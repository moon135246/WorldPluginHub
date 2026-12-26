#include "paint.h"
#include <wincodec.h>
#include <dwrite_1.h>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace skin {
namespace {
constexpr float pi=std::numbers::pi_v<float>;
constexpr float artWidth=1672,artHeight=941;


struct Surface {
    ComPtr<ID2D1DCRenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1LinearGradientBrush> wash;
    bool bind(ID2D1Factory* factory,HDC dc,RECT area,float scale,Canvas& canvas) {
        if(area.right<=area.left || area.bottom<=area.top) return false;
        if(!target) {
            auto props=RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
            if(FAILED(factory->CreateDCRenderTarget(&props,&target))) return false;
        }
        if(!brush && FAILED(target->CreateSolidColorBrush(ColorF(0),&brush))) return false;
        if(FAILED(target->BindDC(dc,&area))) return false;
        target->BeginDraw();
        target->SetTransform(Matrix3x2F::Scale(scale,scale));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        canvas={target.Get(),brush.Get()};
        return true;
    }
    void reset() {wash.Reset();brush.Reset();target.Reset();}
};

struct Pixel { BYTE b,g,r,a; };
struct Layer {
    int x=0,y=0,w=0,h=0;
    std::vector<Pixel> pixels;
    ComPtr<ID2D1Bitmap> bitmap;
    void create(Surface& frame) {
        if(bitmap || pixels.empty()) return;
        auto props=BitmapProperties(PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        if(FAILED(frame.target->CreateBitmap(SizeU(w,h),pixels.data(),w*sizeof(Pixel),props,&bitmap)))
            return;
        std::vector<Pixel>().swap(pixels);
    }
    void draw(Canvas c,float dx,float dy,float opacity=1) const {
        c.target->DrawBitmap(bitmap.Get(),box(x+dx,y+dy,float(w),float(h)),opacity);
    }
};
// Direct2D and DirectWrite must be released on the UI thread, never by the
// CRT under the loader lock during process termination.
struct Graphics {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> type;
    Surface frame,itemSurface;
    Layer mist,dragon,wingShadow,hand,handShadow;
    using LabelKey=std::tuple<std::wstring,float,float,float,const wchar_t*,int,DWRITE_TEXT_ALIGNMENT,float,bool>;
    std::map<LabelKey,ComPtr<IDWriteTextLayout>> labels;
    ComPtr<ID2D1PathGeometry> starPath;
};
Graphics* graphics{};
std::vector<Pixel> decode(IWICImagingFactory* imaging,int id) {
    auto resource=FindResourceW(hub::instance,MAKEINTRESOURCEW(id),RT_RCDATA);
    if(!resource) throw std::runtime_error("resource");
    auto data=static_cast<BYTE*>(LockResource(LoadResource(hub::instance,resource)));
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> source;
    ComPtr<IWICFormatConverter> format;
    UINT w=0,h=0;
    if(!data || FAILED(imaging->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(data,SizeofResource(hub::instance,resource))) ||
        FAILED(imaging->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
        FAILED(decoder->GetFrame(0,&source)) || FAILED(source->GetSize(&w,&h)) || w<1660 || w>1680 || h!=941 ||
        FAILED(imaging->CreateFormatConverter(&format)) ||
        FAILED(format->Initialize(source.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,
            nullptr,0,WICBitmapPaletteTypeCustom))) throw std::runtime_error("PNG resource");
    ComPtr<IWICBitmapScaler> scaler;
    std::vector<Pixel> data32(1672*h);
    if(FAILED(imaging->CreateBitmapScaler(&scaler)) ||
       FAILED(scaler->Initialize(format.Get(),1672,h,WICBitmapInterpolationModeLinear)) ||
       FAILED(scaler->CopyPixels(nullptr,1672*4,1672*h*4,reinterpret_cast<BYTE*>(data32.data()))))
        throw std::runtime_error("PNG pixels");
    return data32;
}

// The approved artwork uses two foreground inks, pure white and very pale cyan.
// Extract coverage once, retaining the anti-aliased edges for subpixel motion.
void silhouette(const std::vector<Pixel>& source,Layer& art,Layer& shadow,int x,int y,int w,int h) {
    art.x=shadow.x=x;art.y=shadow.y=y;art.w=shadow.w=w;art.h=shadow.h=h;
    art.pixels.resize(w*h);shadow.pixels.resize(w*h);
    for(int row=0;row<h;row++) {
        for(int col=0;col<w;col++) {
            Pixel p=source[(row+y)*1672+x+col];
            float base=y<486?222.f:207.f;
            float alpha=std::clamp((p.g-base)/(240.f-base),0.f,1.f);
            if(y<486 && row+y>396 && col+x<1024) alpha=0;
            if(y<486 && row+y<145 && col+x<1200) alpha=0;
            if(y>=486 && row+y<520 && col+x<1030) alpha=0;
            float cyan=std::clamp((p.g-p.r)/27.f,0.f,1.f);
            auto index=row*w+col;
            art.pixels[index]={BYTE((255-6*cyan)*alpha),BYTE((255-12*cyan)*alpha),
                BYTE((255-39*cyan)*alpha),BYTE(255*alpha)};
            shadow.pixels[index]={BYTE(214*alpha),BYTE(110*alpha),BYTE(61*alpha),BYTE(255*alpha)};
        }
    }
}

void loadArt() {
    ComPtr<IWICImagingFactory> imaging;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&imaging)))) throw std::runtime_error("WIC");
    auto& [factory,type,frame,itemSurface,mist,dragon,wingShadow,hand,handShadow,labels,starPath]=*graphics;
    mist.w=1672;mist.h=941;mist.pixels=decode(imaging.Get(),102);
    auto artwork=decode(imaging.Get(),101);
    silhouette(artwork,dragon,wingShadow,790,15,820,471);
    silhouette(artwork,hand,handShadow,940,486,265,455);
}

void star(Canvas c,float x,float y,float radius,float opacity) {
    auto& path=graphics->starPath;
    if(!path) {
        ComPtr<ID2D1PathGeometry> shape;
        ComPtr<ID2D1GeometrySink> sink;
        if(FAILED(graphics->factory->CreatePathGeometry(&shape)) || FAILED(shape->Open(&sink))) return;
        D2D1_POINT_2F points[]={{.1f,-.11f},{1,0},{.1f,.11f},{0,1},{-.1f,.11f},{-1,0},{-.1f,-.11f}};
        sink->BeginFigure({0,-1},D2D1_FIGURE_BEGIN_FILLED);sink->AddLines(points,7);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if(FAILED(sink->Close())) return;
        path=shape;
    }
    D2D1_MATRIX_3X2_F saved;
    c.target->GetTransform(&saved);
    c.target->SetTransform(Matrix3x2F::Scale(radius,radius)*Matrix3x2F::Translation(x,y)*saved);
    c.target->FillGeometry(path.Get(),c.color(0x112ced,opacity));
    c.target->SetTransform(saved);
    c.dot(x,y,radius*.095f,0xffffff,opacity*.85f);
}

D2D1_POINT_2F orbit(float t,float r,float b) {
    float x=r*std::cos(t),y=b*std::sin(t);
    return {1160+.955f*x+.296f*y,266-.296f*x+.955f*y};
}
void chart(Canvas c,float time) {
    constexpr Color cobalt=0x1535ec;
    const D2D1_POINT_2F chain[]={{732,294},{791,233},{862,208},{884,114},{935,78},{995,119}};
    for(int i=1;i<6;i++) {
        auto a=chain[i-1],b=chain[i];
        c.stroke(a.x,a.y,b.x,b.y,cobalt,1,.64f);
        c.dot(b.x,b.y,3.1f,cobalt);
    }
    star(c,732,294,24+3*std::sin(time),.95f);
    star(c,792,309,9,.8f);
    star(c,1144,48,29+4*std::sin(time*.94f),1);
    c.stroke(1144,15,1144,466,cobalt,.7f,.32f);
    for(int ring=0;ring<2;ring++) {
        float major=ring==0 ? 493.f:425.f;
        float minor=ring==0 ? 95.f:159.f;
        auto matrix=Matrix3x2F::Rotation(-17.2f,Point2F(1160,266));
        D2D1_MATRIX_3X2_F saved;
        c.target->GetTransform(&saved);
        c.target->SetTransform(matrix*saved);
        c.target->DrawEllipse(Ellipse(Point2F(1160,266),major,minor),c.color(cobalt,ring?.28f:.72f),ring?.8f:1.f);
        c.target->SetTransform(saved);
        float phase=time*(ring?-.055f:.074f);
        for(int i=0;i<3;i++) {
            float t=phase+pi*2.f*i/3.f+(ring?.95f:.46f);
            auto p=orbit(t,major,minor);
            star(c,p.x,p.y,ring?11.f:19.f,.93f);
            if(ring) continue;
            for(int tick=-4;tick<=4;tick++) {
                if(!tick) continue;
                float u=t+.035f*tick;
                float len=std::abs(tick)==3 ? 6.f:2.5f;
                auto a=orbit(u,major-len,minor-len);
                auto b=orbit(u,major+len,minor+len);
                c.stroke(a.x,a.y,b.x,b.y,cobalt,1.25f,.9f);
            }
        }
    }
}
}

bool init() {
    graphics=new Graphics;
    if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,graphics->factory.GetAddressOf())) ||
       FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
           reinterpret_cast<IUnknown**>(graphics->type.GetAddressOf())))) return false;
    return true;
}
void release() {
    delete graphics;
    graphics=nullptr;
}
bool beginFrame(HWND window,HDC dc,float scale,Canvas& canvas) {
    RECT client{};GetClientRect(window,&client);
    return graphics->frame.bind(graphics->factory.Get(),dc,client,scale,canvas);
}
void endFrame(HWND window) {
    auto& g=*graphics;
    if(FAILED(g.frame.target->EndDraw())) {
        for(auto* layer:{&g.mist,&g.dragon,&g.wingShadow,&g.hand,&g.handShadow}) layer->bitmap.Reset();
        g.frame.reset();InvalidateRect(window,nullptr,FALSE);
    }
}
bool beginItem(const DRAWITEMSTRUCT& item,float scale,Canvas& canvas) {
    return graphics->itemSurface.bind(graphics->factory.Get(),item.hDC,item.rcItem,scale,canvas);
}
void endItem() {
    auto& surface=graphics->itemSurface;
    if(FAILED(surface.target->EndDraw())) surface.reset();
}

void Scene::draw(Canvas c,float w,float h,bool watermark) const {
    auto& [factory,type,frame,itemSurface,mist,dragon,wingShadow,hand,handShadow,labels,starPath]=*graphics;
    if(!mist.bitmap && mist.pixels.empty()) {
        try {loadArt();} catch(...) {return;}
    }
    for(auto* layer:{&mist,&dragon,&wingShadow,&hand,&handShadow}) layer->create(frame);
    if(!mist.bitmap || !dragon.bitmap || !wingShadow.bitmap || !hand.bitmap || !handShadow.bitmap) return;
    D2D1_MATRIX_3X2_F saved;
    c.target->GetTransform(&saved);
    c.target->PushAxisAlignedClip(box(0,0,w,h),D2D1_ANTIALIAS_MODE_ALIASED);
    float sx=std::min(w/artWidth,1.18f*h/artHeight),sy=h/artHeight;
    float left=w-sx*artWidth;
    if(watermark) {
        sx=sy=std::min(w/900,h*.43f/artHeight);
        left=w-1590*sx;
    }
    auto world=Matrix3x2F::Scale(sx,sy)*Matrix3x2F::Translation(left,h-sy*artHeight)*saved;
    c.target->SetTransform(world);
    if(!watermark) {
        c.target->DrawBitmap(mist.bitmap.Get(),box(-44+mouseX*34,-35+mouseY*26,artWidth+88,artHeight+70));
        const D2D1_GRADIENT_STOP stops[]={{0,ColorF(paper)},{1,ColorF(paper,0)}};
        ComPtr<ID2D1GradientStopCollection> fade;
        auto& wash=frame.wash;
        if(wash || (SUCCEEDED(c.target->CreateGradientStopCollection(stops,2,&fade)) &&
           SUCCEEDED(c.target->CreateLinearGradientBrush(
                LinearGradientBrushProperties(Point2F(690,0),Point2F(920,0)),fade.Get(),&wash))))
            c.target->FillRectangle(box(-44,-35,975,artHeight+70),wash.Get());
    }
    chart(c,seconds);
    float bob=std::sin(seconds*.98f);
    auto lift=Matrix3x2F::Scale(1,1+.023f*bob,Point2F(1072,486))*
        Matrix3x2F::Rotation(.54f*std::sin(seconds*.79f),Point2F(1072,486));
    c.target->SetTransform(lift*world);
    wingShadow.draw(c,15,16+2*bob,.29f);
    dragon.draw(c,0,0);
    c.target->SetTransform(world);
    handShadow.draw(c,18,11,.41f);
    hand.draw(c,0,0);
    c.circle(1072,486,34,blue,.95f,.77f);
    c.stroke(1024,486,1120,486,blue,1,.8f);
    c.stroke(1072,437,1072,536,blue,.7f,.48f);
    c.dot(1072,486,4.2f,0xc11d39);
    c.target->SetTransform(saved);
    if(watermark) c.fill(box(0,0,w,h),paper,.86f);
    c.target->PopAxisAlignedClip();
}

ID2D1Brush* Canvas::color(Color c,float opacity) {
    brush->SetColor(ColorF(c,opacity));return brush;
}
void Canvas::fill(Rect r,Color c,float opacity) {target->FillRectangle(r,color(c,opacity));}
void Canvas::stroke(float x,float y,float x2,float y2,Color c,float width,float opacity) {
    target->DrawLine(Point2F(x,y),Point2F(x2,y2),color(c,opacity),width);
}
void Canvas::circle(float x,float y,float r,Color c,float width,float opacity) {
    target->DrawEllipse(Ellipse(Point2F(x,y),r,r),color(c,opacity),width);
}
void Canvas::dot(float x,float y,float r,Color c,float opacity) {
    target->FillEllipse(Ellipse(Point2F(x,y),r,r),color(c,opacity));
}
void Canvas::polygon(std::initializer_list<D2D1_POINT_2F> pts,Color c,float opacity) {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(graphics->factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(*pts.begin(),D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(pts.begin()+1,UINT32(pts.size()-1));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if(SUCCEEDED(sink->Close())) target->FillGeometry(path.Get(),color(c,opacity));
}
void Canvas::flag(float w,float h,Color c,bool shadow) {
    float d=shadow ? 2.4f:0,cut=h*.27f;
    float right=w-d,top=std::max(1.f,h*.055f),bottom=h-top-d;
    if(shadow) polygon({{d,top+d},{w,top+d},{w-cut,bottom+d},{d,bottom+d}},0xbac5e0);
    polygon({{0,top},{right,top},{right-cut,bottom},{0,bottom}},c);
}
void Canvas::label(const std::wstring& value,Rect r,float size,Color c,const wchar_t* face,
                   int weight,DWRITE_TEXT_ALIGNMENT align,float spacing,bool wrap) {
    if(value.empty() || r.right<=r.left || r.bottom<=r.top) return;
    Graphics::LabelKey key{value,r.right-r.left,r.bottom-r.top,size,face,weight,align,spacing,wrap};
    auto& labels=graphics->labels;
    if(auto it=labels.find(key);it!=labels.end()) {
        target->DrawTextLayout(Point2F(r.left,r.top),it->second.Get(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        return;
    }
    ComPtr<IDWriteTextFormat> format;
    if(FAILED(graphics->type->CreateTextFormat(face,nullptr,DWRITE_FONT_WEIGHT(weight),DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",&format))) return;
    format->SetTextAlignment(align);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if(!wrap) format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    ComPtr<IDWriteTextLayout> layout;
    if(FAILED(graphics->type->CreateTextLayout(value.c_str(),UINT32(value.size()),format.Get(),
        r.right-r.left,r.bottom-r.top,&layout))) return;
    if(spacing) {
        ComPtr<IDWriteTextLayout1> spaced;
        if(SUCCEEDED(layout.As(&spaced))) spaced->SetCharacterSpacing(0,spacing,0,{0,UINT32(value.size())});
    }
    if(!wrap) {
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
        ComPtr<IDWriteInlineObject> dots;
        if(SUCCEEDED(graphics->type->CreateEllipsisTrimmingSign(format.Get(),&dots)))
            layout->SetTrimming(&trim,dots.Get());
    }
    if(labels.size()>=192) labels.clear();
    labels.emplace(std::move(key),layout);
    target->DrawTextLayout(Point2F(r.left,r.top),layout.Get(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Canvas::title(float x,float y,float size) {
    if(hub::english())
        label(L"Plugins",box(x,y,size*4.05f,size*1.2f),size,ink,roman,900);
    else label(L"插件目录",box(x,y,size*4.15f,size*1.2f),size,ink,serif,900);
    float end=x+4.1f*size;
    for(int i=0;i<2;i++) fill(box(end+i*.12f*size,y+.29f*size,.075f*size,.64f*size),blue);
    stroke(x,y+1.24f*size,end+.2f*size,y+1.24f*size,ink,.85f);
    const float captionSize=std::max(7.5f,size*.19f);
    label(L"WORLD PLUGIN HUB",box(x,y+1.27f*size,4.35f*size,captionSize*1.4f),captionSize,
          ink,roman,700,DWRITE_TEXT_ALIGNMENT_CENTER,size>30?size*.125f:1.2f);
}
void Canvas::scaleMark(float w,float y,float unit) {
    stroke(0,y,w,y,blue,.88f);
    for(int i=0;i<=100;i++) {
        float x=i*.01f*w;
        stroke(x,y,x,y+unit*(i%5==0?.48f:.2f),blue,.7f,.82f);
    }
    star(*this,0,y,unit*.68f,1);
    star(*this,w,y,unit*.68f,1);
}
void Canvas::compass(float x,float y,float r) {
    for(float t:{1.f,.96f,.8f,.71f}) circle(x,y,r*t,blue,.65f,.16f);
    for(int i=0;i<120;i++) {
        float angle=pi*i/60.f,dx=r*std::cos(angle),dy=r*std::sin(angle);
        float f=i%5==0?.81f:.9f;
        stroke(x+dx*f,y+dy*f,x+dx*.96f,y+dy*.96f,blue,.6f,.22f);
    }
    for(int i=0;i<8;i++) {
        float angle=pi*(i*.25f+.073f),dx=r*std::cos(angle),dy=r*std::sin(angle);
        float f=i%2==0?.93f:.47f;
        polygon({{x,y},{x+dx*f,y+dy*f},{x-dy*.11f,y+dx*.11f}},0x2b5586,.15f);
    }
}
}
