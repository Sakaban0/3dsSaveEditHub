#define MODULE_DIR "sdmc:/3ds/SaveEditHub/modules"
enum {ROWS=4, MAX_MODULES=64};
typedef struct {
    char magic[8];
    u32 version,length,crc,low,high;
    char text[4][96]; // ja title/subtitle, en title/subtitle
    char hint[64],release[16],built[16];
} Header;
_Static_assert(sizeof(Header)==508,"header size");
typedef struct {char path[192];Header h;} Entry;
static Entry library[MAX_MODULES];
static int available;
static const char *failure="empty";
static bool header(FILE *f,Header *h){
    if(fread(h,1,sizeof *h,f)!=sizeof *h||memcmp(h->magic,"SEHMOD01",8)||
       h->version!=ABI||!h->length||h->length>ARENA-CODE_START-262144)return false;
    if(!memchr(h->hint,0,64)||!memchr(h->release,0,16)||!memchr(h->built,0,16))return false;
    for(int i=0;i<4;i++)if(!memchr(h->text[i],0,96))return false;
    return h->text[0][0]&&h->text[2][0];
}
static void loadEditors(void){
    available=0;
    failure="empty";
    DIR *dir=opendir(MODULE_DIR);
    if(!dir)return;
    struct dirent *e;
    while(available<MAX_MODULES&&(e=readdir(dir))){
        const char *name=e->d_name;
        if(!*name||*name=='.')continue;
        Entry *item=library+available;
        int len=snprintf(item->path,sizeof item->path,MODULE_DIR "/%s",name);
        if(len<0||len>=(int)sizeof item->path)continue;
        struct stat st;
        if(stat(item->path,&st)||!S_ISDIR(st.st_mode))continue;
        len=snprintf(item->path,sizeof item->path,MODULE_DIR "/%s/%s.seh",name,name);
        if(len<0||len>=(int)sizeof item->path)continue;
        FILE *f=fopen(item->path,"rb");
        if(!f)continue;
        if(header(f,&item->h))available++;else failure="invalid";
        fclose(f);
    }
    closedir(dir);
}
