#include "score.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace score {
void Event::apply(grand::Piano& piano) const noexcept {
    if (type==1) { piano.keyForce(key,value*.001); return; }
    switch (type & 0xf0) {
    case 0x80: piano.noteOff(key); break;
    case 0x90: piano.noteOn(key,value); break;
    case 0xb0: piano.control(key,value); break;
    }
}

namespace {
struct Reader {
    std::span<const unsigned char> data;
    auto take(std::size_t n) {
        if (n>data.size()) throw std::runtime_error("Truncated MIDI file");
        const auto bytes=data.first(n);
        data=data.subspan(n);
        return bytes;
    }
    unsigned get() { return take(1).front(); }
    unsigned dataByte() {
        const auto b=get();
        if (b>127) throw std::runtime_error("Invalid MIDI data byte");
        return b;
    }
    unsigned number(int size) {
        unsigned n=0;
        while (size--) n=n*256+get();
        return n;
    }
    unsigned variable() {
        unsigned n=0;
        for (int i=0;i<4;++i) {
            unsigned b=get();
            n=n*128+(b&127);
            if (b<128) return n;
        }
        throw std::runtime_error("Invalid MIDI delta or length");
    }
};

void readTrack(Reader r, Song& song) {
    Frame tick=0;
    unsigned status=0;
    while (!r.data.empty()) {
        tick+=r.variable();
        if (r.data.empty()) throw std::runtime_error("Missing MIDI event");
        if (r.data.front()>=128) status=r.get();
        if (status==255) {
            const unsigned type=r.get(), len=r.variable();
            Reader meta{r.take(len)};
            if (type==0x2f) break;
            if (type==0x51) {
                if (len!=3) throw std::runtime_error("Invalid tempo length");
                const int tempo=int(meta.number(3));
                if (!tempo) throw std::runtime_error("Zero MIDI tempo");
                song.events.push_back({tick,255,0,tempo});
            }
            status=0;
        } else if (status==0xf0 || status==0xf7) {
            r.take(r.variable());
            status=0;
        } else {
            if (status<128 || status>=240) throw std::runtime_error("Invalid MIDI status");
            const int type=int(status & 0xf0);
            const int a=int(r.dataByte());
            const int b=type==192 || type==208 ? 0 : int(r.dataByte());
            if (type==0x80 || type==0x90 || type==0xb0)
                // The physical piano is shared, but MIDI thru/export must retain channels.
                song.events.push_back({tick,int(status),a,b});
        }
        if (song.events.size()>2000000) throw std::runtime_error("Too many MIDI events");
    }
    song.end=std::max(song.end,tick);
}

void sort(Song& s) {
    std::stable_sort(s.events.begin(),s.events.end(),[](auto a,auto b){return a.frame<b.frame;});
}
} // namespace

Song midi(std::span<const unsigned char> data, int sampleRate) {
    Reader in{data};
    if (in.number(4)!=0x4d546864) throw std::runtime_error("Expected MThd");
    Reader header{in.take(in.number(4))};
    const unsigned format=header.number(2), tracks=header.number(2), ppq=header.number(2);
    if (format>1 || !tracks || (format==0 && tracks!=1) || !ppq || ppq>=32768)
        throw std::runtime_error("Expected MIDI format 0 or 1 with PPQ timing");
    Song s;
    for (unsigned i=0;i<tracks;) {
        const unsigned id=in.number(4);
        Reader chunk{in.take(in.number(4))};
        if (id==0x4d54726b) { readTrack(chunk,s); ++i; }
    }
    sort(s);
    // Keep fractional frames across tempo boundaries to prevent cumulative drift.
    double frame=0;
    int tempo=500000;
    Frame previous=0;
    auto advance=[&](Frame tick) {
        frame+=double(tick-previous)*tempo*sampleRate/(1.e6*ppq);
        previous=tick;
        if (frame>double(sampleRate)*6*3600) throw std::runtime_error("MIDI exceeds six hours");
        return Frame(std::llround(frame));
    };
    for (auto& e:s.events) {
        e.frame=advance(e.frame);
        if (e.type==255) tempo=e.value;
    }
    s.end=advance(s.end);
    std::erase_if(s.events,[](Event e){return e.type==255;});
    return s;
}

Song note(int rate, int key, int velocity, double seconds) {
    const auto end=Frame(std::llround(seconds*rate));
    return {{{0,0x90,key,velocity},{end,0x80,key,0}},end};
}

// Two pairs of otherwise identical C3 strikes. On the second strike
// of each pair, silently lift selected dampers, then hold them with
// sostenuto. The hammer on each of those keys stays below escapement.
Song resonance(int rate) {
    Song s;
    auto frame=[=](double t) { return Frame(std::llround(t*rate)); };
    for (int i=0;i<4;++i) {
        const double t=3.*i;
        s.events.push_back({frame(t),0xb0,120,0});
        if (i%2) {
            for (int key:{60,67,72,76,79}) s.events.push_back({frame(t+.01),1,key,524});
            s.events.push_back({frame(t+.42),0xb0,66,127});
            for (int key:{60,67,72,76,79}) s.events.push_back({frame(t+.43),1,key,0});
        }
        s.events.push_back({frame(t+.60),0x90,48,i<2 ? 72 : 112});
        s.events.push_back({frame(t+.92),0x80,48,0});
        s.events.push_back({frame(t+2.55),0xb0,66,0});
    }
    s.end=frame(12);
    return s;
}

// An original rubato miniature. Explicit note and pedal timings also make it
// a reproducible integration test of overlapping notes and releases.
Song demo(int rate) {
    Song s;
    auto frame=[=](double time) { return Frame(std::llround(time*rate)); };
    auto play=[&](double t,int n,int v,double length) {
        s.events.push_back({frame(t),0x90,n,v});
        s.events.push_back({frame(t+length),0x80,n,0});
    };
    auto pedal=[&](double t,int cc,int value) {
        s.events.push_back({frame(t),0xb0,cc,value});
    };
    constexpr int chords[][8]={
        {38,45,53,57,64,69,72,76}, {34,41,53,57,62,69,74,77},
        {29,36,48,57,60,67,72,76}, {36,43,52,55,62,67,71,74},
        {31,38,50,58,65,69,74,81}, {34,41,53,60,65,69,72,79},
        {33,40,52,55,61,64,70,76}, {38,45,53,57,62,64,69,77}
    };
    constexpr double beats[]={.333,.323,.320,.341,.293,.301,.360,.443};
    constexpr int dynamics[]={59,66,72,64,82,87,74,54};
    double t=.1;
    pedal(0,67,104);
    for (int bar=0;bar<8;++bar) {
        const auto& c=chords[bar];
        const double b=beats[bar];
        const int v=dynamics[bar];
        if (bar==1) pedal(t-.01,67,0);
        if (bar==7) pedal(t-.01,67,93);
        pedal(t+.049,64,127);
        play(t,c[0],v,.89);
        play(t+.014,c[5],v+8,1.88*b);
        play(t+.91*b,c[1],v-14,.46);
        play(t+1.94*b,c[2],v-9,.56);
        play(t+2.03*b,c[6],v+4,b*.91);
        play(t+2.95*b,c[3],v-13,.45);
        play(t+3.06*b,c[7],v+12,1.8*b);
        play(t+4.04*b,c[4],v-7,.48);
        play(t+5.01*b,c[3],v-18,.33);
        if (bar!=7) play(t+5.06*b,c[6],v-3,b*.88);
        if (bar==4 || bar==5) play(t+4.51*b,c[7]+12,v-12,.16);
        t+=6*b;
        if (bar!=7) pedal(t-.042,64,0);
    }
    play(t,86,46,.7);
    play(t+.045,88,37,.73);
    play(t+.12,93,42,.86);
    pedal(t+1.86,64,82);
    pedal(t+2.2,64,0);
    s.end=frame(t+2.2);
    sort(s);
    return s;
}
} // namespace score
