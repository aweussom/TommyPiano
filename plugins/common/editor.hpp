#pragma once
#include "common/engine.hpp"
#include "voicing_ui.hpp"

namespace rg {
inline constexpr int width=1000,height=620;
void* openEditor(Engine&,void* parent);
void closeEditor(void* token);
void showEditor(void* token,bool visible);
struct Standalone {
    virtual std::wstring title()const=0;
    virtual void action(int n)=0;
    virtual bool playing()const=0;
    virtual bool recording()const=0;
    virtual double progress()const=0;
    virtual ~Standalone()=default;
};
using Color=unsigned;
struct Canvas {
    virtual void box(float x,float y,float w,float h,Color c,float radius=0)=0;
    virtual void text(const std::wstring&,float x,float y,float w,float h,float size,Color c,int align=0,int style=0)=0;
    virtual void line(float x,float y,float xx,float yy,Color c,float pen=1)=0;
    virtual void ring(float x,float y,float r,Color c,float pen,float start,float sweep)=0;
    virtual void image(float x,float y,float w,float h)=0;
    virtual ~Canvas()=default;
};
// Values visible to an open plugin editor. Read on the UI thread only.
struct DisplayState {
    Values controls{};
    std::array<int,92> notes{};
    std::uint64_t hammer{};
    int rate{},left{},right{};
    bool problem{};
    bool operator==(const DisplayState&) const = default;
};
struct Panel {
    Engine& e;
    Standalone* player=nullptr;
    int tab=0,drag=-1,held=-1;
    float startY{},initial{};
    bool picker=false;
    studio::Workshop workshop;
    void applyVoicing(const grand::Voicing& old,const grand::Voicing& v);
    Panel(Engine& engine,Standalone* app=nullptr):e(engine),player(app){}
    ~Panel(){up();}
    DisplayState displayState() const;
    void draw(Canvas& c);
    void down(float x,float y);
    void move(float x,float y);
    void up();
    void scroll(float x,float y,int amount);
};
}
