#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
static u64 gameId;
static FILE *files[12];
static DIR *directory;
static C3D_Tex textures[12];
static bool archiveOpen,sleepBlocked;
static FS_Archive archive;
static bool drawing,waitRelease;
// Present a real intermediate frame while the caller is still running.
// The counter names the current stage, not a time estimate.
static void progressFrame(const char *title,const char *detail,u32 stage,u32 count,bool writing){
    if(!C3D_FrameBegin(C3D_FRAME_SYNCDRAW))return;
    screen(bottom);
    char counter[32];
    snprintf(counter,sizeof counter,"%u / %u",(unsigned)stage,(unsigned)count);
    u32 color=writing?C2D_Color32(255,102,102,255):accent;
    line(16,54,210,1,color,title);
    line(304-measure(counter),54,80,1,muted,counter);
    C2D_DrawRectSolid(16,94,0,288,8,focus);
    C2D_DrawRectSolid(16,94,0,288*stage/count,8,color);
    line(16,124,288,1,white,detail);
    line(16,186,288,1,muted,tr("busy"));
    C3D_FrameEnd(0);
    waitRelease=true;
}
static u32 crcBytes(const u8 *p,u32 len){
    u32 v=~0u;
    while(len--){v^=*p++;for(int i=0;i<8;i++)v=(v>>1)^((v&1)?0xedb88320u:0);}
    return ~v;
}
static void releaseModule(void){
    for(int i=1;i<12;i++){
        if(files[i]){fclose(files[i]);files[i]=NULL;}
        if(textures[i].data){C3D_TexDelete(&textures[i]);memset(&textures[i],0,sizeof textures[i]);}
    }
    if(directory){closedir(directory);directory=NULL;}
    if(archiveOpen){FSUSER_CloseArchive(archive);archiveOpen=false;}
    if(sleepBlocked){aptSetSleepAllowed(true);sleepBlocked=false;}
    free(ram);ram=NULL;
}
static Result iconFile(Handle *h,u32 medium){
    u32 ap[]={(u32)gameId,gameId>>32,medium,0},fp[]={0,0,2,0x6e6f6369,0};
    return FSUSER_OpenFileDirectly(h,ARCHIVE_SAVEDATA_AND_CONTENT,
        (FS_Path){PATH_BINARY,sizeof ap,ap},(FS_Path){PATH_BINARY,sizeof fp,fp},FS_OPEN_READ,0);
}
static bool presentTitle(u32 medium){
    if(medium==MEDIATYPE_GAME_CARD){
        bool inserted=false; FS_CardType type;
        if(R_FAILED(FSUSER_CardSlotIsInserted(&inserted))||!inserted||
            R_FAILED(FSUSER_GetCardType(&type))||type!=CARD_CTR)return false;
    }
    Handle h;
    if(R_SUCCEEDED(iconFile(&h,medium))){FSFILE_Close(h);return true;}
    if(R_FAILED(amInit()))return false;
    bool found=false;u32 n=0,got=0;
    if(R_SUCCEEDED(AM_GetTitleCount(medium,&n))&&n&&n<=8192){
        u64 *ids=malloc(n*sizeof *ids);
        if(ids&&R_SUCCEEDED(AM_GetTitleList(&got,medium,n,ids)))
            for(u32 i=0;i<got;i++)if(ids[i]==gameId)found=true;
        free(ids);
    }
    amExit();return found;
}
static Result transferFile(const char *name,void *buf,u32 len,bool write){
    Handle h;u64 size=0;u32 n=0;
    Result rc=FSUSER_OpenFile(&h,archive,fsMakePath(PATH_ASCII,name),write?FS_OPEN_WRITE:FS_OPEN_READ,0);
    if(R_FAILED(rc))return rc;
    rc=FSFILE_GetSize(h,&size);
    if(R_SUCCEEDED(rc)&&size==len)
        rc=write?FSFILE_Write(h,&n,0,buf,len,FS_WRITE_FLUSH):FSFILE_Read(h,&n,0,buf,len);
    Result closed=FSFILE_Close(h);
    return R_FAILED(rc)?rc:n!=len?-1:closed;
}
static bool range(u32 p,u32 n){return p>=CODE_START&&p<ARENA&&n<=ARENA-p;}
static char *stringAt(u32 p){
    if(!range(p,1)||!memchr(ram+p,0,ARENA-p)){fault=true;return NULL;}
    return (char*)ram+p;
}
static bool validTitle(u32 low,u32 high,u32 media){
    return high==0x40000&&gameId==(((u64)high<<32)|low)&&(media==MEDIATYPE_SD||media==MEDIATYPE_GAME_CARD);
}
static u32 service(u32 op,u32 a,u32 b,u32 c){
    u32 q[8]={0};
    FILE *f=a<12?files[a]:NULL;
    char *s=NULL,*other=NULL;
    int words=op==VM_IMAGE?8:op==ICON?4:(op==VM_TEXT||op==VM_BOX||op==VM_KEYBOARD)?5:0;
    if(words){
        if(!range(a,words*4))goto bad;
        memcpy(q,ram+a,words*4);
    }
    if(op==VM_OPEN||op==DIR_OPEN||op==MAKE_DIR||op==FILE_TYPE){
        s=stringAt(a);
        if(!s||strncmp(s,"sdmc:/",6)||strstr(s,"/../")||strchr(s,'\\'))goto bad;
    }
    switch(op){
    case VM_STORAGE:{
        // Private two-slot storage. Modules cannot supply an overwrite path.
        if(a>7||!gameId||!c||c>65536||!range(b,c))goto bad;
        const char *dir=(a&4)?"sdmc:/3ds/SaveEditHub/settings":"sdmc:/3ds/SaveEditHub/templates";
        char path[96];
        snprintf(path,sizeof path,"%s/%08lX%08lX-%lu.bin",dir,
                 (unsigned long)(gameId>>32),(unsigned long)(u32)gameId,(unsigned long)(a&1));
        bool write=(a&2)!=0;
        if(write&&mkdir(dir,0777)&&errno!=EEXIST)return 2;
        FILE *slot=fopen(path,write?"wb":"rb");
        if(!slot)return !write&&errno==ENOENT?0:2;
        bool ok=write?fwrite(ram+b,1,c,slot)==c:
            fread(ram+b,1,c,slot)==c&&fgetc(slot)==EOF&&!ferror(slot);
        return fclose(slot)==0&&ok?1:2;
    }
    case VM_PROGRESS:{
        u32 stage=c&255,count=(c>>8)&255;
        s=stringAt(a);other=stringAt(b);
        if(!s||!other||drawing||!stage||stage>count)goto bad;
        progressFrame(s,other,stage,count,(c&65536)!=0);
        return 0;
    }
    case VM_LANGUAGE:return isJapanese();
    case VM_SCREEN:if(!drawing||a>1)goto bad;screen(a?bottom:top);return 0;
    case VM_TEXT:
        s=stringAt(q[4]);if(!drawing||!s||q[2]>1024)goto bad;
        line(q[0],q[1],q[2],1,q[3],s);return 0;
    case MEASURE:s=stringAt(a);return s?measure(s):0;
    case VM_BOX:
        if(!drawing)goto bad;
        C2D_DrawRectSolid((int)q[0],(int)q[1],0,q[2],q[3],q[4]);return 0;
    case CREATE_TEXTURE:
        if(a<8||b<8||a>1024||b>1024||(a&(a-1))||(b&(b-1)))goto bad;
        for(int i=1;i<12;i++)if(!textures[i].data){
            if(!C3D_TexInit(&textures[i],a,b,c?GPU_RGBA4:GPU_RGB565))return 0;
            C3D_TexSetFilter(&textures[i],GPU_NEAREST,GPU_NEAREST);return i;
        }
        return 0;
    case UPLOAD:case DROP:{
        if(!a||a>=12||!textures[a].data)goto bad;
        C3D_Tex *t=&textures[a];
        if(op==DROP){C3D_TexDelete(t);memset(t,0,sizeof *t);return 0;}
        if(c!=2u*t->width*t->height||!range(b,c))goto bad;
        memcpy(t->data,ram+b,c);C3D_TexFlush(t);return 0;
    }
    case VM_IMAGE:{
        if(!drawing||!q[0]||q[0]>=12||!textures[q[0]].data)goto bad;
        C3D_Tex *t=&textures[q[0]];
        float w=t->width,h=t->height,z=q[7]/100.f;
        if(q[3]>w||q[4]>h||q[5]>w-q[3]||q[6]>h-q[4])goto bad;
        Tex3DS_SubTexture r={q[3],q[4],q[5]/w,1-q[6]/h,(q[5]+q[3])/w,1-(q[6]+q[4])/h};
        C2D_DrawImageAt((C2D_Image){t,&r},(int)q[1],(int)q[2],.4f,NULL,z,z);return 0;
    }
    case CUE:if(a<SE_COUNT)soundCue(a);return 0;
    case VM_TOUCH:{
        if(!range(a,8))goto bad;
        touchPosition t;hidTouchRead(&t);putMem(a,4,t.px);putMem(a+4,4,t.py);return 0;
    }
    case VM_KEYBOARD:{
        s=stringAt(q[0]);other=stringAt(q[1]);
        if(drawing||!s||!other||!range(q[2],256)||q[4]>255)goto bad;
        SwkbdState kb;swkbdInit(&kb,q[3]?SWKBD_TYPE_NUMPAD:SWKBD_TYPE_NORMAL,2,q[4]);
        swkbdSetHintText(&kb,s);swkbdSetInitialText(&kb,other);
        SwkbdButton result=swkbdInputText(&kb,(char*)ram+q[2],256);
        musicAfterKeyboard();
        return result==SWKBD_BUTTON_CONFIRM;
    }
    case VM_OPEN:
        for(int i=1;i<12;i++)if(!files[i]){
            if(b){
                int fd=open(s,O_WRONLY|O_CREAT|O_EXCL,0666);
                if(fd<0)return 0;
                files[i]=fdopen(fd,"wb");if(!files[i])close(fd);
            }else files[i]=fopen(s,"rb");
            return files[i]?i:0;
        }
        return 0;
    case VM_CLOSE:if(!f)goto bad;files[a]=NULL;return fclose(f);
    case VM_READ:case VM_WRITE:case READLINE:
        if(!f||!range(b,c))goto bad;
        if(op==READLINE)return c&&fgets((char*)ram+b,c,f)!=NULL;
        return op==VM_READ?fread(ram+b,1,c,f):fwrite(ram+b,1,c,f);
    case VM_SEEK:if(!f||c>2)goto bad;return fseek(f,(long)b,c);
    case IOERROR:if(!f)goto bad;return ferror(f);
    case DIR_OPEN:if(directory)goto bad;directory=opendir(s);return directory!=NULL;
    case DIR_NEXT:{
        if(!directory||!range(b,c))goto bad;
        errno=0;struct dirent *e=readdir(directory);
        if(!e)return errno?-1:0;
        if(strlen(e->d_name)>=c)return -1;
        strcpy((char*)ram+b,e->d_name);return 1;
    }
    case DIR_CLOSE:if(!directory)goto bad;closedir(directory);directory=NULL;return 0;
    case FILE_TYPE:{struct stat st;return stat(s,&st)?0:S_ISDIR(st.st_mode)?2:1;}
    case MAKE_DIR:return mkdir(s,0777)?errno:0;
    case VM_CLOCK:{u64 now=osGetTime();if(!range(a,8))goto bad;memcpy(ram+a,&now,8);return 0;}
    case PRESENT:return validTitle(a,b,c)&&presentTitle(c);
    case ICON:{
        if(!validTitle(q[0],q[1],q[2])||!range(q[3],4608))goto bad;
        Handle h;u32 got=0;if(R_FAILED(iconFile(&h,q[2])))return 0;
        Result r=FSFILE_Read(h,&got,0x24c0,ram+q[3],4608);FSFILE_Close(h);
        return R_SUCCEEDED(r)&&got==4608;
    }
    case SAVE_OPEN:{
        if(archiveOpen||!validTitle(a,b,c))goto bad;
        u32 path[]={c,a,b};
        Result rc=FSUSER_OpenArchive(&archive,ARCHIVE_USER_SAVEDATA,(FS_Path){PATH_BINARY,sizeof path,path});
        archiveOpen=R_SUCCEEDED(rc);return rc;
    }
    case SAVE_CLOSE:if(!archiveOpen)goto bad;archiveOpen=false;return FSUSER_CloseArchive(archive);
    case SAVE_READ:case SAVE_WRITE:
        s=stringAt(a);if(!archiveOpen||!range(b,c)||!c||!s||*s!='/'||strstr(s,".."))goto bad;
        return transferFile(s,ram+b,c,op==SAVE_WRITE);
    case SAVE_COMMIT:
        if(!archiveOpen)goto bad;
        return FSUSER_ControlArchive(archive,ARCHIVE_ACTION_COMMIT_SAVE_DATA,NULL,0,NULL,0);
    case VM_SLEEP:sleepBlocked=!a;aptSetSleepAllowed(a!=0);return 0;
    case VM_LAUNCH:
        if(!validTitle(a,b,c)||drawing)goto bad;
        aptSetChainloader(gameId,c);hubLaunching=true;return 0;
    case VM_FILL:if(!range(a,c))goto bad;memset(ram+a,b,c);return a;
    case VM_COMPARE:case VM_COPY:
        if(!c)return op==VM_COPY?a:0;
        if(!range(a,c)||!range(b,c))goto bad;
        if(op==VM_COMPARE)return memcmp(ram+a,ram+b,c);
        memmove(ram+a,ram+b,c);return a;
    case STRING_COMPARE:s=stringAt(a);other=stringAt(b);return s&&other?strcmp(s,other):0;
    case VM_LENGTH:s=stringAt(a);return s?strlen(s):0;
    case VM_CRC32:if(!range(a,b))goto bad;return crcBytes(ram+a,b);
    }
bad:
    fault=true;return 0;
}
