#include "window.hpp"
#include <fstream>
#include <stdexcept>
#include <windowsx.h>

namespace studio {
namespace {
constexpr wchar_t title[]=L"Resonant Grand";
void paint(Studio& s,HDC dc,int w,int h){
    if(w<1||h<1)return;
    const auto factor=std::min(1.f,1.5f/s.scale);
    int pw=int(std::round(w*factor)),ph=int(std::round(h*factor));
    gp::Bitmap pixels(pw,ph,PixelFormat32bppPARGB);
    {
        gp::Graphics g(&pixels);g.Clear(0xff0f1110);
        g.TranslateTransform(s.ox*factor,s.oy*factor);g.ScaleTransform(s.scale*factor,s.scale*factor);
        Canvas c(g);s.draw(c);
    }
    gp::Graphics screen(dc);
    screen.SetCompositingMode(gp::CompositingModeSourceCopy);
    screen.SetPixelOffsetMode(gp::PixelOffsetModeHalf);
    screen.DrawImage(&pixels,0,0,w,h);
}
void resetValue(Studio& s,int id){
    if(id==Tempo||id==Volume||(id>=Knob&&id<Knob+18)){
        auto saved=s.settings;
        s.settings=library()[s.selected].settings;
        double v=id==Volume?.68:id==Tempo||id==Knob+16?1:id==Knob+14?87:id==Knob+15?0:s.get(id);
        s.settings=saved;
        s.change(id,v,true);
    }
}
LRESULT CALLBACK windowProc(HWND hwnd,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_NCCREATE){
        auto* s=static_cast<Studio*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(s));s->window=hwnd;
    }
    auto* p=reinterpret_cast<Studio*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!p)return DefWindowProcW(hwnd,m,wp,lp);
    auto& s=*p;
    const float x=(GET_X_LPARAM(lp)-s.ox)/s.scale,y=(GET_Y_LPARAM(lp)-s.oy)/s.scale;
    try{
        switch(m){
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={944,618};return 0;
        case WM_ERASEBKGND:return 1;
        case WM_SIZE:s.resize(LOWORD(lp),HIWORD(lp));s.invalidate();return 0;
        case WM_TIMER:s.tick();return 0;
        case WM_PAINT:{
            PAINTSTRUCT ps{};
            HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
            try{paint(s,dc,r.right,r.bottom);}catch(...){EndPaint(hwnd,&ps);throw;}
            EndPaint(hwnd,&ps);return 0;}
        case WM_MOUSEMOVE:{
            TRACKMOUSEEVENT t{sizeof t,TME_LEAVE,hwnd,0};TrackMouseEvent(&t);
            s.motion(x,y);return 0;}
        case WM_MOUSELEAVE:s.hot=0;s.hoverKey=-1;s.invalidate();return 0;
        case WM_LBUTTONDBLCLK:{
            int id=s.pick(x,y);
            if(id==Tempo||id==Volume||(id>=Knob&&id<Knob+18)){resetValue(s,id);return 0;}
            [[fallthrough]];}
        case WM_LBUTTONDOWN:SetFocus(hwnd);s.mouse(x,y,true);return 0;
        case WM_CAPTURECHANGED:if(s.drag)s.mouseUp();return 0;
        case WM_LBUTTONUP:s.mouseUp();return 0;
        case WM_MOUSEWHEEL:{
            POINT pos{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&pos);
            s.scroll((pos.x-s.ox)/s.scale,(pos.y-s.oy)/s.scale,GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);
            return 0;}
        case WM_KEYDOWN:if(!(lp&(1L<<30)))s.key(int(wp),true);return 0;
        case WM_KEYUP:s.key(int(wp),false);return 0;
        case WM_KILLFOCUS:s.mouseUp();s.stopNotes();return 0;
        case WM_DROPFILES:{
            auto drop=HDROP(wp);wchar_t file[32768]{};
            DragQueryFileW(drop,0,file,32768);DragFinish(drop);s.load(file);return 0;}
        case WM_CLOSE:
            if(s.recording)s.record();
            if(!s.mayDiscard())return 0;
            if(s.writer.busy&&MessageBoxW(hwnd,s.tr(L"Прервать рендер WAV и выйти?",L"Cancel the WAV export and quit?"),title,
                    MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2)!=IDYES)return 0;
            s.writer.cancel=true;DestroyWindow(hwnd);return 0;
        case WM_DESTROY:
            KillTimer(hwnd,1);s.disconnect();s.window=nullptr;PostQuitMessage(0);return 0;
        }
    }catch(const std::exception&){s.msg(s.tr(L"Не удалось выполнить операцию",L"Could not complete the operation"),5);}
    return DefWindowProcW(hwnd,m,wp,lp);
}
// Exercise a real hidden Win32 window and the driver with zero-filled
// buffers. Capture the meters before muting the device. Never open MIDI ports.
int probe(Studio& s,const fs::path& dir){
    fs::create_directories(dir);
    std::ofstream out(dir/"audio.txt");
    out<<"WinMM audio outputs: "<<s.audioDevices.size()-1<<"\nMIDI inputs: "<<s.inputs.size()-1
       <<"\nMIDI outputs: "<<s.outputs.size()-1<<"\n";
    s.noticeEnd=0;
    if(s.buffer!=256)s.live.devices(-1,-1,s.buffer,s.liveThreads,s.mode);
    out<<"Buffer: "<<s.buffer<<" frames\n";
    s.snapshot(dir/"start.png");
    const double duration=s.music->song.end/double(timeline);
    if(duration>150){s.live.loop=true;s.setLoop(142./duration,150./duration);}
    SendMessageW(s.window,WM_KEYDOWN,VK_RETURN,0);
    SendMessageW(s.window,WM_KEYUP,VK_RETURN,0);
    float maxL=0,maxR=0;
    bool shot=false;
    const auto t=s.now();
    int draws=0;
    while(s.now()-t<4.){
        s.tick();
        if(s.live.playing&&s.displayL>.005&&s.displayR>.005){
            int keys=0;for(auto& v:s.live.keys)keys+=v>0;
            if(keys>=3&&!shot){
                s.section=1;s.snapshot(dir/"instrument.png");
                s.roll=true;s.snapshot(dir/"piano-roll.png");shot=true;
            }
        }
        maxL=std::max(maxL,s.displayL);maxR=std::max(maxR,s.displayR);
        if(s.now()-t>2.)s.roll=true;
        gp::Bitmap frame(int(W),int(H),PixelFormat32bppPARGB);
        {gp::Graphics g(&frame);Canvas c(g);s.draw(c);}
        ++draws;
        std::this_thread::sleep_until(s.start+std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(t+draws/30.)));
    }
    out<<"Live mix before silencing, peak: "<<maxL<<", "<<maxR
       <<"\nwaveOut state (1=open): "<<s.live.deviceState
       <<"\nqueue underruns: "<<s.live.underruns<<"\nUI frames/s (30 target): "<<draws/(s.now()-t)
       <<"\nratio of DSP time to block duration, last moving average: "<<s.live.load<<"\n";
    bool ok=s.live.playing&&maxL>0&&maxR>0&&!s.live.failed;
    SendMessageW(s.window,WM_CLOSE,0,0);
    return ok?0:5;
}
int run(HINSTANCE instance,int show,fs::path initial,fs::path diagnostic={},int frames=256){
    auto s=std::make_unique<Studio>();
    wchar_t exe[32768]{};
    if(GetModuleFileNameW(nullptr,exe,32768))s->readLanguage(fs::path(exe).parent_path());
    WNDCLASSEXW wc{};wc.cbSize=sizeof wc;wc.hInstance=instance;
    wc.style=CS_DBLCLKS|CS_HREDRAW|CS_VREDRAW;wc.lpfnWndProc=windowProc;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"RGStudio12";
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    if(!RegisterClassExW(&wc))return 1;
    RECT screen{};SystemParametersInfoW(SPI_GETWORKAREA,0,&screen,0);
    int width=screen.right-screen.left,height=screen.bottom-screen.top;
    float scale=std::min({(width-44)/W,(height-72)/H,1.28f});
    RECT box{0,0,LONG(scale*W),LONG(scale*H)};
    AdjustWindowRect(&box,WS_OVERLAPPEDWINDOW,FALSE);
    int w=box.right-box.left,h=box.bottom-box.top;
    auto hwnd=CreateWindowExW(0,wc.lpszClassName,title,WS_OVERLAPPEDWINDOW,
        screen.left+(width-w)/2,screen.top+(height-h)/2,w,h,nullptr,nullptr,instance,s.get());
    if(!hwnd)return 2;
    DragAcceptFiles(hwnd,TRUE);
    s->scan();s->live.start(s->settings,false,!diagnostic.empty());s->live.open(s->music);
    if(!initial.empty())s->load(initial);
    if(!diagnostic.empty()){s->buffer=frames;return probe(*s,diagnostic);}
    SetTimer(hwnd,1,33,nullptr);
    ShowWindow(hwnd,show);UpdateWindow(hwnd);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return int(msg.wParam);
}
}
void Studio::snapshot(const fs::path& path){
    gp::Bitmap b(int(W),int(H),PixelFormat32bppPARGB);
    {gp::Graphics g(&b);Canvas c(g);draw(c);}
    png(b,path);
}
int selftest(const fs::path& dir);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show){
    SetProcessDPIAware();
    Gdiplus::GdiplusStartupInput cfg;
    ULONG_PTR token{};
    if(Gdiplus::GdiplusStartup(&token,&cfg,nullptr)!=Gdiplus::Ok)return 3;
    int count=0,result=1;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    bool test=count>=3&&std::wstring_view(args[1])==L"--selftest";
    bool probe=count>=3&&std::wstring_view(args[1])==L"--probe";
    try{
        if(probe)result=studio::run(instance,SW_HIDE,count>=4?args[3]:L"",args[2],count>=5?std::clamp(_wtoi(args[4]),128,1024):256);
        else if(test)result=studio::selftest(args[2]);
        else result=studio::run(instance,show,count>1?args[1]:L"");
    }catch(const std::exception& e){
        if(test||probe){std::ofstream(studio::fs::path(args[2])/L"failed.txt")<<e.what();}
        else MessageBoxA(nullptr,e.what(),"Resonant Grand",MB_OK|MB_ICONERROR);
        result=4;
    }
    LocalFree(args);
    Gdiplus::GdiplusShutdown(token);
    return result;
}
