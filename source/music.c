#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include "music.h"
#include "lang.h"
#include "wav.h"
#include "effects.inc"

extern const uint8_t menuWave[];
extern const uint32_t menuLength;
static ndspWaveBuf buffer;
static void *pcm;
static bool running, paused, external, fallback;

static int prepare(const uint8_t *src,size_t size){
    Track t;
    if(!parseTrack(src,size,&t))return 0;
    pcm=linearAlloc(t.bytes);
    if(!pcm)return 0;
    memcpy(pcm,src+t.offset,t.bytes);
    DSP_FlushDataCache(pcm,t.bytes);
    ndspChnReset(0);
    ndspChnSetInterp(0,NDSP_INTERP_LINEAR);
    ndspChnSetRate(0,(float)t.rate);
    ndspChnSetFormat(0,t.channels==1?NDSP_FORMAT_MONO_PCM16:NDSP_FORMAT_STEREO_PCM16);
    float mix[12]={0.50f,0.50f};
    ndspChnSetMix(0,mix);
    memset(&buffer,0,sizeof buffer);
    buffer.data_vaddr=pcm;
    buffer.nsamples=t.bytes/(2*t.channels);
    buffer.looping=true;
    ndspChnWaveBufAdd(0,&buffer);
    return 1;
}
void musicStart(void){
    if(R_FAILED(ndspInit()))return;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    FILE *f=fopen("sdmc:/3ds/SaveHub/bgm.wav","rb");
    if(f){
        long n=fseek(f,0,SEEK_END)==0?ftell(f):-1;
        if(n>=44 && n<=4194304 && fseek(f,0,SEEK_SET)==0){
            uint8_t *tmp=malloc((size_t)n);
            if(tmp && fread(tmp,1,n,f)==(size_t)n)external=prepare(tmp,n);
            free(tmp);
        }
        fclose(f);
        fallback=!external;
    }
    running=external || prepare(menuWave,menuLength);
    effectsStart();
}
void musicToggle(void){
    if(!running)return;
    paused=!paused;
    ndspChnSetPaused(0,paused);
}
const char *musicLabel(void){
    if(!running)return tr("bgm_off");
    if(paused)return tr("bgm_resume");
    if(external)return tr("bgm_sd");
    if(fallback)return tr("bgm_fallback");
    return tr("bgm_on");
}
void musicStop(void){
    if(!audioReady)return;
    ndspChnWaveBufClear(CURSOR_CHANNEL);
    ndspChnWaveBufClear(EFFECT_CHANNEL);
    if(running)ndspChnWaveBufClear(0);
    ndspExit();
    effectsFree();
    if(pcm)linearFree(pcm);
    pcm=NULL;
    running=false;
}
