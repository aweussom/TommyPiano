// Host-independent block benchmark for the shared AU/VST3/CLAP render path.
// Timings exclude loading and file I/O. Use the same binary settings on both
// sides of a comparison. The optional dump is interleaved stereo float32.
#include "common/engine.hpp"
#include "score.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
score::Song chords(int rate) {
    score::Song s;
    auto add=[&](int ms,int type,int key,int value) {
        s.events.push_back({score::Frame(ms)*rate/1000,type,key,value});
    };
    for (int i=0;i<24;++i) {
        int t=i*137;
        if (i%6==0) add(t,176,64,127);
        for (int n:{28,40,52,55,59,64,71,79})
            add(t,144,n+(i*5)%12,35+(i*13+n)%93);
        for (int n:{28,40,52,55,59,64,71,79})
            add(t+98,128,n+(i*5)%12,0);
        if (i%6==5) add(t+111,176,64,0);
    }
    return s;
}
}

int main(int argc,char** argv) try {
    const bool paced=argc>1 && std::string(argv[argc-1])=="--paced";
    if (paced) --argc;
    if (argc<6 || argc>8) {
        std::cerr<<"Usage: realtime threads rate block quality seconds [chords|idle|controllers|lead|file.mid] [out.f32] [--paced]\n";
        return 2;
    }
    const int workers=std::stoi(argv[1]),rate=std::stoi(argv[2]),block=std::stoi(argv[3]);
    const int quality=std::stoi(argv[4]);
    const double seconds=std::stod(argv[5]);
    if (workers<1 || workers>8 || rate<1000 || rate>768000 || block<1 || block>16384 ||
        quality<0 || quality>3 || !(seconds>0 && seconds<=300)) throw std::invalid_argument("Invalid settings");
    const std::string source=argc>6 ? argv[6] : "chords";
    score::Song song;
    if (source=="chords") song=chords(rate);
    else if (source=="lead" || source=="controllers") {
        const score::Frame onset=score::Frame(337)*rate/1000+3;
        const auto stop=source=="lead" ? onset : score::Frame(seconds*rate);
        for (score::Frame t=0;t<stop;t+=rate/10) {
            for (int cc:{64,121,123,66}) song.events.push_back({t,176,cc,cc==66 ? 127 : 0});
            song.events.push_back({t,176,66,0});
        }
        if (source=="lead") for (auto e:chords(rate).events) {
            e.frame+=onset;
            song.events.push_back(e);
        }
    } else if (source!="idle") {
        std::ifstream in(source,std::ios::binary);
        if (!in) throw std::runtime_error("MIDI open failed");
        std::vector<unsigned char> data(std::istreambuf_iterator<char>{in},{});
        song=score::midi(data,rate);
    }
    rg::Engine engine;
    engine.set(rg::Workers,workers);
    engine.set(rg::Quality,quality);
    if (!engine.prepare(rate,false)) throw std::runtime_error("Engine prepare failed");
    const int blocks=std::max(1,int(seconds*rate/block));
    std::vector<double> times(blocks);
    std::vector<float> l(blocks*block),r(l.size());
    using Clock=std::chrono::steady_clock;
    size_t index=0;
    double total=0;
    const double budget=1000.*block/rate;
    int misses=0;
    const auto period=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(budget/1000));
    auto next=Clock::now();
#ifdef __APPLE__
    const auto cpuStart=std::clock();
#endif
    for (int b=0;b<blocks;++b) {
        const int offset=b*block;
        // Let helpers park between callbacks. Exclude host wake-up jitter
        // from the timed section and never repay a missed block in a burst.
        if (paced && b) std::this_thread::sleep_until(next);
        auto start=Clock::now();
        next=start+period;
        engine.begin();
        int pos=offset;
        while (index<song.events.size() && song.events[index].frame<score::Frame(offset+block)) {
            const auto& e=song.events[index++];
            engine.process(l.data(),r.data(),nullptr,nullptr,pos,int(e.frame));
            engine.midi(e.type,e.key,e.value);
            pos=int(e.frame);
        }
        engine.process(l.data(),r.data(),nullptr,nullptr,pos,offset+block);
        times[b]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        total+=times[b];
        misses+=times[b]>budget;
    }
#ifdef __APPLE__
    const auto cpuEnd=std::clock();
#endif
    engine.stop();
    std::sort(times.begin(),times.end());
    auto p=[&](int n){return times[size_t(blocks-1)*n/100];};
    std::cout<<"paced="<<paced<<" threads="<<workers<<" rate="<<rate<<" block="<<block<<" quality="<<quality
             <<" budget_ms="<<budget<<" mean_ms="<<total/blocks<<" p50="<<p(50)<<" p95="<<p(95)
             <<" p99="<<p(99)<<" max="<<times.back()<<" budget_pct="<<100*total/(blocks*budget)
             <<" late="<<misses<<"/"<<blocks<<" events="<<index;
#ifdef __APPLE__
    if (cpuStart!=std::clock_t(-1) && cpuEnd!=std::clock_t(-1))
        std::cout<<" cpu_seconds_per_audio_second="<<double(cpuEnd-cpuStart)/CLOCKS_PER_SEC*rate/l.size();
#endif
    std::uint64_t digest=14695981039346656037ull;
    std::ofstream out;
    if (argc==8) {
        out.exceptions(std::ios::badbit|std::ios::failbit);
        out.open(argv[7],std::ios::binary);
    }
    for (size_t i=0;i<l.size();++i) {
        if (!std::isfinite(l[i]) || !std::isfinite(r[i])) throw std::runtime_error("Non-finite output");
        float pair[]{l[i],r[i]};
        for (float sample:pair) {
            digest^=std::bit_cast<std::uint32_t>(sample);
            digest*=1099511628211ull;
        }
        if (argc==8) {
            out.write(reinterpret_cast<const char*>(pair),sizeof pair);
        }
    }
    if (argc==8) out.close();
    std::cout<<" pcm="<<std::hex<<digest<<'\n';
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
