#include <stdarg.h>
#include <time.h>
#define CAM_DIAG "CAM09"
#define CAMERA_LOG_ROOT "sdmc:/3ds/SaveEditHub"
#define CAMERA_LOG_DIR CAMERA_LOG_ROOT "/log"
static struct {
    FILE *file;
    char buffer[4096],path[112],name[56];
    const char *model;
    u64 start;
    unsigned frames,restarts;
    bool ioError;
    char reason[80],results[3][80];
    unsigned units[3],interrupts[3];
    int ioCode;
} camTrace;

static void camCheckpoint(void){
    if(camTrace.file&&fflush(camTrace.file))camTrace.ioError=true;
}
static const char *camModel(void){
    static const char *const models[]={"3DS (CTR)","3DS XL (SPR)","New 3DS (KTR)","2DS (FTR)","New 3DS XL (RED)","New 2DS XL (JAN)"};
    u8 id=255;
    if(R_FAILED(cfguInit()))return "unknown";
    Result rc=CFGU_GetSystemModel(&id);
    cfguExit();
    return R_SUCCEEDED(rc)&&id<sizeof models/sizeof *models?models[id]:"unknown";
}
static void camStamp(char stamp[32],const char *format){
    time_t now=time(NULL);
    struct tm *tm=localtime(&now);
    if(!tm||!strftime(stamp,32,format,tm))strcpy(stamp,"unknown");
}
static FILE *newCameraLog(void){
    char stamp[32];
    camStamp(stamp,"%Y-%m-%d_%H-%M-%S");
    for(int i=0;i<1000;i++){
        if(i)snprintf(camTrace.name,sizeof camTrace.name,"%s_%s_%03d.log",stamp,CAM_DIAG,i);
        else snprintf(camTrace.name,sizeof camTrace.name,"%s_%s.log",stamp,CAM_DIAG);
        snprintf(camTrace.path,sizeof camTrace.path,CAMERA_LOG_DIR "/%s",camTrace.name);
        int fd=open(camTrace.path,O_CREAT|O_EXCL|O_WRONLY,0666);
        if(fd<0){
            if(errno==EEXIST)continue;
            return NULL;
        }
        FILE *file=fdopen(fd,"w");
        if(!file){int code=errno;close(fd);errno=code;}
        return file;
    }
    errno=EEXIST;
    return NULL;
}
static void camLog(const char *fmt,...){
    if(!camTrace.file)return;
    unsigned long ms=(unsigned long)((svcGetSystemTick()-camTrace.start)*1000/SYSCLOCK_ARM11);
    char stamp[32];
    camStamp(stamp,"%Y-%m-%d %H:%M:%S");
    va_list args;
    va_start(args,fmt);
    if(fprintf(camTrace.file,"[%s] +%lums ",stamp,ms)<0||vfprintf(camTrace.file,fmt,args)<0||
       fputc('\n',camTrace.file)==EOF)camTrace.ioError=true;
    va_end(args);
}
static void camLogBegin(void){
    memset(&camTrace,0,sizeof camTrace);
    camTrace.start=svcGetSystemTick();
    camTrace.model=camModel();
    mkdir("sdmc:/3ds",0777);
    mkdir(CAMERA_LOG_ROOT,0777);
    mkdir(CAMERA_LOG_DIR,0777);
    camTrace.file=newCameraLog();
    if(!camTrace.file){camTrace.ioError=true;camTrace.ioCode=errno;return;}
    setvbuf(camTrace.file,camTrace.buffer,_IOFBF,sizeof camTrace.buffer);
    camLog("=== SaveEditHub v%s camera %s build=%s %s ===",SAVEEDITHUB_VERSION,CAM_DIAG,__DATE__,__TIME__);
    camLog("file=%s clock=3DS local",camTrace.name);
    camLog("diagnostic=%s model=%s",CAM_DIAG,camTrace.model);
    camLog("OUT1 %dx%d RGB565 15fps bytes=%d linear_free=%lu",CAM_W,CAM_H,CAM_BYTES,(unsigned long)linearSpaceFree());
    camCheckpoint();
}
static void camLogEnd(void){
    camLog("end frames=%u retries=%u result=%s",camTrace.frames,camTrace.restarts,
           camTrace.reason[0]?camTrace.reason:"closed");
    if(camTrace.file&&fclose(camTrace.file))camTrace.ioError=true;
    if(camTrace.file&&!camTrace.ioError){
        FILE *check=fopen(camTrace.path,"rb");
        char linebuf[160];
        if(!check||!fgets(linebuf,sizeof linebuf,check)||!strstr(linebuf,CAM_DIAG))camTrace.ioError=true;
        if(check)fclose(check);
    }
    camTrace.file=NULL;
}
static bool camProblem(const char *why){
    snprintf(camTrace.reason,sizeof camTrace.reason,"%s",why);
    camLog("ERROR %s frames=%u",why,camTrace.frames);
    camCheckpoint();
    return false;
}
static bool camResult(const char *step,Result rc,bool verbose){
    if(rc==0){
        if(verbose)camLog("OK %s",step);
        return true;
    }
    snprintf(camTrace.reason,sizeof camTrace.reason,"%s 0x%08lX",step,(unsigned long)(u32)rc);
    camLog("ERROR %s level=%d summary=%d module=%d description=%d frames=%u",
           camTrace.reason,(int)R_LEVEL(rc),(int)R_SUMMARY(rc),(int)R_MODULE(rc),(int)R_DESCRIPTION(rc),camTrace.frames);
    camCheckpoint();
    return false;
}
#define CAM_STEP(fn,...) (camLog("begin %s",#fn),camResult(#fn,fn(__VA_ARGS__),true))
