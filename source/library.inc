#include <strings.h>
#include "../sdk/api.h"
#include "vm.inc"
#include "services.inc"

#include "discovery.inc"
static bool startEditor(int index){
    const Entry *e=library+index;
    Header h;
    failure="invalid";
    progressFrame(tr("loading"),e->h.text[isJapanese()?0:2],1,3,false);
    FILE *f=fopen(e->path,"rb");if(!f)return false;
    bool ok=header(f,&h)&&!memcmp(&e->h,&h,sizeof h);
    if(ok){
        ram=calloc(1,ARENA);
        if(!ram)failure="memory";
        ok=ram&&fread(ram+CODE_START,1,h.length,f)==h.length&&fgetc(f)==EOF&&!ferror(f)
           &&crcBytes(ram+CODE_START,h.length)==h.crc;
    }
    fclose(f);
    if(ok){
        imageEnd=CODE_START+h.length;fault=false;
        gameId=((u64)h.high<<32)|h.low;
        progressFrame(tr("loading"),tr("data"),2,3,false);
        if(execute(0,0,0)==0&&!fault){
            progressFrame(tr("loading"),tr("prepare"),3,3,false);
            execute(1,0,0);
            if(!fault)return true;
        }
    }
    releaseModule();return false;
}
