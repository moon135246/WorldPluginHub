#pragma once
#include "hub.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

namespace skin {
using Microsoft::WRL::ComPtr;
using namespace D2D1;
using Color = unsigned;
using Rect = D2D1_RECT_F;
constexpr Color ink=0x0b1321, blue=0x103dd6, muted=0x52627a, line=0xc9d3e5;
constexpr Color paper=0xf6f8fd, white=0xffffff;
constexpr wchar_t serif[]=L"Noto Serif SC", sans[]=L"Microsoft YaHei UI";
constexpr wchar_t roman[]=L"Times New Roman", symbol[]=L"Segoe MDL2 Assets";
inline Rect box(double x,double y,double w,double h) {return RectF(float(x),float(y),float(x+w),float(y+h));}
struct Canvas {
    ID2D1RenderTarget* target;
    ID2D1SolidColorBrush* brush;
    ID2D1Brush* color(Color c,float opacity=1);
    void fill(Rect r,Color c,float opacity=1);
    void stroke(float x,float y,float x2,float y2,Color c,float weight=1,float opacity=1);
    void circle(float x,float y,float radius,Color c,float weight=1,float opacity=1);
    void dot(float x,float y,float radius,Color c,float opacity=1);
    void polygon(std::initializer_list<D2D1_POINT_2F> pts,Color c,float opacity=1);
    void flag(float w,float h,Color c,bool shadow=false);
    void label(const std::wstring& value,Rect bounds,float size,Color c,const wchar_t* face=sans,
               int weight=400,DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_LEADING,
               float spacing=0,bool wrap=false);
    void title(float x,float y,float size);
    void scaleMark(float w,float y,float unit);
    void compass(float x,float y,float radius);
};
struct Scene {
    float seconds{}, mouseX{}, mouseY{};
    void draw(Canvas canvas,float width,float height,bool watermark=false) const;
};
bool init();
void release();
bool beginFrame(HWND window,HDC dc,float scale,Canvas& canvas);
void endFrame(HWND window);
bool beginItem(const DRAWITEMSTRUCT& item,float scale,Canvas& canvas);
void endItem();
}
