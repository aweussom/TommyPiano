#pragma once
#include "studio.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace rg {
constexpr char product[]="Resonant Grand",vendor[]="Nefoxya",version[]="12.1.0";
enum Param {Preset,Level,Hardness,Touch,Bridge,Decay,Unison,Action,Far,Under,Room,Time,Treble,
    Dampers,Pitch,Stretch,Extended,Quality,Workers,Sustain,Sostenuto,Soft,Language,Bypass,VoicingBase,Count=VoicingBase+grand::AdjustmentCount};
struct Parameter {
    const char* name;
    const wchar_t* ru;
    float low,high,initial;
    int decimals;
    float clean(double v)const{
        if(!std::isfinite(v))return initial;
        auto x=std::clamp(float(v),low,high);
        return decimals?x:std::round(x);
    }
    double norm(double v)const{return (clean(v)-low)/(high-low);}
    float plain(double v)const{return clean(low+(high-low)*v);}
};
constexpr Parameter voicingParam(int i,const char* en,const wchar_t* ru){
    auto r=grand::rangeOf(i);
    return {en,ru,r.lo,r.hi,r.neutral,1};
}
inline constexpr Parameter params[]={
    {"Preset",L"Пресет",0,17,0,0},{"Output",L"Громкость",0,1.5,.68f,2},
    {"Hammer",L"Молоточек",.5,2,1.91f,2},{"Touch",L"Туше",1,3,2.18f,2},
    {"Coupling",L"Связь с декой",0,1.5,.99f,2},{"Decay",L"Затухание",.5,2,1.30f,2},
    {"Unison",L"Унисон",0,2,1.02f,2},{"Action",L"Механика",0,2,1.08f,2},
    {"Far mics",L"Дальняя пара",0,1,.16f,2},{"Underboard",L"Под декой",-1,1,.10f,2},
    {"Room",L"Отражения",0,1,.76f,2},{"Reverb time",L"Время зала",.4f,3,1.93f,2},
    {"Treble",L"Верх",.35f,1.5,1.24f,2},{"Dampers (ms)",L"Демпферы, мс",0,200,56,1},
    {"A4 (Hz)",L"Строй A4, Гц",415,466,440,1},{"Stretch",L"Растяжка",0,1.5,1,2},
    {"Extra bass",L"Доп. бас",0,1,0,0},{"Quality",L"Качество",0,3,1,0},
    {"CPU threads",L"Потоки CPU",1,8,4,0},{"Sustain",L"Sustain",0,1,0,3},
    {"Sostenuto",L"Sostenuto",0,1,0,3},{"Una corda",L"Una corda",0,1,0,3},
    {"Language",L"Язык",0,1,0,0},{"Bypass",L"Обход",0,1,0,0},
    voicingParam(0,"Velocity / 1",L"Отклик / 1"),
    voicingParam(1,"Velocity / 22",L"Отклик / 22"),
    voicingParam(2,"Velocity / 43",L"Отклик / 43"),
    voicingParam(3,"Velocity / 64",L"Отклик / 64"),
    voicingParam(4,"Velocity / 85",L"Отклик / 85"),
    voicingParam(5,"Velocity / 106",L"Отклик / 106"),
    voicingParam(6,"Velocity / 127",L"Отклик / 127"),
    voicingParam(7,"Sustain CC64 / 16",L"Педаль / 16"),
    voicingParam(8,"Sustain CC64 / 32",L"Педаль / 32"),
    voicingParam(9,"Sustain CC64 / 48",L"Педаль / 48"),
    voicingParam(10,"Sustain CC64 / 64",L"Педаль / 64"),
    voicingParam(11,"Sustain CC64 / 80",L"Педаль / 80"),
    voicingParam(12,"Sustain CC64 / 96",L"Педаль / 96"),
    voicingParam(13,"Sustain CC64 / 112",L"Педаль / 112"),
    voicingParam(14,"Felt / A0",L"Войлок / A0"),
    voicingParam(15,"Felt / C2",L"Войлок / C2"),
    voicingParam(16,"Felt / C3",L"Войлок / C3"),
    voicingParam(17,"Felt / C4",L"Войлок / C4"),
    voicingParam(18,"Felt / C5",L"Войлок / C5"),
    voicingParam(19,"Felt / E6",L"Войлок / E6"),
    voicingParam(20,"Felt / C8",L"Войлок / C8"),
    voicingParam(21,"Tuning / A0",L"Строй / A0"),
    voicingParam(22,"Tuning / C2",L"Строй / C2"),
    voicingParam(23,"Tuning / C3",L"Строй / C3"),
    voicingParam(24,"Tuning / C4",L"Строй / C4"),
    voicingParam(25,"Tuning / C5",L"Строй / C5"),
    voicingParam(26,"Tuning / E6",L"Строй / E6"),
    voicingParam(27,"Tuning / C8",L"Строй / C8"),
    voicingParam(28,"Decay / A0",L"Затухание / A0"),
    voicingParam(29,"Decay / C2",L"Затухание / C2"),
    voicingParam(30,"Decay / C3",L"Затухание / C3"),
    voicingParam(31,"Decay / C4",L"Затухание / C4"),
    voicingParam(32,"Decay / C5",L"Затухание / C5"),
    voicingParam(33,"Decay / E6",L"Затухание / E6"),
    voicingParam(34,"Decay / C8",L"Затухание / C8"),
    voicingParam(35,"Unison / A0",L"Унисон / A0"),
    voicingParam(36,"Unison / C2",L"Унисон / C2"),
    voicingParam(37,"Unison / C3",L"Унисон / C3"),
    voicingParam(38,"Unison / C4",L"Унисон / C4"),
    voicingParam(39,"Unison / C5",L"Унисон / C5"),
    voicingParam(40,"Unison / E6",L"Унисон / E6"),
    voicingParam(41,"Unison / C8",L"Унисон / C8"),
    voicingParam(42,"Felt softness",L"Мягкость войлока"),
    voicingParam(43,"Hammer mass",L"Масса молоточка"),
    voicingParam(44,"Felt relaxation",L"Релаксация войлока"),
    voicingParam(45,"Crown radius",L"Радиус головки"),
    voicingParam(46,"Strike position",L"Точка удара"),
    voicingParam(47,"Shank flexibility",L"Гибкость стержня"),
    voicingParam(48,"Duplex coupling",L"Связь дуплекса"),
    voicingParam(49,"Duplex length",L"Длина дуплекса"),
    voicingParam(50,"Wire bending loss",L"Потери при изгибе"),
    voicingParam(51,"Damper drag",L"Трение демпфера"),
    voicingParam(52,"Damper return",L"Возврат демпфера"),
    voicingParam(53,"Face misalignment",L"Перекос головки")
};
static_assert(std::size(params)==Count);
inline constexpr int pedals[]={64,66,67};
inline constexpr const char* qualityName[]={"Eco","Live","Detail","HD"};
inline bool structural(int i){return i==Preset||(i>=Hardness&&i<=Workers)||i>=VoicingBase+14;}
inline int mapped(int cc){return cc==64?Sustain:cc==66?Sostenuto:cc==67?Soft:-1;}
using Values=std::array<float,Count>;
using State=std::array<unsigned char,8+sizeof(Values)>;
inline constexpr size_t oldSize=8+sizeof(float)*VoicingBase;
inline size_t stateSize(const State& data){
    if(std::memcmp(data.data(),"RG12",4)||data[5]||data[6]||data[7])return 0;
    return data[4]==2?data.size():data[4]==1?oldSize:0;
}
struct EditSink {
    virtual void edited(int id,float value)=0;
    virtual ~EditSink()=default;
};
struct Engine {
    Engine();
    ~Engine();
    std::array<std::atomic<float>,Count> controls{};
    std::array<std::atomic<int>,128> keys{},keyboard{};
    studio::HammerMeter meter;
    std::atomic<float> peakL{},peakR{};
    std::atomic<bool> problem{},panic{};
    EditSink* host=nullptr; // editor thread only
    float get(int i)const{return i>=0&&i<Count?controls[i].load():0;}
    void set(int i,double value);
    void edit(int i,float value);
    Values snapshot()const;
    grand::Voicing voicing()const;
    State save()const;
    bool restore(const State& data);
    grand::Settings settings(int rate,bool offline)const;
    bool prepare(double rate,bool offline);
    void stop();
    void reset();
    void midi(int status,int a,int b);
    void begin();
    void render(float* l,float* r,int n);
    void process(float* l,float* r,double* dl,double* dr,int start,int end);
    std::atomic<double> rate{48000};
    static unsigned latency(double fs);
private:
    struct Voice {std::unique_ptr<grand::Piano> piano;unsigned revision;};
    std::atomic<unsigned> changed{};
    std::atomic<bool> quit{},responseDirty{};
    void syncResponse();
    void syncBypass();
    std::atomic<Voice*> ready{},retired{};
    Voice* active=nullptr;
    std::thread worker;
    int previous[128]{},actualPedals[3]{};
    bool offline=false,muted=false;
    float volume=0;
    int modelRate=48000,taps=0,head=0;
    int64_t phase{},sourceHz{},targetHz{};
    std::array<float,2048> historyL{},historyR{};
    std::vector<float> filter;
    void configureRate(double fs);
    void resample(float* l,float* r,int n);
    Voice* build(unsigned rev)const;
    void rebuild(unsigned rev);
};
void format(int i,float value,char* dest,size_t size);
bool parse(int i,const char* text,double& value);
} // namespace rg
