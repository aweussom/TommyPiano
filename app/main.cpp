#include "score.hpp"
#include "pending_output.hpp"
#include "grand/presets.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
int live(grand::Settings settings, int device);
void devices();
#endif

namespace {
using score::Frame;
constexpr auto usage=R"(Resonant Grand
  piano presets                       (list recording setups)
  piano demo OUTPUT.wav
  piano resonance OUTPUT.wav           (dry string sympathy test)
  piano note MIDI VELOCITY SECONDS OUTPUT.wav
  piano press MIDI NEWTONS SECONDS OUTPUT.wav
  piano render INPUT.mid OUTPUT.wav
  piano inspect MIDI VELOCITY
  piano bench
  piano live [MIDI_DEVICE_ID]        (Windows, defaults: --rate 32000 --partials 24 --compact-bridge 1)
  piano devices                      (Windows)
Append settings after positional arguments:
  --peak-db -1.5                    (render only, optional whole-file peak in dBFS, -60..-0.1)
  --preset NAME                     (see piano presets, alternative to --voicing)
  --far-mix 0                       (0 near, 1 distant, overrides preset)
  --damper-time .046                (settling of damper felt in seconds, 0..0.2)
  --room-time 1.72                  (late diffuse field decay, 0.4..3 s)
  --voicing bright|warm             (optional, explicit settings always take precedence)
  --rate 48000 --tuning 440 --stretch 1 --unison 1 --partials 128
  --room 0.78 --mechanics 1 --hardness 1 --coupling 1 --decay 1
  --treble 1 --touch 2.04 --far-mics 0 --gain 1 --tail 2.5 --extended-bass 0
  --body-mic .20                    (lower microphone with the near pair, -1..1)
  --threads 1..8                     (offline up to 8, live 1, includes calling thread)
  --compact-bridge 0                 (1 uses 16 interpolated bridge positions)
)";

double number(std::string arg) {
    std::size_t n=0;
    const auto x=std::stod(arg,&n);
    if (!std::isfinite(x) || n!=arg.size()) throw std::invalid_argument("Invalid number: "+arg);
    return x;
}

int integer(const char* arg,int lo,int hi) {
    const double x=number(arg);
    if (x<lo || x>hi || std::floor(x)!=x) throw std::invalid_argument("Integer out of range");
    return int(x);
}

void options(grand::Settings& s,double& tail,int argc,char** argv,int start,double* peakDb=nullptr) {
    // Resolve the instrument before individual overrides, leaving gain,
    // rendering quality, tuning, and the live/offline defaults untouched.
    bool selected=false;
    for (int i=start;i<argc;i+=2) {
        const std::string name=argv[i];
        if (i+1>=argc) throw std::invalid_argument("Missing value: "+name);
        if (name!="--voicing" && name!="--preset") continue;
        if (selected) throw std::invalid_argument("Specify only one --preset or --voicing");
        selected=true;
        const std::string preset=argv[i+1];
        if (name=="--preset") {
            const auto* setup=grand::findPreset(preset);
            if (!setup) throw std::invalid_argument("Unknown preset: "+preset+" (see piano presets)");
            setup->apply(s);
        } else if (preset=="bright") {
            s.hardness=1.94; s.coupling=.97; s.decay=1.28; s.touch=2.1;
            s.bodyMic=.035; s.room=.73; s.treble=1.29; s.mechanics=1.16;
        } else if (preset=="warm") {
            s.hardness=.54; s.coupling=.99; s.decay=1.23; s.touch=2.25;
            s.bodyMic=.51; s.room=.8; s.treble=.48; s.mechanics=1;
        } else throw std::invalid_argument("Unknown voicing: "+preset);
    }
    for (int i=start;i<argc;i+=2) {
        const std::string name=argv[i];
        if (name=="--voicing" || name=="--preset") continue;
        const double x=number(argv[i+1]);
        if (name=="--peak-db" && peakDb && x>=-60 && x<=-.1) *peakDb=x;
        else if (name=="--gain") s.gain=x;
        else if (name=="--body-mic") s.bodyMic=x;
        else if (name=="--threads") s.threads=integer(argv[i+1],1,8);
        else if (name=="--touch") s.touch=x;
        else if (name=="--treble") s.treble=x;
        else if (name=="--compact-bridge") s.compactBridge=integer(argv[i+1],0,1)!=0;
        else if (name=="--far-mics") {
            s.farMics=integer(argv[i+1],0,1)!=0;
            s.farMix=0;
        } else if (name=="--far-mix") { s.farMix=x; s.farMics=false; }
        else if (name=="--damper-time") s.damperTime=x;
        else if (name=="--room-time") s.roomTime=x;
        else if (name=="--rate") s.sampleRate=integer(argv[i+1],32000,192000);
        else if (name=="--partials") s.partials=integer(argv[i+1],16,256);
        else if (name=="--tuning") s.tuning=x;
        else if (name=="--stretch") s.stretch=x;
        else if (name=="--unison") s.unison=x;
        else if (name=="--hardness") s.hardness=x;
        else if (name=="--coupling") s.coupling=x;
        else if (name=="--decay") s.decay=x;
        else if (name=="--extended-bass") s.extendedBass=integer(argv[i+1],0,1)!=0;
        else if (name=="--room") s.room=x;
        else if (name=="--mechanics") s.mechanics=x;
        else if (name=="--tail" && x>=0 && x<=120) tail=x;
        else throw std::invalid_argument("Unknown or invalid setting: "+name);
    }
}

std::filesystem::path filePath(const std::string& name) {
#ifdef _WIN32
    return std::u8string(name.begin(),name.end());
#else
    return name;
#endif
}

score::Song load(const std::filesystem::path& name,int rate) {
    std::ifstream in(name,std::ios::binary|std::ios::ate);
    const auto length=in.tellg();
    if (length<0 || length>64*1024*1024) throw std::runtime_error("Cannot open MIDI file or larger than 64 MiB");
    std::vector<unsigned char> data(static_cast<std::size_t>(length));
    if (!in.seekg(0).read(reinterpret_cast<char*>(data.data()),length))
        throw std::runtime_error("Cannot read MIDI");
    return score::midi(data,rate);
}

void put(std::ofstream& out,std::uint32_t x,int bytes) {
    for (int i=0;i<bytes;++i) { out.put(char(x&255)); x>>=8; }
}

void writeSong(const score::Song& song, grand::Settings s,double tail,const char* file,double peakDb=0) {
    const Frame length=song.end + Frame(std::llround(tail*s.sampleRate));
    if (length>(std::numeric_limits<std::uint32_t>::max()-36)/6)
        throw std::runtime_error("Audio exceeds 4 GiB WAV limit");
    const auto path=filePath(file);
    if (path.extension()!=".wav" && path.extension()!=".WAV")
        throw std::invalid_argument("Expected a .wav output path");
    grand::Piano piano(s);
    output::PendingOutput pending(path);
    // Spool floats until the peak is known. Keep only one block in memory.
    std::fstream master;
    if (peakDb<0) {
        master.exceptions(std::ios::failbit|std::ios::badbit);
        master.open(pending.scratch(),std::ios::binary|std::ios::in|std::ios::out|std::ios::trunc);
    }
    std::ofstream out(pending.path(),std::ios::binary);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    out<<"RIFF"; put(out,36+6*length,4);
    out<<"WAVEfmt "; put(out,16,4); put(out,1,2); put(out,2,2);
    put(out,s.sampleRate,4); put(out,s.sampleRate*6,4); put(out,6,2); put(out,24,2);
    out<<"data"; put(out,6*length,4);
    std::size_t next=0;
    constexpr int block=512;
    float left[block],right[block],peak=0;
    float samples[block*2];
    char data[block*6];
    auto encode=[](char*& dest, double scaled) {
        auto v=std::uint32_t(std::lround(scaled));
        for (int byte=0;byte<3;++byte) { *dest++=char(v&255); v>>=8; }
    };
    Frame progress=Frame(20)*s.sampleRate;
    bool released=false;
    const auto start=std::chrono::steady_clock::now();
    for (Frame pos=0;pos<length;) {
        while (next<song.events.size() && song.events[next].frame<=pos)
            song.events[next++].apply(piano);
        if (!released && pos>=song.end) {
            piano.control(123,0);
            piano.control(121,0);
            released=true;
        }
        Frame limit=released ? length : song.end;
        if (next<song.events.size()) limit=std::min(limit,song.events[next].frame);
        const int n=int(std::min<Frame>(block,limit-pos));
        piano.render(left,right,n);
        char* dest=data;
        int index=0;
        for (int i=0;i<n;++i) for (float a:{left[i],right[i]}) {
            if (!std::isfinite(a)) throw std::runtime_error("Non-finite audio");
            peak=std::max(peak,std::abs(a));
            if (peakDb<0) samples[index++]=a;
            else encode(dest,8388607.f*a);
        }
        if (peakDb<0) master.write(reinterpret_cast<const char*>(samples),index*sizeof(float));
        else out.write(data,6*n);
        pos+=n;
        if (peakDb<0 && pos>=progress) {
            std::cout<<file<<" | "<<pos/s.sampleRate<<" / "<<length/s.sampleRate<<" s"<<std::endl;
            progress+=Frame(20)*s.sampleRate;
        }
    }
    if (peakDb<0) {
        const double scale=peak>0 ? std::pow(10.,peakDb/20)/peak : 1;
        std::cout<<"Input peak "<<20*std::log10(peak)<<" dBFS, constant gain "
                 <<20*std::log10(scale)<<" dB\n";
        master.seekg(0);
        for (Frame pos=0;pos<length;pos+=block) {
            const int count=2*int(std::min<Frame>(block,length-pos));
            master.read(reinterpret_cast<char*>(samples),count*sizeof(float));
            char* dest=data;
            for (int i=0;i<count;++i) encode(dest,8388607.*samples[i]*scale);
            out.write(data,dest-data);
        }
        master.close();
        peak=float(peak*scale);
    }
    out.close();
    pending.publish();
    const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cout<<file<<" | "<<double(length)/s.sampleRate<<" s, "<<s.sampleRate<<" Hz stereo PCM24, peak "
             <<20*std::log10(peak)<<" dBFS | "<<elapsed<<" s render, "<<s.threads<<" CPU thread(s)\n";
}

void inspect(grand::Settings s,int key,int velocity) {
    grand::Piano piano(s);
    const auto k=piano.keyInfo(key);
    piano.noteOn(key,velocity);
    std::array<float,256> l{},r{};
    for (int frames=s.sampleRate/10;frames>0;frames-=256)
        piano.render(l.data(),r.data(),std::min(frames,256));
    const auto event=piano.lastStrike(key);
    auto otherStrings=[&](const grand::Piano& instrument) {
        double energy=0;
        for (int n=s.extendedBass?17:21;n<=108;++n)
            if (n!=key) energy+=instrument.stringEnergy(n);
        return energy;
    };
    std::cout<<key<<" | "<<k.strings<<" strings, "<<k.modes<<" string modes, "
             <<piano.bodyModes()<<" coupled modes\n"
             <<"f0 "<<k.frequency<<" Hz, L "<<k.length*1000<<" mm, T "<<k.tension
             <<" N, B "<<std::scientific<<k.inharmonicity<<std::fixed<<'\n'
             <<"steel core "<<k.coreDiameter*1000<<" mm, copper winding wire "
             <<k.windingDiameter*1000<<" mm, mass "<<k.linearDensity*1000
             <<" g/m, fL "<<k.longitudinal<<" Hz\n"
             <<"hammer "<<k.hammerMass*1000<<" g, "<<std::sqrt(2*event.energy/k.hammerMass)
             <<" m/s, "<<event.energy*1000<<" mJ, peak "<<event.peakForce<<" N\n"
             <<"contact "<<event.contactTime*1000<<" ms, compression "
             <<event.compression*1000<<" mm, impulse "<<event.impulse*1000<<" mN s, shank "<<event.shankDeflection*1000<<" mm\n"
             <<"outer contacts "<<event.shoulderImpulse*1000<<" mN s, "
             <<(event.impulse>0 ? 100*event.shoulderImpulse/event.impulse : 0.)<<"% of impulse\n"
             <<std::scientific<<"at 100 ms: played key "<<piano.stringEnergy(key)
             <<" J, other strings "<<otherStrings(piano)
             <<" J, body with air "<<piano.bodyEnergy()<<" J, estimated air share "
             <<piano.airEnergy()<<" J\n";
    // Repeat without action noise or room to isolate the exchange with
    // other strings. Do not include the air share twice in total energy.
    s.mechanics=s.room=0;
    grand::Piano probe(s);
    for (int sustain:{0,127}) {
        probe.reset();
        probe.control(64,sustain);
        probe.noteOn(key,velocity);
        for (int frames=s.sampleRate/5;frames>0;frames-=256)
            probe.render(l.data(),r.data(),std::min(frames,256));
        const double transferred=otherStrings(probe);
        std::cout<<"at 200 ms, action off, CC64="<<sustain
                 <<" | other strings "<<transferred<<" J, "
                 <<100*transferred/probe.lastStrike(key).energy<<"% of strike energy\n";
    }
}

void bench(grand::Settings s) {
    using Clock=std::chrono::steady_clock;
    constexpr int block=256;
    grand::Piano piano(s);
    int modes=0,strings=0;
    for (int n=s.extendedBass?17:21;n<=108;++n) {modes+=piano.keyInfo(n).modes;strings+=piano.keyInfo(n).strings;}
    std::cout<<strings<<" strings, "<<modes<<" string modes, "<<piano.bodyModes()<<" body modes, "<<(s.compactBridge ? "compact" : "full")<<" bridge, "<<s.sampleRate<<" Hz, "<<block<<" frames/block\n";
    for (int which=0; which<3; ++which) {
        piano.reset();
        if (which) piano.control(64,127);
        if (which==2) for (int n=s.extendedBass?17:21;n<=108;++n) piano.noteOn(n,88);
        else for (int n:{36,43,48,55,60,64,67,72,76,79}) piano.noteOn(n,91);
        const int blocks=(s.sampleRate*3)/block;
        std::vector<double> times(blocks);
        float l[block],r[block];
        double sum=0;
        const auto start=Clock::now();
        for (int i=0;i<blocks;++i) {
            const auto t=Clock::now();
            if (i%32==31) piano.noteOn(80+(i/32)%20,81);
            if (which!=2 && i%32==25 && i>32) piano.noteOff(80+(i/32-1)%20);
            piano.render(l,r,block);
            sum+=l[0]+r[0];
            times[i]=std::chrono::duration<double,std::micro>(Clock::now()-t).count();
        }
        const double wall=std::chrono::duration<double>(Clock::now()-start).count();
        std::sort(times.begin(),times.end());
        std::cout<<(which==0?"10 held":which==1?"10 + sustain":s.extendedBass?"92 + sustain":"88 + sustain")
                 <<" | "<<double(blocks*block)/s.sampleRate/wall<<"x realtime, p99 "
                 <<times[blocks*99/100]<<" us, max "<<times.back()<<" us / "
                 <<1.e6*block/s.sampleRate<<" us, check "<<sum<<std::endl;
    }
}
} // namespace

#ifdef _WIN32
int wmain(int argc,wchar_t** native) try {
    // The narrow Windows entry point loses characters outside the system code page.
    std::vector<std::string> args(argc);
    std::vector<char*> pointers(argc+1);
    auto argv=pointers.data();
    for(int i=0;i<argc;++i){
        const auto utf8=std::filesystem::path(native[i]).u8string();
        args[i].assign(utf8.begin(),utf8.end());
        argv[i]=args[i].data();
    }
#else
int main(int argc,char** argv) try {
#endif
    std::cout<<std::fixed<<std::setprecision(3);
    std::string op=argc>1 ? argv[1] : "--help";
    grand::Settings settings;
    double tail=2.5;
    const int rateIndex=(op=="note" || op=="press")?6:(op=="render" || op=="inspect")?4:(op=="demo" || op=="resonance")?3:2;
    if (op=="presets") {
        std::cout<<"Preset | character | near / far | lower (relative to near) | room | RT60 | pad settling\n";
        for (const auto& p:grand::presets)
            std::cout<<p.name<<" | "<<p.description<<" | "<<1-p.farMix<<" / "<<p.farMix
                     <<" | "<<p.bodyMic<<" | "<<p.room<<" | "<<p.roomTime<<" s | "<<p.damperTime<<" s\n";
        return 0;
    }
    if (op=="--help" || op=="help") {std::cout<<usage; return 0;}
#ifdef _WIN32
    if (op=="devices") { devices();return 0; }
    if (op=="live") {
        // Every dampered string remains a load even on a single strike.
        // Leave the full offline defaults intact for all file exports.
        settings.sampleRate=32000;
        settings.partials=24;
        settings.compactBridge=true;
        const bool midi=argc>2 && argv[2][0]!='-';
        options(settings,tail,argc,argv,midi?3:2);
        return live(settings,midi?integer(argv[2],0,65535):-1);
    }
#endif
    if (argc<rateIndex) throw std::invalid_argument(usage);
    // Conservative default for SMT desktops. Always allow an override.
    settings.threads=int(std::clamp(std::thread::hardware_concurrency()/2,1u,8u));
    double peakDb=0;
    options(settings,tail,argc,argv,rateIndex,op=="render" ? &peakDb : nullptr);
    const int rate=settings.sampleRate;
    if (op=="resonance") {
        settings.room=settings.mechanics=0;
        writeSong(score::resonance(rate),settings,tail,argv[2]);
    }
    else if (op=="bench") bench(settings);
    else if (op=="inspect") inspect(settings,integer(argv[2],settings.extendedBass?17:21,108),integer(argv[3],1,127));
    else if (op=="demo") writeSong(score::demo(rate),settings,tail,argv[2]);
    else if (op=="render") {
        const auto input=filePath(argv[2]),output=filePath(argv[3]);
        if (std::filesystem::exists(output) && std::filesystem::equivalent(input,output))
            throw std::invalid_argument("Input and output must be different");
        writeSong(load(input,rate),settings,tail,argv[3],peakDb);
    } else if (op=="note" || op=="press") {
        const double duration=number(argv[4]);
        if (duration<.001 || duration>600) throw std::invalid_argument("Note duration must be 0.001..600 s");
        const int key=integer(argv[2],settings.extendedBass?17:21,108);
        if (op=="press") {
            const double n=number(argv[3]);
            if (n<.001 || n>18) throw std::invalid_argument("Expected force 0.001..18 N");
            auto song=score::note(rate,key,1,duration);
            song.events.front()={0,1,key,int(std::lround(1000*n))};
            song.end+=Frame(rate/5); // let the key rise before final controller reset
            writeSong(song,settings,tail,argv[5]);
        } else {
            writeSong(score::note(rate,key,integer(argv[3],1,127),duration),settings,tail,argv[5]);
        }
    } else throw std::invalid_argument(usage);
    return 0;
} catch (const std::exception& e) {
    std::cerr<<"piano: "<<e.what()<<'\n';
    return 1;
}
