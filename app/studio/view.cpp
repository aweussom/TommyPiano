#include "window.hpp"

namespace studio {
namespace {
constexpr int naturals[12]={0,-1,1,-1,2,3,-1,4,-1,5,-1,6};
bool dark(int k){return naturals[k%12]<0;}
int whitesBefore(int k){return 7*(k/12)+naturals[k%12];}
float keyX(int k,int low){
    const float w=1400.f/(whitesBefore(108)-whitesBefore(low)+1);
    return 20+w*(whitesBefore(dark(k)?k-1:k)-whitesBefore(low)+(dark(k)?1.f:.5f));
}
void divider(Canvas& c,float x,float y,float end){c.line(x,y,end,y,edge);}
void dial(Canvas& c,float x,float y,float ratio,Str number,Str label,bool active){
    float angle=(135+270*ratio)*pi/180.f;
    c.circ(x,y+5,45,0x56100e0d);
    c.circ(x,y+3,44,0xff121311);
    c.circ(x,y,43,0xff111211);
    c.ring(x,y,42,0xff545853,1.3,20,146);
    c.circ(x,y-1,38,0xff252725);
    c.ring(x,y-1,37.5f,0xff686b63,1.3f,160,169);
    gp::GraphicsPath path;path.AddEllipse(x-36,y-37,72.f,72.f);
    gp::LinearGradientBrush fill(Pt(x,y-37),Pt(x,y+35),0xff474945,0xff272926);
    c.g.FillPath(&fill,&path);c.ring(x,y-1,34,0x35202421,.7f);
    c.ring(x,y,49,0xff494c46,2.1f,135,270);
    const auto ink=active?0xffffdb97:gold;
    if(ratio>0)c.ring(x,y,49,ink,2.4f,135,270*ratio);
    for(int i=0;i<=24;++i){
        float t=(135+270*i/24.f)*pi/180;
        float r=i%6==0?58:55;
        c.line(x+52*std::cos(t),y+52*std::sin(t),x+r*std::cos(t),y+r*std::sin(t),
            i<=ratio*24?0xffae976d:0xff666963,i%6?1.f:1.6f);
    }
    c.line(x+25*std::cos(angle),y-1+25*std::sin(angle),x+35*std::cos(angle),
           y-1+35*std::sin(angle),ink,2.7f);
    c.text(number,x-34,y-15,68,28,number.size()>=6?14:16,active?ink:paper,1,1);
    c.text(label,x-92,y+50,184,30,16,active?gold:0xffd0d0c7,1);
}
}
const KnobInfo& knob(int i){
    static const KnobInfo controls[]={
        {{L"Жёсткость",L"Hammer hardness"},L"",.5,2,.01,2},{{L"Туше",L"Touch"},L"",1,3,.01,2},{{L"Связь с декой",L"Bridge coupling"},L"",0,1.5,.01,2},
        {{L"Затухание",L"Decay"},L"",.5,2,.01,2},{{L"Унисон",L"Unison"},L"",0,2,.01,2},{{L"Шум механики",L"Action noise"},L"",0,2,.01,2},
        {{L"Дальняя пара",L"Distant pair"},L"%",0,1,.01,2},{{L"Под декой",L"Underboard mic"},L"", -1,1,.01,2},{{L"Отражения",L"Reflections"},L"%",0,1,.01,2},
        {{L"Время зала",L"Reverb time"},L"",.4,3,.01,2},{{L"Верх",L"Treble"},L"",.35,1.5,.01,2},{{L"Демпферы",L"Dampers"},L"",0,.2,.001,3},
        {{L"Строй A4, Гц",L"A4 pitch, Hz"},L"",415,466,.1,1},{{L"Растяжка",L"Stretch tuning"},L"",0,1.5,.01,2},{{L"Сила нажатия",L"Key velocity"},L"",1,127,1,0},
        {{L"Сдвиг клавиш",L"Transpose"},L"", -12,12,1,0},{{L"Темп MIDI",L"MIDI tempo"},L"%",.5,2,.01,2},{{L"Диапазон",L"Key range"},L"",0,1,1,0}
    };
    return controls[i];
}
Str Studio::noteCount()const{
    const auto n=music->roll.size();
    if(english)return std::to_wstring(n)+(n==1?L" note":L" notes");
    const auto last=n%10;
    const bool teens=n%100>=11&&n%100<=14;
    return std::to_wstring(n)+(teens?L" нот":last==1?L" нота":last>=2&&last<=4?L" ноты":L" нот");
}

void Studio::draw(Canvas& c){
    hits.clear();
    auto btn=[&](int id,float x,float y,float w,float h,Str text,bool active=false,int glyph=0){
        hit(id,{x,y,w,h});
        c.round(x,y,w,h,7,active?gold:(hot==id?0xff3d413b:0xff252825),active?gold:edge);
        Col fg=active?black:paper;
        if(glyph)icon(c,glyph,x+23,y+h/2,fg);
        c.text(text,x+(glyph?31:0),y,w-(glyph?37:0),h,15,fg,1,1);
    };
    auto button=[&](int id,float x,float y,bool on=false,int glyph=0){
        hit(id,{x-19,y-19,38,38});
        if(on||hot==id)c.round(x-18,y-18,36,36,7,on?0x32e5ba76:0xff30342f);
        icon(c,glyph?glyph:id,x,y,on?gold:(hot==id?paper:muted));
    };
    c.g.Clear(gp::Color(black));
    c.box(0,0,W,H,0xff151715);
    logo(c,29,21,1);
    c.text(L"Resonant",76,10,178,51,31,paper,0,2,L"Georgia");
    c.tag(L"G R A N D",230,21,108,32,gold,0,15);
    for(auto [id,x]:{std::pair{Perform,533.f},std::pair{Roll,698.f}}){
        bool on=(id==Roll)==roll;
        hit(id,{x,0,146,74});
        c.text(id==Roll?tr(L"Пианоролл",L"Piano roll"):tr(L"Инструмент",L"Instrument"),x,0,146,73,17,on||hot==id?paper:quiet,1,on?1:0);
        if(on)c.box(x+12,71,122,3,gold);
    }
    c.round(879,19,94,36,7,0xff1d201d,edge);
    for(auto [id,x]:{std::pair{Russian,882.f},std::pair{English,926.f}}){
        bool on=(id==English)==english;
        hit(id,{x,19,44,36});
        if(on||hot==id)c.round(x,22,44,30,5,on?0xff40382b:0xff2b302b);
        c.tag(id==Russian?L"RU":L"EN",x,21,44,32,on?gold:hot==id?paper:muted,1,16);
    }
    button(Info,1005,37);
    btn(Devices,1042,16,172,42,tr(L"MIDI и аудио",L"MIDI & Audio"),false,Devices);
    btn(Bounce,1226,16,186,42,writer.busy?(writer.paused?Str(tr(L"Пауза  ",L"Paused  ")):Str(tr(L"Рендер ",L"Rendering ")))+fixed(100*writer.progress.load())+L"%":tr(L"Экспорт WAV",L"Export WAV"),true,Bounce);
    c.box(0,74,W,72,0xff212421);
    divider(c,0,74,W);
    const bool playing=live.playing;
    c.round(26,89,44,42,8,hot==Play?0xffffd89a:gold);
    icon(c,playing?-Play:Play,48,110,black);hit(Play,{26,88,44,44});
    button(Stop,98,110);button(Repeat,143,110,live.loop);
    hit(Rec,{169,89,44,42});c.circ(191,110,7,recording||hot==Rec?0xffff8c6b:red);
    if(recording)c.ring(191,110,12+2*std::sin(now()*7),red,1.6f);
    else if(hot==Rec)c.ring(191,110,12,red,1.6f);
    c.line(224,94,224,126,0xff40443c);
    button(MidiOpen,256,110);
    hit(MidiOpen,{278,81,210,56});
    c.text(recording?tr(L"Запись",L"Recording"):trackTitle(music),281,86,215,26,16,recording?red:paper,0,1);
    c.tag(recording?stamp(std::chrono::duration<double>(Clock::now()-recordStart).count()):L"MIDI   /   "+noteCount(),281,111,203,22,muted);
    button(MidiSave,519,110);
    const float at=float(drag==Seek&&!marking?preview:live.position.load());
    const double duration=music->song.end/double(timeline)/live.tempo;
    c.tag(stamp(at*duration),560,91,67,38,paper,1,15);
    hit(Seek,{636,83,516,54});
    c.round(636,107,516,5,2.5,0xff484c46);
    c.round(636,107,516*at,5,2.5,gold);
    const float a=636+516*float(marking?std::min(dragStart,preview):loopFrom);
    const float b=636+516*float(marking?std::max(dragStart,preview):loopTo);
    if(marking||loopFrom>0||loopTo<1){
        const auto ink=marking||live.loop?green:quiet;
        c.box(a,97,b-a,25,alpha(ink,38));
        for(auto z:{a,b})c.box(z-1,97,2,25,ink);
    }
    c.circ(636+516*at,109.5,hot==Seek||drag==Seek?7:5,gold);
    c.tag(stamp(duration),1160,91,67,38,muted,1,15);
    btn(Tempo,1244,93,76,34,fixed(live.tempo,2)+L"×");
    c.line(1336,94,1336,126,0xff40443c);
    hit(Panic,{1348,90,68,40});c.tag(L"PANIC",1348,91,68,38,hot==Panic?red:muted,1,15);
    if(roll)waterfall(c);else if(workshop.open)workshopView(c);else hardware(c);
    // Pedals, keyboard mapping and output section.
    c.box(0,568,W,72,0xff1a1c1a);divider(c,0,568,W);
    c.tag(tr(L"ОКТАВА",L"OCTAVE"),27,580,80,47,muted);
    button(OctDown,115,604);
    c.text(L"C"+std::to_wstring(octave/12-1),137,582,47,44,18,paper,1,1);
    button(OctUp,203,604);
    c.line(237,585,237,623,edge);
    for(int i=0;i<3;++i){
        int id[]={Soft,Sost,Damper},ctr[]={67,66,64};
        Str titles[]={L"Una corda",L"Sostenuto",L"Sustain"};
        float x=262+i*149.f;
        bool on=pedals[i]||live.cc[ctr[i]]>=64;
        hit(id[i],{x,586,137,36});
        c.round(x,586,137,36,6,on?0xff41372b:hot==id[i]?0xff343831:0xff262925,on?0xff917648:edge);
        c.circ(x+17,604,3.2f,on?gold:0xff6a7067);
        c.text(titles[i],x+22,586,110,36,15,on?gold:paper,1);
    }
    c.tag(tr(L"ПРОБЕЛ",L"SPACE"),707,584,61,40,quiet);
    c.text(tr(L"Громкость",L"Volume"),832,580,112,48,16,muted,2);
    const float volume=float(live.volume);
    hit(Volume,{966,583,178,42});
    c.round(966,602,178,4,2,0xff3f423e);c.round(966,602,178*volume,4,2,gold);
    c.circ(966+178*volume,604,6,paper);
    c.tag(fixed(volume*100)+L"%",1152,580,57,48,paper,1,15);
    for(int j=0;j<2;++j){
        c.tag(j?L"R":L"L",1224,589+j*14,16,15,muted,0,11);
        float val=std::clamp(1+20*std::log10(std::max(.0001f,j?displayR:displayL))/48.f,0.f,1.f);
        for(int i=0;i<25;++i)c.box(1243+i*6.8f,594+j*14,4.7f,6,
            val*25>i?(i>22?red:i>18?gold:green):0xff3c413b);
    }
    keybed(c);
    c.box(0,859,W,45,0xff131513);
    const bool ok=live.deviceState==1;
    c.circ(31,881,4,ok?green:live.deviceState==0?gold:red);
    c.tag(live.failed?tr(L"ОШИБКА DSP",L"DSP ERROR"):ok?L"LIVE "+fixed(modes[mode].rate/1000.,mode==2?1:0)+L" kHz":live.deviceState<0?tr(L"НЕТ АУДИО",L"NO AUDIO"):tr(L"ИНИЦИАЛИЗАЦИЯ",L"STARTING"),45,861,141,39,ok?green:muted);
    c.tag(L"DSP "+fixed(100*live.load.load())+L" %",195,861,102,39,live.load>.95?red:muted);
    c.tag(std::to_wstring(buffer)+L" FR",309,861,89,39,muted);
    Str hint=tr(L"Z / X   октава      •      Shift   форте      •      Пробел   педаль",L"Z / X   Octave      •      Shift   Accent      •      Space   Sustain");
    if(hot==SlotA||hot==SlotB)hint=tr(L"Tab   ·   Сравнить два тембра с независимыми настройками",L"Tab   ·   Compare two independent piano setups");
    if(hot==CopySlot)hint=slotB?tr(L"Заменить настройки A копией B",L"Copy B to A, replacing the current settings in A"):tr(L"Заменить настройки B копией A",L"Copy A to B, replacing the current settings in B");
    if(hot==Seek||hot==Repeat)hint=tr(L"Shift + протяжка по шкале   ·   Повтор фрагмента       Shift + щелчок   ·   Сброс",L"Shift + drag on the timeline   ·   Loop selection       Shift + click   ·   Clear");
    if(hot==English)hint=L"English";
    if(hot==Russian)hint=L"Русский";
    if(hot==Info)hint=tr(L"Справка и сведения о программе",L"Controls and app information");
    if(hot==Rec)hint=tr(L"Начать или завершить запись MIDI",L"Start or stop MIDI recording");
    if(hot==MidiSave)hint=tr(L"Сохранить текущую партию как MIDI",L"Save the current performance as MIDI");
    if(hot==MidiOpen)hint=tr(L"Открыть MIDI   /   Можно перетащить файл в окно",L"Open a MIDI file or drop it onto the window");
    if(hot>=Knob&&hot<Knob+18)hint=tr(L"Тяните вверх / вниз   ·   Shift — точнее   ·   Двойной щелчок — сброс",L"Drag vertically to adjust   ·   Hold Shift for fine control   ·   Double-click to reset");
    if(hot==Panic)hint=tr(L"Остановить все голоса и MIDI OUT   /   Esc",L"Stop all voices and MIDI output   /   Esc");
    if(writer.busy)hint=(writer.paused?Str(tr(L"Рендер приостановлен   ·   ",L"Export paused   ·   ")):Str(tr(L"Рендер WAV   ·   ",L"Exporting WAV   ·   ")))+fixed(writer.progress*100,1)+L"%";
    if(midiOut>=0&&live.midiFault)hint=tr(L"Ошибка MIDI OUT. Проверьте подключение",L"MIDI output error. Check the connection.");
    if(noticeEnd>now())hint=notice;
    c.text(hint,380,860,727,41,14,noticeEnd>now()?gold:muted,1);
    c.tag((midiIn>=0?L"IN ●    ":L"IN —    ")+Str(midiOut>=0?L"OUT ●    ":L"OUT —    ")+
          std::to_wstring(settings.extendedBass?92:88)+tr(L" КЛАВИШ",L" KEYS"),1100,861,310,39,muted,2);
    if(dialog)overlay(c);
}

void Studio::workshopView(Canvas& c){
    struct Surface {
        Canvas& c;
        void box(float x,float y,float w,float h,Col color,float r=0){
            if(r)c.round(x*workshopX,146+y*workshopY,w*workshopX,h*workshopY,r*workshopY,color);
            else c.box(x*workshopX,146+y*workshopY,w*workshopX,h*workshopY,color);
        }
        void line(float x,float y,float xx,float yy,Col color,float w=1){
            c.line(x*workshopX,146+y*workshopY,xx*workshopX,146+yy*workshopY,color,w*workshopY);
        }
        void text(const Str& s,float x,float y,float w,float h,float z,Col color,int align,int style){
            c.text(s,x*workshopX,146+y*workshopY,w*workshopX,h*workshopY,z*1.24f,color,
                   align,style==3?0:style,style==3?L"Georgia":L"Segoe UI");
        }
    } surface{c};
    int note=0,vel=0;
    for(int k=17;k<=108;k++)if(int v=live.keys[k];v>vel){vel=v;note=k;}
    workshop.draw(surface,settings.voicing,english,note,vel,live.cc[64],live.meter.reading.load());
    hit(WorkArea,{0,146,W,422});
}
void Studio::hardware(Canvas& c){
    if(!artwork)artwork=plate();
    c.g.DrawImage(artwork.get(),Rect(0,146,824,422));
    // Follow the visible courses. The cast frame occludes the moving wires.
    if(std::any_of(glow+17,glow+109,[](float a){return a>.03f;})){
        const auto saved=c.g.Save();
        c.g.TranslateTransform(0,146);
        gp::GraphicsPath mask;
        mask.AddBezier(651.f,0.f,598.f,110.f,570.f,270.f,332.f,405.f);
        mask.AddLine(332.f,405.f,286.f,366.f);
        mask.AddLine(286.f,366.f,354.f,0.f);mask.CloseFigure();
        mask.StartFigure();
        mask.AddBezier(729.f,0.f,646.f,156.f,657.f,265.f,470.f,412.f);
        mask.AddLine(470.f,412.f,824.f,412.f);mask.AddLine(824.f,412.f,824.f,0.f);mask.CloseFigure();
        c.g.SetClip(&mask,gp::CombineModeIntersect);
        const float phase=float(now()*18);
        for(int k=17;k<=108;++k)if(glow[k]>.03f){
            const float v=glow[k],offset=std::sin(phase+k)*v*1.25f;
            float a,b,y,z;
            if(k<59){
                int n=(k-17)*33/41,i=n<6?n:6+(n-6)/2,j=n<6?0:(n-6)%2;
                a=407+i*14.1f+j*4.8f;b=100+i*18.6f+j*5.2f;y=-12;z=448;
            }else{
                int n=k-59,i=14+n/3,j=n%3;
                a=409+i*12.3f+j*2.7f;b=409+i*12.3f+97+j*3.f;y=44+(a-410)*.188f;z=450;
            }
            gp::Pen wire(alpha(0xffffd597,int(146*v)),1.15f);
            c.g.DrawBezier(&wire,Pt(a,y),Pt(.66f*a+.34f*b+offset,y*.66f+.34f*z),
                           Pt(.34f*a+.66f*b+offset,y*.34f+.66f*z),Pt(b,z));
        }
        c.g.Restore(saved);
    }
    c.tag(L"Nº "+(selected<9?Str(L"0"):Str())+std::to_wstring(selected+1)+L"   /   "+library()[selected].group,46,192,365,31,gold,0,15);
    Str title=presetName();
    c.text(title,40,226,563,103,title.size()>10?62:78,paper,0,0,L"Georgia");
    c.text(custom.empty()?tr(library()[selected].detail):tr(L"Пользовательская настройка",L"Custom preset"),47,339,476,34,19,0xffd0cabc);
    if(modified)c.tag(tr(L"ИЗМЕНЁН",L"EDITED"),257,192,165,31,muted,0,13);
    for(auto [id,x]:{std::pair{Previous,47.f},std::pair{Next,102.f}}){
        hit(id,{x,403,46,44});c.round(x,403,46,44,7,hot==id?0xff474538:0xbe252825,0xff5b5c51);
        icon(c,id,x+23,425,paper);
    }
    hit(OpenWorkshop,{365,403,175,44});
    c.round(365,403,175,44,7,hot==OpenWorkshop?0xff594b35:0xef2e2c23,0xff867453);
    c.text(tr(L"Мастерская",L"Workshop"),365,403,175,44,16,gold,1,1);
    hit(Browse,{159,403,192,44});
    c.round(159,403,192,44,7,hot==Browse?0xff454336:0xe32b2e29,0xff656557);
    icon(c,Browse,184,425,gold);c.text(tr(L"Все пресеты",L"All presets"),200,404,138,42,16,paper,1,1);
    c.round(638,177,154,41,7,0xf2171917,0xff5d594d);
    for(auto [id,x]:{std::pair{SlotA,641.f},std::pair{SlotB,683.f},std::pair{CopySlot,725.f}}){
        bool on=id==(slotB?SlotB:SlotA);
        float w=id==CopySlot?64.f:41.f;
        hit(id,{x,180,w,35});
        if(on||hot==id)c.round(x,180,w,35,5,on?gold:0xff363833);
        c.text(id==SlotA?L"A":id==SlotB?L"B":slotB?L"B → A":L"A → B",
               x,180,w,35,id==CopySlot?13:15,on?black:id==CopySlot?muted:paper,1,1);
    }
    static const wchar_t* tones[]={L"C",L"C#",L"D",L"D#",L"E",L"F",L"F#",L"G",L"G#",L"A",L"A#",L"B"};
    Str chord;
    for(int k=17;k<=108;++k)if(live.keys[k]){
        if(!chord.empty())chord+=L"   ";
        chord+=tones[k%12];chord+=std::to_wstring(k/12-1);
    }
    c.tag(L"A4   "+fixed(settings.tuning,1)+L" Hz",47,508,140,32,muted,0,15);
    c.line(185,516,185,532,0xff565850);
    c.tag(chord.empty()?Str(settings.extendedBass?L"F0":L"A0")+L"   —   C8":chord,
          208,508,572,32,chord.empty()?muted:gold,0,15);
    c.box(824,146,616,422,panel);c.line(824,146,824,568,0xff53544b);
    const Str tabs[]={tr(L"Механика",L"Action"),tr(L"Акустика",L"Acoustics"),tr(L"Настройка",L"Setup")};
    for(int i=0;i<3;++i){
        float x=847+i*164;
        hit(Felt+i,{x,157,154,52});bool on=section==i;
        c.text(tabs[i],x,156,154,51,16,on?gold:hot==Felt+i?paper:muted,1,on);
        if(on)c.box(x+9,206,136,2,gold);
    }
    hit(Reset,{1378,164,42,36});icon(c,Reset,1398,182,hot==Reset?gold:muted);
    divider(c,844,209,1416);
    for(int j=0;j<6;++j){
        const int i=section*6+j,id=Knob+i;
        const auto& d=knob(i);double value=get(id);
        Str n=fixed(value,d.places)+d.unit;
        if(d.unit==L"%")n=fixed(value*100)+L"%";
        if(i==9)n+=tr(L" с",L" s");
        if(i==11)n=fixed(value*1000)+tr(L" мс",L" ms");
        if(i==17)n=value>.5?L"92":L"88";
        float x=936+j%3*195.f,y=293+j/3*167.f;
        hit(id,{x-76,y-66,152,145});
        dial(c,x,y,float((value-d.lo)/(d.hi-d.lo)),n,tr(d.label),hot==id||drag==id);
    }
}

void Studio::waterfall(Canvas& c){
    int low=settings.extendedBass?17:21;
    const float w=1400.f/(whitesBefore(108)-whitesBefore(low)+1);
    c.grad(0,146,W,422,0xff121716,0xff252d29);
    for(int k=low;k<=108;++k)if(!dark(k)){
        float x=keyX(k,low)-w/2;
        c.line(x,146,x,568,k%12==0?0xff3f453b:0xff282e2a,1);
        if(k%12==0)c.tag(L"C"+std::to_wstring(k/12-1),x+5,158,w+8,18,quiet,0,12);
    }
    const double current=live.position*music->song.end;
    float speed=float(live.tempo);
    for(int i=0;i<5;++i){
        float y=568-i*96.f+float(std::fmod(current/timeline,1.))*96.f;
        if(y<568)c.line(20,y,1420,y,0x33b8ae8a);
    }
    auto state=c.g.Save();c.g.SetClip(Rect(0,146,W,422));
    for(auto& n:music->roll){
        if(n.on>current+5*speed*timeline)break;
        if(n.off<=current||n.pitch<low||n.pitch>108)continue;
        float x=keyX(n.pitch,low),width=dark(n.pitch)?.57f*w:.91f*w;
        float from=std::max(140.f,568+float(current-n.off)/timeline*96/speed);
        float to=std::min(568.f,568+float(current-n.on)/timeline*96/speed);
        if(to<147)continue;
        Col color=dark(n.pitch)?0xffc99156:0xffa4cbb7;
        c.round(x-width/2,from,width,std::max(to-from-1.6f,3.f),3,
                alpha(color,88+n.velocity),alpha(color,218));
        if(to>=568)c.box(x-width/2,564,width,4,paper);
    }
    for(auto& t:trails){
        if(t.key<low||t.key>108)continue;
        float x=keyX(t.key,low),v=dark(t.key)?.57f*w:.91f*w;
        float top=568-float(now()-t.start)*166;
        float y=t.end?568-float(now()-t.end)*166:568;
        if(y>145)c.round(x-v/2,std::max(144.f,top),v,std::max(5.f,y-std::max(144.f,top)),3,
                            alpha(gold,130+t.velocity/2),gold);
    }
    c.g.Restore(state);
    c.grad(0,146,W,56,0x75121716,0x00121716);
    c.box(20,565,1400,3,gold);
}
int Studio::noteAt(float x,float y)const{
    const int low=settings.extendedBass?17:21;
    const float w=1400.f/(whitesBefore(108)-whitesBefore(low)+1);
    if(y<653||y>848||x<20||x>=1420)return -1;
    if(y<772)for(int k=low;k<=108;++k)if(dark(k)&&std::abs(x-keyX(k,low))<.32f*w)return k;
    for(int k=low;k<=108;++k)if(!dark(k)&&std::abs(x-keyX(k,low))<=.501f*w)return k;
    return -1;
}
void Studio::keybed(Canvas& c){
    const int low=settings.extendedBass?17:21;
    const float w=1400.f/(whitesBefore(108)-whitesBefore(low)+1);
    c.box(0,640,W,219,0xff0d0e0e);c.grad(18,647,1404,8,0xff391313,0xff963628);
    hit(Keys,{20,653,1400,195});
    auto shortcut=[&](int k,float y,Col ink){
        const Str map=L"AWSEDFTGYHUJKOLP";
        int pos=k-octave-transpose;
        if(pos>=0&&pos<int(map.size()))
            c.tag(map.substr(pos,1),keyX(k,low)-12,y,24,18,ink,1,13);
    };
    for(int k=low;k<=108;++k)if(!dark(k)){
        const float x=keyX(k,low),a=x-w*.5f+.7f,v=w-1.4f,p=glow[k];
        float dy=live.keys[k]?4:0;
        c.round(a,654,v,194,3,0xff9a9384);
        c.grad(a,654,v,187+dy,0xffc3bdaf,0xfff6f1e4);
        c.box(a,654,1,186+dy,0x90ffffff);
        c.grad(a,654,v,69,0x4c0c0b09,0x000c0b09);
        c.line(a,841+dy,a+v,841+dy,0xfffbf9f1);
        if(p>0||hoverKey==k){
            c.grad(a,655,v,186+dy,alpha(gold,int(95*p)),alpha(0xffe09339,hoverKey==k?180:int(222*p)));
            c.box(a,837+dy,v,4,alpha(0xffae6d2c,hoverKey==k?210:int(255*p)));
        }
        shortcut(k,791+dy,0xff585950);
        if(k%12==0)c.tag(L"C"+std::to_wstring(k/12-1),x-14,817+dy,28,18,0xff797568,1,12);
    }
    for(int k=low;k<=108;++k)if(dark(k)){
        float x=keyX(k,low),v=w*.64f,a=x-v*.5f,p=glow[k],dy=live.keys[k]?4:0;
        c.round(a+1,657,v+3,120,4,0x60090605);
        c.round(a-.5f,653,v+1,119+dy,3,0xff0b0c0b);
        c.grad(a+1,653,v-2,107+dy,0xff101312,0xff363a38);
        c.grad(a+1,761+dy,v-2,9,0xff161716,0xff080909);
        c.line(a+2,760+dy,a+v-2,760+dy,0xff656963,1.3);
        c.line(a+1,654,a+1,759+dy,0xff5d605a);
        if(p>0||hoverKey==k)c.grad(a+1,654,v-2,106+dy,0x10664b28,
                                            alpha(gold,hoverKey==k?188:int(207*p)));
        shortcut(k,733+dy,0xffc4c6bf);
    }
    c.grad(19,653,1402,19,0x53100f0d,0x00100f0d);
}
void Studio::overlay(Canvas& c){
    hits.clear();
    auto btn=[&](int id,Rect r,Str label,bool on=false){
        hit(id,r);
        c.round(r.X,r.Y,r.Width,r.Height,6,on?gold:hot==id?0xff3e433b:0xff2e322d,on?gold:0xff484e43);
        c.text(label,r.X+6,r.Y,r.Width-12,r.Height,16,on?black:paper,1,on);
    };
    c.box(0,0,W,H,0x9c080908);
    const bool browser=dialog==Browse;
    const float w=browser?1120.f:778.f,x=(W-w)*.5f,y=browser||dialog==Devices?94:122,h=H-2*y;
    c.round(x+4,y+12,w,h,16,0x5c030403);c.round(x,y,w,h,16,panel,0xff525750);
    c.text(browser?tr(L"Коллекция",L"Preset library"):dialog==Devices?tr(L"MIDI и аудио",L"MIDI & Audio"):dialog==Bounce?tr(L"Экспорт WAV",L"Export WAV"):tr(L"Управление",L"Controls & shortcuts"),
           x+34,y+19,w-160,54,32,paper,0,0,L"Georgia");
    hit(Close,{x+w-76,y+20,50,48});
    icon(c,Close,x+w-51,y+44,hot==Close?gold:muted);divider(c,x+30,y+88,x+w-30);
    auto select=[&](int id,Rect r,Str value){
        hit(id,r);
        c.round(r.X,r.Y,r.Width,r.Height,6,hot==id?0xff343b34:0xff282c28,0xff454c43);
        c.text(value,r.X+15,r.Y,r.Width-50,r.Height,16,paper);
        float a=r.X+r.Width-22,b=r.Y+r.Height/2;
        c.line(a-5,b-3,a,b+2,gold,1.5);c.line(a,b+2,a+5,b-3,gold,1.5);
    };
    if(browser){
        for(int i=0;i<18;++i){
            const auto& p=library()[i];
            float a=x+33+(i/6)*357,b=y+146+(i%6)*72;
            if(i%6==0)c.tag(p.group,a+4,b-42,310,38,gold,0,15);
            hit(Choice+i,{a,b,339,65});
            bool is=i==selected;
            c.round(a,b,339,65,6,is?0xff3e3629:hot==Choice+i?0xff343934:0xff262a26,is?0xff987741:0xff313630);
            c.tag((i<9?Str(L"0"):Str())+std::to_wstring(i+1),a+12,b,32,63,is?gold:quiet);
            c.text(p.name,a+48,b+3,267,30,20,is?gold:paper,0,1);
            c.text(tr(p.detail),a+48,b+31,282,27,13,muted);
        }
        btn(VoiceOpen,{x+34,y+h-81,216,46},tr(L"Загрузить свой пресет",L"Load preset"));
        btn(VoiceSave,{x+266,y+h-81,230,46},tr(L"Сохранить настройки",L"Save preset"));
        c.text(tr(L"Выберите тембр  ·  Слушать можно и с открытой коллекцией",L"Select a preset or play while browsing the library."),x+500,y+h-80,w-535,44,15,muted,2);
    }else if(dialog==Devices){
        auto label=[&](int i,Str s){c.text(s,x+38,y+108+61*i,208,46,16,muted);};
        label(0,tr(L"Аудиовыход",L"Audio output"));label(1,tr(L"MIDI-вход",L"MIDI input"));label(2,tr(L"MIDI-выход",L"MIDI output"));
        label(3,tr(L"Каналы MIDI",L"MIDI channels"));label(4,tr(L"Передавать вход",L"Input routing"));label(5,tr(L"Буфер",L"Buffer size"));label(6,tr(L"Качество Live",L"Live quality"));label(7,tr(L"Потоки CPU",L"CPU threads"));
        auto dev=[this](const std::vector<Str>& list,int index){return index+1<int(list.size())?list[index+1]:Str(tr(L"Недоступно",L"Unavailable"));};
        select(AudioSelect,{x+233,y+108,507,45},dev(audioDevices,audio));
        select(InputSelect,{x+233,y+169,507,45},dev(inputs,midiIn));
        select(OutputSelect,{x+233,y+230,507,45},dev(outputs,midiOut));
        select(InChan,{x+233,y+291,241,45},inChannel<0?tr(L"Вход · все",L"In · All"):tr(L"Вход · ",L"In · ")+std::to_wstring(inChannel+1));
        select(OutChan,{x+488,y+291,252,45},live.outChannel<0?tr(L"Выход · исходный",L"Out · Original"):tr(L"Выход · ",L"Out · ")+std::to_wstring(live.outChannel+1));
        btn(Forward,{x+233,y+352,241,45},live.thru?tr(L"MIDI Thru   Вкл",L"MIDI Thru   On"):tr(L"MIDI Thru   Выкл",L"MIDI Thru   Off"),live.thru);
        c.text(tr(L"Избегайте петель MIDI",L"Avoid MIDI feedback loops"),x+489,y+352,250,45,14,muted);
        select(Buffer,{x+233,y+413,507,45},std::to_wstring(buffer)+tr(L" кадров   ·   ",L" frames   ·   ")+fixed(buffer*4000./modes[mode].rate,1)+tr(L" мс в четырёх буферах",L" ms across four buffers"));
        select(Mode,{x+233,y+474,507,45},tr(modes[mode].name));
        select(Threads,{x+233,y+535,507,45},std::to_wstring(liveThreads)+L"   /   Live");
        btn(Refresh,{x+37,y+615,210,48},tr(L"Обновить список",L"Refresh devices"));
        c.text(tr(L"Пропусков буфера  ",L"Buffer underruns  ")+std::to_wstring(live.underruns),x+270,y+615,290,46,15,muted);
        btn(Close,{x+565,y+615,175,48},tr(L"Готово",L"Done"),true);
    }else if(dialog==Bounce){
        const bool busy=writer.busy;
        c.text(trackTitle(busy&&exportMusic?exportMusic:music),x+37,y+101,423,57,20,paper,0,1);
        c.tag((busy?jobVoice:presetName())+L"   /   PCM 24 BIT",x+469,y+103,263,51,gold,2,15);
        if(busy){
            const float progress=float(writer.progress);
            c.text(fixed(progress*100,1)+L"%",x+36,y+191,w-72,106,65,paper,1,0,L"Georgia");
            c.round(x+62,y+318,w-124,8,4,edge);
            c.round(x+62,y+318,(w-124)*progress,8,4,gold);
            c.text(tr(L"Прошло ",L"Elapsed ")+stamp(writer.elapsed)+(progress>.01f?tr(L"     /     Осталось около ",L"     /     Estimated time left ")+stamp(writer.elapsed*(1-progress)/progress):L""),
                   x+36,y+355,w-72,46,17,muted,1);
            c.text(writer.destination.filename().wstring(),x+36,y+420,w-72,46,16,paper,1);
            btn(HoldJob,{x+112,y+h-107,265,50},writer.paused?tr(L"Продолжить",L"Resume"):tr(L"Пауза",L"Pause"),writer.paused);
            btn(Cancel,{x+401,y+h-107,265,50},tr(L"Отменить рендер",L"Cancel export"));
        }else{
            for(int i=0;i<4;++i){
                Str titles[]={tr(L"Частота",L"Sample rate"),tr(L"Мод на плоскость",L"Modes per plane"),tr(L"Хвост",L"Tail length"),tr(L"Потоки CPU",L"CPU threads")};
                Str values[]={std::to_wstring(sampleRate)+tr(L" Гц",L" Hz"),std::to_wstring(partials),
                    fixed(tail,1)+tr(L" с",L" s"),std::to_wstring(renderThreads)};
                int ids[]={Rate,Quality,Tail,Threads};
                float row=y+164+i*63.f;
                c.text(titles[i],x+37,row,244,45,17,muted);
                select(ids[i],{x+287,row,452,45},values[i]);
            }
            btn(Normal,{x+37,y+422,227,45},normalize?tr(L"Пик   −1,5 дБFS",L"Peak   −1.5 dBFS"):tr(L"Уровень мастера",L"Master level"),normalize);
            c.text(normalize?tr(L"Единое усиление для всей пьесы",L"Apply one gain adjustment to the entire track"):tr(L"Громкость по регулятору выхода",L"Use the output volume setting"),x+284,y+422,449,45,16,muted);
            c.text(tr(L"Стерео  ·  Полная подставка  ·  HD  ·  Темп ",L"Stereo  ·  Full bridge  ·  HD  ·  Tempo ")+fixed(live.tempo,2)+L"×",x+37,y+485,696,39,16,paper);
            if(exportSeen==1)btn(OpenResult,{x+37,y+556,310,51},tr(L"Показать последний WAV",L"Show last WAV in folder"));
            btn(Render,{x+w-321,y+556,282,51},tr(L"Сохранить WAV…",L"Save WAV…"),true);
        }
    }else{
        const Str lines[][2]={{L"A W S E D F T G Y H U J K O L P",tr(L"Клавиши рояля",L"Play notes")},{L"Z  /  X",tr(L"Сдвиг на октаву",L"Shift down or up an octave")},
            {tr(L"Пробел  /  Shift",L"Space  /  Shift"),tr(L"Педаль  /  сильный удар",L"Sustain  /  Accent")},{L"Enter  /  Esc",tr(L"Играть или пауза  /  стоп всех нот",L"Play or pause  /  Stop all notes")},
            {L"Ctrl + O   /   Ctrl + S",tr(L"Открыть MIDI  /  сохранить партию",L"Open MIDI  /  Save performance")},
            {L"Ctrl + R   /   Ctrl + E",tr(L"Запись  /  экспорт WAV",L"Record  /  Export WAV")},
            {tr(L"Перетаскивание  /  колесо",L"Drag  /  Scroll wheel"),tr(L"Изменить значение регулятора",L"Adjust a control")},
            {tr(L"Двойной щелчок по ручке",L"Double-click a knob"),tr(L"Восстановить значение пресета",L"Restore its preset value")}};
        for(int i=0;i<8;++i){
            float a=y+98+i*51;
            c.text(lines[i][0],x+34,a,343,46,16,gold);
            c.text(lines[i][1],x+371,a,378,46,16,paper);
        }
        c.text(tr(L"Перетащите MIDI в окно. Для глиссандо ведите мышь по клавишам.",L"Drop a MIDI file onto the window. Drag across the keys for a glissando."),x+36,y+513,712,48,16,muted);
        divider(c,x+35,y+578,x+w-35);
        c.text(L"Resonant Grand",x+35,y+586,250,57,20,paper,0,2,L"Georgia");
        c.text(L"© Nefoxya 2026 v12.1 Public release",x+270,y+586,w-305,57,16,gold,2);
    }
    if(popup){
        auto r=popupBox;
        hits.clear();
        c.round(r.X-1,r.Y-1,r.Width+2,r.Height+2,8,0xff151815,0xff72766c);
        int last=std::min(firstOption+9,int(options.size()));
        for(int i=firstOption;i<last;++i){
            float top=r.Y+5+38*(i-firstOption);
            hit(Option+i,{r.X+4,top,r.Width-8,37});
            if(hot==Option+i||chosen==i)c.round(r.X+5,top,r.Width-10,37,4,hot==Option+i?0xff3a4039:0xff373127);
            c.text(options[i],r.X+15,top,r.Width-32,37,16,i==chosen?gold:paper);
        }
        if(options.size()>9){
            c.round(r.GetRight()-6,r.Y+4+(r.Height-8)*firstOption/options.size(),3,(r.Height-8)*9/options.size(),1.5,gold);
        }
    }
    if(noticeEnd>now())c.text(notice,50,H-49,W-100,38,16,gold,1);
}
}
