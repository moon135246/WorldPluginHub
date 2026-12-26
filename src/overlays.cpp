#include "overlays.h"
#include "compat.h"
#include "wph_version.h"
#include "paint.h"
#include "workspace.h"
#include <cmath>

namespace hub::overlays {
namespace {
using namespace skin;
constexpr wchar_t hintClass[]=L"WorldPluginHub.Startup.v1";
constexpr wchar_t shieldClass[]=L"WorldPluginHub.Pointer.v1";
constexpr wchar_t outlineClass[]=L"WorldPluginHub.Resize.v1";
HWND hint{},shield{},outline{};
bool pending{},tracking{};
RECT initial{},proposed{},shieldRect{};
POINT start{};
int side{},alpha=-1;
float hintScale=1;
ULONGLONG since{},nextCheck{};
std::wstring hintKeys;
constexpr int cardWidth=308,cardHeight=86;
constexpr auto center=DWRITE_TEXT_ALIGNMENT_CENTER;
void card(Canvas c) {
    c.target->Clear(ColorF(paper));
    c.fill(box(0,0,4,cardHeight),blue);
    c.fill(box(4,0,60,cardHeight),0xe9f0fc);
    c.target->PushAxisAlignedClip(box(4,0,60,cardHeight),D2D1_ANTIALIAS_MODE_ALIASED);
    c.compass(34,41,39);
    c.circle(34,41,18,blue,.8f,.74f);
    c.stroke(34,9,34,73,blue,.7f,.8f);
    c.stroke(6,41,62,41,blue,.7f,.8f);
    c.polygon({{34,13},{37,37},{53,41},{37,45},{34,69},{31,45},{15,41},{31,37}},blue);
    c.dot(34,41,3.1f,white);
    c.dot(34,41,1.65f,0xc21b3a);
    c.target->PopAxisAlignedClip();
    c.label(L"World Plugin Hub",box(77,5,176,32),20.5f,ink,roman,700);
    c.label(L"v" WPH_RELEASE_W,box(246,7,46,29),12,muted,roman,600,DWRITE_TEXT_ALIGNMENT_TRAILING);
    c.stroke(78,37,290,37,blue,.9f);
    for(int i=0;i<=40;i++) c.stroke(78+i*5.3f,37,78+i*5.3f,i%5?39.f:41.f,blue,.65f,.65f);
    c.polygon({{81,49},{189,49},{184,73},{76,73}},blue);
    c.label(hintKeys,box(81,47,103,27),hintKeys.size()>13?11.5f:14,white,sans,700,center);
    c.label(tr(L"打开插件平台",L"Open Hub"),box(194,46,103,28),14,ink,serif,800,center);
}
LRESULT CALLBACK auxiliary(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_MOUSEACTIVATE) return MA_NOACTIVATEANDEAT;
    if(msg==WM_ERASEBKGND) return 1;
    if(msg==WM_SETCURSOR) {SetCursor(LoadCursorW(nullptr,IDC_ARROW));return TRUE;}
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(w,&ps);
        RECT r{};GetClientRect(w,&r);
        if(w==hint) {
            DRAWITEMSTRUCT d{};d.hDC=dc;d.rcItem=r;
            Canvas c;
            if(beginItem(d,hintScale,c)) {card(c);endItem();}
        } else if(w==outline) {
            SetDCBrushColor(dc,RGB(16,61,214));
            FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
            FrameRect(dc,&r,(HBRUSH)GetStockObject(WHITE_BRUSH));
        } else FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(w,&ps);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
HWND popup(const wchar_t* name,HWND owner,DWORD extra=0) {
    return CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|extra,name,L"",WS_POPUP,
        0,0,0,0,owner,nullptr,instance,nullptr);
}
bool gameBounds(RECT& r) {
    if(!IsWindowVisible(game) || IsIconic(game) || !GetClientRect(game,&r) ||
       r.right<100 || r.bottom<100) return false;
    MapWindowPoints(game,nullptr,reinterpret_cast<POINT*>(&r),2);return true;
}
void drop(HWND& w) {
    auto previous=w;w=nullptr;
    if(previous && IsWindow(previous)) DestroyWindow(previous);
}
void dismiss() {pending=false;drop(hint);}
void pointerGuard() {
    // A hit-testable, non-activating owner sibling. No cursor counter
    // changes, game-window subclass, exclusive capture or global hook.
    RECT r{};
    auto fg=GetForegroundWindow();
    if(!IsWindowVisible(panel) || IsIconic(panel) || (fg!=panel && fg!=game) || !gameBounds(r)) {
        drop(shield);return;
    }
    if(!shield) {
        shield=popup(shieldClass,game,WS_EX_LAYERED);
        if(!shield || !SetLayeredWindowAttributes(shield,0,1,LWA_ALPHA)) {drop(shield);return;}
        shieldRect={};
    }
    if(!EqualRect(&shieldRect,&r) || !IsWindowVisible(shield) ||
       (fg==game && GetWindow(panel,GW_HWNDNEXT)!=shield)) {
        shieldRect=r;
        SetWindowPos(shield,panel,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
}
}
void initialize(bool showHint) {
    for(auto name:{hintClass,shieldClass,outlineClass}) {
        WNDCLASSW cls{};
        cls.hInstance=instance;cls.lpfnWndProc=auxiliary;cls.lpszClassName=name;
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        RegisterClassW(&cls);
    }
    pending=showHint;
}
void tick(const Shortcuts& keys) {
    auto now=GetTickCount64();
    if(IsWindowVisible(panel)) {
        if(pending) dismiss();
        if(now>=nextCheck) {nextCheck=now+100;pointerGuard();}
        return;
    }
    if(shield) drop(shield);
    if(!pending) return;
    RECT g{};
    if(GetForegroundWindow()!=game || !gameBounds(g)) {
        if(hint) dismiss();else since=0;
        return;
    }
    if(!since) since=now;
    if(now-since<1300) return;
    auto elapsed=now-since-1300;
    if(elapsed>=9000) {dismiss();return;}
    if(!hint) {
        hintScale=std::min(compat::windowDpi(game)/96.f,(g.right-g.left)/344.f);
        hintKeys=keys.text();
        hint=popup(hintClass,game,WS_EX_LAYERED|WS_EX_TRANSPARENT);
        if(!hint) {dismiss();return;}
        auto px=[](int n){return int(std::round(hintScale*n));};
        SetLayeredWindowAttributes(hint,0,0,LWA_ALPHA);
        SetWindowPos(hint,HWND_TOP,g.left+px(18),g.top+px(18),px(cardWidth),px(cardHeight),
                     SWP_NOACTIVATE|SWP_SHOWWINDOW);
        UpdateWindow(hint);
    }
    float t=std::min({1.f,elapsed/230.f,(9000-elapsed)/450.f});
    int next=int(t*t*(3-2*t)*251);
    if(next!=alpha) {alpha=next;SetLayeredWindowAttributes(hint,0,BYTE(alpha),LWA_ALPHA);}
}
void panelVisible(bool shown) {
    if(shown) {dismiss();nextCheck=0;}
    else {finishResize(false);drop(shield);}
}
void release() {finishResize(false);dismiss();drop(shield);}

bool resizing(){return tracking;}
bool beginResize(int edge,POINT at) {
    if(tracking || edge<HTLEFT || edge>HTBOTTOMRIGHT || IsZoomed(panel)) return false;
    outline=popup(outlineClass,panel,WS_EX_TRANSPARENT);
    if(!outline) return false;
    SetCapture(panel);
    if(GetCapture()!=panel) {drop(outline);return false;}
    start=at;side=edge;tracking=true;
    GetWindowRect(panel,&initial);proposed={};
    drag(at);
    return true;
}
void drag(POINT at) {
    if(!tracking) return;
    RECT r=initial;
    int dpi=compat::windowDpi(panel);
    int mw=MulDiv(workspace::minWidth,dpi,96),mh=MulDiv(workspace::minHeight,dpi,96);
    if(side==HTLEFT || side==HTTOPLEFT || side==HTBOTTOMLEFT)
        r.left=std::min(r.left+at.x-start.x,r.right-mw);
    if(side==HTRIGHT || side==HTTOPRIGHT || side==HTBOTTOMRIGHT)
        r.right=std::max(r.right+at.x-start.x,r.left+mw);
    if(side==HTTOP || side==HTTOPLEFT || side==HTTOPRIGHT)
        r.top=std::min(r.top+at.y-start.y,r.bottom-mh);
    if(side==HTBOTTOM || side==HTBOTTOMLEFT || side==HTBOTTOMRIGHT)
        r.bottom=std::max(r.bottom+at.y-start.y,r.top+mh);
    if(EqualRect(&proposed,&r)) return;
    proposed=r;
    int w=r.right-r.left,h=r.bottom-r.top,b=MulDiv(3,dpi,96);
    HRGN ring=CreateRectRgn(0,0,w,h),inside=CreateRectRgn(b,b,w-b,h-b);
    if(!ring || !inside || CombineRgn(ring,ring,inside,RGN_DIFF)==ERROR ||
       !SetWindowRgn(outline,ring,FALSE)) {
        if(ring) DeleteObject(ring);
        if(inside) DeleteObject(inside);
        finishResize(false);return;
    }
    DeleteObject(inside);
    SetWindowPos(outline,HWND_TOP,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOCOPYBITS);
    RedrawWindow(outline,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
}
void finishResize(bool apply) {
    if(!tracking) return;
    tracking=false;
    if(GetCapture()==panel) ReleaseCapture();
    drop(outline);
    if(apply && !EqualRect(&proposed,&initial))
        SetWindowPos(panel,nullptr,proposed.left,proposed.top,proposed.right-proposed.left,
            proposed.bottom-proposed.top,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
}
}
