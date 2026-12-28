#include <3ds/services/cam.h>

enum { CAM_W=400, CAM_H=240, CAM_BYTES=CAM_W*CAM_H*2 };
#include "camera_log.inc"
#include "qr_scan.h"
static enum QrResult qrState;
static int qrPage,qrPages;
static unsigned qrAttempts;
typedef struct {int w,h,fps; CAMU_Size size; CAMU_FrameRate rate;} CaptureMode;
static const CaptureMode modes[]={
    {400,240,15,SIZE_CTR_TOP_LCD,FRAME_RATE_15},
    {320,240,10,SIZE_QVGA,FRAME_RATE_10},
    {160,120,5,SIZE_QQVGA,FRAME_RATE_5}
};
static struct {
    bool initialized,active,streaming;
    int allocated,receiving,visible,retries,mode,displayMode;
    u32 bytes,shortFrames;
    u16 *pixels[2];
    C3D_Tex tex[2];
    Handle event,error;
    u32 transfer;
    u64 deadline,irqDeadline;
} camera;

static bool stopStream(void){
    bool stopped=true;
    if(camera.streaming){
        stopped=false;
        CAM_STEP(CAMU_StopCapture,PORT_CAM1);
        for(int i=0;i<50;i++){
            bool busy=true;
            if(!camResult("CAMU_IsBusy",CAMU_IsBusy(&busy,PORT_CAM1),false))break;
            if(!busy){stopped=true;break;}
            svcSleepThread(2000000);
        }
        if(!stopped&&!camTrace.reason[0])camProblem("Stop timeout");
        camera.streaming=false;
    }
    CAM_STEP(CAMU_ClearBuffer,PORT_CAM1);
    if(camera.event){svcCloseHandle(camera.event);camera.event=0;}
    return stopped;
}
static void closeCamera(void){
    char originalError[sizeof camTrace.reason];
    memcpy(originalError,camTrace.reason,sizeof originalError);
    if(camera.initialized){
        stopStream();
        CAM_STEP(CAMU_Activate,SELECT_NONE);
        if(camera.error)svcCloseHandle(camera.error);
        camExit();
    }
    for(int i=0;i<camera.allocated;i++)C3D_TexDelete(&camera.tex[i]);
    for(int i=0;i<2;i++)if(camera.pixels[i])linearFree(camera.pixels[i]);
    if(qrState==QR_URL)camLog("QR URL length=%u scans=%u",(unsigned)strlen(scanner.url),qrAttempts);
    else camLog("QR result=%d scans=%u",qrState,qrAttempts);
    qrRelease();
    memset(&camera,0,sizeof camera);
    if(originalError[0])memcpy(camTrace.reason,originalError,sizeof originalError);
    camLogEnd();
}
static const u32 frameEndMarker[4]={0x5a3c761e,0x23ad74e1,0xac39e105,0xfe78d912};
static void *frameTail(u16 *pixels){
    return (u8*)pixels+camera.bytes-sizeof frameEndMarker;
}
static bool queueCamera(int slot){
    u16 *pixels=camera.pixels[slot];
    // A buffer error can also signal the receive event. Reject short frames.
    memcpy(frameTail(pixels),frameEndMarker,sizeof frameEndMarker);
    if(!camResult("Flush tail",GSPGPU_FlushDataCache((u8*)pixels+camera.bytes-32,32),false))return false;
    camera.irqDeadline=0;
    camera.receiving=slot;
    camera.deadline=svcGetSystemTick()+2ULL*SYSCLOCK_ARM11;
    return camResult("CAMU_SetReceiving",CAMU_SetReceiving(&camera.event,pixels,PORT_CAM1,camera.bytes,(s16)camera.transfer),false);
}
static bool startStream(void){
    if(!CAM_STEP(CAMU_ClearBuffer,PORT_CAM1))return false;
    camLog("begin CAMU_SetReceiving + CAMU_StartCapture");
    camCheckpoint();
    svcClearEvent(camera.error);
    if(!queueCamera(0)||!camResult("CAMU_StartCapture",CAMU_StartCapture(PORT_CAM1),false))return false;
    camLog("capture started mode=%d",camera.mode);
    camera.streaming=true;
    return true;
}
static bool configureStream(int mode){
    const CaptureMode *m=modes+mode;
    camera.mode=mode;camera.shortFrames=0;
    camera.bytes=m->w*m->h*2;
    camLog("mode=%d %dx%d RGB565 %dfps frame_bytes=%lu",mode,m->w,m->h,m->fps,(unsigned long)camera.bytes);
    if(!CAM_STEP(CAMU_SetSize,SELECT_OUT1,m->size,CONTEXT_A)||
       !CAM_STEP(CAMU_SetOutputFormat,SELECT_OUT1,OUTPUT_RGB_565,CONTEXT_A)||
       !CAM_STEP(CAMU_SetFrameRate,SELECT_OUT1,m->rate)||
       !CAM_STEP(CAMU_SetTrimming,PORT_CAM1,false))return false;
    // DMA chunks may span scanlines (400x240 uses 3840-byte chunks).
    u32 maximum=0;
    if(!CAM_STEP(CAMU_GetMaxBytes,&maximum,m->w,m->h))return false;
    camLog("requested=%lu",(unsigned long)maximum);
    if(!CAM_STEP(CAMU_SetTransferBytes,PORT_CAM1,maximum,m->w,m->h))return false;
    if(!CAM_STEP(CAMU_GetTransferBytes,&camera.transfer,PORT_CAM1))return false;
    camTrace.units[mode]=camera.transfer;
    camLog("actual=%lu",(unsigned long)camera.transfer);
    if(!camera.transfer||camera.transfer>32767||camera.bytes%camera.transfer)
        return camProblem("Invalid transfer size");
    if(!CAM_STEP(CAMU_Activate,SELECT_OUT1)||
       !CAM_STEP(CAMU_GetBufferErrorInterruptEvent,&camera.error,PORT_CAM1))return false;
    return startStream();
}
static bool nextMode(int first){
    for(int i=first;i<(int)(sizeof modes/sizeof modes[0]);i++){
        if(i){
            if(!stopStream())return false;
            if(camera.error){svcCloseHandle(camera.error);camera.error=0;}
            if(!CAM_STEP(CAMU_Activate,SELECT_NONE))return false;
            camTrace.restarts++;
        }
        camTrace.reason[0]=0;
        if(configureStream(i))return true;
        strcpy(camTrace.results[i],camTrace.reason);
    }
    return false;
}
static bool openCamera(void){
    qrState=QR_WAIT;qrPage=qrAttempts=0;qrPages=1;
    memset(scanner.url,0,sizeof scanner.url);
    camLogBegin();
    if(!CAM_STEP(camInit)){camLogEnd();return false;}
    camera.initialized=true;
    for(int i=0;i<2;i++){
        camera.pixels[i]=linearMemAlign(CAM_BYTES,128);
        if(!camera.pixels[i]){camProblem("linearMemAlign");goto fail;}
        if(!C3D_TexInit(&camera.tex[i],512,256,GPU_RGB565)){camProblem("C3D_TexInit");goto fail;}
        camLog("buffer=%d linear_free=%lu",i,(unsigned long)linearSpaceFree());
        camera.allocated++;
        memset(camera.tex[i].data,0,512*256*2);
        C3D_TexFlush(&camera.tex[i]);
        if(!CAM_STEP(GSPGPU_FlushDataCache,camera.pixels[i],CAM_BYTES))goto fail;
    }
    if(!nextMode(0))goto fail;
    camera.active=true;
    return true;
fail:
    closeCamera();return false;
}
static bool recoverStream(void){
    strcpy(camTrace.results[camera.mode],camTrace.reason);
    camera.retries++;
    return nextMode(camera.mode+1);
}
static bool updateCamera(void){
    // A zero-duration poll returns positive 0x09401BFE while pending. Only zero signals.
    Result irq=svcWaitSynchronization(camera.error,0);
    if(irq!=0&&R_DESCRIPTION(irq)!=RD_TIMEOUT){
        camResult("Wait error event",irq,false);return recoverStream();
    }
    Result rc=svcWaitSynchronization(camera.event,0);
    if(irq==0){
        svcClearEvent(camera.error);
        camTrace.interrupts[camera.mode]++;
        // The transfer can finish after the interrupt. Allow two frame periods.
        if(!camera.irqDeadline){
            camera.irqDeadline=svcGetSystemTick()+2ULL*SYSCLOCK_ARM11/modes[camera.mode].fps;
            camLog("buffer IRQ mode=%d event=0x%08lX",camera.mode,(unsigned long)(u32)rc);
        }
    }
    if(rc!=0){
        if(R_DESCRIPTION(rc)!=RD_TIMEOUT){camResult("Wait frame",rc,false);return recoverStream();}
        if(camera.irqDeadline&&svcGetSystemTick()>=camera.irqDeadline){
            camProblem("Buffer IRQ timeout");return recoverStream();
        }
        if(svcGetSystemTick()>=camera.deadline){camProblem("Frame timeout");return recoverStream();}
        return true;
    }
    svcCloseHandle(camera.event);camera.event=0;
    int slot=camera.receiving;
    u16 *src=camera.pixels[slot];
    // Start the next DMA before touching the completed buffer.
    if(!queueCamera(slot^1))return recoverStream();
    if(!camResult("Invalidate cache",GSPGPU_InvalidateDataCache(src,camera.bytes),false))return recoverStream();
    if(!memcmp(frameTail(src),frameEndMarker,sizeof frameEndMarker)){
        // The next receive has already been queued; tolerate startup drops.
        if(++camera.shortFrames<3)return true;
        camProblem("Short frame");return recoverStream();
    }
    camera.shortFrames=0;
    static const int spread[]={0,1,4,5,16,17,20,21};
    int next=camera.visible^1;
    u16 *dst=camera.tex[next].data;
    const CaptureMode *m=modes+camera.mode;
    for(int y=0;y<m->h;y++){
        int base=(y/8)*512*8+2*spread[y&7];
        for(int x=0;x<m->w;x++)
            dst[base+(x/8)*64+spread[x&7]]=src[y*m->w+x];
    }
    C3D_TexFlush(&camera.tex[next]);
    camera.visible=next;camera.displayMode=camera.mode;
    if(!camTrace.frames||camera.retries)camLog("valid frame=%u mode=%d slot=%d",camTrace.frames+1,camera.mode,slot);
    camTrace.frames++;
    if((camTrace.frames-1)%((m->fps+4)/5)==0){
        qrAttempts++;
        enum QrResult result=qrScan(src,m->w,m->h);
        if(result==QR_MEMORY)return camProblem("QR allocation");
        if(result!=QR_WAIT)qrState=result;
    }
    camTrace.reason[0]=0;
    camera.retries=0;
    return true;
}
static void drawCamera(void){
    screen(top);
    const CaptureMode *m=modes+camera.displayMode;
    int crop=m->w*CAM_H/CAM_W,topRow=(m->h-crop)/2;
    float zoom=(float)CAM_W/m->w;
    Tex3DS_SubTexture r={m->w,crop,0,1-topRow/256.f,m->w/512.f,1-(topRow+crop)/256.f};
    C2D_DrawImageAt((C2D_Image){&camera.tex[camera.visible],&r},0,0,0,NULL,zoom,zoom);
    screen(bottom);
    line(16,24,288,1,accent,tr("preview"));
    line(230,24,80,1,muted,CAM_DIAG);
    line(16,49,288,1,muted,camTrace.model);
    if(qrState==QR_TEXT||qrState==QR_LONG)
        line(16,137,288,1,accent,tr(qrState==QR_LONG?"qr_long":"qr_text"));
    char details[64];
    snprintf(details,sizeof details,"%d x %d   %d fps   QR %u",m->w,m->h,m->fps,qrAttempts);
    line(16,76,288,1,muted,tr("camera_info"));
    if(camTrace.frames)line(16,110,288,1,white,details);
    hubButton(16,166,288,"B",tr("close"),focus);
}

static void drawQrResult(void){
    screen(top);
    line(12,10,280,1,C2D_Color32(161,231,100,255),tr("qr_success"));
    C2D_DrawRectSolid(12,36,0,376,1,focus);
    const char *s=scanner.url;
    int rows=0;
    while(*s){
        char part[96];int n=0;
        while(*s&&n<95){
            part[n++]=*s++;part[n]=0;
            if(measure(part)>372){part[--n]=0;s--;break;}
        }
        if(!n)break;
        if(rows/8==qrPage)line(12,44+24*(rows%8),376,1,white,part);
        rows++;
    }
    qrPages=(rows+7)/8;
    char page[32];snprintf(page,sizeof page,"%d / %d",qrPage+1,qrPages);
    line(312,10,82,1,accent,page);
    screen(bottom);
    line(16,5,288,1,white,tr("qr_local"));
    if(qrPages>1)line(16,29,288,1,accent,tr("qr_page"));
    hubButton(16,57,288,"X",tr("qr_again"),C2D_Color32(23,46,69,255));
    hubButton(16,106,288,"A",tr("qr_fetch"),focus);
    hubButton(16,166,288,"B",tr("close"),focus);
}
static void drawCameraReport(void){
    char buf[144];
    screen(top);
    snprintf(buf,sizeof buf,"%s   %s   frames: %u",CAM_DIAG,camTrace.model,camTrace.frames);
    line(12,10,376,1,accent,buf);
    for(int i=0;i<3;i++){
        int y=44+63*i;
        snprintf(buf,sizeof buf,"%dx%d  %d fps   DMA %u   IRQ %u",modes[i].w,modes[i].h,
            modes[i].fps,camTrace.units[i],camTrace.interrupts[i]);
        line(12,y,376,1,muted,buf);
        line(12,y+22,376,1,white,camTrace.results[i][0]?camTrace.results[i]:"--");
    }
    screen(bottom);
    line(12,16,296,1,accent,tr("camera_error"));
    line(12,52,296,1,white,camTrace.reason);
    if(camTrace.ioError)snprintf(buf,sizeof buf,"SD log error (%d)",camTrace.ioCode);
    else strcpy(buf,"/3ds/SaveEditHub/log/");
    line(12,92,296,1,muted,buf);
    if(!camTrace.ioError)line(12,118,296,1,white,camTrace.name);
    hubButton(16,166,288,"B",tr("close"),focus);
}
