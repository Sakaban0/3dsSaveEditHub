#include <string.h>
typedef struct {u16 code; u8 advance,pad;} Glyph;
extern const Glyph glyphs[];
extern const u32 glyphCount;
extern const unsigned char fontPixels[];
static C3D_Tex sheets[2];
static int ready;
static bool loadFont(void){
    for(;ready<2;ready++){
        C3D_Tex *t=&sheets[ready];
        if(!C3D_TexInit(t,1024,1024,GPU_A8))return false;
        memcpy(t->data,fontPixels+(ready<<20),1<<20);
        C3D_TexSetFilter(t,GPU_NEAREST,GPU_NEAREST);
        C3D_TexFlush(t);
    }
    return true;
}
static int findGlyph(unsigned c){
    int a=0,b=glyphCount;
    while(a<b){
        int m=(a+b)/2;
        if(glyphs[m].code<c)a=m+1;
        else b=m;
    }
    if(a<(int)glyphCount && glyphs[a].code==c)return a;
    return '?' - 32;
}
static int nextGlyph(const char **s){
    const unsigned char *p=(const unsigned char *)*s;
    unsigned c=*p++;
    if(c>=128){
        int n=c<0xc2 || c>0xf4?0:c<224?1:c<240?2:3;
        c=n?c&(63>>n):'?';
        while(n--){
            if((*p&192)!=128){c='?';break;}
            c=(c<<6)|(*p++&63);
        }
    }
    *s=(const char *)p;
    return findGlyph(c);
}
int measure(const char *s){
    int w=0;
    while(*s)w+=glyphs[nextGlyph(&s)].advance;
    return w;
}
void line(int x,int y,int width,float scale,unsigned int color,const char *s){
    (void)scale;
    int right=x+width, dots=findGlyph(0x2026);
    bool cut=measure(s)>width;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint,color,1.f);
    while(*s){
        int id=nextGlyph(&s);
        bool end=cut && x+glyphs[id].advance+glyphs[dots].advance>right;
        if(end)id=dots;
        if(x+glyphs[id].advance>right)break;
        float u=(id%64)/64.f,v=1-((id/64)%64)/64.f;
        Tex3DS_SubTexture rect={16,16,u,v,u+1/64.f,v-1/64.f};
        C2D_Image image={&sheets[id/4096],&rect};
        C2D_DrawImageAt(image,x,y,0.5f,&tint,1,1);
        if(end)break;
        x+=glyphs[id].advance;
    }
}
