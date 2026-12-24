#include "editor.h"
#include "music.h"
#include "lang.h"
#include <stdio.h>

#define EDITOR(id) extern const Editor id;
#include "editors.def"
#undef EDITOR
#define EDITOR(id) &id,
static const Editor *const engines[]={
#include "editors.def"
};
#undef EDITOR
enum { ENGINE_COUNT=sizeof engines/sizeof engines[0], ROWS=4 };
static const Editor *library[ENGINE_COUNT];
static int available;
static ModuleStatus failure=MODULE_ABSENT;
static void loadEditors(void){
    for(int i=0;i<ENGINE_COUNT;i++){
        ModuleStatus status=engines[i]->load();
        if(status==MODULE_READY)library[available++]=engines[i];
        else if(status>failure)failure=status;
    }
}

C3D_RenderTarget *top,*bottom;
unsigned int white,muted,accent,bg,focus;
#include "jp.inc"
void screen(C3D_RenderTarget *target){
    C2D_TargetClear(target,bg);
    C2D_SceneBegin(target);
}

static void menu(int index){
    char buf[80];
    screen(top);
    line(16,10,290,.70f,white,tr("title"));
    snprintf(buf,sizeof buf,"%02d  /  %02d",available?index+1:0,available);
    line(311,15,81,.47f,accent,buf);
    C2D_DrawRectSolid(16,43,0,368,1,focus);
    for(int i=index/ROWS*ROWS;i<available && i<index/ROWS*ROWS+ROWS;i++){
        int y=51+(i%ROWS)*46;
        if(i==index){
            C2D_DrawRectSolid(14,y,0,372,43,focus);
            C2D_DrawRectSolid(14,y,0,4,43,accent);
        }
        line(27,y+1,337,.56f,white,library[i]->title(false));
        line(27,y+23,337,.41f,muted,library[i]->title(true));
    }
    if(!available){
        line(16,72,368,1,accent,tr(failure==MODULE_MEMORY?"memory":failure==MODULE_INVALID?"invalid":"empty"));
        screen(bottom);
        line(15,18,290,1,white,tr("install"));
        line(15,51,290,1,accent,"/3ds/SaveHub/modules/");
        line(15,94,290,1,muted,tr("restart"));
        line(15,179,290,1,white,tr("quit"));
        return;
    }
    screen(bottom);
    line(15,13,290,.49f,accent,tr("sd"));
    line(15,41,290,.72f,white,library[index]->backup);
    line(15,76,288,.44f,muted,tr("folders"));
    line(15,99,288,.44f,muted,tr("original"));
    C2D_DrawRectSolid(15,137,0,290,1,focus);
    line(15,153,290,.48f,white,tr("controls"));
    line(15,179,290,.48f,white,tr("quit"));
    line(15,207,290,.44f,accent,musicLabel());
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
    const Editor *active=NULL;
    hidSetRepeatParameters(24,5);
    while(aptMainLoop()){
        hidScanInput();
        // Draw the library before accessing optional SD audio. Hold L to skip audio.
        if(!startup)startup=(hidKeysHeld()&KEY_L)?-1:1;
        u32 k=hidKeysDown(),nav=k|hidKeysDownRepeat();
        if(startup>0&&startup<32&&(++startup==32||(k&(KEY_A|KEY_TOUCH|KEY_SELECT)))){
            startup=32;
            musicStart();
        }
        if(k&KEY_SELECT)musicToggle();
        int oldIndex=index;
        if(active){
            if(!active->update(k,nav))active=NULL;
        }else if(k&KEY_START)break;
        else if(!available){if(k&(KEY_A|KEY_TOUCH))soundCue(SE_ERROR);}
        else if(k&(KEY_A|KEY_TOUCH)){active=library[index];active->open();soundCue(SE_OPEN);}
        else if(nav&KEY_DUP)index=(index+available-1)%available;
        else if(nav&KEY_DDOWN)index=(index+1)%available;
        if(oldIndex!=index)soundCue(SE_CURSOR);
        soundFlush();
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        
        if(active)active->draw();else menu(index);
        C3D_FrameEnd(0);
    }
    musicStop();
    for(int i=0;i<available;i++)library[i]->unload();
cleanup:
    while(ready)C3D_TexDelete(&sheets[--ready]);
    C2D_Fini();C3D_Fini();gfxExit();
    return 0;
}
