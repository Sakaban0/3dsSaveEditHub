// Channel zero is reserved for looping music. Each effect keeps its own
// immutable PCM buffer, so no SD reads or allocations occur on key repeat.
#define EFFECT(id, file) extern const uint8_t se_##file[]; extern const uint32_t se_##file##_size;
#include "effects.def"
#undef EFFECT
static const struct { const char *path; const uint8_t *bytes; const uint32_t *size; } sources[]={
#define EFFECT(id, file) [SE_##id]={"sdmc:/3ds/SaveHub/se/" #file ".wav",se_##file,&se_##file##_size},
#include "effects.def"
#undef EFFECT
};
typedef struct {void *pcm; uint32_t samples,rate,channels;} Clip;
static Clip clips[SE_COUNT];
static ndspWaveBuf buffers[2];
static bool audioReady;
static SoundEffect queued=SE_COUNT;
enum { EFFECT_CHANNEL=1, CURSOR_CHANNEL=2, EFFECT_LIMIT=256*1024 };

static bool loadClip(Clip *out,const uint8_t *src,size_t size){
    Track t;
    if(size>EFFECT_LIMIT||!parseTrack(src,size,&t))return false;
    out->pcm=linearAlloc(t.bytes);
    if(!out->pcm)return false;
    memcpy(out->pcm,src+t.offset,t.bytes);
    DSP_FlushDataCache(out->pcm,t.bytes);
    out->samples=t.bytes/(2*t.channels);
    out->rate=t.rate;
    out->channels=t.channels;
    return true;
}
static void effectsStart(void){
    audioReady=true;
    for(int i=0;i<SE_COUNT;i++){
        FILE *f=fopen(sources[i].path,"rb");
        if(f){
            long n=fseek(f,0,SEEK_END)==0?ftell(f):-1;
            if(n>=44&&n<=EFFECT_LIMIT&&fseek(f,0,SEEK_SET)==0){
                uint8_t *tmp=malloc(n);
                if(tmp&&fread(tmp,1,n,f)==(size_t)n)loadClip(&clips[i],tmp,n);
                free(tmp);
            }
            fclose(f);
        }
        if(!clips[i].pcm)loadClip(&clips[i],sources[i].bytes,*sources[i].size);
    }
}
void soundCue(SoundEffect effect){
    if(audioReady&&(unsigned)effect<SE_COUNT)queued=effect;
}
void soundFlush(void){
    if(queued==SE_COUNT)return;
    SoundEffect id=queued;
    queued=SE_COUNT;
    Clip *c=&clips[id];
    if(!c->pcm)return;
    int channel=id==SE_CURSOR?CURSOR_CHANNEL:EFFECT_CHANNEL;
    ndspWaveBuf *buf=&buffers[channel-EFFECT_CHANNEL];
    ndspChnWaveBufClear(channel);
    ndspChnReset(channel);
    ndspChnSetInterp(channel,NDSP_INTERP_LINEAR);
    ndspChnSetRate(channel,(float)c->rate);
    ndspChnSetFormat(channel,c->channels==1?NDSP_FORMAT_MONO_PCM16:NDSP_FORMAT_STEREO_PCM16);
    float gain=id==SE_CURSOR?0.24f:0.48f;
    float mix[12]={gain,gain};
    ndspChnSetMix(channel,mix);
    memset(buf,0,sizeof *buf);
    buf->data_vaddr=c->pcm;
    buf->nsamples=c->samples;
    ndspChnWaveBufAdd(channel,buf);
}
static void effectsFree(void){
    for(int i=0;i<SE_COUNT;i++){
        if(clips[i].pcm)linearFree(clips[i].pcm);
        clips[i]=(Clip){0};
    }
    queued=SE_COUNT;
    audioReady=false;
}
