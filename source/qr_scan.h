#pragma once
#include "quirc/quirc.h"
#include <string.h>
#include <strings.h>

enum QrResult { QR_WAIT, QR_URL, QR_TEXT, QR_LONG, QR_MEMORY };
static struct {
    struct quirc *reader;
    struct quirc_code code;
    struct quirc_data data;
    int w,h;
    char url[1024];
} scanner;

static void qrRelease(void){
    if(scanner.reader)quirc_destroy(scanner.reader);
    scanner.reader=NULL;
    scanner.w=scanner.h=0;
    memset(&scanner.data,0,sizeof scanner.data);
    memset(&scanner.code,0,sizeof scanner.code);
}
static enum QrResult qrPayload(const unsigned char *p,int n){
    if(n<=0)return QR_TEXT;
    for(int i=0;i<n;i++)if(p[i]<33||p[i]>126||p[i]=='\\'||p[i]=='"')return QR_TEXT;
    int host=n>=8&&!strncasecmp((const char*)p,"https://",8)?8:
             n>=7&&!strncasecmp((const char*)p,"http://",7)?7:0;
    if(!host||host>=n||strchr("/?#:",p[host]))return QR_TEXT;
    if(n>=(int)sizeof scanner.url)return QR_LONG;
    memcpy(scanner.url,p,n);scanner.url[n]=0;
    return QR_URL;
}
static enum QrResult qrScan(const uint16_t *src,int w,int h){
    if(!scanner.reader)scanner.reader=quirc_new();
    if(!scanner.reader)return QR_MEMORY;
    if(w!=scanner.w||h!=scanner.h){
        if(quirc_resize(scanner.reader,w,h)<0)return QR_MEMORY;
        scanner.w=w;scanner.h=h;
    }
    uint8_t *gray=quirc_begin(scanner.reader,NULL,NULL);
    for(int i=0;i<w*h;i++){
        unsigned px=src[i];
        gray[i]=(4*(px>>11)+5*((px>>5)&63)+2*(px&31))>>1;
    }
    quirc_end(scanner.reader);
    enum QrResult result=QR_WAIT;
    int count=quirc_count(scanner.reader);
    for(int i=0;i<count&&i<4;i++){
        quirc_extract(scanner.reader,i,&scanner.code);
        if(quirc_decode(&scanner.code,&scanner.data)){
            quirc_flip(&scanner.code);
            if(quirc_decode(&scanner.code,&scanner.data))continue;
        }
        result=qrPayload(scanner.data.payload,scanner.data.payload_len);
        if(result==QR_URL)break;
    }
    return result;
}
