#include "common/editor.hpp"

namespace rg {
namespace {
using Str=std::wstring;
constexpr Color ink=0xff121512,face=0xff1d201e,paper=0xffede9dc,gold=0xffe6be7c,
    dim=0xffadb0a8,border=0xff373b36,green=0xff93c9a6;
constexpr int groups[][6]={{Hardness,Touch,Bridge,Decay,Unison,Action},
    {Far,Under,Room,Time,Treble,Dampers},{Pitch,Stretch,Extended,Quality,Workers,Level}};
Str wide(const char* x){return Str(x,x+std::strlen(x));}
constexpr int whites[]={0,-1,1,-1,2,3,-1,4,-1,5,-1,6};
bool dark(int k){return whites[k%12]<0;}
int pos(int k){return 7*(k/12)+whites[k%12];}
float keyWidth(int low){return 970.f/(pos(108)-pos(low)+1);}
float keyX(int k,int low){return 15+keyWidth(low)*(pos(dark(k)?k-1:k)-pos(low)+(dark(k)?1.f:.5f));}
int keyAt(float x,float y,int low){
    if(y<437||y>575||x<15||x>=985)return -1;
    auto w=keyWidth(low);
    if(y<521)for(int k=low;k<=108;++k)if(dark(k)&&std::abs(keyX(k,low)-x)<w*.32f)return k;
    for(int k=low;k<=108;++k)if(!dark(k)&&std::abs(keyX(k,low)-x)<=w*.5f)return k;
    return -1;
}
int meterSegments(float v){
    return std::clamp(int(std::ceil(28+13*std::log10(std::max(.0001f,v)))),0,28);
}
int controlAt(int tab,float x,float y){
    if(x<500||x>=998||y<123||y>=370)return -1;
    return groups[tab][int((x-500)/166)+(y<245?0:3)];
}
}
DisplayState Panel::displayState() const {
    DisplayState state;
    state.controls=e.snapshot();
    for (int k=17;k<=108;++k) state.notes[k-17]=e.keys[k];
    if (workshop.open) state.hammer=e.meter.reading;
    state.rate=int(e.rate.load()+.5);
    state.left=meterSegments(e.peakL);
    state.right=meterSegments(e.peakR);
    state.problem=e.problem;
    return state;
}
void Panel::draw(Canvas& c){
    bool en=e.get(Language)>0;
    auto tr=[&](const wchar_t* a,const wchar_t* b){return en?b:a;};
    auto button=[&](Str name,float x,float y,float w,bool on=false){
        c.box(x,y,w,32,on?gold:0xff2b2e2b,5);
        c.text(name,x,y,w,32,14,on?ink:paper,1,1);
    };
    c.box(0,0,width,height,ink);
    for(int i=0;i<5;++i){
        c.line(22+i*4,48,22+i*4,30+i*2,gold,2);
        c.ring(34+i*4,30+i*2,12,gold,2,180,90);
        c.line(34+i*4,18+i*2,52,18+i*2,gold,2);
    }
    c.text(L"Resonant",63,6,152,52,27,paper,0,2);
    c.text(L"G R A N D",194,10,109,48,13,gold,0,1);
    if(player){
        const wchar_t* labels[]={tr(L"Открыть",L"Open"),player->playing()?tr(L"Стоп",L"Stop"):tr(L"Играть",L"Play"),
            player->recording()?L"● REC":L"REC",L"MIDI",L"WAV",tr(L"Порты",L"Ports")};
        for(int i=0;i<6;++i)button(labels[i],309+78*i,17,72,(i==1&&player->playing())||(i==2&&player->recording()));
    }else{
        c.text(L"NEFOXYA    /    "+Str(tr(L"КОНЦЕРТНЫЙ РОЯЛЬ",L"CONCERT GRAND")),311,0,447,66,13,dim,1,1);
    }
    button(L"RU",805,17,43,!en);button(L"EN",852,17,43,en);button(L"PANIC",905,17,80);
    c.box(0,66,1000,308,face);
    c.image(0,66,495,308);
    int index=int(e.get(Preset));auto& voice=studio::library()[index];
    c.text((index<9?Str(L"0"):Str())+std::to_wstring(index+1)+L"     /     "+voice.group,29,91,380,34,14,gold,0,1);
    c.text(voice.name,25,121,450,86,52,paper,0,3);
    c.text(en?voice.detail.en:voice.detail.ru,29,208,460,35,16,paper);
    button(L"‹",30,263,38);button(L"›",74,263,38);
    button(tr(L"Все пресеты",L"All presets"),119,263,146);
    button(tr(L"Мастерская",L"Workshop"),275,263,139,e.voicing().values!=grand::Voicing{}.values);
    c.text(player?player->title():Str(en?L"MIDI IN   /   STEREO OUT":L"MIDI IN   /   СТЕРЕО"),29,324,444,30,14,dim);
    if(player)c.box(0,371,float(std::clamp(player->progress(),0.,1.))*495,3,gold);
    const wchar_t* tabs[]={tr(L"Механика",L"Action"),tr(L"Акустика",L"Acoustics"),tr(L"Настройка",L"Setup")};
    for(int i=0;i<3;++i){
        c.text(tabs[i],500+i*166,69,166,45,16,i==tab?gold:dim,1,i==tab);
        c.box(509+i*166,115,148,i==tab?2:1,tab==i?gold:border);
    }
    for(int j=0;j<6;++j){
        int i=groups[tab][j];
        float x=583+j%3*166,y=173+j/3*123;
        auto& m=params[i];float v=e.get(i),q=float(m.norm(v));
        c.ring(x,y,36,0xff484d47,3,135,270);
        c.ring(x,y,36,gold,3,135,270*q);
        c.box(x-30,y-29,60,60,0xff0f110f,30);
        c.box(x-29,y-29,58,58,drag==i?0xff514639:0xff30342f,29);
        auto a=(135+270*q)*.017453293f;
        c.line(x+23*std::cos(a),y+23*std::sin(a),x+29*std::cos(a),y+29*std::sin(a),gold,2);
        char value[48]{};format(i,v,value,sizeof value);
        c.text(wide(value),x-44,y-16,88,32,13,paper,1,1);
        c.text(en?wide(m.name):Str(m.ru),x-81,y+39,162,28,14,dim,1);
    }
    c.box(0,374,1000,58,0xff1a1c1a);
    for(int k=0;k<3;++k)button(wide(params[Soft-k].name),15+116*k,387,109,e.get(Soft-k)>.5f);
    c.text(tr(L"Громкость",L"Output"),388,379,102,46,15,dim,2);
    c.box(508,400,209,5,border,2);float gain=float(params[Level].norm(e.get(Level)));
    c.box(508,400,209*gain,5,gold,2);c.box(502+209*gain,396,13,13,paper,6);
    for(int j=0;j<2;++j){
        const int lit=meterSegments(j?e.peakR.load():e.peakL.load());
        c.text(j?L"R":L"L",753,387+15*j,17,15,11,dim);
        for(int k=0;k<28;++k)c.box(774+k*7.5f,391+15*j,6,7,
            (lit>k)?(k>25?0xfff38665:green):border);
    }
    if(workshop.open){
        struct Local {
            Canvas& canvas;
            void box(float x,float y,float w,float h,Color c,float r=0){canvas.box(x,y+66,w,h,c,r);}
            void line(float x,float y,float x2,float y2,Color c,float w=1){canvas.line(x,y+66,x2,y2+66,c,w);}
            void text(const Str& s,float x,float y,float w,float h,float z,Color c,int a,int style){
                canvas.text(s,x,y+66,w,h,z,c,a,style);
            }
        } sub{c};
        int key=0,vel=0;
        for(int k=17;k<=108;k++)if(int v=e.keys[k];v>vel){vel=v;key=k;}
        workshop.draw(sub,e.voicing(),en,key,vel,int(std::lround(127*e.get(Sustain))),e.meter.reading.load());
    }
    int low=e.get(Extended)>0?17:21;
    float w=keyWidth(low);
    c.box(15,433,970,5,0xff8a372a);
    for(int k=low;k<=108;++k)if(!dark(k)){
        float x=keyX(k,low);
        c.box(x-w*.5f+.45f,438,w-.9f,137,e.keys[k]?gold:paper,2);
        if(k%12==0)c.text(L"C"+std::to_wstring(k/12-1),x-15,548,30,23,10,0xff6c6555,1);
    }
    for(int k=low;k<=108;++k)if(dark(k)){
        float x=keyX(k,low);
        c.box(x-w*.34f,437,w*.68f,85,0xff0c0d0c,2);
        c.box(x-w*.29f,438,w*.58f,77,e.keys[k]?gold:0xff303230,2);
    }
    c.text(L"© Nefoxya 2026 v12.1 Public release",17,579,355,39,13,dim);
    c.text(e.problem?tr(L"Ошибка модели",L"Model error"):Str()+
        wide(qualityName[int(e.get(Quality))])+L"    /    "+std::to_wstring(int(e.rate.load()+.5))+L" Hz    /    CPU × "+std::to_wstring(int(e.get(Workers))),
        480,579,503,39,13,dim,2);
    if(picker){
        c.box(0,66,1000,509,face);
        for(int i=0;i<18;++i){
            auto& item=studio::library()[i];
            float x=18+324*(i/6),y=80+74*(i%6);
            c.box(x,y,315,67,i==index?0xff493c29:0xff282b28,6);
            c.text(item.name,x+13,y+4,290,31,18,i==index?gold:paper,0,1);
            c.text(en?item.detail.en:item.detail.ru,x+13,y+32,296,29,13,dim);
        }
        c.text(tr(L"Закрыть",L"Close"),365,525,270,42,15,gold,1);
    }
}
void Panel::applyVoicing(const grand::Voicing& old,const grand::Voicing& v){
    for(int i=0;i<grand::AdjustmentCount;++i)
        if(old.values[i]!=v.values[i])e.edit(VoicingBase+i,v.values[i]);
}
void Panel::down(float x,float y){
    up();
    if(y<66){
        if(x>=805&&x<895)e.edit(Language,x>=850);
        else if(x>=905)e.panic=true;
        else if(player&&x>=309&&x<777)player->action(int(x-309)/78);
        return;
    }
    if(picker){
        if(x>=18&&x<990&&y>=80&&y<524)e.edit(Preset,int((x-18)/324)*6+int((y-80)/74));
        picker=false;return;
    }
    if(workshop.open&&y<433){
        auto old=e.voicing(),v=old;
        workshop.down(x,y-66,v);applyVoicing(old,v);return;
    }
    if(x<495&&y<374){
        if(y>=260&&y<=302&&x>=273&&x<=416){workshop.open=true;return;}
        if(y>=260&&y<=302&&x<=116)e.edit(Preset,(int(e.get(Preset))+(x<72?17:1))%18);
        else picker=true;
    }else if(y<123&&x>=500)tab=std::clamp(int(x-500)/166,0,2);
    else if(y>=374&&y<432&&x>=15&&x<363){
        int i=Soft-(int(x)-15)/116;e.edit(i,e.get(i)>.5?0:1);
    }else if(y>=374&&y<432&&x>493&&x<733){drag=-3;move(x,y);}
    else if(y>432&&y<579){drag=-2;move(x,y);}
    else if(int i=controlAt(tab,x,y);i>=0){
        if(i==Extended){e.edit(i,1-e.get(i));return;}
        if(i==Quality){e.edit(i,(int(e.get(i))+1)%4);return;}
        drag=i;startY=y;initial=float(params[i].norm(e.get(i)));
    }
}
void Panel::move(float x,float y){
    if(workshop.grab>=0){workshop.move(x,y-66);return;}
    if(drag==-2){
        int note=keyAt(x,y,e.get(Extended)?17:21);
        if(note!=held){
            if(held>=0)e.keyboard[held]=0;
            held=note;if(note>=0)e.keyboard[note]=std::clamp(int((y-437)*.48f+53),1,127);
        }
    }else if(drag==-3)e.edit(Level,params[Level].plain((x-508)/209));
    else if(drag>=0)e.edit(drag,params[drag].plain(initial+(startY-y)/156));
}
void Panel::up(){
    if(workshop.grab>=0){auto old=e.voicing(),v=old;workshop.up(v);applyVoicing(old,v);}
    if(held>=0)e.keyboard[held]=0;
    held=drag=-1;
}
void Panel::scroll(float x,float y,int step){
    if(picker)return;
    if(workshop.open){
        auto old=e.voicing(),v=old;
        workshop.wheel(x,y-66,step,v);applyVoicing(old,v);return;
    }
    const int i=controlAt(tab,x,y);
    if(i>=0)e.edit(i,e.get(i)+step*(params[i].decimals?(params[i].high-params[i].low)*.01f:1.f));
}
}
