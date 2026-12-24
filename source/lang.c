#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "lang.h"

static Label strings[]={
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
void loadGameLabels(const char *module,Label *entries,size_t count,NameLoader loadName){
    char path[128];
    for(size_t i=0;i<count;i++)entries[i].local[0]=0;
    int len=snprintf(path,sizeof path,"sdmc:/3ds/SaveHub/modules/%s/lang/%s.ini",module,japanese?"ja":"en");
    if(len<0||len>=(int)sizeof path)return;
    FILE *f=fopen(path,"rb");
    if(!f)return; // Older modules retain their original Japanese UI.
    // The module dictionary is much larger than the built-in UI strings.
    // Consume one line at a time; discard overlong lines including their tails.
    const int limit=256;
    while(fgets(buf,limit,f)){
        if(!strchr(buf,'\n')&&!feof(f)){
            int ch;
            do{ch=fgetc(f);}while(ch!=EOF&&ch!='\n');
            continue;
        }
        apply(entries,count,strlen(buf),loadName);
    }
    fclose(f);
}
const char *tr(const char *key){
    for(size_t i=0;i<NUM_STRINGS;i++)
        if(!strcmp(strings[i].key,key))return strings[i].local[0]?strings[i].local:key;
    return key;
}
