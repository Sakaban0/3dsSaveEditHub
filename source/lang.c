#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "lang.h"

static Label strings[]={
    {"qr_fetch",NULL,""},
    {"install_new",NULL,""},
    {"installed",NULL,""},
    {"https_only",NULL,""},
    {"conflict",NULL,""},
    {"qr_source",NULL,""},
    {"qr_trust",NULL,""},

    {"qr_success",NULL,""},
    {"qr_text",NULL,""},
    {"qr_long",NULL,""},
    {"qr_local",NULL,""},
    {"qr_page",NULL,""},
    {"qr_again",NULL,""},

    {"check",NULL,""},
    {"apply",NULL,""},
    {"connecting",NULL,""},
    {"receiving",NULL,""},
    {"no_url",NULL,""},
    {"network",NULL,""},{"wifi_check",NULL,""},{"reconnect",NULL,""},
    {"clock_check",NULL,""},{"cert_date",NULL,""},
    {"bad_info",NULL,""},
    {"latest",NULL,""},
    {"update_error",NULL,""},
    {"rollback_error",NULL,""},
    {"old_left",NULL,""},
    {"updated",NULL,""},

    {"camera",NULL,""},
    {"remove",NULL,""},
    {"confirm_remove",NULL,""},
    {"delete",NULL,""},
    {"cancel",NULL,""},
    {"remove_warn",NULL,""},
    {"remove_keep",NULL,""},
    {"remove_error",NULL,""},
    {"removed",NULL,""},
    {"camera_error",NULL,""},
    {"preview",NULL,""},
    {"camera_info",NULL,""},
    {"close",NULL,""},

    {"loading",NULL,""},{"data",NULL,""},{"prepare",NULL,""},{"busy",NULL,""},
    {"title",NULL,""},{"sd",NULL,""},{"folders",NULL,""},{"original",NULL,""},
    {"controls",NULL,""},{"quit",NULL,""},{"empty",NULL,""},{"invalid",NULL,""},
    {"memory",NULL,""},{"install",NULL,""},{"restart",NULL,""},{"bgm_off",NULL,""},
    {"bgm_resume",NULL,""},{"bgm_sd",NULL,""},{"bgm_fallback",NULL,""},{"bgm_on",NULL,""}
};
#define NUM_STRINGS (sizeof(strings)/sizeof(strings[0]))
static bool japanese;
static char buf[4097];
static void apply(Label *entries,size_t count,size_t n,NameLoader loadName){
    if(n>=sizeof buf)return;
    buf[n]=0;
    char *text=buf;
    if(!strncmp(text,"\xef\xbb\xbf",3))text+=3;
    char *next=NULL;
    for(char *row=strtok_r(text,"\r\n",&next);row;row=strtok_r(NULL,"\r\n",&next)){
        char *v=strchr(row,'=');
        if(!v||row[0]=='#'||!v[1]||strlen(v+1)>=sizeof entries[0].local)continue;
        *v++=0;
        if(loadName&&strchr(row,'.')){loadName(row,v);continue;}
        for(size_t i=0;i<count;i++)
            if(!strcmp(entries[i].key,row)){strcpy(entries[i].local,v);break;}
    }
}
extern const char jaDefault[],enDefault[];
extern const u32 jaSize,enSize;
void languageInit(void){
    u8 lang=CFG_LANGUAGE_EN;
    if(R_SUCCEEDED(cfguInit())){
        if(R_SUCCEEDED(CFGU_GetSystemLanguage(&lang)))japanese=lang==CFG_LANGUAGE_JP;
        cfguExit();
    }
    if(enSize<sizeof buf){memcpy(buf,enDefault,enSize);apply(strings,NUM_STRINGS,enSize,NULL);}
    if(japanese&&jaSize<sizeof buf){memcpy(buf,jaDefault,jaSize);apply(strings,NUM_STRINGS,jaSize,NULL);}
}
bool isJapanese(void){return japanese;}
const char *tr(const char *key){
    for(size_t i=0;i<NUM_STRINGS;i++)
        if(!strcmp(strings[i].key,key))return strings[i].local[0]?strings[i].local:key;
    return key;
}
