#pragma once
#include "grand/voicing.hpp"
#include <string>
#include <cstdint>
#include <cwchar>

namespace studio {
// All front ends use the same coordinates, knots, interpolation and editing rules.
// The editor stages a drag locally. Hosts commit mechanical adjustments on release.
struct Workshop {
    using Voice=grand::Voicing;
    using Str=std::wstring;
    bool open=false;
    int page=0,grab=-1,focus=3,undoPage=-1;
    Voice before{},staged{};
    static constexpr int drawingWidth=1000,drawingHeight=366;
    static constexpr float left=270,top=99,wide=482,high=164;
    static constexpr int first(int p){return p<6?p*7:grand::Cushion+(p-6)*6;}
    static constexpr int length(int p){return p<6?7:6;}
    static constexpr float controlsX=234,controlsY=87,cellW=250,cellH=106;
    static constexpr float bar=204;
    static constexpr float shapes[8][3][7]={
        {{13,39,62,83,100,115,127},{1,9,23,43,66,95,127},{1,11,34,66,94,117,127}},
        {{35,62,82,98,111,120,125},{2,10,23,42,66,92,111},{0,0,9,64,118,127,127}},
        {{83,86,88,91,95,99,102},{110,109,108,108,111,114,115},{100,100,99,95,89,85,81}},
        {{-11,-6,-2,0,1.5f,6,13},{4,3,1,0,0,-1,-3},{-4,2,-1.5f,0,2,-2,5}},
        {{135,130,119,108,103,100,98},{85,81,78,79,82,88,93},{100,100,105,110,117,127,132}},
        {{65,65,58,50,45,38,35},{100,130,152,146,139,125,120},{85,110,140,123,95,65,42}},
        {{119,102,128,121,103,117},{91,108,84,86,94,91},{108,86,116,102,111,138}},
        {{38,94,145,132,119,80},{147,112,79,75,84,96},{93,103,107,86,72,168}}
    };
    static Str label(int p,int i,bool en){
        static const wchar_t* names[][2]={
            {L"Сила нажатия",L"Velocity"},{L"Полупедаль",L"Half-pedal"},
            {L"Жёсткость войлока",L"Felt stiffness"},{L"Микрострой",L"Fine tuning"},
            {L"Затухание струн",L"String decay"},{L"Разброс унисона",L"Unison spread"},
            {L"Молоточки",L"Hammers"},{L"Струны и демпферы",L"Strings & dampers"}
        };
        static const wchar_t* profiles[][3][2]={
            {{L"Лёгкое туше",L"Light touch"},{L"Тугое туше",L"Heavy touch"},{L"S-кривая",L"S-curve"}},
            {{L"Ранний подъём",L"Early lift"},{L"Поздний подъём",L"Late lift"},{L"Переключатель",L"Switch"}},
            {{L"Тёплый бас",L"Warm bass"},{L"Яркая атака",L"Bright attack"},{L"Мягкий верх",L"Soft treble"}},
            {{L"Растяжка",L"Wide stretch"},{L"Узкий строй",L"Narrow"},{L"Винтаж",L"Vintage"}},
            {{L"Глубокий бас",L"Deep bass"},{L"Стаккато",L"Staccato"},{L"Певучий верх",L"Singing treble"}},
            {{L"Точный",L"Focused"},{L"Широкий",L"Wide"},{L"Живой центр",L"Lively mids"}},
            {{L"Бархат",L"Velvet"},{L"Плотный удар",L"Firm strike"},{L"Лёгкая механика",L"Light action"}},
            {{L"Сухие струны",L"Dry strings"},{L"Послезвучие",L"Bloom"},{L"Старый рояль",L"Vintage grand"}}
        };
        if(i<0)return names[p][en];
        if(i==0)return p<2?(en?L"Linear":L"Линейная"):(en?L"Neutral":L"Нейтрально");
        return profiles[p][i-1][en];
    }
    static Str valueLabel(double x){
        wchar_t b[24];
        std::swprintf(b,24,std::abs(x-std::round(x))<.045?L"%.0f":L"%.1f",x);
        return b;
    }
    static Str abscissa(int p,int k){
        static const wchar_t* notes[]={L"A0",L"C2",L"C3",L"C4",L"C5",L"E6",L"C8"};
        return p<2?std::to_wstring(grand::nodeX(p,k)):notes[k];
    }
    static float xAt(int p,double x){
        const int lo=p==0?1:p==1?0:21;
        return left+wide*float((x-lo)/(double(p<2?127:108)-lo));
    }
    static float unit(int i,float v){
        auto r=grand::rangeOf(i);
        return (v-r.lo)/(r.hi-r.lo);
    }
    static float profile(int p,int i,int k){
        return i==0?grand::rangeOf(first(p)+k).neutral:shapes[p][i-1][k];
    }
    int nearby(float x)const{
        int k=0;
        for(int j=1;j<7;j++)if(std::abs(x-xAt(page,grand::nodeX(page,j)))<
            std::abs(x-xAt(page,grand::nodeX(page,k))))k=j;
        return k;
    }
    int cell(float x,float y)const{
        x-=controlsX;y-=controlsY;
        if(x<0||x>=3*cellW||y<0||y>=2*cellH||std::fmod(x,cellW)>225)return -1;
        return int(x/cellW)+3*int(y/cellH);
    }
    void change(Voice& v,int idx,float value){
        auto r=grand::rangeOf(idx);
        if(page<2){
            if(idx%7)r.lo=v.values[idx-1];
            if(idx%7!=6)r.hi=v.values[idx+1];
            // Automation can supply a folded curve. Never pass reversed limits to clamp.
            if(r.lo>r.hi)r=grand::rangeOf(idx);
        }
        v.values[idx]=std::clamp(std::round(10*value)*.1f,r.lo,r.hi);
    }
    void move(float x,float y){
        if(grab<0)return;
        auto r=grand::rangeOf(grab);
        float t=page<6?1-(y-top)/high:(x-controlsX-cellW*(focus%3))/bar;
        change(staged,grab,r.lo+std::clamp(t,0.f,1.f)*(r.hi-r.lo));
    }
    void remember(const Voice& v){before=v;undoPage=page;}
    void down(float x,float y,Voice& v){
        if(x<207){
            if(y<46){open=false;return;}
            int next=int((y-48)/38);
            if(y>=48&&next>=0&&next<8){page=next;focus=3;}
            return;
        }
        int base=first(page);
        if(y>=12&&y<48&&x>=770&&x<874&&undoPage==page){
            for(int j=base;j<base+length(page);++j)std::swap(v.values[j],before.values[j]);
            return;
        }
        if(y>=12&&y<48&&x>=883&&x<982){
            remember(v);
            for(int j=base;j<base+length(page);++j)v.values[j]=grand::rangeOf(j).neutral;
            return;
        }
        if(y>=311&&y<350&&x>=228&&x<980){
            int k=int((x-228)/188);remember(v);
            for(int j=0;j<length(page);j++)v.values[base+j]=profile(page,k,j);
            return;
        }
        if(page<6){
            if(y>=236&&y<276&&x>=810&&x<972){
                remember(v);change(v,base+focus,v.values[base+focus]+(x<891?-1:1)*(page==3?.1f:1.f));return;
            }
            if(x<left-15||x>left+wide+15||y<top-14||y>top+high+33)return;
            focus=nearby(x);
            if(y>top+high+12)return;
        }else{
            int i=cell(x,y);if(i<0)return;
            focus=i;
            if(std::fmod(y-controlsY,cellH)<32){
                remember(v);v.values[base+i]=100;return;
            }
        }
        grab=base+focus;remember(v);staged=v;
        if(page>=6||std::abs(y-(top+high*(1-unit(grab,v.values[grab]))))>8)move(x,y);
    }
    void up(Voice& v){
        if(grab>=0){v.values[grab]=staged.values[grab];grab=-1;}
    }
    void wheel(float x,float y,int amount,Voice& v){
        if(grab>=0||x<215||y<78||y>304)return;
        int k=page<6?(x<788?nearby(x):focus):cell(x,y);
        if(k<0)return;
        remember(v);focus=k;int i=first(page)+k;
        change(v,i,v.values[i]+amount*(page==3?.1f:1.f));
    }
    template<class Surface>
    void draw(Surface& c,const Voice& current,bool en,int lastKey,int lastVelocity,int pedal,std::uint64_t measurement=0)const{
        auto tr=[&](const wchar_t* ru,const wchar_t* eng){return en?eng:ru;};
        constexpr unsigned bg=0xff1d201e,rail=0xff151815,field=0xff111410,sand=0xffe6be7c,
            cream=0xffede9dc,dim=0xffaeb2aa,rule=0xff393e39,mint=0xff96c9a8;
        auto& v=grab>=0?staged:current;
        auto text=[&](Str s,float x,float y,float w,float h,float sz,unsigned col,int a=0,int style=0){
            c.text(s,x,y,w,h,sz,col,a,style);
        };
        auto chip=[&](Str s,float x,float y,float w,float h,bool active=false,bool off=false){
            c.box(x,y,w,h,active?0xff443a29:0xff2a2e2a,5);
            text(s,x,y,w,h,14,off?0xff797f77:active?sand:cream,1,1);
        };
        c.box(0,0,1000,366,bg);
        c.box(0,0,207,366,rail);
        c.line(207,0,207,366,rule);
        text(tr(L"‹   К роялю",L"‹   Back to piano"),20,5,170,36,16,sand,0,1);
        for(int i=0;i<8;i++){
            float y=48+i*38;
            if(page==i){c.box(0,y,206,36,0xff30312a);c.box(0,y,3,36,sand);}
            text(L"0"+std::to_wstring(i+1),17,y,23,36,11,i==page?sand:0xff858981);
            text(label(i,-1,en),44,y,162,36,14,i==page?cream:dim,0,i==page);
            if(i==1||i==5)c.line(15,y+37,188,y+37,rule);
        }
        static const wchar_t* hints[][2]={
            {L"Скорость MIDI до расчёта движения молоточка",L"MIDI velocity before the hammer speed calculation"},
            {L"Ход педали CC64 и высота подъёма демпферов",L"CC64 travel and damper lift"},
            {L"Сила сопротивления войлока по клавиатуре",L"Felt resistance across the keyboard"},
            {L"Поправка в центах к строю каждой группы струн",L"Pitch offset in cents on top of the current stretch"},
            {L"Время свободного затухания по регистрам",L"Free string decay time across the keyboard"},
            {L"Разница строя струн одной ноты",L"Tuning separation between strings of the same note"},
            {L"Тяните шкалу. Нажмите на название, чтобы вернуть 100 %.",L"Drag a scale. Click its name to restore 100%."},
            {L"Тяните шкалу. Нажмите на название, чтобы вернуть 100 %.",L"Drag a scale. Click its name to restore 100%."}
        };
        text(label(page,-1,en),229,4,533,42,26,cream,0,3);
        if(page==6&&(measurement>>16)){
            const int key=int(measurement&127);
            static const wchar_t* notes[]={L"C",L"C♯",L"D",L"D♯",L"E",L"F",L"F♯",L"G",L"G♯",L"A",L"A♯",L"B"};
            wchar_t data[160];
            std::swprintf(data,160,en?L"%ls%d    /    MIDI %d       Peak  %.2f N       Contact  %.2f ms       Compression  %.3f mm":
                L"%ls%d    /    MIDI %d       Пик  %.2f Н       Контакт  %.2f мс       Сжатие  %.3f мм",
                notes[key%12],key/12-1,int((measurement>>8)&127),((measurement>>16)&65535)*.01,
                ((measurement>>32)&65535)*.001,(measurement>>48)*.001);
            text(data,230,46,749,25,14,mint);
        }else text(hints[page][en],230,46,744,25,14,dim);
        chip(tr(L"Отменить",L"Undo"),770,12,104,34,false,undoPage!=page);
        chip(tr(L"Сброс",L"Reset"),883,12,99,34);
        int base=first(page);
        if(page<6){
            auto curve=grand::Curve(page);auto r=grand::rangeOf(base);
            c.box(229,81,556,217,field,7);
            for(int j=0;j<=4;j++){
                float y=top+high*(1-j/4.f);
                c.line(left,y,left+wide,y,rule);
                if(j%2==0)text(valueLabel(r.lo+.25*j*(r.hi-r.lo)),230,y-10,32,20,11,dim,2);
            }
            for(int j=0;j<7;j++){
                float x=xAt(page,grand::nodeX(page,j));
                c.line(x,top,x,top+high,rule);
                text(abscissa(page,j),x-20,top+high+5,40,22,12,focus==j?sand:dim,1,focus==j);
            }
            auto yAt=[&](double value){return top+high*(1-unit(base,float(value)));};
            int lo=page<2?(page==0?1:0):21,hi=page<2?127:108;
            auto fx=[&](float x){return yAt(v.value(curve,lo+(hi-lo)*(x-left)/wide));};
            for(int j=0;j<48;++j){
                float x=left+j*wide/48.f;
                float y=page<2?top+high*(1-j/48.f):yAt(r.neutral);
                c.line(x,y,x+5,y-(page<2?high*5/wide:0),0xff818575,1);
            }
            float prev=fx(left);
            for(int j=1;j<=160;++j){
                float x=left+j*wide/160.f,y=fx(x);
                c.line(x-wide/160,prev,x,y,sand,2.4f);prev=y;
            }
            int marker=page==0?lastVelocity:page==1?pedal:lastKey;
            if(marker>0){
                float x=xAt(page,std::clamp(marker,lo,hi)),y=fx(x);
                c.line(x,top,x,top+high,mint,1.3f);
                c.box(x-5,y-5,10,10,mint,5);
            }
            for(int j=0;j<7;j++){
                float x=xAt(page,grand::nodeX(page,j)),y=yAt(v.values[base+j]);
                if(j==focus)c.box(x-10,y-10,20,20,0xff765f3e,10);
                c.box(x-6,y-6,12,12,j==focus?sand:cream,6);
                c.box(x-3,y-3,6,6,field,3);
            }
            const auto val=v.values[base+focus];
            Str suffix=page<2?L"":page==3?L" ct":L" %";
            Str fieldName=page==0?L"MIDI  ":page==1?L"CC64  ":tr(L"Клавиша  ",L"Key  ");
            text(fieldName+abscissa(page,focus),793,86,186,32,15,dim,1,1);
            text((page==3&&val>0?L"+":L"")+valueLabel(val)+suffix,789,112,193,63,38,sand,1,3);
            Str live=marker>0?valueLabel(marker)+L"   →   "+valueLabel(v.value(curve,marker))+suffix:
                tr(L"Тяните точки",L"Drag the nodes");
            text(live,790,181,194,35,14,marker>0?mint:dim,1);
            chip(L"−",810,236,74,38);
            chip(L"+",895,236,74,38);
        }else{
            static const wchar_t* captions[][2]={
                {L"Мягкость войлока",L"Felt softness"},{L"Масса молоточка",L"Hammer mass"},
                {L"Время релаксации",L"Felt relaxation"},{L"Радиус головки",L"Crown radius"},
                {L"Точка удара",L"Strike position"},{L"Гибкость стержня",L"Shank flexibility"},
                {L"Связь дуплекса",L"Duplex coupling"},{L"Длина дуплекса",L"Duplex length"},
                {L"Потери при изгибе",L"Wire bending loss"},{L"Трение демпфера",L"Damper drag"},
                {L"Возврат демпфера",L"Damper return"},{L"Перекос головки",L"Face misalignment"}
            };
            for(int j=0;j<6;++j){
                float x=controlsX+j%3*cellW,y=controlsY+j/3*cellH;
                int id=base+j;auto r=grand::rangeOf(id);
                float mid=unit(id,100)*bar,u=unit(id,v.values[id])*bar;
                text(captions[id-grand::Cushion][en],x,y,162,28,14,cream,0,1);
                text(valueLabel(v.values[id])+L"%",x+151,y,66,28,14,sand,2,1);
                for(int l=0;l<=20;l++){
                    float a=x+bar*l/20;
                    c.line(a,y+43,a,y+(l%5?47:50),0xff575e55,1);
                }
                c.box(x,y+54,bar,4,0xff454b44,2);
                c.box(x+std::min(mid,u),y+54,std::abs(mid-u),4,sand,2);
                c.line(x+mid,y+48,x+mid,y+64,mint,1.5);
                c.box(x+u-5,y+47,10,18,grab==id?cream:sand,3);
                text(valueLabel(r.lo),x,y+65,44,21,11,dim);
                text(valueLabel(r.hi),x+bar-44,y+65,44,21,11,dim,2);
                text(L"100",x+mid-20,y+65,40,21,11,mint,1);
            }
        }
        for(int k=0;k<4;k++){
            bool active=true;
            for(int j=0;j<length(page);++j)if(std::abs(v.values[base+j]-profile(page,k,j))>.05)active=false;
            chip(label(page,k,en),228+k*188,312,181,37,active);
        }
    }
};
}
