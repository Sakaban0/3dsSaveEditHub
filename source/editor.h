#pragma once
#define SAVEEDITHUB_VERSION "1.0.0"
#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
extern bool hubLaunching;

extern C3D_RenderTarget *top, *bottom;
extern unsigned int white, muted, accent, bg, focus;
int measure(const char *s);
void line(int x,int y,int width,float scale,unsigned int color,const char *s);
void screen(C3D_RenderTarget *target);
