#include <3ds.h>
#include <3ds/services/csnd.h>
#include <stdio.h>
#include <stdlib.h>
#include "music.h"
#include "lang.h"
#include "wav.h"
static char status[80];
static int channels[3],numChannels;
static bool initialized,playing,paused,external,fallback;
static void csndFailure(const char *step,Result rc){
    snprintf(status,sizeof status,"CSND %s: %08lX",step,(unsigned long)rc);
}
static bool sendAudio(int slot,void *pcm,u32 size,u32 rate,float gain,bool loop,u32 offset){
    u32 addr=osConvertVirtToPhys(pcm);
    if(!addr){csndFailure("ADDR",0);return false;}
    int ch=channels[slot];
    u32 flags=SOUND_CHANNEL(ch)|SOUND_FORMAT_16BIT|SOUND_LINEAR_INTERP|SOUND_ENABLE|
              (loop?SOUND_REPEAT:SOUND_ONE_SHOT)|(CSND_TIMER(rate)<<16);
    CSND_SetPlayState(ch,0);
    CSND_SetChnRegs(flags,addr+offset,addr,size-offset,CSND_VOL(gain,0.f),0);
    if(loop)CSND_SetBlock(ch,1,addr,size);
    // Do not wait indefinitely on emulators with incomplete CSND emulation.
    Result rc=csndExecCmds(false);
    if(R_FAILED(rc)){csndFailure(loop?"BGM":"SE",rc);return false;}
    return true;
}
static void *convert(const uint8_t *src,Track *t){
    u32 count=t->bytes/(2*t->channels);
    u32 bytes=(count*2+3)&~3u;
    s16 *out=linearAlloc(bytes);
    if(!out)return NULL;
    const u8 *p=src+t->offset;
    for(u32 i=0;i<count;i++,p+=2*t->channels){
        int v=(s16)(p[0]|(p[1]<<8));
        if(t->channels==2)v=(v+(s16)(p[2]|(p[3]<<8)))/2;
        out[i]=v;
    }
    if(count&1)out[count]=0;
    t->bytes=bytes;t->channels=1;
    GSPGPU_FlushDataCache(out,bytes);
    return out;
}
#include "effects.inc"
extern const uint8_t menuWave[];
extern const uint32_t menuLength;
static void *pcm;
static Track music;
static u64 nextLoop,loopTicks,pausedAt,loopStart;
static bool checkingLoop;
static bool startLoop(u64 elapsed){
    loopTicks=(u64)(music.bytes/2)*SYSCLOCK_ARM11/music.rate;
    elapsed%=loopTicks;
    // The first block plays the remaining PCM. The repeat block is the full song.
    u32 offset=(u32)(elapsed*music.rate/SYSCLOCK_ARM11/2)*4;
    if(!sendAudio(0,pcm,music.bytes,music.rate,.90f,true,offset))return false;
    checkingLoop=false;
    loopStart=svcGetSystemTick()-elapsed;
    nextLoop=loopStart+loopTicks+SYSCLOCK_ARM11/30;
    return true;
}
// Some CSND implementations stop at the end even with a repeat block.
void musicUpdate(void){
    if(!playing||paused||svcGetSystemTick()<nextLoop)return;
    // Read back on the following frame without a blocking CSND wait.
    if(!checkingLoop&&R_SUCCEEDED(CSND_UpdateInfo(false))){
        checkingLoop=true;
        return;
    }
    const CSND_ChnInfo *info=checkingLoop?csndGetChnInfo(channels[0]):NULL;
    checkingLoop=false;
    if(info&&info->active)nextLoop+=loopTicks;
    else if(!startLoop(0))playing=false;
}
// An applet may have replaced the channel with a key sound. Its active
// flag alone cannot tell us whether it is still playing our music.
void musicAfterKeyboard(void){
    if(playing&&!paused)playing=startLoop(svcGetSystemTick()-loopStart);
}
static bool prepare(const uint8_t *src,size_t bytes){
    if(!parseTrack(src,bytes,&music)){csndFailure("WAV",bytes);return false;}
    pcm=convert(src,&music);
    if(!pcm){csndFailure("RAM",music.bytes);return false;}
    if(startLoop(0))return true;
    linearFree(pcm);
    pcm=NULL;
    return false;
}
void musicStart(void){
    Result rc=csndInit();
    if(R_FAILED(rc)){csndFailure("INIT",rc);return;}
    initialized=true;
    // Keep music away from the first channels used for short sound effects.
    for(int i=CSND_NUM_CHANNELS-1;i>=0;i--)
        if(csndChannels&(1u<<i)){channels[numChannels++]=i;break;}
    for(int i=0;i<CSND_NUM_CHANNELS&&numChannels<3;i++)
        if((csndChannels&(1u<<i))&&i!=channels[0])channels[numChannels++]=i;
    if(numChannels<3){csndFailure("MASK",csndChannels);return;}
    FILE *f=fopen("sdmc:/3ds/SaveEditHub/bgm.wav","rb");
    if(f){
        long n=fseek(f,0,SEEK_END)==0?ftell(f):-1;
        if(n>=44&&n<=4194304&&fseek(f,0,SEEK_SET)==0){
            uint8_t *tmp=malloc(n);
            if(tmp&&fread(tmp,1,n,f)==(size_t)n)external=prepare(tmp,n);
            free(tmp);
        }
        fclose(f);
        fallback=!external;
    }
    playing=external||prepare(menuWave,menuLength);
    if(playing)status[0]=0;
    effectsStart();
}
void musicToggle(void){
    if(!playing)return;
    if(paused){
        playing=startLoop(pausedAt-loopStart);
        paused=false;
        return;
    }
    CSND_SetPlayState(channels[0],0);
    Result rc=csndExecCmds(false);
    if(R_FAILED(rc)){csndFailure("PAUSE",rc);return;}
    pausedAt=svcGetSystemTick();
    checkingLoop=false;
    paused=true;
}
const char *musicLabel(void){
    if(status[0])return status;
    if(!playing)return tr("bgm_off");
    if(paused)return tr("bgm_resume");
    if(external)return tr("bgm_sd");
    return tr(fallback?"bgm_fallback":"bgm_on");
}
void musicStop(void){
    if(!initialized)return;
    if(playing||audioReady){
        for(int i=0;i<numChannels;i++)CSND_SetPlayState(channels[i],0);
        csndExecCmds(false);
        svcSleepThread(20000000LL);
    }
    csndExit();
    effectsFree();
    if(pcm)linearFree(pcm);
    pcm=NULL;initialized=playing=paused=external=fallback=false;
    numChannels=0;status[0]=0;
}
