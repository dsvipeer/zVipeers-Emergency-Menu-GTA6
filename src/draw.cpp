#include "draw.h"
#include <d2d1.h>
#include <dwrite.h>
static ID2D1Factory*fac;static IDWriteFactory*dw;static ID2D1DCRenderTarget*rt;static ID2D1SolidColorBrush*br;static IDWriteTextFormat*fmt[F_N];
static HDC mem;static HBITMAP dib,old;static int bw,bh,clips;float g_alpha=1;
static D2D1_COLOR_F D(Col c){return D2D1::ColorF(c.r,c.g,c.b,c.a*g_alpha);}
static std::wstring Wide(const std::string&s){int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)s.size(),nullptr,0);std::wstring w(n,0);if(n)MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)s.size(),&w[0],n);return w;}
static bool target(){ // made again when the graphics driver drops it
  auto p=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
  if(FAILED(fac->CreateDCRenderTarget(&p,&rt))){rt=nullptr;return false;}
  rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);return SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(1,1,1,1),&br));
}
static void drop(){if(br)br->Release();if(rt)rt->Release();br=nullptr;rt=nullptr;}
bool DrawInit(){
  if(dw)return true;
  if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&fac))||FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),(IUnknown**)&dw)))return false;
  const wchar_t*fam=L"Segoe UI";IDWriteFontCollection*fc=nullptr;
  if(SUCCEEDED(dw->GetSystemFontCollection(&fc))&&fc){UINT32 i;BOOL e=FALSE;if(SUCCEEDED(fc->FindFamilyName(L"Segoe UI Variable Text",&i,&e))&&e)fam=L"Segoe UI Variable Text";fc->Release();}
  static const struct{float s;int w;}k[F_N]={{23,600},{15.5f,400},{15.5f,600},{13,400},{13,600},{11.5f,600}};
  for(int i=0;i<F_N;i++){if(FAILED(dw->CreateTextFormat(fam,nullptr,(DWRITE_FONT_WEIGHT)k[i].w,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,k[i].s,L"en-us",&fmt[i])))return false;
    DWRITE_TRIMMING t={DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};IDWriteInlineObject*e=nullptr;if(SUCCEEDED(dw->CreateEllipsisTrimmingSign(fmt[i],&e))){fmt[i]->SetTrimming(&t,e);e->Release();}}
  mem=CreateCompatibleDC(nullptr);return mem&&target();
}
bool DrawBegin(int w,int h,float z){
  if(!DrawInit()||(!rt&&!target()))return false;
  if(!dib||w!=bw||h!=bh){if(dib){SelectObject(mem,old);DeleteObject(dib);}BITMAPINFO b={};b.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};void*p;dib=CreateDIBSection(mem,&b,DIB_RGB_COLORS,&p,nullptr,0);if(!dib)return false;old=(HBITMAP)SelectObject(mem,dib);bw=w;bh=h;}
  RECT r={0,0,w,h};if(FAILED(rt->BindDC(mem,&r)))return false;rt->BeginDraw();rt->SetTransform(D2D1::Matrix3x2F::Scale(z,z));rt->Clear(D2D1::ColorF(0,0,0,0));clips=0;g_alpha=1;return true;
}
static D2D1_ROUNDED_RECT rr(float x,float y,float w,float h,float r){return D2D1::RoundedRect(D2D1::RectF(x,y,x+w,y+h),r,r);}
void Round(float x,float y,float w,float h,float r,Col c){br->SetColor(D(c));rt->FillRoundedRectangle(rr(x,y,w,h,r),br);}
void Outline(float x,float y,float w,float h,float r,Col c,float t){br->SetColor(D(c));rt->DrawRoundedRectangle(rr(x+t/2,y+t/2,w-t,h-t,r),br,t);}
void Disc(float x,float y,float r,Col c){br->SetColor(D(c));rt->FillEllipse(D2D1::Ellipse({x,y},r,r),br);}
void Line(float a,float b,float x,float y,Col c,float t){br->SetColor(D(c));rt->DrawLine({a,b},{x,y},br,t);}
void Glow(float x,float y,float r,Col c){for(int i=3;i>0;i--){Col g=c;g.a*=.09f;Disc(x,y,r+i*2.f,g);}Disc(x,y,r,c);}
void Text(int f,Col c,float x,float y,float w,float h,const std::string&s,int align,bool wrap){
  if(s.empty()||w<4)return;auto*t=fmt[f];t->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
  t->SetParagraphAlignment(wrap?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);t->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
  auto q=Wide(s);br->SetColor(D(c));((ID2D1RenderTarget*)rt)->DrawText(q.c_str(),(UINT32)q.size(),t,D2D1::RectF(x,y,x+w,y+h),br,D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
float Measure(int f,const std::string&s){auto q=Wide(s);IDWriteTextLayout*l=nullptr;fmt[f]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);if(FAILED(dw->CreateTextLayout(q.c_str(),(UINT32)q.size(),fmt[f],2000,40,&l))||!l)return 0;DWRITE_TEXT_METRICS m={};l->GetMetrics(&m);l->Release();return m.widthIncludingTrailingWhitespace;}
void ClipOn(float x,float y,float w,float h){rt->PushAxisAlignedClip(D2D1::RectF(x,y,x+w,y+h),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);clips++;}
void ClipOff(){if(clips){rt->PopAxisAlignedClip();clips--;}}
static bool finish(){while(clips)ClipOff();if(FAILED(rt->EndDraw())){drop();return false;}return true;}
bool DrawPresent(HWND w,int x,int y,float alpha){
  if(!finish())return false;POINT p={x,y},z={0,0};SIZE s={bw,bh};BLENDFUNCTION b={AC_SRC_OVER,0,(BYTE)std::min(255.f,std::max(0.f,alpha*255)),AC_SRC_ALPHA};
  return UpdateLayeredWindow(w,nullptr,&p,&s,mem,&z,0,&b,ULW_ALPHA)!=0;
}
bool DrawPrint(HDC d){return finish()&&BitBlt(d,0,0,bw,bh,mem,0,0,SRCCOPY);}
