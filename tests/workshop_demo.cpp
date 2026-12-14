#include "score.hpp"
#include "grand/presets.hpp"
#include "voicing_ui.hpp"
#include <fstream>
#include <iostream>
#include <vector>

// The same two bars of the bundled study, changing only the hammer profile.
int main(){
    constexpr int rate=48000,frames=6*rate;
    const auto demo=score::demo(rate);
    const auto start=score::Frame(std::llround(7.902*rate)); // 100 ms before bar 5
    std::vector<float> output;
    float peak=0;
    for(int id:{0,1,2}){
        grand::Settings s;grand::findPreset("concert")->apply(s);
        s.sampleRate=rate;s.partials=256;s.threads=3;s.gain=.15;
        for(int i=0;i<6;i++)s.voicing.values[grand::Cushion+i]=studio::Workshop::profile(6,id,i);
        grand::Piano piano(s);
        std::vector<float> l(frames),r(frames);
        int pos=0;
        auto until=[&](int f){
            if(f>pos)piano.render(l.data()+pos,r.data()+pos,f-pos);
            pos=f;
        };
        for(auto event:demo.events){
            if(event.frame<start||event.frame>=start+score::Frame(3.66*rate))continue;
            until(int(event.frame-start));event.apply(piano);
        }
        until(int(3.68*rate));piano.control(123,0);piano.control(64,0);until(frames);
        double energy=0;
        for(int i=0;i<frames;i++)for(auto sample:{l[i],r[i]}){
            if(!std::isfinite(sample))return 2;
            sample*=std::min(1.f,(frames-1-i)/4800.f);
            energy+=sample*sample;peak=std::max(peak,std::abs(sample));output.push_back(sample);
        }
        std::cout<<"profile "<<id<<"  rms "<<std::sqrt(energy/(2*frames))<<std::endl;
        if(!energy)return 3;
    }
    // One common gain for the whole comparison, no per-profile matching.
    std::ofstream out("workshop_ABC.wav",std::ios::binary);
    auto write=[&](uint32_t x,int n=4){while(n--){out.put(char(x&255));x>>=8;}};
    out<<"RIFF";write(36+3*output.size());out<<"WAVEfmt ";write(16);
    write(1,2);write(2,2);write(rate);write(6*rate);write(6,2);write(24,2);
    out<<"data";write(3*output.size());
    for(auto x:output)write(uint32_t(std::lround(8388607.*.84*x/peak)),3);
    return out.good()?0:4;
}
