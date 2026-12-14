#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <commdlg.h>
#include "studio.hpp"
#include "voicing_ui.hpp"
#include <cmath>
#include <functional>
#include <numbers>
#include <string_view>

namespace studio {
namespace gp=Gdiplus;
using Str=std::wstring;
using Col=unsigned;
using Rect=gp::RectF;
using Pt=gp::PointF;
constexpr float W=1440,H=904;
constexpr Col paper=0xffede9dc, gold=0xffe6be7c,muted=0xffa4a69e,quiet=0xff858983;
constexpr Col panel=0xff1e201f,edge=0xff393c38,black=0xff101210,green=0xffa5cead,red=0xffea795e;
constexpr float pi=std::numbers::pi_v<float>;
constexpr Col alpha(Col c,int a){return (c&0xffffff)|(unsigned(a)<<24);}
inline Str fixed(double v,int places=0){
    wchar_t text[40];swprintf(text,40,L"%.*f",places,v);return text;
}
inline Str stamp(double seconds){
    int n=int(seconds);wchar_t text[32];swprintf(text,32,L"%02d:%02d",n/60,n%60);return text;
}

struct Canvas {
    gp::Graphics& g;
    explicit Canvas(gp::Graphics& gg):g(gg){
        g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(gp::TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(gp::PixelOffsetModeHighQuality);
    }
    void box(float x,float y,float w,float h,Col c);
    void line(float x,float y,float a,float b,Col c,float width=1);
    void circ(float x,float y,float r,Col c);
    void ring(float x,float y,float r,Col c,float width=1,float start=0,float arc=360);
    void round(float x,float y,float w,float h,float r,Col c,Col border=0);
    void grad(float x,float y,float w,float h,Col c,Col d,bool across=false);
    void poly(std::initializer_list<Pt> pts,Col c);
    void text(const Str& s,float x,float y,float w,float h,float size,Col c,int align=0,
              int weight=0,const wchar_t* font=L"Segoe UI");
    void tag(const Str& s,float x,float y,float w,float h,Col c,int align=0,float size=13);
};
std::unique_ptr<gp::Bitmap> plate();
void logo(Canvas& c,float x,float y,float k);
void icon(Canvas& c,int id,float x,float y,Col ink);
void png(gp::Bitmap& image,const fs::path& path);

enum Id {
    None,Play,Stop,Repeat,Rec,MidiOpen,MidiSave,Seek,Tempo,Perform,Roll,Devices,Bounce,
    Previous,Next,Browse,Felt,Space,Setup,Close,OctDown,OctUp,Volume,Panic,
    Damper,Sost,Soft,VoiceSave,VoiceOpen,Refresh,AudioSelect,InputSelect,OutputSelect,
    InChan,OutChan,Forward,Buffer,Mode,Threads,Rate,Quality,Tail,Normal,Render,Cancel,Keys,
    OpenResult,Reset,Info,Russian,English,SlotA,SlotB,CopySlot,HoldJob,
    OpenWorkshop,WorkArea,
    Knob=100,Choice=200,Option=1000
};
struct Hit {Rect r;int id;};
struct Trail {int key,velocity;double start,end;};
struct KnobInfo {Text label;Str unit;double lo,hi,step;int places;};
const KnobInfo& knob(int i);

struct Studio {
    HWND window{};
    Live live;
    Export writer;
    Music music=demo();
    int selected=0,section=0,mode=1,dialog=0,popup=0,hot=0,drag=0,hoverKey=-1;
    Settings settings=library()[0].settings;
    Workshop workshop;
    static constexpr float workshopX=W/Workshop::drawingWidth,workshopY=422.f/Workshop::drawingHeight;
    void applyVoicing(const grand::Voicing& v);
    void workshopView(Canvas& c);
    Str custom,notice,jobVoice;
    Music exportMusic;
    bool english=false;
    fs::path languageFile;
    const wchar_t* tr(const wchar_t* ru,const wchar_t* en)const{return english?en:ru;}
    const wchar_t* tr(Text text)const{return tr(text.ru,text.en);}
    Str trackTitle(const Music& track)const{
        if(track->example)return tr(L"Étude   ·   Демо",L"Étude   ·   Demo");
        if(track->name.empty())return tr(L"Запись исполнения",L"Recorded performance");
        return track->name;
    }
    void readLanguage(const fs::path& folder);
    void switchLanguage(bool useEnglish);
    void deviceLabels();
    Str errorText(Str detail)const;
    Str noteCount()const;
    struct Slot {Settings settings=library()[2].settings; int selected=2;Str custom;bool modified=false;};
    Slot other;
    bool slotB=false,marking=false;
    double loopFrom=0,loopTo=1,preview=0;
    void setLoop(double from,double to);
    double noticeEnd=0,nextRefresh=0;
    bool modified=false,roll=false,recording=false,dirtyTake=false,testing=false;
    int sampleRate=192000,partials=256,renderThreads=8,liveThreads=4,buffer=256;
    int octave=60,velocity=87,transpose=0,midiIn=-1,audio=-1,midiOut=-1,inChannel=-1;
    bool normalize=true;
    double tail=4;
    HMIDIIN input{};
    std::vector<Str> audioDevices,inputs,outputs,options;
    int firstOption=0,chosen=0;
    Rect popupBox,dragBox;
    float scale=1,ox=0,oy=0,dragX=0,dragY=0;
    double dragStart=0;
    int mouseNote=-1;
    int held[256]{},pedals[3]{};
    bool pedalKey=false;
    float glow[128]{},displayL=0,displayR=0;
    std::vector<Trail> trails;
    Clock::time_point start=Clock::now(),recordStart{},midiStart{};
    score::Song capture;
    std::vector<Hit> hits;
    std::unique_ptr<gp::Bitmap> artwork;
    int exportSeen=0;
    Str presetName()const{return custom.empty()?library()[selected].name:custom;}
    double now()const{return std::chrono::duration<double>(Clock::now()-start).count();}
    void msg(Str text,double seconds=3);
    void invalidate();
    void applyPreset(int n);
    void commit();
    double get(int id)const;
    void change(int id,double v,bool finish);
    void inputEvent(int type,int key,int value,bool ext=false,Clock::time_point when=Clock::now());
    void pedal(int n,bool value);
    void key(int vk,bool down);
    void drainMidi();
    void mouse(float x,float y,bool down);
    void mouseUp();
    void motion(float x,float y);
    void scroll(float x,float y,int steps);
    void activate(int id);
    void record();
    void writePreset(const fs::path& path) const;
    void draw(Canvas& c);
    void hardware(Canvas& c);
    void overlay(Canvas& c);
    void waterfall(Canvas& c);
    void keybed(Canvas& c);
    void hit(int id,Rect r){hits.push_back({r,id});}
    int pick(float x,float y,Rect* box=nullptr)const;
    int noteAt(float x,float y)const;
    void resize(int w,int h);
    void tick();
    void stopNotes();
    void allOff();
    void scan();
    void connectIn();
    void disconnect();
    void menu(int id,Rect box);
    void selectOption(int i);
    void file(bool save,bool voice=false);
    void load(const fs::path& path);
    bool mayDiscard();
    void bounce();
    void snapshot(const fs::path& path);
    fs::path choose(int kind,bool save);
    ~Studio(){disconnect();live.shutdown();}
};
}
