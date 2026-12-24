#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct { uint32_t offset, bytes, rate, channels; } Track;
static uint32_t le32(const uint8_t *p){
    return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static int parseTrack(const uint8_t *src,size_t size,Track *out){
    if(size<44 || size>4194304 || memcmp(src,"RIFF",4) ||
       memcmp(src+8,"WAVE",4) || le32(src+4)!=size-8)return 0;
    Track t={0};
    for(size_t pos=12;pos+8<=size;){
        const uint8_t *tag=src+pos;
        uint32_t len=le32(tag+4);
        pos+=8;
        if(len>size-pos)return 0;
        if(!memcmp(tag,"fmt ",4)){
            const uint8_t *p=src+pos;
            if(len<16 || t.rate || p[0]!=1 || p[1] || p[3] ||
               (p[2]!=1 && p[2]!=2) || p[14]!=16 || p[15])return 0;
            t.channels=p[2];t.rate=le32(p+4);
            if(t.rate<8000 || t.rate>48000 || p[12]!=2*t.channels || p[13] ||
               le32(p+8)!=t.rate*2*t.channels)return 0;
        }else if(!memcmp(tag,"data",4)){
            if(t.offset || !len)return 0;
            t.offset=pos;t.bytes=len;
        }
        pos+=len+(len&1);
    }
    if(!t.rate || !t.bytes || t.bytes%(t.channels*2))return 0;
    *out=t;
    return 1;
}
