static bool confirming,deleteSelected;
static const char *menuNotice;
static void hubButton(int x,int y,int w,const char *key,const char *label,u32 color){
    C2D_DrawRectSolid(x,y,0,w,40,color);
    line(x+9,y+12,18,1,accent,key);
    line(x+30,y+12,w-34,1,white,label);
}
#include "camera.inc"

static bool hit(u32 keys,int x,int y,int width){
    if(!(keys&KEY_TOUCH))return false;
    touchPosition t;hidTouchRead(&t);
    return t.px>=x&&t.px<x+width&&t.py>=y&&t.py<y+40;
}
static void drawConfirmation(int index){
    const Entry *e=library+index;
    line(12,9,296,1,C2D_Color32(255,125,119,255),tr("confirm_remove"));
    line(12,40,296,1,white,e->h.text[isJapanese()?0:2]);
    line(12,62,296,1,muted,e->h.text[isJapanese()?1:3]);
    char folder[192];strcpy(folder,e->path+sizeof MODULE_DIR);
    char *slash=strchr(folder,'/');if(slash)*slash=0;
    line(12,89,296,1,accent,folder);
    line(12,116,296,1,white,tr("remove_warn"));
    line(12,140,296,1,muted,tr("remove_keep"));
    u32 idle=C2D_Color32(23,46,69,255);
    hubButton(10,183,146,deleteSelected?"A":"",tr("delete"),deleteSelected?C2D_Color32(154,49,54,255):idle);
    hubButton(164,183,146,deleteSelected?"B":"A",tr("cancel"),deleteSelected?idle:focus);
}
#include "module_actions.inc"
