#include "window.hpp"
#include "common/editor.hpp"

namespace rg {
namespace {
namespace gp=Gdiplus;
struct Surface:Canvas{
    studio::Canvas c;
    gp::Bitmap* art;
    Surface(gp::Graphics& g,gp::Bitmap* b):c(g),art(b){}
    void box(float x,float y,float w,float h,Color color,float radius)override{
        if(radius)c.round(x,y,w,h,radius,color);else c.box(x,y,w,h,color);
    }
    void text(const std::wstring& s,float x,float y,float w,float h,float size,Color color,int align,int style)override{
        c.text(s,x,y,w,h,size,color,align,style==3?0:style,style>=2?L"Georgia":L"Segoe UI");
    }
    void line(float x,float y,float xx,float yy,Color color,float pen)override{c.line(x,y,xx,yy,color,pen);}
    void ring(float x,float y,float r,Color color,float pen,float a,float b)override{
        if(b>0)c.ring(x,y,r,color,pen,a,b);
    }
    void image(float x,float y,float w,float h)override{
        if(art)c.g.DrawImage(art,gp::RectF(x,y,w,h));
    }
};
struct Window{
    Panel panel;
    HWND hwnd{};
    ULONG_PTR token{};
    std::unique_ptr<gp::Bitmap> art,frame;
    Window(Engine& e):panel(e){
        gp::GdiplusStartupInput config;
        if(gp::GdiplusStartup(&token,&config,nullptr)!=gp::Ok)throw std::runtime_error("GDI+");
        art=studio::plate();
        frame=std::make_unique<gp::Bitmap>(width,height,PixelFormat32bppPARGB);
    }
    ~Window(){if(hwnd)DestroyWindow(hwnd);frame.reset();art.reset();if(token)gp::GdiplusShutdown(token);}
    void paint(){
        gp::Graphics g(frame.get());Surface canvas(g,art.get());panel.draw(canvas);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
        auto* w=reinterpret_cast<Window*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!w)return DefWindowProcW(h,m,wp,lp);
        const auto x=short(LOWORD(lp)),y=short(HIWORD(lp));
        switch(m){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);
            try{w->paint();gp::Graphics g(dc);g.DrawImage(w->frame.get(),0,0,width,height);}catch(...){}
            EndPaint(h,&ps);return 0;}
        case WM_TIMER:if(IsWindowVisible(h))InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:SetCapture(h);w->panel.down(x,y);break;
        case WM_MOUSEMOVE:if(GetCapture()==h)w->panel.move(x,y);else return 0;break;
        case WM_LBUTTONUP:w->panel.up();if(GetCapture()==h)ReleaseCapture();break;
        case WM_CAPTURECHANGED:w->panel.up();break;
        case WM_MOUSEWHEEL:{
            POINT pos{x,y};ScreenToClient(h,&pos);
            w->panel.scroll(float(pos.x),float(pos.y),short(HIWORD(wp))>0?1:-1);break;}
        case WM_NCDESTROY:
            KillTimer(h,1);w->hwnd=nullptr;w->panel.up();SetWindowLongPtrW(h,GWLP_USERDATA,0);
            return DefWindowProcW(h,m,wp,lp);
        default:return DefWindowProcW(h,m,wp,lp);
        }
        InvalidateRect(h,nullptr,FALSE);return 0;
    }
};
}
void* openEditor(Engine& e,void* parent){
    auto w=std::make_unique<Window>(e);
    w->hwnd=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_CLIPSIBLINGS|SS_NOTIFY,0,0,width,height,
        static_cast<HWND>(parent),nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w->hwnd)return nullptr;
    SetWindowLongPtrW(w->hwnd,GWLP_USERDATA,LONG_PTR(w.get()));
    SetWindowLongPtrW(w->hwnd,GWLP_WNDPROC,LONG_PTR(Window::proc));
    SetTimer(w->hwnd,1,40,nullptr);ShowWindow(w->hwnd,SW_SHOWNA);
    return w.release();
}
void closeEditor(void* token){delete static_cast<Window*>(token);}
void showEditor(void* t,bool on){ShowWindow(static_cast<Window*>(t)->hwnd,on?SW_SHOWNA:SW_HIDE);}
}
