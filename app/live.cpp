#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include "score.hpp"
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
constexpr int frames=256;
struct Output {
    HWAVEOUT wave{};
    HANDLE ready{};
    WAVEHDR buffers[4]{};
    short pcm[4][frames*2]{};
    ~Output() {
        if (wave) {
            waveOutReset(wave);
            for (auto& h:buffers)
                if (h.dwFlags&WHDR_PREPARED) waveOutUnprepareHeader(wave,&h,sizeof h);
            waveOutClose(wave);
        }
        if (ready) CloseHandle(ready);
    }
    void open(int rate) {
        ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,DWORD(rate),DWORD(rate*4),4,16,0};
        if (!ready || waveOutOpen(&wave,WAVE_MAPPER,&fmt,DWORD_PTR(ready),0,CALLBACK_EVENT))
            throw std::runtime_error("Cannot open stereo wave output at this sample rate");
        for (int i=0;i<4;++i) {
            auto& h=buffers[i];
            h.lpData=reinterpret_cast<LPSTR>(pcm[i]);
            h.dwBufferLength=sizeof pcm[i];
            if (waveOutPrepareHeader(wave,&h,sizeof h)) throw std::runtime_error("Cannot prepare audio");
        }
    }
};

struct Midi {
    static constexpr unsigned mask=1023;
    HMIDIIN device{};
    std::atomic<unsigned> head{}, tail{};
    std::atomic<bool> overflow{};
    DWORD data[mask+1]{};

    static void CALLBACK receive(HMIDIIN,UINT type,DWORD_PTR instance,DWORD_PTR message,DWORD_PTR) {
        if (type!=MIM_DATA && type!=MIM_MOREDATA) return;
        auto& self=*reinterpret_cast<Midi*>(instance);
        const unsigned i=self.head.load(std::memory_order_relaxed), next=(i+1)&mask;
        if (next==self.tail.load(std::memory_order_acquire)) {self.overflow=true;return;}
        self.data[i]=DWORD(message);
        self.head.store(next,std::memory_order_release);
    }
    void open(int id) {
        if (midiInOpen(&device,UINT(id),DWORD_PTR(&receive),DWORD_PTR(this),CALLBACK_FUNCTION)
                || midiInStart(device)) throw std::runtime_error("Cannot open MIDI input");
    }
    void drain(grand::Piano& piano) {
        auto i=tail.load(std::memory_order_relaxed);
        const auto limit=head.load(std::memory_order_acquire);
        while (i!=limit) {
            const DWORD d=data[i];
            score::Event{0,int(d&255),int((d>>8)&127),int((d>>16)&127)}.apply(piano);
            i=(i+1)&mask;
        }
        tail.store(i,std::memory_order_release);
        if (overflow.exchange(false)) piano.reset();
    }
    ~Midi() {
        if (device) {
            midiInStop(device);
            midiInReset(device);
            midiInClose(device);
        }
    }
};

struct Keyboard {
    int octave=60, held[256]{};
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
    bool process(grand::Piano& piano) {
        constexpr std::string_view keys="AWSEDFTGYHUJKOLP";
        DWORD count=0;
        if (!GetNumberOfConsoleInputEvents(input,&count))
            throw std::runtime_error("Run live from an interactive Windows console");
        if (!count) return true;
        INPUT_RECORD events[64];
        if (!ReadConsoleInputW(input,events,count>64?64:count,&count))
            throw std::runtime_error("Cannot read keyboard");
        for (DWORD i=0;i<count;++i) {
            if (events[i].EventType!=KEY_EVENT) continue;
            const auto& e=events[i].Event.KeyEvent;
            const auto code=e.wVirtualKeyCode;
            if (code>=256) continue;
            if (code==VK_ESCAPE) return false;
            if (!e.bKeyDown) {
                if (code==VK_SPACE) piano.control(64,0);
                if (held[code]>0) piano.noteOff(held[code]);
                held[code]=0;
            } else if (!held[code]) {
                held[code]=-1;
                if (code==VK_SPACE) piano.control(64,127);
                if (code=='Z' && octave>24) octave-=12;
                if (code=='X' && octave<84) octave+=12;
                const auto k=keys.find(char(code));
                if (k!=keys.npos) {
                    held[code]=octave+int(k);
                    piano.noteOn(held[code],e.dwControlKeyState&SHIFT_PRESSED ? 111 : 77);
                }
            }
        }
        return true;
    }
};
} // namespace

void devices() {
    const auto n=midiInGetNumDevs();
    if (!n) std::cout<<"No MIDI inputs detected. Use piano live for computer keyboard.\n";
    for (UINT i=0;i<n;++i) {
        MIDIINCAPSA caps{};
        if (!midiInGetDevCapsA(i,&caps,sizeof caps)) std::cout<<i<<"  "<<caps.szPname<<'\n';
    }
}

int live(grand::Settings settings,int device) {
    grand::Piano piano(settings);
    Keyboard keys;
    Midi midi;
    Output output;
    if (device>=0) midi.open(device);
    output.open(settings.sampleRate);
    std::cout<<"Keys A W S E D F T G Y H U J K O L P | Z/X octave | Shift forte | Space sustain | Esc quit\n";
    float l[frames],r[frames];
    int i=0;
    for (;;) {
        auto& h=output.buffers[i];
        if (h.dwFlags&WHDR_INQUEUE) {
            if (WaitForSingleObject(output.ready,1000)!=WAIT_OBJECT_0)
                throw std::runtime_error("Audio device timeout");
            continue;
        }
        if (!keys.process(piano)) break;
        midi.drain(piano);
        piano.render(l,r,frames);
        for (int j=0;j<frames;++j) {
            output.pcm[i][2*j]=short(l[j]*32767);
            output.pcm[i][2*j+1]=short(r[j]*32767);
        }
        if (waveOutWrite(output.wave,&h,sizeof h)) throw std::runtime_error("Audio device write failed");
        i=(i+1)%4;
    }
    return 0;
}
