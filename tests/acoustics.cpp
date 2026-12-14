// Single-note physical audit. Compile against the same libgrand as the renderer.
// All energies are in J. All receiver levels are RMS relative to digital full scale.
#include "grand/piano.hpp"
#include <algorithm>
#include <fstream>
#include <cmath>
#include <iostream>
#include <iomanip>

namespace {
double others(const grand::Piano& p,int played) {
    double sum=0;
    for (int k=21;k<=108;++k) if (k!=played) sum+=p.stringEnergy(k);
    return sum;
}

double level(grand::Piano& p,int ms) {
    float x[512],y[512];
    const int frames=ms*p.sampleRate()/1000;
    double sum=0;
    for (int i=0;i<frames;i+=512) {
        const int n=std::min(frames-i,512);
        p.render(x,y,n);
        for (int j=0;j<n;++j) sum+=double(x[j])*x[j]+double(y[j])*y[j];
    }
    return 10*std::log10(std::max(1.e-30,sum/(2*frames)));
}

void measure(int rate) {
    grand::Settings s;
    s.sampleRate=rate;
    s.gain=.18;
    s.partials=256;
    s.room=s.mechanics=0;
    grand::Piano p(s);
    for (int k:{33,41,48,60,67,81,88,96}) {
        for (int vel:{48,108}) {
            if (rate!=48000 && vel!=108) continue;
            p.reset();
            p.noteOn(k,vel);
            const double level0=level(p,50);
            const auto h=p.lastStrike(k);
            const double total=p.stringEnergy(k)+p.bodyEnergy()+others(p,k);
            const double level1=level(p,150);
            const auto direct=p.stringEnergy(k),sympathetic=others(p,k);
            std::cout<<rate<<','<<k<<','<<vel<<','<<h.energy<<','<<h.peakForce<<','
                     <<1000*h.contactTime<<','<<1000*h.compression<<','<<total/h.energy
                     <<','<<level0<<','<<level1<<','<<direct<<','<<sympathetic<<','
                     <<p.bodyEnergy()<<','<<p.airEnergy()<<','<<1000*h.shankDeflection<<'\n';
        }
    }
}

void pedal(std::ostream& out) {
    grand::Settings s;
    s.partials=256;
    s.room=s.mechanics=0;
    grand::Piano p(s);
    for (int vel:{48,108}) for (int position:{0,48,75,105,127}) {
        p.reset();
        p.control(64,127);
        p.noteOn(60,vel);
        level(p,180);
        p.noteOff(60);
        p.control(64,position);
        const double e0=p.stringEnergy(60);
        out<<vel<<','<<position;
        for (int dt:{10,40,100,150,300}) {
            level(p,dt);
            out<<','<<10*std::log10(std::max(1.e-30,p.stringEnergy(60)/e0));
        }
        out<<'\n';
    }
}
}
int main(int argc,char** argv) {
    if (argc!=2) {std::cerr<<"Usage: acoustics pedal.csv > notes.csv\n";return 1;}
    std::ofstream out(argv[1]);
    if (!out) return 2;
    std::cout<<std::setprecision(9)<<"Hz,key,velocity,hammer_J,peak_N,contact_ms,compression_mm,"
        "retained_50ms,level_0_50,level_50_200,played_J,others_J,body_J,air_J,shank_mm\n";
    for (int rate:{32000,48000,96000}) measure(rate);
    out<<"velocity,CC64,drop10,drop50,drop150,drop300,drop600\n";
    pedal(out);
    out.flush();
    return out && std::cout ? 0 : 3;
}
