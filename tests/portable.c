#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../source/wav.h"
#include <stdint.h>
typedef uint8_t byte;

static void audio(const char *name,unsigned rate,unsigned channels,unsigned frames){
    FILE *f=fopen(name,"rb");
    assert(f && fseek(f,0,SEEK_END)==0);
    long n=ftell(f);
    assert(n>0 && n<=4194304);
    rewind(f);
    byte *a=malloc(n);
    assert(a && fread(a,1,n,f)==(size_t)n);
    fclose(f);
    Track tr;
    assert(parseTrack(a,n,&tr));
    assert(tr.bytes>0);
    if(rate)assert(tr.rate==rate && tr.channels==channels && tr.bytes==frames*2*channels);
    assert(!parseTrack(a,n-1,&tr));
    a[0]=0;
    assert(!parseTrack(a,n,&tr));
    free(a);
}
int main(void){
    audio("assets/home.wav",0,0,0);
    audio("assets/menu.wav",0,0,0);
    puts("OK");
}
