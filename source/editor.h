#pragma once
#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>

typedef enum { MODULE_READY, MODULE_ABSENT, MODULE_INVALID, MODULE_MEMORY } ModuleStatus;
typedef struct {
    const char *(*title)(bool subtitle);
    const char *backup;
    ModuleStatus (*load)(void);
    void (*unload)(void);
    void (*open)(void);
    bool (*update)(u32 down, u32 nav); // false returns to the library
    void (*draw)(void);
} Editor;

extern C3D_RenderTarget *top, *bottom;
extern unsigned int white, muted, accent, bg, focus;
int measure(const char *s);
void line(int x,int y,int width,float scale,unsigned int color,const char *s);
void screen(C3D_RenderTarget *target);
