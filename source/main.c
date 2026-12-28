#include "editor.h"
#include "music.h"
#include "lang.h"
#include <stdio.h>
bool hubLaunching;

#include "library.inc"
static bool loadError;
C3D_RenderTarget *top,*bottom;
unsigned int white,muted,accent,bg,focus;
#include "jp.inc"
void screen(C3D_RenderTarget *target){
    C2D_TargetClear(target,bg);
    C2D_SceneBegin(target);
}

#include "module_menu.inc"
static void menu(int index){
    if(camera.active){drawCamera();return;}
    if(qrState==QR_URL){drawQrResult();return;}
    if(menuNotice&&!strcmp(menuNotice,"camera_error")){drawCameraReport();return;}
    if(up.offer){
        screen(top);
        line(16,12,368,1,accent,tr(up.fresh?"install_new":"check"));
        line(16,48,368,1,white,up.id);
        if(!up.fresh){
            line(16,76,368,1,white,library[index].h.text[isJapanese()?0:2]);
            line(16,98,368,1,muted,library[index].h.text[isJapanese()?1:3]);
        }
        line(16,135,368,1,accent,tr("qr_source"));
        line(16,162,368,1,white,up.source);
        line(16,205,368,1,muted,tr("qr_trust"));
        screen(bottom);drawOffer(index);return;
    }
    char buf[80];
    screen(top);
    line(16,10,146,.70f,white,tr("title"));
    snprintf(buf,sizeof buf,"%02d  /  %02d",available?index+1:0,available);
    line(168,15,137,1,muted,"v" SAVEEDITHUB_VERSION "  " NET_DIAG);
    line(311,15,81,.47f,accent,buf);
    C2D_DrawRectSolid(16,43,0,368,1,focus);
    for(int i=index/ROWS*ROWS;i<available && i<index/ROWS*ROWS+ROWS;i++){
        int y=51+(i%ROWS)*46;
        if(i==index){
            C2D_DrawRectSolid(14,y,0,372,43,focus);
            C2D_DrawRectSolid(14,y,0,4,43,accent);
        }
        const Header *h=&library[i].h;
        snprintf(buf,sizeof buf,"Ver. %s",h->release[0]?h->release:"--");
        const char *stamp=h->built[0]?h->built:"--";
        int ver=measure(buf),dateWidth=measure(stamp);
        if(ver>115)ver=115;
        if(dateWidth>115)dateWidth=115;
        line(24,y+3,348-ver,1,white,h->text[isJapanese()?0:2]);
        line(24,y+23,351-dateWidth,1,muted,h->text[isJapanese()?1:3]);
        line(380-ver,y+3,ver,1,accent,buf);
        line(380-dateWidth,y+23,dateWidth,1,white,stamp);
    }
    if(!available)line(16,72,368,1,accent,tr(failure));
    screen(bottom);
    if(confirming){drawConfirmation(index);return;}
    if(available)hubButton(10,12,146,"Y",tr("remove"),C2D_Color32(113,50,60,255));
    hubButton(164,12,146,"X",tr("camera"),focus);
    bool clockWarning=menuNotice&&!strcmp(menuNotice,"clock_check");
    if(menuNotice)line(12,63,296,1,(!strcmp(menuNotice,"updated")||!strcmp(menuNotice,"installed"))?C2D_Color32(161,231,100,255):accent,tr(menuNotice));
    else if(loadError)line(12,63,296,1,accent,tr(failure));
    else if(available){
        snprintf(buf,sizeof buf,"%s  %s",tr("sd"),library[index].h.hint);
        line(12,63,296,1,accent,buf);
    }
    if(available){
        line(12,91,296,1,muted,up.status[0]?up.status:tr("folders"));
        if(!clockWarning||up.certDate)line(12,114,296,1,muted,tr(clockWarning?"cert_date":"original"));
        hubButton(10,145,146,"A",tr("controls"),focus);
        hubButton(164,145,146,"R",tr("check"),focus);
    }else{
        line(12,94,296,1,white,up.status[0]?up.status:tr("install"));
        if(clockWarning){
            if(up.certDate)line(12,119,296,1,muted,tr("cert_date"));
        }else line(12,119,296,1,accent,"/3ds/SaveEditHub/modules/");
        if(!clockWarning)line(12,151,296,1,muted,tr("restart"));
    }
    line(12,192,296,1,white,tr("quit"));
    line(12,215,296,1,accent,musicLabel());
}
// Opt-in boot check. Avoid citro2d, font textures, sound and file writes.
// The built-in console has an ASCII font only. Run SD calls on demand so
// the first screen also distinguishes failures before the filesystem probe.
static void bootCheck(void){
    consoleInit(GFX_TOP,NULL);
    printf("\x1b[2JSaveEditHub  /  BOOT CHECK  01\n\n");
    printf("main + gfx: OK\n");
    printf("A: Check SD (read only)\nSTART: Exit\n");
    bool tested=false;
    while(aptMainLoop()){
        hidScanInput();
        u32 down=hidKeysDown();
        if(down&KEY_START)break;
        if(!tested&&(down&KEY_A)){
            tested=true;
            printf("\nChecking SD...\n");
            gfxFlushBuffers();
            gspWaitForVBlank();
            bool present=false,writable=false;
            Result rc=FSUSER_IsSdmcDetected(&present);
            printf("Detect  %08lX  %s\n",(unsigned long)rc,R_FAILED(rc)?"?":present?"YES":"NO");
            rc=FSUSER_IsSdmcWritable(&writable);
            printf("Write   %08lX  %s\n",(unsigned long)rc,R_FAILED(rc)?"?":writable?"YES":"NO");
            FS_Archive sd;
            rc=FSUSER_OpenArchive(&sd,ARCHIVE_SDMC,fsMakePath(PATH_EMPTY,""));
            printf("Open    %08lX  %s\n",(unsigned long)rc,R_FAILED(rc)?"FAIL":"OK");
            if(R_SUCCEEDED(rc))FSUSER_CloseArchive(sd);
        }
        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }
}
int main(void){
    gfxInitDefault();
    hidScanInput();
    if(hidKeysHeld()&KEY_R){bootCheck();gfxExit();return 0;}
    if(!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)){gfxExit();return 1;}
    if(!C2D_Init(C2D_DEFAULT_MAX_OBJECTS)){C3D_Fini();gfxExit();return 1;}
    C2D_Prepare();
    top=C2D_CreateScreenTarget(GFX_TOP,GFX_LEFT);
    bottom=C2D_CreateScreenTarget(GFX_BOTTOM,GFX_LEFT);
    if(!top||!bottom||!loadFont())goto cleanup;
    white=C2D_Color32(247,249,255,255);muted=C2D_Color32(183,205,226,255);
    accent=C2D_Color32(255,195,86,255);bg=C2D_Color32(13,26,45,255);focus=C2D_Color32(31,76,109,255);
    languageInit();
    loadEditors();
    int startup=0;
    int index=0;
    bool active=false;
    hidSetRepeatParameters(24,5);
    while(aptMainLoop()){
        hidScanInput();
        // Draw the library before accessing optional SD audio. Hold L to skip audio.
        if(!startup)startup=(hidKeysHeld()&KEY_L)?-1:1;
        u32 k=hidKeysDown(),nav=k|hidKeysDownRepeat();
        moduleHeld=waitRelease?0:hidKeysHeld();
        if(waitRelease){
            // An A press or held touch during a save must not accept the next dialog.
            k=nav=0;
            waitRelease=(hidKeysHeld()&(KEY_A|KEY_B|KEY_TOUCH|KEY_START|KEY_X|KEY_Y))!=0;
        }
        if(startup>0&&startup<32&&(++startup==32||(k&(KEY_A|KEY_TOUCH|KEY_SELECT)))){
            startup=32;
            musicStart();
        }
        if(k&KEY_SELECT)musicToggle();
        int oldIndex=index;
        if(active){
            if(!execute(2,k,nav)||fault){
                if(!fault)execute(4,0,0);
                loadError=fault;failure="invalid";
                releaseModule();active=false;
            }
            if(hubLaunching)break;
        }else if(!camera.active&&!confirming&&(k&KEY_START))break;
        else manageLibrary(k,nav,&index,&active);
        if(oldIndex!=index)soundCue(SE_CURSOR);
        musicUpdate();
        soundFlush();
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        
        if(active){drawing=true;execute(3,0,0);drawing=false;}
        else menu(index);
        C3D_FrameEnd(0);
    }
    if(camera.active)closeCamera();
    musicStop();
    if(active)releaseModule();
cleanup:
    while(ready)C3D_TexDelete(&sheets[--ready]);
    C2D_Fini();C3D_Fini();gfxExit();
    return 0;
}
