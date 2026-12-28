#pragma once
#include <map>
#include <cmath>
#include <uxtheme.h>
#include <vsstyle.h>
#pragma comment(lib,"uxtheme")
// Size from the original resource coordinates on every monitor change.
// Preserve readable text when a window must scroll to fit the work area.
namespace desktop {
struct Fit{int width,height;double ratio;};
Fit fit(int w,int h,int availableW,int availableH,int originalDpi,int dpi){
    double natural=(double)dpi/originalDpi;
    double ratio=std::min({natural,(double)availableW/w,(double)availableH/h});
    ratio=std::max(ratio,natural*0.85);
    return {std::max(1,(int)std::round(w*ratio)),std::max(1,(int)std::round(h*ratio)),ratio};
}
struct Child {
    HWND h;
    RECT r;
    LOGFONTW font{};
    HFONT current=nullptr;
};
struct Layout {
    HWND h;
    int dpi=96,w=0,height=0,x=0,y=0;
    bool resizing=false,flex=false;
    Fit size{};
    vector<Child> controls;
    ~Layout(){for(auto& c:controls)if(c.current)DeleteObject(c.current);}
    void collect(){
        RECT r{};GetClientRect(h,&r);w=r.right;height=r.bottom;dpi=GetDpiForWindow(h);
        flex=GetDlgItem(h,LC_VIEW)!=nullptr;
        for(HWND child=GetWindow(h,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            Child c{child,{}};
            GetWindowRect(child,&c.r);
            wchar_t type[50]{};GetClassNameW(child,type,50);
            if(!_wcsicmp(type,L"ComboBox"))SendMessage(child,CB_GETDROPPEDCONTROLRECT,0,(LPARAM)&c.r);
            MapWindowPoints(nullptr,h,(POINT*)&c.r,2);
            GetObjectW((HFONT)SendMessage(child,WM_GETFONT,0,0),sizeof(c.font),&c.font);
            controls.push_back(c);
        }
    }
    int scaled(int v)const{return (int)std::round(v*size.ratio);}
    void place(bool fonts=false){
        RECT r{};GetClientRect(h,&r);
        int dx=flex?std::max(0,(int)r.right-size.width):0;
        int dy=flex?std::max(0,(int)r.bottom-size.height):0;
        for(auto& c:controls){
            if(fonts&&c.font.lfHeight){
                auto lf=c.font;lf.lfHeight=scaled(lf.lfHeight);
                if(auto next=CreateFontIndirectW(&lf)){
                    SendMessage(c.h,WM_SETFONT,(WPARAM)next,FALSE);
                    if(c.current)DeleteObject(c.current);
                    c.current=next;
                }
            }
            int left=scaled(c.r.left)-x,top=scaled(c.r.top)-y;
            int width=scaled(c.r.right-c.r.left),cy=scaled(c.r.bottom-c.r.top);
            if(flex)switch(GetDlgCtrlID(c.h)){
                case LC_VIEW:width+=dx;cy+=dy;break;
                case LC_CRASH:case LC_REFRESH:case LC_STREAM:case LC_PAUSE:case LC_CLEAR:left+=dx;break;
                case LC_DEVICE:case LC_FILTER:width+=dx;break;
                case IDCANCEL:case LC_BROWSE:top+=dy;left+=dx;break;
                case LC_PATH:case LC_STATUS:case LC_NOTE:top+=dy;width+=dx;break;
                case LC_SAVE:top+=dy;break;
            }
            SetWindowPos(c.h,nullptr,left,top,width,cy,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
        }
        RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void page(bool fonts=false){
        resizing=true;
        RECT r{};
        ShowScrollBar(h,SB_BOTH,FALSE);GetClientRect(h,&r);
        bool a=size.width>r.right,b=size.height>r.bottom;
        if(a)ShowScrollBar(h,SB_HORZ,TRUE);
        if(b)ShowScrollBar(h,SB_VERT,TRUE);
        GetClientRect(h,&r);
        if(!b&&size.height>r.bottom)ShowScrollBar(h,SB_VERT,TRUE);
        if(!a&&size.width>r.right)ShowScrollBar(h,SB_HORZ,TRUE);
        GetClientRect(h,&r);
        for(int axis:{SB_HORZ,SB_VERT}){
            auto& offset=axis==SB_HORZ?x:y;
            int total=axis==SB_HORZ?size.width:size.height;
            int span=std::max(1L,axis==SB_HORZ?r.right:r.bottom);
            offset=std::min(offset,std::max(0,total-span));
            SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,total-1,(UINT)span,offset,0};
            SetScrollInfo(h,axis,&si,TRUE);
        }
        place(fonts);resizing=false;
    }
    void adapt(UINT newDpi,RECT anchor,bool center){
        if(resizing||IsIconic(h))return;
        MONITORINFO monitor{sizeof(monitor)};
        if(!GetMonitorInfo(MonitorFromRect(&anchor,MONITOR_DEFAULTTONEAREST),&monitor))return;
        auto area=monitor.rcWork;
        RECT border{};
        auto style=(DWORD)GetWindowLongPtr(h,GWL_STYLE)&~(WS_HSCROLL|WS_VSCROLL);
        AdjustWindowRectExForDpi(&border,style,FALSE,(DWORD)GetWindowLongPtr(h,GWL_EXSTYLE),newDpi);
        int frameX=border.right-border.left,frameY=border.bottom-border.top;
        int spanX=area.right-area.left,spanY=area.bottom-area.top;
        int margin=MulDiv(10,newDpi,96);
        size=fit(w,height,spanX-frameX-2*margin,spanY-frameY-2*margin,dpi,newDpi);
        int cx=std::min(size.width+frameX,spanX-2*margin);
        int cy=std::min(size.height+frameY,spanY-2*margin);
        if(!center&&flex){
            cx=std::clamp<int>(anchor.right-anchor.left,cx,spanX);
            cy=std::clamp<int>(anchor.bottom-anchor.top,cy,spanY);
        }
        int left=center?area.left+(spanX-cx)/2:std::clamp<LONG>(anchor.left,area.left,area.right-cx);
        int top=center?area.top+(spanY-cy)/2:std::clamp<LONG>(anchor.top,area.top,area.bottom-cy);
        resizing=true;x=y=0;
        if(!IsZoomed(h))SetWindowPos(h,nullptr,left,top,cx,cy,SWP_NOACTIVATE|SWP_NOZORDER);
        page(true);
    }
    void scroll(int axis,int code,int delta=0){
        SCROLLINFO info{sizeof(info),SIF_ALL};
        if(!GetScrollInfo(h,axis,&info))return;
        int pos=info.nPos;
        switch(code){
        case SB_THUMBTRACK:case SB_THUMBPOSITION:pos=info.nTrackPos;break;
        case SB_PAGEUP:pos-=(int)info.nPage;break;
        case SB_PAGEDOWN:pos+=(int)info.nPage;break;
        case SB_LINEUP:pos-=scaled(26);break;
        case SB_LINEDOWN:pos+=scaled(26);break;
        default:pos+=delta;break;
        }
        auto& offset=axis==SB_HORZ?x:y;
        int dest=std::clamp(pos,0,std::max(0,info.nMax-(int)info.nPage+1));
        if(offset!=dest){offset=dest;SetScrollPos(h,axis,dest,TRUE);place();}
    }
    void focus(){
        HWND child=GetFocus();if(!child||!IsChild(h,child))return;
        RECT r{},view{};GetWindowRect(child,&r);MapWindowPoints(nullptr,h,(POINT*)&r,2);GetClientRect(h,&view);
        if(r.top<0||r.bottom>view.bottom)scroll(SB_VERT,-1,r.top<0?r.top:r.bottom-view.bottom);
        if(r.left<0||r.right>view.right)scroll(SB_HORZ,-1,r.left<0?r.left:r.right-view.right);
    }
};
// Themed checkboxes draw their own captions and can ignore WM_CTLCOLORSTATIC.
// Keep the native button for input, check state and accessibility.
constexpr COLORREF checkText(bool night,bool enabled){
    if(night)return enabled?RGB(240,246,252):RGB(177,196,211);
    return enabled?RGB(17,45,63):RGB(83,101,117);
}
bool paintCheck(const NMCUSTOMDRAW& draw){
    if(draw.dwDrawStage!=CDDS_PREPAINT)return false;
    HWND box=draw.hdr.hwndFrom;
    wchar_t kind[16]{};
    if((GetWindowLongPtrW(box,GWL_STYLE)&BS_TYPEMASK)!=BS_AUTOCHECKBOX||
       !GetClassNameW(box,kind,_countof(kind))||_wcsicmp(kind,L"Button"))return false;
    HIGHCONTRASTW contrast{sizeof contrast};
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof contrast,&contrast,0)&&
       (contrast.dwFlags&HCF_HIGHCONTRASTON))return false;
    auto dc=draw.hdc;
    auto style=GetWindowTheme(box);
    if(!style)return false;
    bool enabled=IsWindowEnabled(box)!=FALSE;
    int stateId=SendMessageW(box,BM_GETCHECK,0,0)==BST_CHECKED?CBS_CHECKEDNORMAL:CBS_UNCHECKEDNORMAL;
    if(!enabled)stateId+=CBS_UNCHECKEDDISABLED-CBS_UNCHECKEDNORMAL;
    else if(draw.uItemState&CDIS_SELECTED)stateId+=CBS_UNCHECKEDPRESSED-CBS_UNCHECKEDNORMAL;
    else if(draw.uItemState&CDIS_HOT)stateId+=CBS_UNCHECKEDHOT-CBS_UNCHECKEDNORMAL;
    RECT row{};GetClientRect(box,&row);
    SIZE size{};
    if(FAILED(GetThemePartSize(style,dc,BP_CHECKBOX,stateId,nullptr,TS_TRUE,&size)))return false;
    int top=(row.bottom-size.cy)/2;
    RECT mark{0,top,size.cx,top+size.cy};
    FillRect(dc,&row,background);
    if(FAILED(DrawThemeBackground(style,dc,BP_CHECKBOX,stateId,&mark,nullptr)))return false;
    int saved=SaveDC(dc);
    if(!saved)return false;
    SelectObject(dc,(HFONT)SendMessageW(box,WM_GETFONT,0,0));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,checkText(dark,enabled));
    wchar_t label[512]{};GetWindowTextW(box,label,_countof(label));
    row.left=size.cx+MulDiv(5,GetDpiForWindow(box),96);
    auto cues=SendMessageW(box,WM_QUERYUISTATE,0,0);
    DrawTextW(dc,label,-1,&row,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|
              ((cues&UISF_HIDEACCEL)?DT_HIDEPREFIX:0));
    if(GetFocus()==box&&!(cues&UISF_HIDEFOCUS)){
        row.left-=2;
        DrawFocusRect(dc,&row);
    }
    RestoreDC(dc,saved);
    return true;
}
constexpr UINT adjust=WM_APP+46,reveal=WM_APP+47;
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR cookie,DWORD_PTR data){
    auto p=(Layout*)data;
    switch(msg){
    case WM_NOTIFY:
        if(l&&((NMHDR*)l)->code==NM_CUSTOMDRAW&&paintCheck(*(NMCUSTOMDRAW*)l))return CDRF_SKIPDEFAULT;
        break;
    case WM_NCDESTROY:RemoveWindowSubclass(h,proc,cookie);delete p;break;
    case WM_DPICHANGED:p->adapt(LOWORD(w),*(RECT*)l,false);return 0;
    case WM_SETTINGCHANGE:case WM_DISPLAYCHANGE:case WM_EXITSIZEMOVE:
        PostMessage(h,adjust,0,0);break;
    case adjust:{RECT rect{};GetWindowRect(h,&rect);p->adapt(GetDpiForWindow(h),rect,false);return 0;}
    case WM_SIZE:if(!p->resizing&&w!=SIZE_MINIMIZED)p->page();break;
    case WM_HSCROLL:case WM_VSCROLL:
        if(!l){p->scroll(msg==WM_HSCROLL?SB_HORZ:SB_VERT,LOWORD(w));return 0;}break;
    case WM_MOUSEWHEEL:{
        int axis=(GET_KEYSTATE_WPARAM(w)&MK_SHIFT)?SB_HORZ:SB_VERT;
        if(GetWindowLongPtr(h,GWL_STYLE)&(axis==SB_VERT?WS_VSCROLL:WS_HSCROLL)){
            p->scroll(axis,-1,-GET_WHEEL_DELTA_WPARAM(w)*p->scaled(65)/120);return 0;
        }
        break;
    }
    case WM_NEXTDLGCTL:PostMessage(h,reveal,0,0);break;
    case reveal:p->focus();return 0;
    }
    return DefSubclassProc(h,msg,w,l);
}
void attach(HWND h){
    auto p=new Layout{h};
    p->collect();
    if(!SetWindowSubclass(h,proc,1,(DWORD_PTR)p)){delete p;return;}
    RECT r{};GetWindowRect(h,&r);
    if(auto owner=GetWindow(h,GW_OWNER);owner&&IsWindowVisible(owner))GetWindowRect(owner,&r);
    p->adapt(GetDpiForWindow(h),r,true);
}
} // namespace desktop
