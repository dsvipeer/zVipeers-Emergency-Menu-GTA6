#pragma once
#include "common.h"
// Direct2D into a picture in memory, shown as a see-through window. Sizes are in menu units; the scale is given to DrawBegin.
struct Col{float r,g,b,a;};
inline Col C(u32 h,float a=1){return{(h>>16&255)/255.f,(h>>8&255)/255.f,(h&255)/255.f,a};}
enum Face{F_TITLE,F_BODY,F_BOLD,F_SMALL,F_SMALLB,F_TINY,F_N};
extern float g_alpha; // everything drawn is multiplied by this
bool DrawInit(); bool DrawBegin(int w,int h,float z);
void Round(float x,float y,float w,float h,float r,Col c); void Outline(float x,float y,float w,float h,float r,Col c,float t=1);
void Disc(float x,float y,float r,Col c); void Line(float x1,float y1,float x2,float y2,Col c,float t); void Glow(float x,float y,float r,Col c);
void Text(int f,Col c,float x,float y,float w,float h,const std::string&s,int align=0,bool wrap=false); float Measure(int f,const std::string&s);
void ClipOn(float x,float y,float w,float h); void ClipOff();
bool DrawPresent(HWND w,int x,int y,float alpha); bool DrawPrint(HDC d);
