#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../source/wav.h"
#include "../source/neppuu/save.h"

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
    data[0]=0xfe; data[1]=0xff; data[4]=0xf1; data[5]=0xc4; data[6]=0x46; data[7]=2;
    data[0x1c438]=1;
    int p=0x5acc;
    data[p]=1;data[p+4]=5;data[p+18]=82;data[p+34]=0x59;
    encode();
    assert(decode()==1 && record(0)==p);
    toggle(p);setlevel(p,67);setlevel(p,100);
    encode();
    assert(decode()==1 && data[p+34]==0x19 && data[p+18]==67);
    encode();data[42]^=1;
    assert(!decode());
    puts("OK");
}
