#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include "studio.hpp"
#include <cmath>

namespace studio {
namespace {
constexpr int capacity=1024;
struct Output {
    HWAVEOUT wave{};
    HANDLE ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    WAVEHDR buffers[4]{};
    short pcm[4][capacity*2]{};
    int head{};
    ~Output(){
        if(wave){
            waveOutReset(wave);
            for(auto& h:buffers)if(h.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(wave,&h,sizeof h);
            waveOutClose(wave);
        }
        if(ready)CloseHandle(ready);
    }
    bool open(int device,int n,int rate){
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,DWORD(rate),DWORD(rate*4),4,16,0};
        if(!ready||waveOutOpen(&wave,device<0?WAVE_MAPPER:UINT(device),&fmt,
                               DWORD_PTR(ready),0,CALLBACK_EVENT))return false;
        for(int i=0;i<4;++i){
            auto& h=buffers[i];h.lpData=reinterpret_cast<LPSTR>(pcm[i]);h.dwBufferLength=n*4;
            if(waveOutPrepareHeader(wave,&h,sizeof h))return false;
        }
        return true;
    }
};
struct MidiOut {
    HMIDIOUT port{};
    int id=-1;
    void silence(){if(port)midiOutReset(port);}
    void close(){if(port){silence();midiOutClose(port);}port=nullptr;id=-1;}
    ~MidiOut(){close();}
    bool open(int dev){
        if(dev==id)return true;
        close();
        if(dev<0)return true;
        if(midiOutOpen(&port,UINT(dev),0,0,CALLBACK_NULL)){port=nullptr;return false;}
        id=dev;return true;
    }
};
}
// The driver callback only does fixed bounded work. Keep the note-on pitch
// for note-off even if a player transposes while the key is held.
void MidiInput::receive(unsigned data,unsigned ms) noexcept {
    const int type=data&255,ch=type&15,op=type&240,k=(data>>8)&127,v=(data>>16)&127;
    const int filter=channel.load();
    if(filter>=0&&filter!=ch)return;
    const unsigned generation=epoch.load();
    int key=k;
    if(op==144||op==128){
        if(op==144&&v){
            epochs[ch][k]=generation;
            mapped[ch][k]=std::clamp(k+transpose.load(),0,127);
        }
        if(epochs[ch][k]!=generation)return;
        key=mapped[ch][k];
        if(op==128||!v)epochs[ch][k]=0;
    }else if(op!=176)return;
    const MidiPacket packet{ms,generation,type,key,v};
    if(!audio.push(packet)||!visual.push(packet))overflow=true;
}
unsigned midiWord(Event e,int channel) noexcept {
    unsigned status=channel<0?e.type:((e.type&240)|channel);
    return status|(unsigned(e.key)<<8)|(unsigned(e.value)<<16);
}
void Live::start(Settings s,bool silent,bool mute){
    shutdown();headless=silent;muted=mute;failed=false;running=true;
    worker=std::thread([this,s]{try {process(s);}catch(...){failed=true;running=false;}});
}
void Live::shutdown(){
    running=false;
    if(worker.joinable())worker.join();
}
void Live::send(Command cmd){
    std::lock_guard guard(lock);
    if(pending.size()>=4096){pending.clear();pending.emplace_back(Command::Panic);}
    if(!pending.empty()&&(cmd.type==Command::Instrument||cmd.type==Command::Seek)&&pending.back().type==cmd.type)
        pending.back()=std::move(cmd);
    else pending.push_back(std::move(cmd));
}
void Live::input(int type,int key,int value){
    Command c(Command::Note);c.a=type;c.b=key;c.c=value;send(c);
}
void Live::instrument(Settings s){Command c(Command::Instrument);c.settings=s;send(c);}
void Live::open(Music music){Command c(Command::Load);c.music=std::move(music);send(c);}
void Live::devices(int audio,int out,int frames,int threads,int mode){
    Command c(Command::Device);c.a=audio;c.b=out;c.c=frames;c.amount=threads;c.mode=mode;send(c);
}

void Live::process(Settings settings){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);
    std::unique_ptr<Output> wav;
    MidiOut midi;
    std::unique_ptr<grand::Piano> piano;
    std::vector<Command> cmds;cmds.reserve(256);
    int frames=256,threads=4,output=-1,mode=1,liveRate=modes[1].rate;
    double regionStart=0,regionEnd=1;
    double cursor=0;
    Music song;
    std::size_t next=0;
    bool play=false;
    int sustained[128]{},velocities[128]{};
    // Continue the previous instrument briefly during a timbre change.
    constexpr int transition=192;
    float prevL[transition]{},prevR[transition]{};
    int blend=transition;
    auto revoice=[&]{
        if(piano&&piano->activeKeys()){
            piano->render(prevL,prevR,transition);blend=0;
        }
        settings.compactBridge=true;settings.partials=modes[mode].partials;
        settings.sampleRate=liveRate;settings.threads=threads;
        settings.gain=.45;
        piano=std::make_unique<grand::Piano>(settings);
        for(int cmd:{64,66,67})if(cc[cmd])piano->control(cmd,cc[cmd]);
        for(int k=0;k<128;++k)if(velocities[k])piano->noteOn(k,velocities[k]);
    };
    auto startDevice=[&]{
        wav.reset();deviceState=0;if(headless)return;
        wav=std::make_unique<Output>();
        if(!wav->open(output,frames,liveRate)){wav.reset();deviceState=-1;}
        else deviceState=1;
    };
    auto silence=[&]{
        blend=transition;
        if(piano)piano->reset();
        meter.clear();
        midi.silence();
        for(int k=0;k<128;++k){keys[k]=0;cc[k]=0;velocities[k]=0;sustained[k]=0;}
    };
    auto dispatch=[&](Event e,bool send){
        const int op=e.type&240,k=e.key,v=e.value;
        if(k<0||k>127||v<0||v>127)return;
        if(op==144||op==128){
            if(op==144&&v>0){meter.strike(k,v);keys[k]=v;velocities[k]=v;sustained[k]=0;}
            else {
                velocities[k]=0;
                if(cc[64]>=64)sustained[k]=keys[k].load();
                keys[k]=0;
            }
        } else if(op==176){
            if(k==120 || k==123)for(int i=0;i<128;++i){keys[i]=0;velocities[i]=sustained[i]=0;}
            if(k==121){cc[64]=0;cc[66]=0;cc[67]=0;}
            cc[k]=v;
            if(k==64 && v<64)std::fill_n(sustained,128,0);
        } else return;
        e.apply(*piano);
        if(midi.port && send){
            const DWORD d=midiWord(e,outChannel.load());
            if(midiOutShortMsg(midi.port,d))midiFault=1;
        }
    };
    auto locate=[&](double to,bool retrigger){
        silence();cursor=to;next=0;if(!song)return;
        int held[128]{},controller[128]{},noteChannel[128]{},ccChannel[128]{};
        while(next<song->song.events.size()&&song->song.events[next].frame<cursor){
            const auto& e=song->song.events[next++];
            const int op=e.type&240;
            if(op==144){held[e.key]=e.value;noteChannel[e.key]=e.type&15;}
            if(op==128)held[e.key]=0;
            if(op==176) {
                if(e.key==120||e.key==123)std::fill_n(held,128,0);
                if(e.key==121)std::fill_n(controller,128,0);
                controller[e.key]=e.value;ccChannel[e.key]=e.type&15;
            }
        }
        if(retrigger){
            for(int k:{64,66,67})if(controller[k])dispatch({0,176|ccChannel[k],k,controller[k]},true);
            for(int k=0;k<128;++k)if(held[k])dispatch({0,144|noteChannel[k],k,held[k]},true);
        }
    };
    startDevice();revoice();
    float l[capacity],r[capacity];
    auto deadline=Clock::now();
    int populated=0;
    double ratio=0;
    float smooth=volume.load()/.68f;
    while(running){
        if(wav && (wav->buffers[wav->head].dwFlags&WHDR_INQUEUE)){
            if(WaitForSingleObject(wav->ready,200)==WAIT_TIMEOUT){
                wav.reset();deviceState=-1;
            }
            continue;
        }
        auto begin=Clock::now();
        {std::lock_guard guard(lock);pending.swap(cmds);}
        for(auto& c:cmds){
            switch(c.type){
            case Command::Instrument:settings=c.settings;revoice();break;
            case Command::Response:
                settings.voicing=c.settings.voicing;
                if(piano)piano->setResponse(settings.voicing);
                break;
            case Command::Note:dispatch({0,c.a,c.b,c.c},true);break;
            case Command::Panic:play=false;silence();break;
            case Command::Load:play=false;song=std::move(c.music);regionStart=0;regionEnd=1;locate(0,false);break;
            case Command::Seek:locate(song?c.amount*song->song.end:0,play);break;
            case Command::Region:
                regionStart=c.amount;regionEnd=c.end;
                if(song&&loop)locate(song->song.end*regionStart,play);
                break;
            case Command::Play:
                if(song){
                    if(loop&&(cursor<song->song.end*regionStart||cursor>=song->song.end*regionEnd))
                        cursor=song->song.end*regionStart;
                    locate(cursor>=song->song.end?0:cursor,true);play=true;
                }break;
            case Command::Pause:play=false;silence();break;
            case Command::Stop:play=false;locate(0,false);break;
            case Command::Device:
                silence();
                output=c.a;frames=std::clamp(c.c,64,capacity);threads=int(c.amount);
                mode=c.mode;liveRate=modes[mode].rate;underruns=0;
                midiFault=headless?0:midi.open(c.b)?0:1;
                startDevice();revoice();populated=0;
                if(play)locate(cursor,true);
                break;
            }
        }
        cmds.clear();
        // Preserve the timing inside the buffer even when several short
        // incoming notes arrive in one device period.
        std::array<MidiPacket,256> input;
        int inputs=0;
        MidiPacket packet;
        while(inputs<int(input.size())&&wire.audio.pop(packet)){
            if(packet.epoch==wire.epoch.load())input[inputs++]=packet;
        }
        int idx=0;
        const double advance=double(timeline)/liveRate*tempo.load();
        for(int pos=0;pos<frames;){
            int count=frames-pos;
            while(idx<inputs){
                const auto& e=input[idx];
                const auto delta=std::min(e.ms-input[0].ms,100u);
                int offset=std::min(frames-1,int(delta*liveRate/1000));
                if(pos<offset){count=offset-pos;break;}
                dispatch({0,e.type,e.key,e.value},thru.load());++idx;
            }
            if(play&&song){
                const auto end=loop?song->song.end*regionEnd:double(song->song.end);
                if(loop&&end>song->song.end*regionStart&&cursor>=end){
                    locate(song->song.end*regionStart,true);continue;
                }
                while(next<song->song.events.size()&&song->song.events[next].frame<=cursor)
                    dispatch(song->song.events[next++],true);
                if(cursor>=song->song.end){
                    play=false;
                    dispatch({0,176,123,0},true);
                    dispatch({0,176,64,0},true);
                    dispatch({0,176,66,0},true);
                } else {
                    const double target=next<song->song.events.size()?std::min(end,double(song->song.events[next].frame)):end;
                    count=std::clamp(int(std::ceil((target-cursor)/advance)),1,count);
                    cursor+=advance*count;
                }
            }
            piano->render(l+pos,r+pos,count);
            pos+=count;
        }
        meter.measure(*piano);
        active=play||piano->activeKeys()!=0;
        playing=play;position=song && song->song.end?std::min(1.,cursor/song->song.end):0;
        float pl=0,pr=0;
        const float master=volume.load()/.68f;
        for(int i=0;i<frames;++i){
            if(blend<transition){
                const float f=1.f-blend/float(transition);
                l[i]+=f*(prevL[blend]-l[i]);r[i]+=f*(prevR[blend]-r[i]);++blend;
            }
            smooth+=.006f*(master-smooth);
            const float a=l[i]*smooth,b=r[i]*smooth;
            pl=std::max(pl,std::abs(a));pr=std::max(pr,std::abs(b));
            if(wav&&!muted){
                wav->pcm[wav->head][i*2]=short(std::clamp(a,-1.f,1.f)*32767);
                wav->pcm[wav->head][i*2+1]=short(std::clamp(b,-1.f,1.f)*32767);
            }
        }
        const float fall=std::exp(-frames/(.20f*liveRate));
        left=std::max(pl,left.load()*fall);right=std::max(pr,right.load()*fall);
        const auto period=std::chrono::duration<double>(double(frames)/liveRate);
        ratio=.93*ratio+.07*std::chrono::duration<double>(Clock::now()-begin).count()/period.count();
        load=float(ratio);
        if(wav){
            const auto i=wav->head;
            if(populated>=4 && !(wav->buffers[(i+3)%4].dwFlags&WHDR_INQUEUE))++underruns;
            if(waveOutWrite(wav->wave,&wav->buffers[i],sizeof(WAVEHDR))){
                wav.reset();deviceState=-1;
            } else {wav->head=(i+1)%4;populated=std::min(4,populated+1);}
        } else {
            // With no audio endpoint the transport can still drive MIDI OUT.
            deadline=std::max(begin,deadline)+std::chrono::duration_cast<Clock::duration>(period);
            std::this_thread::sleep_until(deadline);
        }
    }
}
}
