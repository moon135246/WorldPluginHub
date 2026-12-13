#pragma once
// Optional header-only C++17 adapter for the World Plugin Hub v1 create_page callback.
// Link comctl32, user32 and gdi32. Keep the form, its rows and callbacks alive until unregister returns.
#include "WorldPluginHub.h"
#include <commctrl.h>

namespace wph {
enum class Kind { Toggle, Slider, Action };
struct Field {
    Kind kind;
    const wchar_t* name;
    int value = 0;
    int minimum = 0;
    int maximum = 100;
};
struct Form {
    HINSTANCE module;
    const wchar_t* windowClass;
    Field* fields;
    unsigned count;
    void (*changed)(unsigned index, int value, void* user);
    void* user = nullptr;
};

namespace detail {
constexpr COLORREF accent=RGB(16,61,214);
constexpr COLORREF surface=RGB(246,248,253);
inline int px(HWND hwnd,int n) { return MulDiv(n,GetDpiForWindow(hwnd),96); }
inline HBRUSH color(HDC dc,COLORREF value) {
    SetDCBrushColor(dc,value);
    return (HBRUSH)GetStockObject(DC_BRUSH);
}
inline void text(HDC dc,RECT r,const wchar_t* name,COLORREF ink,UINT align=DT_LEFT) {
    SetTextColor(dc,ink);SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,name,-1,&r,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS|align);
}
inline void paintButton(HWND button,HDC dc,const Field& field) {
    RECT rect{};GetClientRect(button,&rect);
    auto old=SelectObject(dc,(HFONT)SendMessageW(button,WM_GETFONT,0,0));
    FillRect(dc,&rect,color(dc,surface));
    if(field.kind==Kind::Toggle) {
        int r=px(button,10),cy=rect.bottom/2,x=rect.right-4*r-3;
        RECT label=rect;label.right=x-4;
        text(dc,label,field.name,RGB(14,23,39));
        bool on=SendMessageW(button,BM_GETCHECK,0,0)==BST_CHECKED;
        auto brush=SelectObject(dc,color(dc,on?accent:RGB(144,160,184)));
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        RoundRect(dc,x,cy-r,x+4*r,cy+r,2*r,2*r);
        int cx=x+(on?3:1)*r,knob=r*7/10;
        color(dc,RGB(255,255,255));
        Ellipse(dc,cx-knob,cy-knob,cx+knob,cy+knob);
        SelectObject(dc,brush);SelectObject(dc,pen);
    } else {
        RECT box=rect;InflateRect(&box,-2,-px(button,4));
        bool pressed=(SendMessageW(button,BM_GETSTATE,0,0)&BST_PUSHED)!=0;
        FillRect(dc,&box,color(dc,pressed?RGB(10,37,143):accent));
        text(dc,box,field.name,RGB(255,255,255),DT_CENTER);
    }
    if(GetFocus()==button) DrawFocusRect(dc,&rect);
    SelectObject(dc,old);
}
inline LRESULT CALLBACK buttonProc(HWND button,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps{};HDC dc=BeginPaint(button,&ps);
        paintButton(button,dc,*reinterpret_cast<const Field*>(data));
        EndPaint(button,&ps);return 0;
    }
    auto result=DefSubclassProc(button,msg,wp,lp);
    if(msg==BM_SETCHECK || msg==BM_SETSTATE || msg==WM_SETFOCUS || msg==WM_KILLFOCUS)
        InvalidateRect(button,nullptr,FALSE);
    return result;
}
inline void arrange(HWND page,Form& form,int offset) {
    RECT r{};GetClientRect(page,&r);
    int gap=px(page,24),step=px(page,54);
    SCROLLINFO info{sizeof(info),SIF_PAGE|SIF_RANGE|SIF_POS,0,
        int(form.count)*step+gap-1,UINT(r.bottom),offset,0};
    SetScrollInfo(page,SB_VERT,&info,TRUE);
    GetClientRect(page,&r);
    int y=gap/2-GetScrollPos(page,SB_VERT);
    for(unsigned i=0;i<form.count;i++,y+=step) {
        const auto& field=form.fields[i];
        int left=gap,right=r.right-gap;
        if(field.kind==Kind::Slider) {left=r.right*2/5;right-=px(page,52);}
        if(field.kind==Kind::Action && right-left>px(page,170)) right=left+px(page,170);
        // Positions outside the viewport need not exceed Win32's signed range.
        int childY=y< -step?-step:(y>r.bottom?r.bottom:y);
        MoveWindow(GetDlgItem(page,int(i+1)),left,childY,right>left?right-left:1,step-px(page,8),TRUE);
    }
    InvalidateRect(page,nullptr,TRUE);
}
inline LRESULT CALLBACK pageProc(HWND page,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_NCCREATE)
        SetWindowLongPtrW(page,GWLP_USERDATA,(LONG_PTR)reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    Form* form=reinterpret_cast<Form*>(GetWindowLongPtrW(page,GWLP_USERDATA));
    if(!form) return DefWindowProcW(page,msg,wp,lp);
    if(msg==WM_CREATE) {
        auto font=CreateFontW(-px(page,15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
        SetWindowLongPtrW(page,0,(LONG_PTR)font);
        for(unsigned i=0;i<form->count;i++) {
            auto& field=form->fields[i];
            bool slider=field.kind==Kind::Slider;
            DWORD style=slider?TBS_HORZ|TBS_NOTICKS|TBS_BOTH:
                BS_NOTIFY|(field.kind==Kind::Toggle?BS_AUTOCHECKBOX:BS_PUSHBUTTON);
            auto control=CreateWindowW(slider?TRACKBAR_CLASSW:L"BUTTON",field.name,
                WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,1,1,page,(HMENU)UINT_PTR(i+1),form->module,nullptr);
            if(!control) return -1;
            SendMessageW(control,WM_SETFONT,(WPARAM)font,FALSE);
            if(slider) {
                SendMessageW(control,TBM_SETRANGEMIN,FALSE,field.minimum);
                SendMessageW(control,TBM_SETRANGEMAX,FALSE,field.maximum);
                SendMessageW(control,TBM_SETPOS,TRUE,field.value);
            } else {
                if(field.kind==Kind::Toggle) SendMessageW(control,BM_SETCHECK,field.value?BST_CHECKED:BST_UNCHECKED,0);
                if(!SetWindowSubclass(control,buttonProc,1,(DWORD_PTR)&field)) return -1;
            }
        }
        return 0;
    }
    if(msg==WM_DPICHANGED_AFTERPARENT) {
        SCROLLINFO old{sizeof(old),SIF_POS|SIF_RANGE};
        GetScrollInfo(page,SB_VERT,&old);
        auto font=CreateFontW(-px(page,15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
        if(font) {
            auto previous=(HFONT)SetWindowLongPtrW(page,0,(LONG_PTR)font);
            for(unsigned i=1;i<=form->count;i++) SendDlgItemMessageW(page,int(i),WM_SETFONT,(WPARAM)font,TRUE);
            if(previous) DeleteObject(previous);
        }
        int extent=int(form->count)*px(page,54)+px(page,24);
        arrange(page,*form,MulDiv(old.nPos,extent,old.nMax+1));
        return 0;
    }
    if(msg==WM_SIZE || msg==WM_VSCROLL || msg==WM_MOUSEWHEEL) {
        int pos=GetScrollPos(page,SB_VERT),line=px(page,54);
        if(msg==WM_MOUSEWHEEL) pos-=GET_WHEEL_DELTA_WPARAM(wp)*line/WHEEL_DELTA;
        if(msg==WM_VSCROLL) {
            switch(LOWORD(wp)) {
            case SB_LINEUP:pos-=line;break;
            case SB_LINEDOWN:pos+=line;break;
            case SB_PAGEUP:pos-=line*3;break;
            case SB_PAGEDOWN:pos+=line*3;break;
            case SB_TOP:pos=0;break;
            case SB_BOTTOM:pos=INT_MAX;break;
            case SB_THUMBTRACK:case SB_THUMBPOSITION: {
                SCROLLINFO info{sizeof(info),SIF_TRACKPOS};
                if(GetScrollInfo(page,SB_VERT,&info)) pos=info.nTrackPos;
                break;
            }
            }
        }
        arrange(page,*form,pos);return 0;
    }
    auto nm=msg==WM_NOTIFY?reinterpret_cast<NMHDR*>(lp):nullptr;
    if(nm && nm->code==NM_CUSTOMDRAW) {
        auto draw=reinterpret_cast<NMCUSTOMDRAW*>(lp);
        if(draw->dwDrawStage!=CDDS_PREPAINT) return CDRF_DODEFAULT;
        RECT box{},thumb{},bar{};
        HWND slider=nm->hwndFrom;
        HDC dc=draw->hdc;
        GetClientRect(slider,&box);
        FillRect(dc,&box,color(dc,surface));
        SendMessageW(slider,TBM_GETCHANNELRECT,0,(LPARAM)&bar);
        SendMessageW(slider,TBM_GETTHUMBRECT,0,(LPARAM)&thumb);
        int cx=(thumb.left+thumb.right)/2,cy=box.bottom/2,r=px(page,5);
        bar.top=cy-px(page,2);bar.bottom=cy+px(page,2);
        FillRect(dc,&bar,color(dc,RGB(197,209,232)));
        bar.right=cx;FillRect(dc,&bar,color(dc,accent));
        auto brush=SelectObject(dc,color(dc,accent));
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        Ellipse(dc,cx-r,cy-r,cx+r,cy+r);
        SelectObject(dc,brush);SelectObject(dc,pen);
        if(GetFocus()==slider) DrawFocusRect(dc,&box);
        return CDRF_SKIPDEFAULT;
    }
    if((msg==WM_COMMAND && HIWORD(wp)==BN_SETFOCUS && lp) || (nm && nm->code==NM_SETFOCUS)) {
        RECT client{};GetClientRect(page,&client);
        int index=GetDlgCtrlID(nm?nm->hwndFrom:(HWND)lp)-1;
        if(index<0 || unsigned(index)>=form->count) return 0;
        int top=px(page,24)/2+index*px(page,54)-GetScrollPos(page,SB_VERT);
        int bottom=top+px(page,54)-px(page,8);
        int delta=top<0?top:(bottom>client.bottom?bottom-client.bottom:0);
        if(delta) arrange(page,*form,GetScrollPos(page,SB_VERT)+delta);
    }
    if((msg==WM_COMMAND && HIWORD(wp)==BN_CLICKED) || msg==WM_HSCROLL) {
        auto control=(HWND)lp;
        if(!control) return 0;
        unsigned index=unsigned(GetDlgCtrlID(control))-1;
        if(index>=form->count) return 0;
        auto& field=form->fields[index];
        if(field.kind==Kind::Slider) {
            int value=int(SendMessageW(control,TBM_GETPOS,0,0));
            if(field.value==value) return 0;
            field.value=value;
            InvalidateRect(page,nullptr,FALSE);
        } else if(field.kind==Kind::Toggle) {
            field.value=SendMessageW(control,BM_GETCHECK,0,0)==BST_CHECKED;
            InvalidateRect(control,nullptr,FALSE);
        }
        if(form->changed) form->changed(index,field.value,form->user);
        return 0;
    }
    if(msg==WM_ERASEBKGND) return TRUE;
    if(msg==WM_CTLCOLORSTATIC) return (LRESULT)color((HDC)wp,surface);
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps{};HDC dc=BeginPaint(page,&ps);
        RECT r{};GetClientRect(page,&r);
        FillRect(dc,&r,color(dc,surface));
        auto old=SelectObject(dc,(HFONT)GetWindowLongPtrW(page,0));
        int x=px(page,24),step=px(page,54),y=x/2-GetScrollPos(page,SB_VERT);
        for(unsigned i=0;i<form->count;i++,y+=step) {
            if(y+step<0 || y>=r.bottom) continue;
            const auto& field=form->fields[i];
            if(field.kind==Kind::Slider) {
                RECT left{x,y,r.right*2/5-6,y+step-px(page,8)};
                text(dc,left,field.name,RGB(14,23,39));
                RECT right{r.right-x-px(page,52),y,r.right-x,left.bottom};
                wchar_t value[24]{};wsprintfW(value,L"%d",field.value);
                text(dc,right,value,accent,DT_RIGHT);
            }
            RECT rule{x,y+step-4,r.right-x,y+step-3};
            FillRect(dc,&rule,color(dc,RGB(207,216,233)));
        }
        SelectObject(dc,old);EndPaint(page,&ps);return 0;
    }
    if(msg==WM_NCDESTROY) DeleteObject((HFONT)GetWindowLongPtrW(page,0));
    return DefWindowProcW(page,msg,wp,lp);
}
}
inline HWND WINAPI createForm(HWND parent,void* context) {
    auto form=static_cast<Form*>(context);
    if(!form || !form->fields || !form->module || !form->windowClass || !form->count || form->count>1024) return nullptr;
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES};
    InitCommonControlsEx(&cc);
    WNDCLASSW wc{};
    wc.lpfnWndProc=detail::pageProc;
    wc.cbWndExtra=sizeof(LONG_PTR);
    wc.hInstance=form->module;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=form->windowClass;
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    return CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"",WS_CHILD|WS_CLIPCHILDREN|WS_VSCROLL,
        0,0,1,1,parent,nullptr,form->module,form);
}
}
