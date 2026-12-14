#pragma once
#include "grand/presets.hpp"
#include "score.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace studio {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
using Settings=grand::Settings;
using Event=score::Event;
using Frame=score::Frame;
constexpr int timeline=48000;
struct Text {const wchar_t *ru,*en;};
struct LiveMode {int rate,partials;Text name;};
inline constexpr LiveMode modes[]={
    {32000,16,{L"32 кГц    ·    16 мод    /    Экономный",L"32 kHz    ·    16 modes    /    Economy"}},
    {32000,24,{L"32 кГц    ·    24 моды    /    Баланс",L"32 kHz    ·    24 modes    /    Balanced"}},
    {44100,24,{L"44,1 кГц    ·    24 моды",L"44.1 kHz    ·    24 modes"}},
    {48000,32,{L"48 кГц    ·    32 моды",L"48 kHz    ·    32 modes"}},
    {48000,64,{L"48 кГц    ·    64 моды    /    Детальный",L"48 kHz    ·    64 modes    /    Detailed"}}
};


// Publish one consistent contact measurement without touching the model from the UI.
struct HammerMeter {
    int note=0,velocity=0; // audio thread
    std::atomic<uint64_t> reading{};
    void clear(){note=velocity=0;reading=0;}
    void strike(int k,int v){note=k;velocity=v;}
    void measure(const grand::Piano& piano){
        if(!note)return;
        auto hit=piano.lastStrike(note);
        auto u=[](double x){return uint64_t(std::clamp(x+.5,0.,65535.));};
        // u16 peak centinewtons, contact microseconds and compression microns.
        uint64_t value=uint64_t(note)|(uint64_t(velocity)<<8)|(u(hit.peakForce*100)<<16)|
                       (u(hit.contactTime*1e6)<<32)|(u(hit.compression*1e6)<<48);
        if(value!=reading.load(std::memory_order_relaxed))reading.store(value,std::memory_order_relaxed);
    }
};
struct KeyStroke {
    Frame on,off;
    int pitch,velocity;
};

struct Track {
    std::wstring name;
    score::Song song; // Timeline at 48 kHz, independent of the output device.
    std::vector<KeyStroke> roll;
    std::vector<unsigned char> original;
    bool example=false;
    void index();
    score::Song atRate(int rate,double tempo) const;
};
using Music=std::shared_ptr<const Track>;
Music loadMidi(const fs::path& path);
Music demo();
std::vector<unsigned char> midiFile(const score::Song& song);
Music performance(score::Song song);
void saveMidi(const fs::path& path,const Track& take);

struct Voice {
    const wchar_t* name;
    const wchar_t* group;
    Text detail;
    Settings settings;
};
const std::vector<Voice>& library();

// WinMM is the single producer. Audio and recording drain separate queues
// so a paint, file dialog or busy window cannot hold up an incoming chord.
struct MidiPacket {
    unsigned ms,epoch;
    int type,key,value;
};
class MidiQueue {
    static constexpr unsigned mask=4095;
    std::array<MidiPacket,mask+1> events{};
    std::atomic<unsigned> write{},read{};
public:
    bool push(MidiPacket e) noexcept {
        const auto i=write.load(std::memory_order_relaxed),next=(i+1)&mask;
        if(next==read.load(std::memory_order_acquire))return false;
        events[i]=e;write.store(next,std::memory_order_release);return true;
    }
    bool pop(MidiPacket& e) noexcept {
        const auto i=read.load(std::memory_order_relaxed);
        if(i==write.load(std::memory_order_acquire))return false;
        e=events[i];read.store((i+1)&mask,std::memory_order_release);return true;
    }
};
class MidiInput {
    unsigned epochs[16][128]{};
    int mapped[16][128]{};
public:
    MidiQueue audio,visual;
    std::atomic<int> channel{-1},transpose{};
    std::atomic<unsigned> epoch{1};
    std::atomic<bool> overflow{};
    void receive(unsigned data,unsigned ms) noexcept;
};
unsigned midiWord(Event e,int channel) noexcept;

struct Command {
    enum Type { Note, Instrument, Response, Load, Seek, Region, Play, Pause, Stop, Panic, Device } type;
    int a=0,b=0,c=0;
    double amount=0,end=1;
    int mode=1;
    Music music{};
    Settings settings{};
    explicit Command(Type t):type(t){}
};

class Live {
public:
    std::array<std::atomic<int>,128> keys{};
    std::array<std::atomic<int>,128> cc{};
    std::atomic<float> left{},right{},load{};
    std::atomic<int> underruns{},deviceState{},midiFault{};
    std::atomic<bool> playing{},loop{},thru{},failed{};
    std::atomic<double> tempo{1},volume{.68},position{};
    std::atomic<int> outChannel{-1};
    MidiInput wire;
    HammerMeter meter;
    std::atomic<bool> active{};
    std::atomic<bool> running{};
    void start(Settings s,bool silent=false,bool mute=false);
    void shutdown();
    ~Live(){shutdown();}
    void send(Command cmd);
    void input(int type,int key,int value);
    void instrument(Settings s);
    void devices(int audio,int midiOut,int frames,int threads,int mode=1);
    void open(Music music);
private:
    bool headless=false,muted=false;
    std::mutex lock;
    std::vector<Command> pending;
    std::thread worker;
    void process(Settings s);
};

class Export {
public:
    std::atomic<bool> busy{},cancel{},paused{};
    std::atomic<int> result{};
    std::atomic<double> progress{},elapsed{};
    std::wstring error;
    fs::path destination;
    ~Export(){cancel=true;join();}
    void begin(Music music,Settings s,double speed,double tail,bool normalize,
               const fs::path& path,bool allowOverwrite);
    void join(){if(worker.joinable())worker.join();}
private:
    std::thread worker;
};
}
