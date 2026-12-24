// Little-endian SHNEPPUU v1. No pointers or executable code on disk.
typedef struct {word id;char name[72];} PlayerName;
typedef struct {char name[40];word pos,mask;} RecordDef;
typedef struct {word id;char name[48];int cat;} ItemDef;
typedef struct {char label[16];int freePoints;word moves[4];} PlayerDef;
typedef struct {
    PlayerName playerNames[1578];
    RecordDef playRecords[73];
    ItemDef itemsById[2906],movesById[302];
    PlayerDef initial[1578];
    byte unlock[791],bannerPixels[131072];
} NeppuuModule;
_Static_assert(sizeof(NeppuuModule)==1578*112+73*48+3208*56+792+131072,"module layout");
static NeppuuModule *pack;
#define names (pack->playerNames)
#define records (pack->playRecords)
#define itemDB (pack->itemsById)
#define moveDB (pack->movesById)
#define defs (pack->initial)
#define pitchBanner (pack->bannerPixels)
static void unloadModule(void){free(pack);pack=NULL;}
static bool validPack(const NeppuuModule *m){
    for(int i=0;i<1578;i++){
        const PlayerDef *d=m->initial+i;
        if(!m->playerNames[i].id||!m->playerNames[i].name[0]||m->playerNames[i].name[71]||
           !d->label[0]||d->label[15]||d->freePoints<0||d->freePoints>999)return false;
    }
    for(int i=0;i<73;i++){
        const RecordDef *r=m->playRecords+i;
        if(r->pos<0x29c||r->pos>0x2a5||!r->mask||r->mask>128||(r->mask&(r->mask-1))||
           !r->name[0]||r->name[39])return false;
    }
    for(int i=0;i<3208;i++){
        const ItemDef *it=i<2906?m->itemsById+i:m->movesById+(i-2906);
        if(!it->name[0]||it->name[47]||it->cat<0||it->cat>23)return false;
        if(i>0&&i<2906&&it->id<=m->itemsById[i-1].id)return false;
    }
    return true;
}
// Translation overrides are keyed by immutable IDs. Never write IDs or save data.
static void loadName(const char *key,const char *value){
    const char *hex=strchr(key,'.');
    if(!hex||strlen(++hex)!=8||strspn(hex,"0123456789abcdefABCDEF")!=8)return;
    word id=(word)strtoul(hex,NULL,16);
    char *dst=NULL;
    size_t cap=0;
    if(!strncmp(key,"player.",7)){
        for(int i=0;i<LEN(names);i++)if(names[i].id==id){
            dst=names[i].name;cap=sizeof names[i].name;break;
        }
    }else if(!strncmp(key,"item.",5)){
        int lo=0,hi=LEN(itemDB);
        while(lo<hi){
            int mid=(lo+hi)/2;
            if(itemDB[mid].id<id)lo=mid+1;else hi=mid;
        }
        if(lo<LEN(itemDB)&&itemDB[lo].id==id){
            dst=itemDB[lo].name;cap=sizeof itemDB[lo].name;
        }
    }else if(!strncmp(key,"move.",5)){
        for(int i=0;i<LEN(moveDB);i++)if(moveDB[i].id==id){
            dst=moveDB[i].name;cap=sizeof moveDB[i].name;break;
        }
    }else if(!strncmp(key,"record.",7)){
        for(int i=0;i<LEN(records);i++)if(((records[i].pos<<8)|records[i].mask)==id){
            dst=records[i].name;cap=sizeof records[i].name;break;
        }
    }
    if(dst&&strlen(value)<cap)strcpy(dst,value);
}
static ModuleStatus loadModule(void){
    if(pack)return MODULE_READY;
    FILE *f=fopen("sdmc:/3ds/SaveHub/modules/neppuu.shm","rb");
    if(!f)return errno==ENOENT?MODULE_ABSENT:MODULE_INVALID;
    struct {char magic[8];word version,size,crc;} header;
    size_t size=sizeof(NeppuuModule)-1; // exclude final alignment byte
    if(fread(&header,1,sizeof header,f)!=sizeof header||memcmp(header.magic,"SHNEPPUU",8)||
       header.version!=1||header.size!=size){fclose(f);return MODULE_INVALID;}
    NeppuuModule *m=malloc(sizeof *m);
    if(!m){fclose(f);return MODULE_MEMORY;}
    bool ok=fread(m,1,size,f)==size&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);
    if(ok){
        word crc=0xffffffffu;
        const byte *p=(const byte *)m;
        for(size_t i=0;i<size;i++){
            crc^=p[i];
            for(int j=0;j<8;j++)crc=(crc>>1)^((crc&1)?0xedb88320u:0);
        }
        ok=(~crc==header.crc)&&validPack(m);
    }
    if(!ok){free(m);return MODULE_INVALID;}
    pack=m;
    loadGameLabels("neppuu",gameLabels,LEN(gameLabels),loadName);
    return MODULE_READY;
}
static void unlockData(void){
    // The module can supply values only, never arbitrary write addresses.
    const byte *u=pack->unlock;
    memcpy(data+0x2ab,u,6);memcpy(data+0x2b5,u+6,6);
    data[0x2d2]=u[12];memcpy(data+0x2df,u+13,9);
    data[0x2e9]=u[22];memcpy(data+0x242b4,u+23,768);
}
