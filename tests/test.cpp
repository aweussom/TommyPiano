#include "score.hpp"
#include "grand/presets.hpp"
#include "../src/board.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
void require(bool ok,const std::string& msg) {
    if (!ok) throw std::runtime_error(msg);
}
template<class F> void rejects(F run) {
    try { run(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Invalid input accepted");
}

struct Audio {
    std::vector<float> l,r;
    Audio(grand::Piano& p,int samples,int block=512):l(samples),r(samples) {
        for (int i=0;i<samples;i+=block) {
            const auto count=std::min(block,samples-i);
            p.render(l.data()+i,r.data()+i,count);
        }
        for (int i=0;i<samples;++i)
            if (!(std::abs(l[i])<=1 && std::abs(r[i])<=1))
                throw std::runtime_error("Non-finite or out-of-range audio");
    }
    double rms() const {
        double sum=0;
        for (float v:l) sum+=v*v;
        return std::sqrt(sum/l.size());
    }
    double brightness() const {
        double sum=0;
        for (std::size_t i=1;i<l.size();++i) sum+=std::pow(l[i]-l[i-1],2);
        return std::sqrt(sum/l.size())/rms();
    }
    double magnitude(double f,int fs) const {
        double re=0,im=0;
        for (std::size_t i=0;i<l.size();++i) {
            const double a=2*std::numbers::pi*i;
            const double x=l[i]*(1-std::cos(a/l.size()));
            re+=x*std::cos(a*f/fs); im+=x*std::sin(a*f/fs);
        }
        return std::hypot(re,im)/l.size();
    }
};

grand::Settings dry() {
    grand::Settings s;
    s.mechanics=s.room=0;
    return s;
}

void keyboard() {
    rejects([]{auto s=dry();s.tuning=std::numeric_limits<double>::quiet_NaN();grand::Piano p(s);});
    rejects([]{auto s=dry();s.sampleRate=1;grand::Piano p(s);});
    rejects([]{auto s=dry();s.treble=0;grand::Piano p(s);});
    rejects([]{auto s=dry();s.touch=0;grand::Piano p(s);});
    grand::Piano p(dry());
    p.noteOn(20,99); p.noteOn(109,120);
    require(Audio(p,512).rms()==0 && p.activeKeys()==0,"Idle piano");
    int strings=0;
    for (int i=21;i<=108;++i) {
        p.reset();
        const auto info=p.keyInfo(i);
        strings+=info.strings;
        require(info.frequency>p.keyInfo(i-1).frequency && info.modes>0,"Scale order");
        p.noteOn(i,91);
        const Audio a(p,4800);
        require(a.rms()>.001 && a.rms()<.25 && a.l!=a.r,"Stereo level at "+std::to_string(i));
        const double energy=p.stringEnergy(i);
        require(energy>1.e-7 && energy<.05,"Hammer energy at "+std::to_string(i));
    }
    require(strings==230 && p.keyInfo(69).frequency==440,"Keyboard scale");
}

void materialsAndEnergy() {
    grand::Piano p(dry());
    require(p.bodyModes()>1000 && p.bodyEnergy()==0 && p.airEnergy()==0,
            "Uninitialised board or missing acoustic modes");
    const double pi=std::numbers::pi;
    for (int n=21;n<=108;++n) {
        const auto k=p.keyInfo(n);
        const double d=k.coreDiameter,h=k.windingDiameter;
        const double steelMass=7850*pi*d*d/4;
        const double winding=h==0 ? 0 : 8960*pi*h*h/4*std::hypot(1.,pi*(d+h)/h);
        require((n<=40)==(h>0) && std::abs(steelMass+winding-k.linearDensity)<1.e-9,
                "Core and winding mass at "+std::to_string(n));
        const double ideal=std::sqrt(k.tension/k.linearDensity)/(2*k.length);
        const double coreB=pi*pi*202.e9*pi*std::pow(d,4)/(64*k.length*k.length*k.tension);
        require(h>0 ? k.inharmonicity>coreB : std::abs(k.inharmonicity-coreB)<1.e-10,
                "Bending stiffness at "+std::to_string(n));
        require(k.tension>450 && k.tension<1800 && k.inharmonicity>0 &&
                std::abs(ideal*std::sqrt(1+k.inharmonicity)-k.frequency)<1.e-8 &&
                k.longitudinal>k.frequency,"Invalid scale at "+std::to_string(n));
    }
    for (int n : {24,36,48,60,72,84,96}) {
        grand::Impact soft{};
        for (int velocity : {40,112}) {
            p.reset();
            p.noteOn(n,velocity);
            Audio(p,1920);
            const auto h=p.lastStrike(n);
            double energy=p.bodyEnergy();
            for (int k=21;k<=108;++k) energy+=p.stringEnergy(k);
            require(energy>0 && energy<h.energy && p.airEnergy()>0 &&
                    p.airEnergy()<p.bodyEnergy(),"Energy transfer at "+std::to_string(n));
            require(h.impulse>0 && h.contactTime>.0002 && h.contactTime<.010 &&
                    h.impulse<=h.contactTime*h.peakForce && h.compression>0 &&
                    h.compression<.002 && h.shankDeflection>0 && h.shankDeflection<.004,"Felt contact at "+std::to_string(n));
            require(h.shoulderImpulse>=0 && h.shoulderImpulse<h.impulse,
                    "Invalid distribution of contact force at "+std::to_string(n));
            if (velocity==40) soft=h;
            else require(h.shoulderImpulse/h.impulse>soft.shoulderImpulse/soft.impulse &&
                         h.compression>soft.compression &&
                         h.peakForce/h.compression>2*soft.peakForce/soft.compression,
                         "Missing nonlinear crown at "+std::to_string(n));
        }
    }
    p.reset();
    require(p.lastStrike(60).energy==0 && p.airEnergy()==0 && p.bodyEnergy()==0,
            "Strike or pressure history survived reset");
    auto isolated=dry();
    isolated.coupling=0;
    grand::Piano freeStrings(isolated);
    freeStrings.noteOn(60,112);
    require(Audio(freeStrings,4800).rms()==0 && freeStrings.stringEnergy(60)>0 &&
            freeStrings.bodyEnergy()==0 && freeStrings.airEnergy()==0,
            "Direct signal bypassed the disconnected bridge");
}

void microphonePosition() {
    auto s=dry();
    grand::Piano nearField(s);
    s.farMics=true;
    grand::Piano farField(s);
    for (const int n : {21,48,60,79,84,95,100,105,108}) {
        nearField.reset(); farField.reset();
        nearField.noteOn(n,98);
        farField.noteOn(n,98);
        const Audio a(nearField,4800),b(farField,4800);
        require(nearField.stringEnergy(n)==farField.stringEnergy(n) &&
                nearField.bodyEnergy()==farField.bodyEnergy() &&
                nearField.airEnergy()==farField.airEnergy(),
                "Changing receivers changed mechanical motion");
        require(a.l!=b.l && a.r!=b.r && b.rms()>.0001 &&
                std::all_of(b.l.begin(),b.l.begin()+48,[](float x){return x==0;}),
                "Invalid pressure at distant pair");
    }
}

void pitch() {
    for (auto rate:{32000,44100,48000,96000,192000}) {
        auto s=dry();
        s.sampleRate=rate; s.tuning=rate==44100 ? 432 : 440;
        grand::Piano p(s);
        p.noteOn(69,88);
        const Audio a(p,rate/2);
        const double f=s.tuning;
        const double peak=a.magnitude(f,rate);
        require(peak>.005 && peak>3*a.magnitude(f-4,rate) && peak>3*a.magnitude(f+4,rate),
                "A4 fundamental at "+std::to_string(rate));
    }
    grand::Piano p(dry());
    p.noteOn(60,106);
    const auto c=p.keyInfo(60);
    const Audio a(p,36000);
    const double f=c.frequency*7;
    const double stiff=f*std::sqrt((1+49*c.inharmonicity)/(1+c.inharmonicity));
    require(a.magnitude(stiff,48000)>3*a.magnitude(f,48000),"Stretched seventh partial");
}

void action() {
    grand::Piano p(dry());
    p.keyForce(60,.2);
    require(Audio(p,2400).rms()==0 && p.keyTravel(60)==0,"Sub-threshold pressure");
    p.keyForce(60,4.);
    require(Audio(p,480).rms()==0 && p.keyTravel(60)>0,"Key travel before strike");
    Audio(p,4200);
    require(p.keyTravel(60)==.01 && p.stringEnergy(60)>1.e-5,"Escapement");
    const double e=p.stringEnergy(60);
    p.keyForce(60,0);
    Audio(p,15000);
    require(p.keyTravel(60)==0 && p.stringEnergy(60)<e*.01,"Key return and damping");
    p.keyForce(60,10);
    Audio(p,4680);
    require(p.stringEnergy(60)>e,"Key repetition and force response");
}

void attacks() {
    grand::Piano p(dry());
    p.noteOn(60,34);
    const Audio pp(p,9600);
    p.reset();p.noteOn(60,112);
    const Audio ff(p,9600);
    require(ff.rms()>pp.rms()*3,"Dynamic range");
    require(ff.brightness()>pp.brightness()*1.14,"Velocity changes spectral balance");
    const auto before=p.stringEnergy(60);
    p.noteOff(60);p.noteOn(60,86);
    require(before>0 && before==p.stringEnergy(60),"Restrike discarded string energy");
    p.reset();p.control(67,127);p.noteOn(60,112);
    require(Audio(p,9600).rms()<.94*ff.rms(),"Una corda");
    p.reset();p.noteOn(60,112);
    const Audio split(p,9600,37);
    require(split.l==ff.l && split.r==ff.r,"Audio depends on buffer boundaries");
}

void pedals() {
    grand::Piano p(dry());
    const auto release=[&](int pedal) {
        p.reset();p.control(64,pedal);p.noteOn(60,90);
        Audio(p,5000);
        p.noteOn(60,0);
        Audio(p,12000);
        return p.stringEnergy(60);
    };
    const double off=release(0), half=release(75), open=release(127);
    require(off<half*.1 && half<.4*open,"Half-pedal damping");
    p.reset();p.noteOn(60,99);p.control(66,127);p.noteOn(63,99);
    Audio(p,4000);
    p.control(123,0);
    Audio(p,18000);
    require(p.stringEnergy(60)>100*p.stringEnergy(63),"Sostenuto latch");
    const double held=p.stringEnergy(60);
    p.control(66,0);
    Audio(p,26000);
    // Other strings can still drive this note through the bridge.
    require(p.stringEnergy(60)<held*1.e-7,"Incomplete damper closure");
    p.reset();p.noteOn(93,92);
    Audio(p,600);p.noteOff(93);Audio(p,4800);
    const double tail=p.stringEnergy(93);
    p.reset();p.noteOn(93,92);Audio(p,5400);
    require(tail==p.stringEnergy(93) && tail>0,"Undamped treble");
}

void damperContact() {
    grand::Piano p(dry());
    auto remaining=[&](int vel,int cc,int recapture) {
        p.reset();
        p.control(64,127);
        p.noteOn(60,vel);
        Audio(p,8640);
        const double initial=p.stringEnergy(60);
        p.noteOff(60);
        p.control(64,cc);
        if (recapture) {
            Audio(p,recapture);
            p.control(64,127);
        }
        Audio(p,7200-recapture);
        return p.stringEnergy(60)/initial;
    };
    const double quiet=remaining(48,75,0),loud=remaining(108,75,0);
    require(quiet>2*loud && loud>0 && quiet<1,
            "Half-pedal gap is insensitive to vibration amplitude");
    const double closed=remaining(108,0,0),early=remaining(108,0,144);
    const double late=remaining(108,0,960),open=remaining(108,127,0);
    require(closed<.01*late && late<.65*early && early>.8*open,
            "Damper travel or pedal recapture lost");
}

void flexibleContact() {
    // Isolate integration of the felt, shank and string from the
    // external room, bearing loads and the finite radiation bandwidth.
    auto s=dry();
    s.coupling=0;
    s.partials=32;
    grand::Impact reference{};
    for (int rate : {96000,32000,44100,48000,192000}) {
        s.sampleRate=rate;
        grand::Piano p(s);
        p.noteOn(60,108);
        Audio(p,rate/40);
        const auto h=p.lastStrike(60);
        if (rate==96000) reference=h;
        require(h.shankDeflection>1.e-5 && h.shankDeflection<.003 &&
                std::abs(h.peakForce/reference.peakForce-1)<.025 &&
                std::abs(h.impulse/reference.impulse-1)<.025 &&
                std::abs(h.shoulderImpulse/reference.shoulderImpulse-1)<.03 &&
                std::abs(h.shankDeflection/reference.shankDeflection-1)<.03,
                "Felt or flexible shank depends on audio rate "+std::to_string(rate));
    }
}

void resonance() {
    auto s=dry();
    for (int coupled:{0,1}) {
        s.coupling=coupled;
        grand::Piano p(s);
        p.control(64,127); p.noteOn(48,106);
        require(p.activeKeys()==88,"Sustain did not lift dampers");
        Audio(p,15000);
        const auto octave=p.stringEnergy(60);
        std::cout<<"Sympathetic C4 energy at coupling "<<coupled<<" = "<<octave<<" J\n";
        require(coupled ? octave>1.e-9 : octave==0,"Sympathetic resonance");
    }
}

void coupledScale() {
    grand::Piano piano(dry());
    auto transfer=[&](int strength,int pedal) {
        piano.reset();
        piano.control(64,pedal);
        piano.noteOn(60,strength);
        Audio(piano,9600);
        double damped=0,other=0;
        for (int n=21;n<=108;++n) if (n!=60) {
            const double e=piano.stringEnergy(n);
            if (n<90) damped+=e;
            other+=e;
        }
        const double strike=piano.lastStrike(60).energy;
        require(other+piano.bodyEnergy()+piano.stringEnergy(60)<strike,
                "Passive exchange added energy");
        // Even closed dampers are a finite load. Removing the unplayed
        // strings from the loop would make this energy identically zero.
        require(damped>strike*1.e-5 && piano.activeKeys()==88,"Inactive dampered strings");
        return other;
    };
    const double soft=transfer(52,0),forte=transfer(108,0),lifted=transfer(108,127);
    require(forte>5*soft && lifted>10*forte,"Weak sympathy or missing pedal contrast");

    // Re-pedalling must preserve this residual state at the control boundary.
    piano.control(64,0);
    Audio(piano,4800);
    const double before=piano.stringEnergy(48);
    piano.control(64,127);
    require(before>0 && before==piano.stringEnergy(48),"Repedalling reset a vibrating wire");

    auto s=dry();
    s.touch=1.5;
    grand::Piano lighter(s);
    lighter.noteOn(60,52);
    piano.reset();
    piano.noteOn(60,52);
    require(lighter.lastStrike(60).energy>piano.lastStrike(60).energy,"MIDI touch calibration");
    piano.reset(); lighter.reset();
    piano.keyForce(60,4.);
    lighter.keyForce(60,4.);
    require(Audio(piano,4200).l==Audio(lighter,4200).l,"MIDI mapping changed the physical key");
}

void silentLift() {
    // Exercise the first pair from the dry demonstration. Match the times
    // in the actual event sequence at a different sample rate.
    auto s=dry();
    s.sampleRate=32000; s.partials=32; s.compactBridge=true;
    grand::Piano piano(s);
    const auto demo=score::resonance(s.sampleRate);
    auto next=demo.events.begin();
    score::Frame pos=0;
    auto runUntil=[&](int ms) {
        const auto limit=score::Frame(ms)*32;
        while (next!=demo.events.end() && next->frame<=limit) {
            require(next->frame>=pos,"Unordered resonance demonstration");
            if (next->frame>pos) Audio(piano,int(next->frame-pos));
            pos=next->frame;
            next++->apply(piano);
        }
        if (pos<limit) Audio(piano,int(limit-pos));
        pos=limit;
    };
    runUntil(1200);
    const double normal=piano.stringEnergy(60);
    runUntil(3590);
    for (int n:{60,67,72,76,79})
        require(piano.lastStrike(n).energy==0 && piano.stringEnergy(n)==0,
                "Silent lift triggered a hammer");
    runUntil(4200);
    require(piano.lastStrike(60).energy==0 && piano.stringEnergy(60)>100*normal &&
            piano.stringEnergy(60)>1.e-10,"Silent octave did not respond");
}

void bridgeResolution() {
    // At low partial counts the full operator still resolves a position
    // per note. The live option changes mobility but retains all strings.
    auto s=dry();
    s.sampleRate=32000;
    s.partials=24;
    grand::Piano full(s);
    s.compactBridge=true;
    grand::Piano compact(s);
    for (auto* p : {&full,&compact}) {
        p->noteOn(59,90);
        Audio(*p,1800);
        require(p->activeKeys()==88 && p->stringEnergy(60)>0 && p->bodyEnergy()>0,
                "String coupling lost in a reduced configuration");
    }
    require(full.stringEnergy(59)!=compact.stringEnergy(59) &&
            full.keyInfo(59).modes==compact.keyInfo(59).modes,
            "Bridge sampling is not independent of partial count");
}

void stress() {
    grand::Settings s;
    s.sampleRate=32000; s.coupling=1.5; s.hardness=2; s.decay=2;
    grand::Piano p(s);
    p.control(64,127);
    for (int n=21;n<=108;++n) p.noteOn(n,127);
    Audio(p,6400);
    double start=0,end=0;
    for (int n=21;n<=108;++n) start+=p.stringEnergy(n);
    Audio(p,22000);
    for (int n=21;n<=108;++n) end+=p.stringEnergy(n);
    require(start>0 && start<11 && end<start,"Energy grew without a new strike");
    for (int j=0;j<20;++j) {
        p.noteOn(22,127);p.noteOn(106,127);
        Audio(p,800);
    }
    p.control(120,0);
    require(Audio(p,6000).rms()==0,"Panic did not clear tails");
}

void extendedBass() {
    auto s=dry();
    s.extendedBass=true;
    grand::Piano p(s);
    p.noteOn(16,87);
    require(!p.activeKeys() && p.keyInfo(16).strings==0,"Invalid extension key");
    p.noteOn(17,45);
    require(p.keyInfo(17).frequency<22 && p.keyInfo(17).frequency>21,
            "Extended scale does not start on F0");
    require(Audio(p,20000).rms()>.0001 && p.stringEnergy(17)>0,"Silent F0");
    p.control(64,127);
    require(p.activeKeys()==92,"Extended damper count");
}

void propagation() {
    // Compare the shared transform path against a direct time sum
    // including the delayed state and differences across hop edges.
    for (int fs : {32000,44100,48000,88200,96000,192000}) {
        const int delay=int(std::lround(.015*fs));
        grand::detail::Flight field(3,4,fs,delay);
        using Signals=grand::detail::Flight::Signals;
        std::vector<std::array<double,4>> reference(3*delay+99);
        std::vector<float> h(delay);
        const int events[]={5,31,32,63,64,127,128,255,256,delay-1,delay,delay+1};
        reference[delay+21].fill(.125);
        for (int o=0;o<4;++o) for (int k=0;k<3;++k) {
            for (int i=0;i<delay;++i) h[i]=i<fs/500+o ? 0.f :
                float(std::cos(.3*i+.17*k+.5*o)*.002);
            field.setKernel(o,k,h.data());
            for (int n : events)
                for (int i=0;i<delay;++i)
                    reference[n+i][o]+=double(h[i])*double(k+1);
        }
        for (int pass=0;pass<2;++pass) {
            field.reset();
            for (int t=0;t<int(reference.size());++t) {
                bool excite=false;
                for (int n : events)
                    excite|=n==t;
                const float f=excite ? 1.f : 0.f,x[]={f,2*f,3*f};
                Signals tail{};
                if (t==21) tail.fill(.125f);
                const auto y=field.step(x,tail);
                for (int o=0;o<4;++o) {
                    const double expected=reference[t][o]-(t ? reference[t-1][o] : 0.);
                    require(std::abs(y[o]-expected)<2.e-8 &&
                            (t>=5+fs/500+o || y[o]==0),"Flight delay, overlap or reset");
                }
            }
        }
    }
}

void roomWaves() {
    // At low frequencies the two receivers are only a small fraction
    // of a wavelength apart, even in a diffuse late field.
    for (bool far:{false,true}) {
        grand::detail::Room room(48000,far);
        auto response=[&] {
            std::vector<std::complex<double>> y;
            for (int i=0;i<24000;++i) {
                grand::detail::Stereo source{i==0 ? 1.f : 0.f,i==0 ? .7f : 0.f};
                auto v=room.step({},source,.75f);
                y.emplace_back(v.l,v.r);
            }
            return y;
        };
        auto y=response();
        room.reset();
        require(response()==y,"Room aperture taps survived reset");
        auto ratio=[&](int from,int to) {
            double mid=0,side=0;
            for (int f=from; f<=to; f+=17) {
                std::complex<double> m{},s{};
                for (int i=2400;i<24000;++i) {
                    const auto phase=std::polar(1.,i*(2*std::numbers::pi*f/48000));
                    m+=phase*(y[i].real()+y[i].imag());
                    s+=phase*(y[i].real()-y[i].imag());
                }
                mid+=std::norm(m);
                side+=std::norm(s);
            }
            return side/mid;
        };
        const double low=ratio(55,145),high=ratio(1000,2200);
        require(low<.12 && high>.25 && high>6*low,"Incorrect spatial coherence of reflections");
    }
}

void radiation() {
    grand::Piano p;
    p.control(64,127);
    const Audio pedal(p,12000);
    require(pedal.rms()>.00001 && pedal.rms()<.008,"Pedal mechanism level");
    p.reset();
    p.noteOn(60,77);
    const Audio first(p,6000);
    p.reset();
    p.noteOn(60,77);
    const Audio second(p,6000,77);
    require(first.l==second.l && first.r==second.r,"Room or propagation reset");
    double total=0, mid=0, side=0;
    for (int n : {38,49,56,62,70,75,78,82,85,87,90,96}) {
        p.reset();
        p.noteOn(n,75);
        const Audio a(p,14400);
        double mono=0,stereo=0;
        for (std::size_t j=0;j<a.l.size();++j) {
            double l=a.l[j],r=a.r[j];
            mono+=(l+r)*(l+r);
            side+=(l-r)*(l-r);
            stereo+=l*l+r*r;
        }
        require(mono>.07*stereo,"Excessive cancellation in mono");
        total+=stereo;
        mid+=mono;
    }
    require(side>.29*total && mid>.5*total,"Stereo projection has collapsed");
}

void onsetAndSpace() {
    // At a fresh strike, the first two milliseconds after acoustic arrival
    // must not carry a full-scale partial or a keybed impulse.
    for (const int rate : {32000,48000,96000}) {
        grand::Settings s;
        s.sampleRate=rate;
        grand::Piano p(s);
        for (int n=21;n<=108;++n) {
            // Cover the full keyboard at 48 kHz. Also check the transition
            // to the undamped register at the two other sample rates.
            if (rate!=48000 && n!=60 && n!=69 && (n<81 || n>96)) continue;
            for (int velocity : {30,65,108}) {
                p.reset();
                p.noteOn(n,velocity);
                const Audio a(p,rate*60/1000);
                auto power=[&](int from,int to) {
                    const int start=rate*from/1000,end=rate*to/1000;
                    double sum=0;
                    for (int i=start;i<end;++i)
                        sum+=a.l[i]*a.l[i]+a.r[i]*a.r[i];
                    return sum/(end-start);
                };
                require(power(0,1)==0 && power(2,4)<.16*power(10,60),
                        "Excessive initial transient at "+std::to_string(n)+
                        " velocity "+std::to_string(velocity)+" rate "+std::to_string(rate));
            }
        }
    }

    // A very light treble strike must still be a pitched note. Compare
    // mechanically identical runs except for the action/rail contribution.
    auto withoutRoom=dry();
    grand::Piano strings(withoutRoom);
    withoutRoom.mechanics=1;
    grand::Piano complete(withoutRoom);
    for (int n : {86,93,96,100,105,107,108}) {
        for (auto* piano : {&strings,&complete}) {
            piano->reset();
            piano->noteOn(n,30);
        }
        const Audio tone(strings,4800),full(complete,4800);
        double noise=0,signal=0;
        for (std::size_t i=0;i<tone.l.size();++i) {
            noise+=std::pow(full.l[i]-tone.l[i],2)+std::pow(full.r[i]-tone.r[i],2);
            signal+=tone.l[i]*tone.l[i]+tone.r[i]*tone.r[i];
        }
        require(noise<.12*signal,"Keybed masks treble at "+std::to_string(n));
    }

    // The local pressure response should not gate the existing wave at a
    // fast retrigger. Compare the first 3.5 ms to an uninterrupted wave,
    // including the propagation delay and start of the second contact.
    grand::Piano p(dry()),reference(dry());
    for (auto* piano : {&p,&reference}) {
        piano->noteOn(84,84);
        Audio(*piano,864);
    }
    p.noteOn(84,48);
    const Audio repeat(p,168), sustained(reference,168);
    double diff=0,energy=0;
    for (std::size_t i=0;i<repeat.l.size();++i) {
        diff+=std::pow(repeat.l[i]-sustained.l[i],2)+std::pow(repeat.r[i]-sustained.r[i],2);
        energy+=sustained.l[i]*sustained.l[i]+sustained.r[i]*sustained.r[i];
    }
    require(sustained.rms()>.001 && diff<.01*energy,
            "Retrigger interrupted the previous pressure wave");

    auto s=dry();
    grand::Piano close(s);
    s.room=.68;
    grand::Piano room(s);
    for (auto* piano : {&close,&room}) piano->noteOn(62,78);
    const Audio a(close,9600),b(room,9600);
    require(std::equal(a.l.begin(),a.l.begin()+300,b.l.begin()),
            "Room arrived before first reflection");
    close.noteOff(62);room.noteOff(62);
    Audio(close,9600);Audio(room,9600);
    const Audio dryTail(close,12000),wetTail(room,12000);
    require(wetTail.rms()>.0001 && wetTail.rms()>4*dryTail.rms() && wetTail.rms()<b.rms(),
            "Missing or excessive room tail");
}

void steelPartials() {
    // Listen only to harmonics of the played note. Broadband key noise
    // must not let an almost sinusoidal high note pass this test.
    grand::Piano p(dry());
    for (int n : {79,81,84,86,88}) {
        const auto info=p.keyInfo(n);
        auto harmonics=[&](int velocity) {
            p.reset();
            p.noteOn(n,velocity);
            Audio(p,240);
            Audio a(p,3840);
            auto power=[&](int k) {
                const double b=info.inharmonicity;
                const double f=info.frequency*k*std::sqrt((1+k*k*b)/(1+b));
                const double l=a.magnitude(f,48000);
                a.l.swap(a.r);
                const double r=a.magnitude(f,48000);
                a.l.swap(a.r);
                return l*l+r*r;
            };
            return (power(2)+power(3)+power(4))/power(1);
        };
        const double quiet=harmonics(40),strong=harmonics(112);
        require(strong>.012 && strong<1 && strong>quiet*3.5,
                "Lost velocity-dependent treble harmonics at "+std::to_string(n));
    }
}

// Track H1 in both channels after the first wavefront and again in
// sustain. The phase difference between two overlapping windows is
// independent of the fixed propagation phase at the microphones.
void treblePitchDrift() {
    grand::Piano p(dry());
    constexpr int framesPerMs=48, shift=10*framesPerMs;
    for (int n : {79,81,84,86,88,91,96,100,107}) {
        const double f=p.keyInfo(n).frequency;
        const double step=2*std::numbers::pi*f/48000;
        for (int velocity : {40,65,90,112}) {
            p.reset();
            p.noteOn(n,velocity);
            const Audio a(p,180*framesPerMs);
            auto frequency=[&](int from,int to) {
                auto project=[&](const std::vector<float>& channel,int offset) {
                    const int length=(to-from)*framesPerMs;
                    std::complex<double> z{};
                    for (int i=0;i<length;++i) {
                        const int t=from*framesPerMs+i+offset;
                        const double w=1-std::cos(2*std::numbers::pi*i/(length-1));
                        z+=w*channel[t]*std::polar(1.,-step*t);
                    }
                    return z;
                };
                std::complex<double> phase{};
                for (auto channel : {&a.l,&a.r})
                    phase+=std::conj(project(*channel,0))*project(*channel,shift);
                return f+std::arg(phase)*48000/(2*std::numbers::pi*shift);
            };
            const double cents=1200*std::log2(frequency(15,55)/frequency(115,170));
            require(std::abs(cents)<1.7,"Treble pitch sweep at "+std::to_string(n)
                    +" velocity "+std::to_string(velocity));
        }
    }
}

void trebleBalance() {
    auto s=dry();
    grand::Piano flat(s);
    s.treble=.45;
    grand::Piano mellow(s);
    for (int n : {48,96}) {
        flat.reset(); mellow.reset();
        flat.noteOn(n,75); mellow.noteOn(n,75);
        const Audio a(flat,4800),b(mellow,4800);
        require(flat.stringEnergy(n)==mellow.stringEnergy(n),"Voicing changed string work");
        // Compare the fundamental. A microphone shelf also affects
        // the high partials of a bass string, even with no key noise.
        const double f=flat.keyInfo(n).frequency;
        const double ratio=b.magnitude(f,48000)/a.magnitude(f,48000);
        require(n==48 ? std::abs(ratio-1)<.01 : ratio<.85,"Treble radiation balance");
    }
}

void damperReturn() {
    grand::Piano p(dry());
    double bass=0;
    for (int n:{33,48,60,70}) {
        p.reset();p.noteOn(n,100);
        Audio(p,7200);
        const double before=p.stringEnergy(n);
        p.noteOff(n);
        Audio(p,960);
        const double early=p.stringEnergy(n)/before;
        Audio(p,1440);
        const double falling=p.stringEnergy(n)/before;
        Audio(p,4800);
        const double late=p.stringEnergy(n)/before;
        require(early>.35 && early<1.01 && falling<early && falling>.009 &&
                late<falling*.15,"Abrupt or ineffective damper return "+std::to_string(n));
        if (n==33) bass=falling;
        if (n==60) require(bass>2*falling,"Missing register-dependent damper travel");
    }
}

void residualMotion() {
    // At equal travel, extending the time needed to seat the footprint
    // must preserve energy in the string, the plate and the rest of the
    // instrument. Disable room, action noise and pedal for this check.
    for (double v:{-.01,.201}) rejects([&]{auto s=dry();s.damperTime=v;grand::Piano invalid(s);});
    auto measure=[](double time) {
        grand::Settings s;
        grand::findPreset("stage")->apply(s);
        s.damperTime=time;
        s.room=s.mechanics=0;
        s.partials=256;
        grand::Piano p(s);
        p.noteOn(60,100);
        Audio(p,7200);
        const auto initial=p.stringEnergy(60);
        p.noteOff(60);
        std::array<double,3> sum{};
        for (int bin=0;bin<15;++bin) {
            Audio(p,480);
            if (bin<5) continue;
            sum[0]+=p.stringEnergy(60);
            sum[1]+=p.bodyEnergy();
            for (int n=21;n<=108;++n) if (n!=60) sum[2]+=p.stringEnergy(n);
        }
        Audio(p,16800);
        require(p.stringEnergy(60)<initial*.001,"Released key left ringing");
        return sum;
    };
    const auto fast=measure(0),settling=measure(.105);
    require(settling[0]>fast[0]*1.4 && settling[1]>fast[1] && settling[2]>fast[2],
            "Felt seating lost the residual vibration");
}

void recordingPresets() {
    require(!grand::findPreset("invalid"),"Unknown preset accepted");
    for (const auto& preset:grand::presets) {
        grand::Settings s;
        s.sampleRate=192000; s.partials=256; s.extendedBass=true; s.gain=.15;
        require(grand::findPreset(preset.name)==&preset,"Ambiguous preset name");
        preset.apply(s);
        require(s.sampleRate==192000 && s.partials==256 && s.extendedBass && s.gain==.15,
                "Preset changed render quality, gain or instrument range");
        grand::Piano p(s);
        p.noteOn(59,104);
        require(Audio(p,3840).rms()>1.e-6,"Silent preset at 192 kHz");
    }
    for (double v:{-.1,1.1}) rejects([&]{grand::Settings s; s.farMix=v; grand::Piano p(s);});
    for (double v:{.1,3.2}) rejects([&]{grand::Settings s; s.roomTime=v; grand::Piano p(s);});
    grand::Settings s;
    grand::findPreset("chamber")->apply(s);
    s.gain=.12;
    const double blend=s.farMix;
    grand::Piano mixed(s);
    s.farMix=0;
    grand::Piano close(s);
    s.farMics=true;
    grand::Piano farField(s);
    s.farMics=false; s.farMix=1;
    grand::Piano remote(s);
    for (auto* p:{&mixed,&close,&farField,&remote}) p->noteOn(44,95);
    const int count=6500;
    Audio ab(mixed,count),a(close,count),b(farField,count),end(remote,count);
    require(end.l==b.l && end.r==b.r,"Far mix endpoint differs from farMics");
    double error=0, signal=0;
    for (int i=0;i<count;++i) {
        error+=std::pow(ab.l[i]-(1-blend)*a.l[i]-blend*b.l[i],2);
        error+=std::pow(ab.r[i]-(1-blend)*a.r[i]-blend*b.r[i],2);
        signal+=ab.l[i]*ab.l[i]+ab.r[i]*ab.r[i];
    }
    require(signal>1.e-6 && error<signal*1.e-8 &&
            mixed.bodyEnergy()==farField.bodyEnergy(),"Mixed pressure differs from independent microphones");
    mixed.reset(); mixed.noteOn(44,95);
    Audio second(mixed,count,71);
    require(ab.l==second.l && ab.r==second.r,"Mixed room reset or block size changed audio");
}

void lowerReceiver() {
    auto s=dry();
    s.bodyMic=0;
    grand::Piano pair(s);
    s.bodyMic=.4;
    grand::Piano add(s);
    s.bodyMic=-.4;
    grand::Piano subtract(s);
    s.bodyMic=1.1;
    rejects([&]{grand::Piano invalid(s);});
    for (auto* p:{&pair,&add,&subtract}) p->noteOn(33,93);
    Audio a(pair,9600),b(add,9600),c(subtract,9600);
    require(pair.stringEnergy(33)==add.stringEnergy(33) &&
            pair.bodyEnergy()==subtract.bodyEnergy(),"Receiver changed the instrument");
    double total=0,error=0,side=0;
    for (std::size_t i=0;i<a.l.size();++i) {
        const double dl=b.l[i]-a.l[i],dr=b.r[i]-a.r[i];
        total+=dl*dl;
        error+=std::pow(dl+c.l[i]-a.l[i],2);
        side+=std::pow(dl-dr,2);
    }
    require(total>1.e-5 && error<total*1.e-5 && side<total*1.e-5,
            "Incorrect lower microphone polarity or stereo routing");
}

void repetitions() {
    auto play=[](int block) {
        grand::Piano p;
        p.control(64,127);
        std::vector<float> signal;
        for (int i=0;i<10;++i) {
            p.noteOn(55,51+7*i);
            p.noteOn(84,46+8*i);
            Audio a(p,4200,block);
            p.noteOff(55);p.noteOff(84);
            p.control(64,0);
            Audio b(p,300,block);
            p.control(64,127);
            signal.insert(signal.end(),a.l.begin(),a.l.end());
            signal.insert(signal.end(),b.r.begin(),b.r.end());
            require(p.stringEnergy(55)<.10 && p.stringEnergy(84)<.10,
                    "Unbounded energy on a repeated strike");
        }
        const double before=p.stringEnergy(55)+p.stringEnergy(84);
        p.control(64,0);
        Audio(p,26000,block);
        // A slowly seating pad has two decay slopes. Check the residual
        // motion at 542, 625 and 750 ms instead of sampling one instant.
        const double early=p.stringEnergy(55)+p.stringEnergy(84);
        Audio(p,4000,block);
        const double middle=p.stringEnergy(55)+p.stringEnergy(84);
        Audio(p,6000,block);
        const double late=p.stringEnergy(55)+p.stringEnergy(84);
        require(before>1.e-6 && early<before*1.e-6 && middle<before*1.e-7 &&
                late<before*1.e-8 && late<middle && middle<early,
                "Repeated strikes did not decay after damper closure");
        return signal;
    };
    require(play(256)==play(59),"Repedalling depends on render block size");
}

void silence() {
    grand::Piano p;
    p.noteOn(60,77);
    Audio(p,8192);
    p.noteOff(60);
    Audio(p,48000*10);
    require(!p.activeKeys() && Audio(p,1024).rms()==0,"Tail did not retire");
    p.noteOn(60,77);
    require(Audio(p,8192).rms()>0,"Wake from idle");
}

void parallelRender() {
    {
        grand::Settings s;
        s.room=.8;
        s.farMix=.29;
        s.compactBridge=true;
        s.partials=24;
        grand::Piano idle(s),reference(s);
        // An unrendered key force cancelled by CC123 enters the complete
        // solver with zero initial motion. Compare the subsequent attack.
        reference.keyForce(61,1);
        for (auto* p:{&idle,&reference}) {
            p->control(123,0);
            p->control(66,127);
            p->control(64,0);
            require(Audio(*p,1411,127).rms()==0,"Neutral controls generated audio");
            p->control(121,0);
            p->noteOn(44,100);
        }
        const Audio a(idle,7101,127),b(reference,7101,512);
        require(a.l==b.l && a.r==b.r && a.rms()>0,"Controller pre-roll changed the attack");
        idle.reset();
        idle.control(121,0);
        Audio silence(idle,s.sampleRate/2+17);
        require(!idle.activeKeys() && silence.rms()==0,"Empty scale did not retire");
    }
    for (int n:{0,9}) {
        grand::Settings s;
        s.threads=n;
        rejects([&]{grand::Piano invalid(s);});
    }
    for (bool compact:{false,true}) {
        auto play=[=](int threads,int block) {
            grand::Settings s;
            s.threads=threads;
            s.extendedBass=!compact;
            s.compactBridge=compact;
            s.partials=compact ? 24 : 256;
            s.room=compact ? 0 : .7;
            if (!compact) {
                s.hardness=1.32;
                s.coupling=.98;
                s.decay=1.34;
                s.room=.82;
                s.bodyMic=.36;
                s.farMix=.21;
                s.gain=.18;
            }
            s.sampleRate=compact ? 32000 : 48000;
            grand::Piano p(s);
            std::vector<float> output;
            auto run=[&](int count) {
                Audio a(p,count,block);
                output.insert(output.end(),a.l.begin(),a.l.end());
                output.insert(output.end(),a.r.begin(),a.r.end());
            };
            run(3);
            // An exposed treble attack detects rounding differences between workers.
            p.noteOn(70,100);
            run(7200);
            p.reset();
            p.control(64,92);
            for (int n:{17,28,47,51,60,78,108}) p.noteOn(n,109);
            p.keyForce(61,14);
            run(1259);
            p.control(66,127);
            p.noteOff(47);
            p.noteOn(60,77);
            run(3);
            p.control(64,0);
            run(2183);
            p.reset();
            run(113);
            p.noteOn(35,97);
            run(2467);
            return output;
        };
        const auto reference=play(1,512);
        // The per-sample barrier needs a runnable CPU for each worker.
        const auto limit=std::clamp(std::thread::hardware_concurrency(),2u,8u);
        for (unsigned n=2;n<=limit;++n)
            require(play(int(n),n==3 ? 5 : 123)==reference,"Worker count changed stereo output");
    }
}

void smf() {
    using Bytes=std::vector<unsigned char>;
    Bytes file={'M','T','h','d',0,0,0,6,0,1,0,2,0,96,
        'M','T','r','k',0,0,0,11,96,255,81,3,0x0f,0x42,0x40,0,255,47,0,
        'M','T','r','k',0,0,0,12,0,149,60,101,0x81,64,60,0,0,255,47,0};
    const auto song=score::midi(file,48000);
    require(song.end==72000 && song.events.size()==2 && song.events[1].frame==72000
            && song.events[1].value==0,"Tempo map and running status");
    require(song.events[0].type==149 && song.events[1].type==149,
            "Preserve MIDI channel through running status");
    file.pop_back();
    rejects([&]{score::midi(file,48000);});
    file.push_back(0);
    file[42]=0x40;
    rejects([&]{score::midi(file,48000);});
    file[42]=144;
    file[12]=128;
    rejects([&]{score::midi(file,48000);});
}
void workshop(){
    using namespace grand;
    Settings s;
    s.sampleRate=48000;s.compactBridge=true;s.partials=32;s.threads=1;s.room=0;
    for(int i=0;i<128;++i){
        require(s.voicing.value(Velocity,i)==std::max(1,i),"Neutral velocity identity");
        require(s.voicing.value(Pedal,i)==i,"Neutral pedal identity");
    }
    auto response=s.voicing;
    response.values[3]=84;response.values[10]=80;
    for(int i=1;i<=127;++i){
        for(auto c:{Velocity,Pedal})require(response.value(c,i)>=response.value(c,i-1),"Monotone MIDI mapping");
    }
    Piano reference(s);
    reference.noteOn(60,92);
    Audio referenceAudio(reference,2400);
    const auto normal=reference.lastStrike(60);
    auto describe=[](const char* label,Impact hit){
        std::cout<<label<<" force_N="<<hit.peakForce<<" contact_ms="<<hit.contactTime*1000
                 <<" compression_mm="<<hit.compression*1000<<" energy_J="<<hit.energy<<"\n";
    };
    describe("C4 v92 cushion 100%",normal);
    for(int percent:{80,125}){
        Settings v=s;v.voicing.values[Cushion]=float(percent);
        Piano p(v);p.noteOn(60,92);Audio sample(p,2400);
        auto hit=p.lastStrike(60);
        describe(percent<100?"C4 v92 cushion 80%":"C4 v92 cushion 125%",hit);
        require(normal.energy==hit.energy&&sample.l!=referenceAudio.l,"Felt works without changing input energy");
        require((hit.compression>normal.compression)==(percent>100),"Felt compliance changes compression");
    }
    const double energy=reference.stringEnergy(60);
    reference.setResponse(response);
    require(energy>0&&energy==reference.stringEnergy(60),"MIDI response edit preserves string motion");
    reference.noteOn(60,64);
    Piano mapped(s);mapped.noteOn(60,84);
    require(reference.lastStrike(60).energy==mapped.lastStrike(60).energy,"Velocity precedes physical hammer launch");
    Settings tuned=s;
    tuned.voicing.values[7*Tuning+3]=12;
    tuned.voicing.values[Mass]=115;tuned.voicing.values[Strike]=90;
    Piano custom(tuned);
    auto a=reference.keyInfo(60),b=custom.keyInfo(60);
    require(std::abs(1200*std::log2(b.frequency/a.frequency)-12)<1e-6&&
            std::abs(b.hammerMass/a.hammerMass-1.15)<1e-7&&
            std::abs(b.strikePosition/a.strikePosition-.9)<1e-7,"Per-register tuning, mass and strike geometry");
    auto half=[&](int cc,bool edit){
        Piano piano(s);piano.noteOn(48,90);Audio start(piano,1800);
        piano.control(64,cc);
        if(edit)piano.setResponse(response);
        piano.noteOff(48);Audio tail(piano,5600);
        return piano.stringEnergy(48);
    };
    require(half(64,true)>half(64,false),"Held CC64 remaps without a new MIDI event");
    for(bool high:{false,true}){
        Settings extreme=s;
        for(int i=0;i<AdjustmentCount;i++){
            auto r=rangeOf(i);
            extreme.voicing.values[i]=high?r.hi:r.lo;
        }
        require(extreme.voicing.value(Pedal,0)==0&&extreme.voicing.value(Pedal,127)==127,"Hard CC64 stops");
        Piano p(extreme);
        for(int n:{21,36,60,78,97,108})p.noteOn(n,127);
        Audio sound(p,3400);
        require(sound.rms()>1.e-7&&std::isfinite(p.bodyEnergy()),"Extreme voicing finite output");
    }
    rejects([&]{s.voicing.values[Mass]=0;Piano invalid(s);});
    rejects([&]{s.voicing.values[Mass]=100;s.voicing.values[3]=std::numeric_limits<float>::quiet_NaN();Piano invalid(s);});
}
} // namespace

int main(int argc,char** argv) try {
    const std::string group=argc==1 ? "all" : argv[1];
    if (group=="all" || group=="strings") {
        keyboard(); materialsAndEnergy(); microphonePosition(); pitch(); action(); attacks();
    }
    if (group=="all" || group=="pedals") {
        pedals(); damperContact(); damperReturn(); residualMotion(); flexibleContact(); resonance(); coupledScale(); silentLift();
    }
    if (group=="all" || group=="space") {
        propagation(); roomWaves(); recordingPresets(); lowerReceiver(); radiation(); onsetAndSpace();
    }
    if (group=="all" || group=="treble") {
        steelPartials(); treblePitchDrift(); trebleBalance(); repetitions();
    }
    if (group=="all" || group=="system") {
        bridgeResolution(); stress(); extendedBass(); silence(); smf();
    }
    if (group=="all" || group=="workshop") workshop();
    if (group=="all" || group=="parallel") parallelRender();
    require(group=="workshop" || group=="parallel" || group=="all" || group=="strings" || group=="pedals" || group=="space" ||
            group=="treble" || group=="system","Unknown test group");
    std::cout<<"Acoustic and MIDI tests passed for "<<group<<"\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<"Test failure: "<<e.what()<<'\n';
    return 1;
}
