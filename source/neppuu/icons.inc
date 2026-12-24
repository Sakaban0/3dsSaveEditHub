// One SD read per editor session. The two textures are shared by all visible rows.
typedef struct { word id,slot; } IconRef;
static IconRef *iconRefs;
static word iconCount;
static C3D_Tex itemSheets[2];
static int allocatedSheets;

static void closeIcons(void){
    while(allocatedSheets)C3D_TexDelete(&itemSheets[--allocatedSheets]);
    free(iconRefs);iconRefs=NULL;iconCount=0;
}
static void openIcons(void){
    FILE *file=fopen("sdmc:/3ds/SaveHub/modules/neppuu/icons.bin","rb");
    if(!file)return;
    word header[2];
    if(fread(header,sizeof header,1,file)!=1||header[0]!=0x31494853u||
       !header[1]||header[1]>LEN(itemDB))goto fail;
    iconCount=header[1];
    iconRefs=malloc(iconCount*sizeof *iconRefs);
    if(!iconRefs||fread(iconRefs,sizeof *iconRefs,iconCount,file)!=iconCount)goto fail;
    for(word i=0;i<iconCount;i++){
        if(!iconRefs[i].id||iconRefs[i].slot>=441+105||
           (i&&iconRefs[i-1].id>=iconRefs[i].id))goto fail;
    }
    for(int i=0;i<2;i++){
        int height=i?128:512;
        C3D_Tex *tex=itemSheets+i;
        if(!C3D_TexInit(tex,512,height,GPU_RGBA4))goto fail;
        allocatedSheets++;
        if(fread(tex->data,512*height*2,1,file)!=1)goto fail;
        C3D_TexSetFilter(tex,GPU_NEAREST,GPU_NEAREST);
        C3D_TexFlush(tex);
    }
    if(fgetc(file)!=EOF||ferror(file))goto fail;
    fclose(file);
    return;
fail:
    fclose(file);
    closeIcons();
}
static bool drawItemIcon(word id,int x,int y,int scale){
    word lo=0,hi=iconCount;
    while(lo<hi){
        word mid=(lo+hi)/2;
        if(iconRefs[mid].id<id)lo=mid+1;else hi=mid;
    }
    if(lo==iconCount||iconRefs[lo].id!=id)return false;
    int slot=iconRefs[lo].slot,page=slot>=441;
    if(page)slot-=441;
    int u=slot%21*24,v=slot/21*24;
    float h=page?128.f:512.f;
    Tex3DS_SubTexture rect={24,24,u/512.f,1-v/h,(u+24)/512.f,1-(v+24)/h};
    C2D_DrawImageAt((C2D_Image){itemSheets+page,&rect},x,y,.4f,NULL,scale,scale);
    return true;
}
