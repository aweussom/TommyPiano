#include "../piano.hpp"
#include "board.hpp"
#include "team.hpp"
#include "wire_simd.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

// CPU changes on top of upstream, on unless GRAND_LOD_OFF: the longitudinal projection is skipped for a string whose tension
// modulation is small (LOD_AXIAL, with its four oscillators stopped too far below that: LOD_AXIAL_DROP), and a key at rest
// with next to no energy left sleeps until a strike or its damper wakes it (LOD_SLEEP joules, LOD_WAKEALL)
#ifndef GRAND_LOD_OFF
#define LOD_AXIAL 1e-5
#define LOD_AXIAL_DROP 0.01
#define LOD_SLEEP 1e-12
#define LOD_WAKEALL 1
#endif
namespace grand {
// EXPERIMENT (cpu-experiments branch): GRAND_EXP=<bits> picks cheaper handling of seated dampered strings, for listening tests.
//   1  reduced model while the damper is seated: the first two groups of 8 modes per string, no longitudinal part
//   2  lumped: seated keys are summed into one admittance per bridge point (not implemented yet)
//   4  removal: seated keys are not simulated at all (they keep their state and resume when the damper lifts)
//   8  dampWire constants: skip sqrt and the divisor when the pad is fully in contact
namespace exp_ { constexpr int get() noexcept { return 1; } }   // TommyPiano: seated keys reduced, always
namespace {
using namespace detail;
constexpr double pi = std::numbers::pi;
constexpr int first = 17, last = 108, undamped = 90;

const Settings& validate(const Settings& s) {
    auto range = [](double x,double lo,double hi){ return x>=lo && x<=hi; };
    if (!s.voicing.valid() || !range(s.sampleRate,32000,192000) || !range(s.tuning,415,466) ||
        !range(s.touch,1,3) || !range(s.stretch,0,1.5) || !range(s.unison,0,2) || !range(s.hardness,.5,2) ||
        !range(s.coupling,0,1.5) || !range(s.decay,.5,2) || !range(s.room,0,1) ||
        !range(s.mechanics,0,2) || !range(s.treble,.35,1.5) || !range(s.gain,0,8) || !range(s.partials,16,256) ||
        !range(s.threads,1,8) || !range(s.bodyMic,-1,1) || !range(s.farMix,0,1) ||
        !range(s.roomTime,.4,3) || !range(s.damperTime,0,.2))
        throw std::invalid_argument("Grand piano settings out of range");
    return s;
}

// The quoted bass diameter is the *effective bending* diameter.
// Resolve it into a steel core and a close-wound helix. The copper adds
// mass but carries essentially no axial tension along the string.
constexpr double steel=7850, copper=8960, young=202.e9;
struct Scale {
    double length,tension,B,mass,power,stiffness,point;
    double mu,core,wrap,diameter,ea;
};
Scale design(int note,double frequency) {
    auto [length,d,mass]=geometry(note);
    const double mu=mass>0 ? mass : steel*pi*d*d/4;
    // The correction at a winding/core mass ratio of 15 is based on
    // the measured specimen of Horvath and Szalai. It is not universal.
    double core=d;
    double wrap=0;
    if (mass>0) {
        for (int i=0;i<8;++i) {
            const double ratio=mu/(steel*pi*core*core/4)-1;
            core=d/std::pow(1+.72*std::clamp(ratio/15.,0.,1.),.25);
        }
        const double extra=mu-steel*pi*core*core/4;
        double a=0,b=.003;
        for (int i=0;i<40;++i) {
            const double h=.5*(a+b);
            const double m=copper*pi*h*h/4*std::hypot(1.,pi*(core+h)/h);
            if (m<extra) a=h; else b=h;
        }
        wrap=.5*(a+b);
    }
    const double EI=young*pi*std::pow(d,4)/64;
    const double bend=pi*pi*EI/(length*length);
    const double tension=mu*std::pow(2*length*frequency,2)-bend;
    // Mass fit from RT-0425. The felt anchors are Chaigne and
    // Askenfelt's C2, C4 and C7 power laws. Interpolate reference force
    // at 0.5 mm, which has the same units even when the exponent varies.
    const double k=std::clamp(note-20,1,88);
    const bool bass=note<60;
    const double t=bass ? (note-36.)/24. : (note-60.)/36.;
    const double p=bass ? std::lerp(2.30,2.50,t) : std::lerp(2.50,3.00,t);
    const double lo=bass ? 4.e8*std::pow(.0005,2.3) : 4.5e9*std::pow(.0005,2.5);
    const double hi=bass ? 4.5e9*std::pow(.0005,2.5) : 1.e12*std::pow(.0005,3.);
    const double stiffness=lo*std::pow(hi/lo,t)/std::pow(.0005,p);
    const double point=.120+.024*std::clamp((60.-note)/24.,0.,1.)-.049*std::clamp((note-72.)/31.,0.,1.);
    return {length,tension,bend/tension,.0112-.000062348*k,p,stiffness,point,
            mu,core,wrap,core+2*wrap,young*pi*core*core/4};
}

double internalLoss(const Scale& p,double f,double b,double materialLoss) {
    // Viscous drag on a round wire, then the material loss tangent
    // weighted by the fraction of potential energy held in bending.
    const double w=2*pi*f, m=.25*p.diameter*std::sqrt(w/1.5e-5);
    const double density=p.mu/(pi*p.diameter*p.diameter/4);
    const double visc=1.29/density*(2*std::sqrt(2.)*m+1)/(m*m);
    const double flex=(p.wrap>0 ? .0011 : .00048)*b/(1+b);
    return .5*w*(visc+flex*materialLoss)+.085+2.e-9*w*w;
}

// x = sqrt(modal mass)*omega*displacement, v = sqrt(modal mass)*velocity.
// Consequently 0.5*(x*x+v*v) is energy in J for each component.
constexpr int lanes=8, axialLimit=4, slopes=32, padModes=16;
struct alignas(32) Modes {
    float x[lanes]{}, v[lanes]{}, c[lanes]{}, s[lanes]{};
    float bridge[lanes]{}, bearing[lanes]{}, damper[lanes]{}, bend[lanes]{}, flex[lanes]{};
};
// Three overlapping pressure distributions along each wire. The end
// patches sit on the shoulders of the rounded crown.
constexpr int patches=3, contacts=3*patches;
struct alignas(32) Patch {
    float distance[lanes]{}, dx[lanes]{}, dv[lanes]{};
};
struct alignas(32) Contact {
    Patch pad[patches];
    float c[lanes]{}, s[lanes]{};
};
struct String {
    int begin{},end{},ns{},na{},lateral{};
    float lateralScale{}, feltVelocity{};
    double compliance[patches][patches]{};
    int padGroups{};
    alignas(32) float padX[padModes]{},padV[padModes]{},padNorm{};
    struct alignas(16) Axial {
        float c[axialLimit]{},s[axialLimit]{},invAngle[axialLimit]{},bridge[axialLimit]{};
        float x[axialLimit]{},v[axialLimit]{},load[axialLimit]{};
    } axial;
    alignas(32) float slope[slopes]{},kick[slopes]{},strain{};
    float strainPeak{};
};
// A rigid coordinate and two damped bending coordinates at the head.
// eta is the modal inverse mass at the crown relative to the rigid
// inverse mass. The equal and opposite contact impulse acts on all three.
struct Shank {
    double a{},b{},c{},d{},kickX{},kickV{};
    void setup(double frequency,double loss,double eta,double mass,double h) {
        const double w=2*pi*frequency, wd=std::sqrt(w*w-loss*loss);
        const double r=std::exp(-h*loss), rc=r*std::cos(wd*h);
        b=r*std::sin(wd*h)/wd;
        a=rc+loss*b; c=-w*w*b; d=rc-loss*b;
        const double factor=std::sqrt(r)*eta/mass;
        kickX=factor*std::sin(.5*wd*h)/wd;
        kickV=factor*std::cos(.5*wd*h)-loss*kickX;
    }
};
struct Hammer {
    double x[2]{},v[2]{};
    double position{}, speed{}, stiffness{};
    double hit[3]{}, face[3]{};
    int age{};
    bool inFlight{};
};
struct Lever {
    double newtons{}, travel{}, speed{};
    bool active{}, escaped{};
};
struct Force { float bridge{},bearing{}; };
struct Key {
    KeyInfo info{};
    Bridge port{},front{};
    float shared{};
    std::vector<Modes> modes;
    std::vector<Contact> contact;
    int knockDelay{};
    double rate{};
    float rustleRate{}, frictionRate{};
    std::uint32_t stroke{};
    String strings[3]{};
    int midi{};
    float beta{}, axialSeries{}, localCompliance{}, transmission{};
    float axialRelief{}, supportEnergy{};
    double power{},stiffness{}, relaxation{}, railGain{}, densification{};
    double alignment{};
    double relaxed[contacts]{}, drop[patches]{}, weight[patches]{};
    static constexpr int bins=1024;
    static constexpr double grid=250000.;
    alignas(32) std::array<double,bins+1> felt{};
    double feltLaw(double d) const noexcept {
        const double t=d*densification;
        return std::pow(d,power)*(1+t*t);
    }
    double feltPower(double d) const noexcept {
        if (d<=0) return 0;
        const double b=d*grid;
        if (b>=bins) return feltLaw(d);
        const int i=int(b);
        return felt[i]+(b-i)*(felt[i+1]-felt[i]);
    }
    // Dynamic state, including the action and the longitudinal projection.
    Impact event{};
    Lever lever{};
    Hammer hammer{};
    Shank shank[2]{};
    int contactSteps{};
    bool down{}, caught{};
    bool asleep{};
    float peakHold{};
    bool reduced{};   // EXPERIMENT: GRAND_EXP bit 1
    float compression{}, follower{}, target{};
    float feltArea{}, seatRate{};
    float step{},padTravel{},padDrag{},returnRate{},feltStep{},feltMid{};
    float loadScale{},seatScale{};
    float action{}, actionLow{}, rustle{}, keyImpulse{};
    float reaction{}, rail{}, flex{}, transfer{}, railPole{};
    std::uint32_t random{};

    void setup(int note,const Settings& settings,const Board& board);
    void clear() noexcept;
    void strike(double speed,float soft,double clearance) noexcept;
    void moveKey(double dt,float sustain,float soft) noexcept;
    void impact(double h, double* gap, double* freeGap, double* impulses) noexcept;
    float dampWire(String& wire,float dx,float df) noexcept;
    float linearAxial(String& wire,float dx) noexcept;
    double energy() const noexcept;
    template<int groups> float stressProjection(String& wire,float dx) noexcept;
    float stretchWire(String& wire,float dx) noexcept;
    template<bool hitting> void propagate(Force& result,float dx,float df,double dt,int part=0) noexcept;
    float noise() noexcept;
};

void Key::setup(int note, const Settings& settings, const Board& board) {
    midi=note;
    stroke=std::uint32_t(midi)*2946739u;
    const double fs=settings.sampleRate;
    rate=fs;
    const double x=(note-69.)/(note<69 ? 48. : 39.);
    const auto& v=settings.voicing;
    const double cents=settings.stretch*(x<0 ? 13 : 28)*x*x*x+v.value(Tuning,note);
    const double f0=settings.tuning*std::exp2((note-69+cents*.01)/12.);
    auto p=design(note,f0);
    p.mass*=v.factor(Mass);
    p.point*=v.factor(Strike);
    alignment=v.factor(Alignment);
    const double cushion=v.factor(Cushion);
    const double duration=settings.decay*(v.value(RingTime,note)/100.);
    const double rearScale=v.factor(RearLength);
    const int count=note<29 ? 1 : (note<47 ? 2 : 3);
    const double longitudinal=.5*std::sqrt(p.ea/p.mu)/p.length;
    info={count,0,f0,p.length,p.tension,p.B,p.mass,p.point,p.core,p.wrap,p.mu,longitudinal};
    const double invRootMass=std::sqrt(2/(p.length*p.mu));
    const double treble=std::clamp((note-60.)/42.,0.,1.);
    const double crown=std::clamp((note-51.)/27.,0.,1.);
    // Less felt remains over the wooden moulding at the very top.
    const double tip=std::clamp((note-92.)/16.,0.,1.);
    power=p.power+.55*crown-1.42*tip;
    // The thin crown approaches the wooden core earlier at the top.
    // More compliant felt takes more travel to reach the same strain.
    // Scale both the small-strain law and the onset of densification.
    densification=1./(.00086-.00032*crown-.00022*tip)/cushion;
    for (int i=0;i<=bins;++i) felt[i]=feltLaw(i/grid);
    // Only the hammer contact uses a finer clock. Keep all modal
    // coordinates across the change back to the normal sample interval.
    contactSteps=int(std::ceil(96000./fs));
    const double contactRate=fs*contactSteps;
    const double tuning=std::sqrt(.0085/p.mass/v.factor(grand::Shank));
    shank[0].setup(50*tuning,45,.075,p.mass,1/contactRate);
    shank[1].setup(250*tuning,86,.034,p.mass,1/contactRate);
    relaxation=1-std::exp(-1/(contactRate*(.00021-.000082*crown)*v.factor(Memory)));
    // The static compression law is for the whole hammer. The
    // contact solver partitions that stiffness among the strings.
    stiffness=p.stiffness*settings.hardness*(1.22-.61*crown)/count;
    stiffness/=std::pow(.00034,power-p.power);
    stiffness*=1+tip*tip*3.1;
    stiffness*=(v.value(Felt,note)/100.)/std::pow(cushion,power);
    // Effective radii and contact widths are voicing parameters, in metres.
    // Normalize to the static force of the original felt at 0.34 mm.
    const double pitch=.00172-.00061*treble;
    const double radius=(.014-.005*treble)*v.factor(Crown);
    const double depth=.00034;
    double load=0;
    for (int q=0;q<patches;++q) {
        const double xq=(q-1)*pitch;
        drop[q]=radius-std::sqrt(radius*radius-xq*xq);
        weight[q]=q==1 ? .5 : .25;
        load+=weight[q]*feltLaw(depth-drop[q]);
    }
    for (double& w:weight) w*=feltLaw(depth)/load;
    railGain=1.48;
    railPole=float(1-std::exp(-2*pi*960/fs));
    const double damperAt=.202+.026*std::sin(note*.46);
    const double pad=std::min(.15,.024/p.length);
    step=float(1/fs);
    // Effective motion near the strings in sqrt(modal mass) * metres.
    padTravel=float((.00052+.0011*std::clamp((89.-note)/56.,0.,1.))/invRootMass);
    // The heavier bass assembly has further to fall. Model the return
    // as a critically damped second-order motion. Contact begins near
    // 47% of travel. Use the same lifted position for key and pedal.
    const double bassPad=std::clamp((65.-note)/36.,0.,1.);
    returnRate=float(-std::expm1(-(111.-48.*bassPad)*v.factor(ReturnSpeed)/fs));
    loadScale=4.f/padTravel;
    seatScale=1.72f/padTravel;
    // The local contact is immediate, but the remaining felt footprint
    // seats progressively under load. A common block spans each unison.
    const double settle=settings.damperTime*(1.+.65*bassPad);
    seatRate=settle>0 ? float(-std::expm1(-1/(fs*settle))) : 1.f;
    // Integrate the relaxing branch at the midpoint of the impulse.
    const double tau=.00036+.00063*bassPad;
    feltStep=float(step/(tau+.5*step));
    feltMid=float(1-.5*feltStep);
    padDrag=float((156.+note*.86)*(.70-.15*bassPad)*v.factor(PadDrag));
    const double spread=settings.unison*(v.value(Spread,note)/100.)*std::min(1.04,820/f0)*(1.06+.20*std::sin(note*17.));
    const double maxHz=std::min(18000.,.415*fs);
    beta=float(std::sqrt(p.ea/(2*p.length))/p.tension);
    // Series compliance of the unplayed lengths and pin supports
    // under the slowly varying mean axial load.
#ifdef GRAND_DETAILED
    // A unison shares the support. Let S be the additional axial force,
    // K the series stiffness of a wire and a the support compliance.
    // S_i=K*(extension_i-a*sum(S_j)). Eliminate the single common
    // displacement analytically. Include the rear duplex in series.
    const double rear=note>=60 ? p.length*rearScale/(3.28+.32*std::sin(note*.63)) : 0.;
    const double total=p.length+.124+rear;
    const double support=1.08e-6;
    axialSeries=float(p.length/total);
    axialRelief=float(support*p.ea/(total+count*support*p.ea));
    supportEnergy=float(.5*support*p.tension*p.tension);
#else
    axialSeries=float(p.length/(p.length+.124+p.ea*1.08e-6));
#endif
    const double coupling=(.63+.16*treble)*settings.coupling;
    double g2=0, b2=0, cross=0;
    // The string pulls at both ends. The piano frame spreads the
    // agraffe / capo reaction across the front rail.
    const double seat=.39-.12*treble;
    for (int j=0;j<count;++j) {
        auto& wire=strings[j];
        wire.begin=int(modes.size());
        const double offset=count==1 ? 0 : (count==2 ? (j==0 ? -.66 : .66) : j-1.);
        const double fundamental=f0*std::exp2(offset*spread*(1+.29*offset*std::cos(note*3.71))/1200);
        const double tension=p.mu*std::pow(2*fundamental*p.length,2)-p.B*p.tension;
        const double wireB=p.B*p.tension/tension*(1+.008*settings.unison*offset*std::cos(.623*note+.27*j));
        const double width=(.00110-.00039*treble)/p.length;
        int n=0;
        auto add=[&](double f,double loss,const std::array<double,patches>& shape,
                     double g,double flex,double padLoss,double endRatio=0.) {
            const int i=n++%lanes;
            if (!i) { modes.emplace_back(); contact.emplace_back(); }
            ++info.modes;
            auto& m=modes.back();
            auto& h=contact.back();
            const double w=2*pi*f,angle=w/fs,r=std::exp(-loss/fs);
            m.c[i]=float(r*std::cos(angle));
            m.s[i]=float(r*std::sin(angle));
            m.bend[i]=float(angle*flex);
            m.flex[i]=float(flex);
            // The broad contact dissipates both polarizations. The
            // low modes also see the explicit contact impulse below.
            const double patch=1-.46/(1+std::pow(f/1100.,2));
            m.damper[i]=float(1-std::exp(-patch*padLoss*(30+note*.40+f*.005)/fs));
            m.bridge[i]=float(g);
            const double b=g*endRatio;
            m.bearing[i]=float(b);
            b2+=b*b;
            cross+=g*b;
            g2+=g*g;
            const double arc=w/contactRate,atten=std::exp(-loss/contactRate);
            h.c[i]=float(atten*std::cos(arc));
            h.s[i]=float(atten*std::sin(arc));
            for (int q=0;q<patches;++q) {
                auto& padq=h.pad[q];
                padq.distance[i]=float(shape[q]/w);
                padq.dx[i]=float(shape[q]*std::sin(.5*arc));
                padq.dv[i]=float(shape[q]*std::cos(.5*arc));
            }
            for (int q=0;q<patches;++q)
                for (int z=0;z<patches;++z)
                    wire.compliance[q][z]+=h.pad[q].distance[i]*h.pad[z].dx[i];
        };
        const double planeShift=.00043+.00025*std::sin(note+j);
        wire.lateralScale=float(1/(1+planeShift));
        for (int plane=0;plane<2;++plane) {
            if (plane==1) {
                // Begin each plane on a SIMD boundary. Padding lanes
                // have zero shape, force, compliance and energy.
                n=(n+lanes-1)/lanes*lanes;
                wire.lateral=int(modes.size());
            }
            for (int k=1;k<=settings.partials;++k) {
                const double b=wireB*k*k;
                const double f=fundamental*k*std::sqrt((1+b)/(1+wireB));
                if (f>maxHz) break;
                const double padAngle=pi*k*pad;
                const double padLoss=1-.72*std::cos(2*pi*k*damperAt)*std::sin(padAngle)/padAngle;
                const double loss=internalLoss(p,f,b,v.factor(WireLoss))/duration;
                std::array<double,patches> shape{};
                const double footprint=invRootMass*std::exp(-.5*std::pow(pi*k*width,2));
                for (int q=0;q<patches;++q)
                    shape[q]=footprint*std::sin(pi*k*(p.point+offset*.0006+(q-1)*pitch/p.length));
                const double slope=(k%2 ? 1 : -1)*pi*k/p.length;
                const double g=std::sqrt(coupling)*invRootMass*tension*slope*(1+b)/(2*pi*f);
                if (plane==0) {
                    add(f,loss,shape,g,1/(1+b),k<=padModes ? .72*padLoss : padLoss,k%2 ? seat : -seat);
                    if (k<=padModes && f<.16*fs && note<undamped) {
                        const double h=std::sin(pi*k*damperAt)*std::sin(.5*padAngle)/(.5*padAngle);
                        wire.padGroups=(k+lanes-1)/lanes;
                        wire.padX[k-1]=float(h/(2*pi*f));
                        wire.padV[k-1]=float(h);
                        wire.padNorm+=float(h*h);
                    }
                    if (k<=slopes && f<.21*fs) {
                        wire.slope[k-1]=float(1/std::sqrt(1+b));
                        wire.kick[k-1]=float(2*pi*f/fs/std::sqrt(1+b));
                        ++wire.ns;
                    }
                } else {
                    // Independent motion parallel to the soundboard.
                    for (double& value:shape) value*=.14+.027*offset;
                    add(f*(1+planeShift),loss,shape,(.26+.049*offset)*g,1/(1+b),.53*padLoss,k%2 ? seat : -seat);
                }
            }
        }
        // The short length behind the bridge has its own bending stiffness.
        if (note>=60) {
            const double ratio=(3.28+.32*std::sin(note*.63)+.011*offset)/rearScale;
            for (int i=1;i<=5;++i) {
                const double k=i*ratio, b=wireB*k*k;
                const double f=fundamental*k*std::sqrt((1+b)/(1+wireB));
                if (f>=maxHz) break;
                add(f,24+.004*f,{},std::sqrt(coupling*2*tension*ratio*(1+b)/p.length)*v.factor(Duplex),0,0);
            }
        }
        wire.end=int(modes.size());
        for (int i=0;i<axialLimit;++i) {
            const double f=(i+1)*longitudinal;
            if (f>maxHz) break;
            auto& m=wire.axial;
            ++wire.na;
            ++info.modes;
            const double angle=2*pi*f/fs,r=std::exp(-(10+.0035*f)/fs);
            m.c[i]=float(r*std::cos(angle));
            m.s[i]=float(r*std::sin(angle));
            m.invAngle[i]=float(1/angle);
            m.bridge[i]=float((i%2 ? -1 : 1)*.014*std::sqrt(coupling*2*p.ea/p.length));
            g2+=m.bridge[i]*m.bridge[i];
        }
    }
    port=board.bridge(note,g2,fs);
    front=board.bearing(note,b2,fs);
    shared=float(cross);
    const double admittance=(.000016+.000031*treble*treble)/settings.decay;
    transmission=float(std::exp(-admittance*g2/fs));
    localCompliance=g2>0 ? float(-std::expm1(-admittance*g2/fs)/g2) : 0;
    rustleRate=float(1-std::exp(-245./fs));
    frictionRate=float(1-std::exp(-2*pi*3850./fs));
    clear();
}

void Key::clear() noexcept {
    lever = {};
    hammer = {};
    down=caught=false;
    asleep=false;
    feltArea=compression=follower=target=midi<undamped ? 1.f : 0.f;
    knockDelay=0;
    keyImpulse=rustle=action=actionLow=0;
    reaction=rail=flex=0;
    for (int j=0;j<info.strings;++j) {
        for (int q=0;q<patches;++q) relaxed[j*patches+q]=0;
        strings[j].strain=strings[j].feltVelocity=0;
        strings[j].strainPeak=0;
        auto& m=strings[j].axial;
        for (int i=0;i<axialLimit;++i) m.x[i]=m.v[i]=m.load[i]=0;
    }
    random=std::uint32_t(midi)*231547U;
    for (auto& m: modes) {
        std::fill_n(m.x,lanes,0.f);
        std::fill_n(m.v,lanes,0.f);
    }
}

// The front of the key moves a hammer through a lever. The reflected
// inertia disappears at escapement and returns at the repetition point.
void Key::moveKey(double dt,float sustain,float soft) noexcept {
    auto& l=lever;
    constexpr double ratio=4.8, dip=.010, escape=.00965;
    const double mass=.053 + (l.escaped ? 0 : info.hammerMass*ratio*ratio);
    const double restoring=(l.escaped ? .31 : .48) + 10*l.travel + .42*l.speed;
    l.speed+=dt*(l.newtons-restoring)/mass;
    l.travel+=dt*l.speed;
    if (l.travel>=escape && !l.escaped) {
        l.escaped=true;
        if (!hammer.inFlight) strike(std::min(6.,l.speed*ratio),soft,.0016);
    }
    if (l.travel>=dip) {
        if (l.speed>.01) action+=float(l.speed*.26);
        l.travel=dip; l.speed=0;
    }
    if (l.travel<.0053) l.escaped=false;
    const bool lifted=l.travel>.004;
    if (down && !lifted) action+=.045f;
    down=lifted;
    target=(down || caught || midi>=undamped) ? 0.f : 1-sustain;
    if (l.travel<=0) {
        if (l.speed<-.01) action+=float(-l.speed*.19);
        l.travel=l.speed=0;
        if (l.newtons==0) l.active=false;
    }
}

void Key::strike(double speed, float soft, double clearance) noexcept {
    down=true;
    feltArea=compression=follower=target=0;
    for (auto& wire:strings) wire.feltVelocity=0;
    // MIDI note onset represents escapement. Preserve vibrating strings on
    // repeated strokes and start below their lowest current contact point.
    hammer={};
    hammer.speed=speed*(1-.18*soft);
    event={.5*info.hammerMass*hammer.speed*hammer.speed};
    hammer.position=-clearance;
    // A slightly uneven felt face does not contact all three strings
    // simultaneously. Repeatable variations model small changes in seating.
    auto variation=[this]() {
        stroke=1664525u*stroke+1013904223u;
        return double(stroke>>8)/8388608.-1.;
    };
    hammer.stiffness=stiffness*(1-.41*soft)*(1+.018*variation());
    const double drive=hammer.speed*hammer.speed;
    for (int j=0;j<info.strings;++j) {
        hammer.hit[j]=(j==0 && info.strings>1) ? 1-soft : 1;
        hammer.face[j]=alignment*(.000012*std::sin(midi*1.713+j*2.15)+.000004*variation());
        for (int q=0;q<patches;++q) {
            double y=0;
            for (int t=strings[j].begin;t<strings[j].end;++t)
                for (int i=0;i<lanes;++i) y+=modes[t].x[i]*contact[t].pad[q].distance[i];
            hammer.position=std::min(hammer.position,y+drop[q]-hammer.face[j]-.000025);
            relaxed[j*patches+q]=0;
        }
    }
    hammer.inFlight=true;
    // The front rail is reached after escapement. Keep this transfer
    // separate from the string wavefront, with a shorter delay at forte.
    knockDelay=int(rate*std::clamp(.008/hammer.speed,.002,.014));
    const double seating=drive/(drive+3.2);
    const double leverage=std::clamp((midi-62.)/31.,0.,1.);
    transfer=float((.046+.036*leverage)*seating);
    keyImpulse+=float((.020+railGain*seating*(1+.28*leverage))*info.hammerMass*hammer.speed*(1+.07*variation()));
    action+=float(.84*speed*seating);
}

// Midpoint unilateral contact. Each wire has a dense compliance block.
// The common flexible hammer adds a rank-one term to the Jacobian.
void Key::impact(double h, double* gap, double* freeGap, double* impulses) noexcept {
    auto& a=hammer;
    const int n=info.strings*patches;
    const double gravity=9.81;
    const double next=a.position+h*(a.speed-.5*h*gravity);
    double here=a.position,there=next;
    double common=.25*h*h/info.hammerMass;
    for (int i=0;i<2;++i) {
        const auto& m=shank[i];
        here+=a.x[i];
        const double x=m.a*a.x[i]+m.b*a.v[i];
        a.v[i]=m.c*a.x[i]+m.d*a.v[i];
        a.x[i]=x;
        there+=x;
        common+=.5*h*m.kickX;
    }
    double rhs[contacts]{}, k[contacts]{}, d[contacts]{}, f[contacts]{};
    bool touching=false;
    for (int j=0; j<n; ++j) {
        const int q=j%patches, wire=j/patches;
        rhs[j]=d[j]=.5*(here+there-gap[j]-freeGap[j])+a.face[wire]-drop[q];
        k[j]=a.hit[wire]*a.stiffness*weight[q];
        touching |= d[j]>0 && k[j]>0;
    }
    // Compression lag and a smooth, compression-dependent viscous
    // branch. Its bounded loss factor prevents a tensile contact and
    // brings force and slope to zero together at separation.
    const double memory=(1-.5*relaxation)/.000115;
    if (touching) {
        for (int iter=0;iter<10;++iter) {
            double derivative[contacts], forceSum=0;
            for (int j=0;j<n;++j) {
                if (d[j]<=0 || k[j]==0) {
                    f[j]=derivative[j]=0;
                    continue;
                }
                const double z=feltPower(d[j]);
                const double t=d[j]*densification;
                const double lag=(d[j]-relaxed[j])*memory;
                const double r=1/std::sqrt(1+lag*lag);
                const double branch=1+.78*lag*r;
                f[j]=k[j]*z*branch;
                derivative[j]=f[j]>0 ? f[j]*(power+2*t*t/(1+t*t))/d[j]
                                       + k[j]*z*.78*memory*r*r*r : 0;
                forceSum+=f[j];
            }
            // Solve B u = residual and B v = 1 for each wire, then
            // use Sherman-Morrison for the shared hammer displacement.
            // B = I + h/2 C diag(F'), with C positive semidefinite.
            double u[contacts], v[contacts], shift=0, sum=0, error=0;
            for (int base=0;base<n;base+=patches) {
                const auto& c=strings[base/patches].compliance;
                double b[patches][patches];
                for (int q=0;q<patches;++q) {
                    const int j=base+q;
                    u[j]=d[j]-rhs[j]+common*forceSum;
                    v[j]=1;
                    for (int z=0;z<patches;++z) {
                        const double m=.5*h*c[q][z];
                        u[j]+=m*f[base+z];
                        b[q][z]=(q==z)+m*derivative[base+z];
                    }
                    error=std::max(error,std::abs(u[j]));
                }
                for (int q=0;q<patches;++q) {
                    const int j=base+q;
                    const double inv=1/b[q][q];
                    for (int z=q+1;z<patches;++z) b[q][z]*=inv;
                    u[j]*=inv; v[j]*=inv;
                    for (int l=0;l<patches;++l) if (l!=q) {
                        const double m=b[l][q];
                        for (int z=q+1;z<patches;++z) b[l][z]-=m*b[q][z];
                        u[base+l]-=m*u[j];
                        v[base+l]-=m*v[j];
                    }
                }
            }
            if (error<1.e-10) break;
            for (int j=0;j<n;++j) {
                shift+=derivative[j]*u[j];
                sum+=derivative[j]*v[j];
            }
            shift*=common/(1+common*sum);
            for (int j=0;j<n;++j) d[j]+=v[j]*shift-u[j];
        }
    }
    double impulse=0;
    for (int j=0;j<n;++j) {
        relaxed[j]+=relaxation*(std::max(0.,d[j])-relaxed[j]);
        impulses[j]=h*f[j]; impulse+=impulses[j];
        if (j%patches!=1) event.shoulderImpulse+=impulses[j];
    }
    if (impulse>0) {
        event.peakForce=std::max(event.peakForce,impulse/h);
        event.impulse+=impulse;
        event.contactTime+=h;
        for (int j=0;j<n;++j) if (f[j]>0) event.compression=std::max(event.compression,d[j]);
    }
    for (int i=0;i<2;++i) {
        a.x[i]-=impulse*shank[i].kickX;
        a.v[i]-=impulse*shank[i].kickV;
    }
    const double tip=a.x[0]+a.x[1];
    event.shankDeflection=std::max(event.shankDeflection,std::abs(tip));
    reaction+=transfer*float(impulse);
    a.position=next-.5*h*impulse/info.hammerMass;
    a.speed-=h*gravity+impulse/info.hammerMass;
    ++a.age;
    if ((a.speed<0 && a.position+tip<-std::min(.003,.26/info.frequency)) || a.age*h>.032) a.inFlight=false;
}

// Axial strain e=u'+(w')^2/2. For a longitudinal mode a the normalized
// potential is (x_a + beta*P_a)^2/2, where P is the cosine coefficient
// of the squared transverse slope. Use its gradient in both directions.
// x_a stores the shifted coordinate. Integrate the stress over one
// damped axial rotation before the reaction kick on transverse modes.
float Key::linearAxial(String& wire,float dx) noexcept {
    // Longitudinal modes still exchange with the bridge. Only the quadratic
    // projection of the transverse slopes and its reaction are omitted.
    auto& m=wire.axial;
    float sum=0;
    for (int i=0;i<axialLimit;++i) {
        const float x=m.x[i]+dx*m.bridge[i]-m.load[i];
        const float v=m.v[i];
        m.load[i]=0;
        m.x[i]=m.c[i]*x+m.s[i]*v;
        m.v[i]=m.c[i]*v-m.s[i]*x;
        sum+=m.bridge[i]*m.x[i];
    }
    return sum;
}

double Key::energy() const noexcept {
    double sum=0;
    for (const auto& m:modes)
        for (int i=0;i<lanes;++i) sum+=m.x[i]*m.x[i]+m.v[i]*m.v[i];
    for (int j=0;j<info.strings;++j)
        for (int i=0;i<axialLimit;++i) sum+=strings[j].axial.x[i]*strings[j].axial.x[i]+strings[j].axial.v[i]*strings[j].axial.v[i];
    return .5*sum;
}

float Key::stretchWire(String& wire,float dx) noexcept {
    if (!wire.na) return 0;
#ifdef LOD_AXIAL
    // Relative tension modulation, peak-held for about 40 ms at 48 kHz.
    wire.strainPeak=std::max(std::abs(wire.strain),wire.strainPeak*.9995f);
    if (wire.strainPeak<float(LOD_AXIAL)) {
#ifdef LOD_AXIAL_DROP
        // Second tier: far below the gate, stop the four longitudinal oscillators as well.
        if (wire.strainPeak<float(LOD_AXIAL)*float(LOD_AXIAL_DROP)) return 0;
#endif
        return linearAxial(wire,dx);
    }
#endif
    // The highest admitted fundamental is below the slope cutoff.
    // Keep the vector count constant inside each kernel to unroll
    // short products and only store four longitudinal stress values.
    switch ((wire.ns+lanes-1)/lanes) {
    case 0:
    case 1: return stressProjection<1>(wire,dx);
    case 2: return stressProjection<2>(wire,dx);
    case 3: return stressProjection<3>(wire,dx);
    default: return stressProjection<4>(wire,dx);
    }
}

template<int groups>
float Key::stressProjection(String& wire,float dx) noexcept {
    // The local extension is proportional to the sum of the squares
    // of BOTH transverse slopes. Each plane receives the corresponding
    // gradient of the same longitudinal stress. Even extension about
    // zero supplies the terms where the difference index changes sign.
    static_assert(slopes==4*lanes);
    constexpr int size=groups*lanes;
    alignas(32) float storage[2][lanes+size+lanes], stress[axialLimit]{};
    Modes* planes[]={modes.data()+wire.begin,modes.data()+wire.lateral};
    for (int plane=0;plane<2;++plane) {
        auto* s=storage[plane]+lanes;
        const float scale=plane ? wire.lateralScale : 1.f;
#if defined(GRAND_WIRE_SIMD) && defined(__aarch64__)
        using namespace detail::wire;
        for (int i=0;i<size;i+=width) {
            const auto v=load<Pack>(planes[plane][i/lanes].x+i%lanes);
            store(s+i,scale*load<Pack>(wire.slope+i)*v);
        }
#else
        for (int j=0;j<groups;++j) {
            using namespace detail::wire;
            store(s+j*lanes,all(scale)*load<Pack>(wire.slope+j*lanes)*load<Pack>(planes[plane][j].x));
        }
#endif
        s[-1]=0;
        for (int a=2;a<=axialLimit;++a) s[-a]=s[a-2];
        std::fill_n(s+size,axialLimit,0.f);
    }
#ifdef GRAND_WIRE_SIMD
    detail::wire::Four products{};
    for (int plane=0;plane<2;++plane)
        products=detail::wire::correlate<size>(storage[plane]+lanes,products);
    // A single vector holds all axial oscillators on the wire. Unused
    // lanes have zero bridge, rotation and inverse angle, hence no kick.
    static_assert(axialLimit==4);
    using namespace detail::wire;
    auto& m=wire.axial;
    const auto h=beta*products;
    const auto bridge=load<Four>(m.bridge);
    const auto x=load<Four>(m.x)+dx*bridge+(h-load<Four>(m.load));
    const auto v=load<Four>(m.v);
    const auto c=load<Four>(m.c),sn=load<Four>(m.s);
    const auto xn=c*x+sn*v;
    const auto vn=c*v-sn*x;
    store(m.load,h);
    store(m.x,xn);
    store(m.v,vn);
    store(stress,(v-vn)*load<Four>(m.invAngle)*beta);
    float sum=0;
    for (int i=0;i<axialLimit;++i) sum=detail::wire::fma(bridge[i],xn[i],sum);
#else
    float sum=0;
    auto solve=[&](int a) {
        auto& m=wire.axial;
        const int index=a-1;
        float product=0;
        for (int plane=0;plane<2;++plane) {
            auto* s=storage[plane]+lanes;
            #pragma omp simd reduction(+:product)
            for (int i=0;i<size;++i) product+=s[i]*s[i+a];
            for (int i=1;i<a;++i) product+=.5f*s[i-1]*s[a-i-1];
        }
        const float h=beta*product;
        const float x=m.x[index]+dx*m.bridge[index]+(h-m.load[index]);
        const float v=m.v[index];
        m.load[index]=h;
        m.x[index]=m.c[index]*x+m.s[index]*v;
        m.v[index]=m.c[index]*v-m.s[index]*x;
        stress[index]=(v-m.v[index])*m.invAngle[index]*beta;
        sum+=m.bridge[index]*m.x[index];
    };
    solve(1);
    if (wire.na>1) solve(2);
    if (wire.na>2) solve(3);
    if (wire.na>3) solve(4);
#endif
    for (int plane=0;plane<2;++plane) {
        auto* s=storage[plane]+lanes;
#ifdef GRAND_WIRE_SIMD
        for (int i=0;i<size;i+=width) {
            auto* v=planes[plane][i/lanes].v+i%lanes;
            auto gradient=_mm256_setzero_ps();
            for (int a=1;a<=axialLimit;++a)
                gradient=_mm256_fmadd_ps(_mm256_set1_ps(stress[a-1]),(load<Pack>(s+i+a)+load<Pack>(s+i-a)).v,gradient);
            store(v,Pack(_mm256_fnmadd_ps(gradient,load<Pack>(wire.kick+i).v,load<Pack>(v).v)));
        }
#else
        for (int j=0;j<groups;++j) {
            #pragma omp simd
            for (int i=0;i<lanes;++i) {
                const int t=j*lanes+i;
                float gradient=0;
                for (int a=1;a<=axialLimit;++a) gradient+=stress[a-1]*(s[t+a]+s[t-a]);
                planes[plane][j].v[i]-=gradient*wire.kick[t];
            }
        }
#endif
    }
    return sum;
}

// The moving damper has a finite initial clearance. At partial lift
// the vibrating wire can still touch the felt on one side of its cycle.
// Project the finite contact footprint and return the impulse through
// the same weights. Include a linearised static preload at rest.
float Key::dampWire(String& w,float dx,float df) noexcept {
    const float preload=(compression-.47f)*padTravel;
    const float seat=std::max(0.f,preload);
    auto* a=modes.data()+w.begin;
    float x=0,v=0;
    for (int j=0;j<w.padGroups;++j) {
        auto& m=a[j];
#if defined(GRAND_WIRE_SIMD) && defined(__aarch64__)
        // Keep Clang's two sequential FMA chains per group. Only the
        // eight independent bridge displacements run in parallel.
        using namespace detail::wire;
        float px=0,pv=0;
        for (int i=0;i<lanes;i+=width) {
            const auto displacement=load<Pack>(m.x+i)+dx*load<Pack>(m.bridge+i)+df*load<Pack>(m.bearing+i);
            for (int r=0;r<width;++r) {
                const int t=j*lanes+i+r;
                px+=w.padX[t]*displacement[r];
                pv+=w.padV[t]*m.v[i+r];
            }
        }
        x+=px;
        v+=pv;
#else
        using namespace detail::wire;
        const auto px=mad(all(df),load<Pack>(m.bearing),mad(all(dx),load<Pack>(m.bridge),load<Pack>(m.x)));
        x+=total(load<Pack>(w.padX+j*lanes)*px);
        v+=total(load<Pack>(w.padV+j*lanes)*load<Pack>(m.v));
#endif
    }
    const float depth=std::max(0.f,preload+x+.5f*step*v);
    // Linear pressure near a closed pad, vanishing force on separation.
    // The projected velocity solves a scalar midpoint equation, so the
    // viscous part alone cannot add energy even at large contact loads.
    // A vibrating string can still brush a raised or half-lifted pad.
    // The gap contribution to the force is independent of static seating.
    const float load=std::min(1.f,depth*loadScale);
    const float brush=std::min(load,std::max(0.f,depth-seat)*loadScale);
    const float area=brush+(load-brush)*(.61f+.39f*feltArea);
    // Using sqrt(load) in both directions of the relaxation branch keeps
    // its stored energy independent of the instantaneous contact area.
    const float contact=(exp_::get() & 8) && area==1.f ? 1.f : std::sqrt(area);   // EXPERIMENT bit 8
    const float memory=.51f*padDrag*feltMid;
    const float visc=(.49f*padDrag+memory)*area;
    const float k=62000.f;
    const float slope=depth>0 ? k : 0;
    const float impulse=-step*(visc*v-memory*contact*w.feltVelocity+k*(depth-seat))/
        (1+.5f*step*w.padNorm*(visc+.5f*step*slope));
    w.feltVelocity+=feltStep*(contact*(v+.5f*w.padNorm*impulse)-w.feltVelocity);
    for (int j=0;j<w.padGroups;++j) {
        detail::wire::store(a[j].v,detail::wire::mad(detail::wire::all(impulse),detail::wire::load<detail::wire::Pack>(w.padV+j*lanes),detail::wire::load<detail::wire::Pack>(a[j].v)));
    }
    // Local contact resolves low modes. The rest of the pad dissipates
    // energy over its width in both polarizations.
    return std::min(1.f,seat*seatScale*feltArea+.28f*area);
}

template<bool hitting>
void Key::propagate(Force& result,float dx,float df,double dt,int part) noexcept {
    const float firstKick=dx;
    if (hitting && part) dx=df=0;
    alignas(32) float sum[lanes]{},endSum[lanes]{};
    double gap[contacts]{},freeGap[contacts]{},impulses[contacts]{};
    for (int j=0;j<info.strings;++j) {
        auto& wire=strings[j];
        const float damp=(!hitting || !part) && compression>0 ? dampWire(wire,dx,df) : 0;
        alignas(32) float y[patches][lanes]{},yn[patches][lanes]{},extension[lanes]{};
        const int stop=(!hitting && reduced) ? std::min(wire.end,wire.begin+2) : wire.end;   // EXPERIMENT bit 1
        for (int t=wire.begin;t<stop;++t) {
            auto& m=modes[t];
            using namespace detail::wire;
            const auto x=mad(all(df),load<Pack>(m.bearing),mad(all(dx),load<Pack>(m.bridge),load<Pack>(m.x)));
            const auto v=nmad(all(hitting && part ? 0.f : wire.strain)*load<Pack>(m.bend),x,load<Pack>(m.v));
            const auto r=nmad(all(damp),load<Pack>(m.damper),all(1));
            Pack c,s;
            if constexpr (hitting) { c=load<Pack>(contact[t].c); s=load<Pack>(contact[t].s); }
            else { c=load<Pack>(m.c); s=load<Pack>(m.s); }
            const auto xn=r*mad(s,v,c*x);
            store(m.v,r*nmad(s,x,c*v));
            store(m.x,xn);
            if constexpr (hitting) {
                for (int q=0;q<patches;++q) {
                    const auto shape=load<Pack>(contact[t].pad[q].distance);
                    store(y[q],mad(x,shape,load<Pack>(y[q])));
                    store(yn[q],mad(xn,shape,load<Pack>(yn[q])));
                }
            } else {
                store(extension,mad(load<Pack>(m.flex)*xn,xn,load<Pack>(extension)));
                store(sum,mad(xn,load<Pack>(m.bridge),load<Pack>(sum)));
                store(endSum,mad(xn,load<Pack>(m.bearing),load<Pack>(endSum)));
            }
        }
        for (int i=0;i<lanes;++i) {
            if constexpr (hitting) for (int q=0;q<patches;++q) {
                gap[j*patches+q]+=y[q][i];
                freeGap[j*patches+q]+=yn[q][i];
            }
        }
        if constexpr (!hitting) {
            float squared=0;
            for (float v:extension) squared+=v;
            wire.strain=axialSeries*beta*beta*squared;
        }
    }
    if constexpr (hitting) {
        impact(dt/contactSteps,gap,freeGap,impulses);
        for (int j=0;j<info.strings;++j) {
            auto& wire=strings[j];
            alignas(32) float extension[lanes]{};
            float impulse[patches];
            for (int q=0;q<patches;++q) impulse[q]=float(impulses[j*patches+q]);
            // With a separated hammer, the free step already produced
            // the complete state. Only the last substep needs projections.
            if (part+1<contactSteps && impulse[0]==0 && impulse[1]==0 && impulse[2]==0)
                continue;
            for (int t=wire.begin;t<wire.end;++t) {
                auto& m=modes[t];
                auto& h=contact[t];
                using namespace detail::wire;
                auto x=load<Pack>(m.x),v=load<Pack>(m.v);
                for (int q=0;q<patches;++q) {
                    x=mad(all(impulse[q]),load<Pack>(h.pad[q].dx),x);
                    v=mad(all(impulse[q]),load<Pack>(h.pad[q].dv),v);
                }
                store(m.x,x);
                store(m.v,v);
                if (part+1==contactSteps) {
                    store(sum,mad(x,load<Pack>(m.bridge),load<Pack>(sum)));
                    store(endSum,mad(x,load<Pack>(m.bearing),load<Pack>(endSum)));
                    store(extension,mad(load<Pack>(m.flex)*x,x,load<Pack>(extension)));
                }
            }
            if (part+1==contactSteps) {
                float squared=0;
                for (float v:extension) squared+=v;
                wire.strain=axialSeries*beta*beta*squared;
            }
        }
        if (part+1<contactSteps) return;
    }
#ifdef GRAND_DETAILED
    float load=0;
    for (int j=0;j<info.strings;++j) load+=strings[j].strain;
    for (int j=0;j<info.strings;++j) strings[j].strain-=axialRelief*load;
#endif
    float force=0,frontForce=0;
    for (float v:sum) force+=v;
    for (float v:endSum) frontForce+=v;
    if (!reduced) for (int j=0;j<info.strings;++j) force+=stretchWire(strings[j],firstKick);   // EXPERIMENT bit 1: no longitudinal part
    result={force,frontForce};
}

float Key::noise() noexcept {
    rustle+=rustleRate*(action-rustle);
    random=random*1664525U+1013904223U;
    const float sample=float(random>>8)*(1.f/8388608.f)-1.f;
    actionLow+=frictionRate*(sample-actionLow);
    // Fine friction excites the plate through the mechanical port.
    return (actionLow+1.6f*(sample-actionLow))*rustle;
}

float protect(float x) noexcept {
    // Linear up to -3 dBFS, asymptotic saturation on extreme chords.
    const float a=std::abs(x);
    return a<=.70f ? x : std::copysign(1-.09f/(a-.4f),x);
}
} // namespace

struct Piano::Impl {
    Settings settings;
    Board board;
    // Use the physical spacing of each pair for the diffuse field too.
    // A second receiver is only needed for a mixed perspective.
    double farMix;
    Room room;
    std::unique_ptr<Room> distant;
    std::array<Key,last-first+1> keys{};
    std::array<Key*,last-first+1> running{};
    int count{}, quiet{};
    int cc64{};
    float sustain{}, soft{}, liftRate, noiseRate;
    bool sostenuto{};
    // Only a known zero mechanical state qualifies. Never infer this
    // from the output level, the pedal position or a key count.
    bool pristine=true;
    double dt;
    struct Drive { float dx,df; bool contact; };
    std::array<Drive,last-first+1> drive{};
    std::array<float,last-first+1> frontKick{};
    std::array<int,last-first+1> strikes{};
    // Group returned forces so the serial exchange does not have to
    // fetch a pair of writable cache lines per key from the other cores.
    alignas(64) std::array<Force,last-first+1> forces{};
    std::array<int,9> split{};
    Team team;
    explicit Impl(const Settings& s):settings(s),
        board(s.sampleRate,s.treble,s.farMics ? 1. : s.farMix,s.compactBridge,s.room>0,s.bodyMic),
        farMix(s.farMics ? 1. : s.farMix),room(s.sampleRate,farMix==1,s.roomTime),
        distant(s.room>0 && farMix>0 && farMix<1 ?
                std::make_unique<Room>(s.sampleRate,true,s.roomTime) : nullptr),
        liftRate(float(1-std::exp(-126./s.sampleRate))),
        noiseRate(float(std::exp(-47./s.sampleRate))),dt(1./s.sampleRate) {
        for (int i=first;i<=last;++i) keys[i-first].setup(i,s,board);
        // Keep ownership stable even across note changes. All strings
        // (including muted ones) see every non-silent sample.
        int n=0;
        std::array<int,last-first+2> prefix{};
        for (const auto& k:keys) {
            if (!valid(k.midi)) continue;
            // Longitudinal projections stop above the audio band.
            // Account for their varying cost and the damper projections.
            int work=int(k.modes.size());
            for (int j=0;j<k.info.strings;++j) {
                const auto& w=k.strings[j];
                work+=2+w.padGroups+(w.na ? 6+(w.ns+7)/8 : 0);
            }
            prefix[n+1]=prefix[n]+work;
            ++n;
        }
        for (int i=1;i<=s.threads;++i) {
            const int goal=prefix[n]*i/s.threads;
            int end=int(std::lower_bound(prefix.begin(),prefix.begin()+n+1,goal)-prefix.begin());
            if (end>0 && prefix[end]-goal>goal-prefix[end-1]) --end;
            split[i]=end;
        }
        team.start(s.threads);
    }

    void damper(Key& k) noexcept {
        if (k.compression!=k.target || k.follower!=k.target) {
            const float rate=k.target>k.compression ? k.returnRate : liftRate;
            k.follower+=rate*(k.target-k.follower);
            k.compression+=rate*(k.follower-k.compression);
            if (std::abs(k.target-k.compression)<.0001f && std::abs(k.target-k.follower)<.0001f)
                k.compression=k.follower=k.target;
            if (k.compression==0) for (auto& wire:k.strings) wire.feltVelocity=0;
        }
        // Once the damper lifts, immediately respect the smaller
        // footprint. On return the contact region grows under load.
        const float patch=std::max(0.f,(k.compression-.47f)/.53f);
        if (k.feltArea!=patch) {
            k.feltArea=patch<=k.feltArea ? patch : k.feltArea+k.seatRate*(patch-k.feltArea);
            if (patch-k.feltArea<.0002f) k.feltArea=patch;
        }
    }

    void advance(int index) noexcept {
        for (int i=split[index];i<split[index+1];++i) {
            const auto& d=drive[i];
            if (!d.contact) {
                damper(*running[i]);
                running[i]->propagate<false>(forces[running[i]->midi-first],d.dx,d.df,dt);
            }
        }
        const int end=Board::partitions*(index+1)/settings.threads;
        for (int p=Board::partitions*index/settings.threads;p<end;++p)
            board.advance(p,settings.room>0);
    }

    bool valid(int note) const noexcept {
        return note>=(settings.extendedBass ? first : 21) && note<=last;
    }

    void update() noexcept {
        if (sustain!=0) pristine=false;
        quiet=count=0;
#ifdef LOD_WAKEALL
        // A new strike changes the drive at every bridge point: wake the whole scale first.
        for (const auto& k:keys) if (k.hammer.inFlight && k.hammer.age==0) wakeAll=true;
#endif
        for (auto& k:keys) {
            if (!valid(k.midi)) continue;
            const float target=(k.down || k.caught || k.midi>=undamped) ? 0.f : 1-sustain;
            if (target>k.target) {
                k.action+=.009f*(target-k.target);
            }
#ifdef LOD_WAKEALL
            if (target!=k.target) moved[k.midi-first]=true;
            if (k.hammer.inFlight && k.hammer.age==0) wakeAll=true;
#endif
            k.target=target;
            // EXPERIMENT: a key whose damper is fully seated and that nobody is touching
            const bool seated=target>=1 && k.compression>=1 && !k.down && !k.caught && !k.lever.active && !k.hammer.inFlight;
            const int f=exp_::get();
            if (seated && (f & 4)) { forces[k.midi-first]={}; frontKick[k.midi-first]=0; continue; }
            if ((f & 1) && seated && !k.reduced)   // the dropped modes are damped by the seated felt anyway: start them from rest
                for (int j=0;j<k.info.strings;++j) for (int q=k.strings[j].begin+2;q<k.strings[j].end;++q) for (int i=0;i<lanes;++i) k.modes[q].x[i]=k.modes[q].v[i]=0;
            k.reduced=(f & 1) && seated;
            // The bridge also drives strings in contact with a damper.
            // Keep their motion through re-pedalling and subsequent strikes.
#ifdef LOD_SLEEP
#ifdef LOD_WAKEALL
            if (k.asleep && (wakeAll || moved[k.midi-first] || k.lever.active || k.hammer.inFlight)) { k.asleep=false; }
#else
            if (k.asleep && (target<1 || k.lever.active || k.hammer.inFlight)) { k.asleep=false; }
#endif
            if (k.asleep) continue;
#endif
            running[count++]=&k;
        }
#ifdef LOD_WAKEALL
        if (wakeAll) holdOff=clock+unsigned(settings.sampleRate/4);
        wakeAll=false; moved={};
        live=true;
#endif
        partition();
    }

    void partition() noexcept {
        // Same weighting as the constructor, over the keys that are awake.
        std::array<int,last-first+2> prefix{};
        for (int n=0;n<count;++n) {
            const auto& k=*running[n];
            int work=k.reduced ? 2*k.info.strings : int(k.modes.size());   // a reduced key: two mode groups per string
            for (int j=0;j<k.info.strings;++j) {
                const auto& w=k.strings[j];
                work+=2+w.padGroups+(w.na && !k.reduced ? 6+(w.ns+7)/8 : 0);
            }
            prefix[n+1]=prefix[n]+work;
        }
        for (int i=1;i<=settings.threads;++i) {
            const int goal=prefix[count]*i/settings.threads;
            int end=int(std::lower_bound(prefix.begin(),prefix.begin()+count+1,goal)-prefix.begin());
            if (end>0 && prefix[end]-goal>goal-prefix[end-1]) --end;
            split[i]=end;
        }
        split[settings.threads]=count;
    }

#ifdef LOD_SLEEP
    unsigned clock=0, holdOff=0;
    bool wakeAll=false, live=false;
    std::array<bool,last-first+1> moved{};
    void settle() noexcept {
        // Evaluate on a fixed 64-sample grid of engine time, independent of host blocks.
        bool changed=false;
#ifdef LOD_WAKEALL
        if (int(clock-holdOff)<0) return;
#endif
        for (int i=0;i<count;++i) {
            Key& k=*running[i];
#ifdef LOD_WAKEALL
            // Any key whose mechanics are at rest may sleep, whatever its damper position.
            const float patch=std::max(0.f,(k.compression-.47f)/.53f);
            if (k.compression!=k.target || k.follower!=k.target || k.feltArea!=patch ||
                k.lever.active || k.hammer.inFlight || k.knockDelay || k.keyImpulse!=0 ||
                k.reaction!=0 || k.flex>1.e-12f || k.action>1.e-6f || k.rustle>1.e-6f) continue;
#else
            if (k.midi>=undamped || k.target!=1 || k.compression!=1 || k.follower!=1 || k.feltArea!=1 ||
                k.down || k.caught || k.lever.active || k.hammer.inFlight || k.knockDelay || k.keyImpulse!=0 ||
                k.reaction!=0 || k.flex>1.e-12f || k.action>1.e-6f || k.rustle>1.e-6f) continue;
#endif
            if (k.energy()<double(LOD_SLEEP)) { k.asleep=true; forces[k.midi-first]={}; changed=true; }
        }
        if (changed) {
            int n=0;
            for (int i=0;i<count;++i) if (!running[i]->asleep) running[n++]=running[i];
            count=n;
            partition();
        }
    }
#endif

    void retireTail() noexcept {
        quiet=0;
        if (sustain>0) return;
        for (const Key& k:keys) {
            if (!valid(k.midi)) continue;
            if (k.down || k.caught || k.lever.active || k.hammer.inFlight) return;
        }
#ifdef LOD_WAKEALL
        live=false;
#endif
        // Keep controller positions. The next event wakes the whole scale.
        for (auto& k:keys) if (valid(k.midi)) k.clear();
        count=0;
        pristine=true;
        forces={};
        board.reset();
        room.reset();
        if (distant) distant->reset();
    }

    void impact(int i) noexcept {
        auto& k=*running[i];
        damper(k);
        for (int part=0;part<k.contactSteps;++part)
            k.propagate<true>(forces[running[i]->midi-first],drive[i].dx,drive[i].df,dt,part);
    }

#ifdef GRAND_WIRE_SIMD
    // Each group of adjacent keys projects onto the same
    // two bridge pins. Keep that pair in registers through the group.
    // The three rail velocities are needed between the two rotations.
    // The board overwrites all velocity projections in finish().
    int compactExchange() noexcept {
        constexpr int pins=Board::livePins;
        int hits=0;
        auto& v=board.velocity;
        float rail0=v[pins],rail1=v[pins+1],rail2=v[pins+2];
        int i=0;
        while (i<count) {
            const int pin=running[i]->port.first;
            float x=v[pin], y=v[pin+1];
            do {
                auto& k=*running[i];
                if (k.lever.active) k.moveKey(dt,sustain,soft);
                const auto& b=k.port;
                const auto& f=k.front;
                const float a=forces[running[i]->midi-first].bridge*k.transmission;
                const float u=detail::wire::fma(b.a,x,b.b*y);
                const float j=detail::wire::fma(b.xv,a,b.vv*u);
                const float dx=detail::wire::fma(-k.localCompliance,forces[running[i]->midi-first].bridge,
                                               detail::wire::fma(b.xx,a,-b.xv*u));
                board.apply(b,j);
                rail0+=b.response[pins]*j;
                rail1+=b.response[pins+1]*j;
                rail2+=b.response[pins+2]*j;
                const float g=detail::wire::fma(k.shared,dx,forces[running[i]->midi-first].bearing);
                const float w=f.first==pins ? detail::wire::fma(f.a,rail0,f.b*rail1)
                                           : detail::wire::fma(f.a,rail1,f.b*rail2);
                const float t=detail::wire::fma(f.xv,g,f.vv*w);
                const float df=detail::wire::fma(f.xx,g,-f.xv*w);
                frontKick[running[i]->midi-first]=t;
                rail0+=f.response[pins]*t;
                rail1+=f.response[pins+1]*t;
                rail2+=f.response[pins+2]*t;
                x+=b.response[pin]*j; y+=b.response[pin+1]*j;
                x+=f.response[pin]*t; y+=f.response[pin+1]*t;
                // Keep the remaining pins up to date for the next group.
                static_assert(pins%8==0);
                for (int p=0;p<pins;p+=8) {
                    using namespace detail::wire;
                    const auto once=mad(load<Pack>(b.response.data()+p),all(j),load<Pack>(v.data()+p));
                    store(v.data()+p,mad(load<Pack>(f.response.data()+p),all(t),once));
                }
                drive[i]={dx,df,k.hammer.inFlight};
                if (k.hammer.inFlight) strikes[hits++]=i;
                ++i;
            } while (i<count && running[i]->port.first==pin);
        }
        return hits;
    }
#endif

    Stereo step() noexcept {
        int hits=0;
#ifdef GRAND_WIRE_SIMD
        if (settings.compactBridge) hits=compactExchange();
        else
#endif
        for (int i=0;i<count;++i) {
            auto& k=*running[i];
            if (k.lever.active) k.moveKey(dt,sustain,soft);
            float j;
            const float dx=board.exchange(k.port,forces[running[i]->midi-first].bridge*k.transmission,j)-k.localCompliance*forces[running[i]->midi-first].bridge;
            board.apply(k.port,j);
            // Project the changed string coordinate onto the second
            // bearing before its exchange. This preserves the work of
            // each rotation even when the end projections overlap.
            const float df=board.exchange(k.front,forces[running[i]->midi-first].bearing+k.shared*dx,frontKick[running[i]->midi-first]);
            drive[i]={dx,df,k.hammer.inFlight};
            if (k.hammer.inFlight) strikes[hits++]=i;
        }
        // Once the bridge has supplied both displacements, each hammer is
        // independent until it returns its reaction to the action rail.
        if (hits==1) impact(strikes[0]);
        else if (hits>1) team.compute([this,hits](int worker) {
            for (int n=worker;n<hits;n+=settings.threads) impact(strikes[n]);
        });
        // The three front bearings are disjoint from the bridge pins.
        // Accumulate their impulses, rail loads and friction in the original
        // key order, even when several hammers hit within the same sample.
        for (int i=0;i<count;++i) {
            auto& k=*running[i];
            board.apply(k.front,frontKick[running[i]->midi-first]);
            if (k.knockDelay>0) --k.knockDelay;
            if (k.keyImpulse!=0 && !k.knockDelay) {
                board.knock(float(settings.mechanics)*k.keyImpulse,k.midi);
                k.keyImpulse=0;
            }
            // The action transmits part of the hammer reaction to the
            // wooden rail. Its finite compliance spreads the impulse,
            // exciting the plate without sending a click to the output.
            // This path starts at string contact. Only the keybed impulse
            // waits for key travel to reach the front rail.
            if (k.reaction>0 || k.flex>1.e-12f) {
                k.rail+=k.railPole*(k.reaction-k.rail);
                k.flex+=k.railPole*(k.rail-k.flex);
                k.reaction=0;
                const float j=float(settings.mechanics)*k.flex;
                board.impulse[k.front.first]+=k.front.a*j;
                board.impulse[k.front.first+1]+=k.front.b*j;
            }
            if (k.action>1.e-6f || k.rustle>1.e-6f) {
                // Friction excites the wood through the action seats.
                const float j=float(dt*settings.mechanics)*k.noise();
                k.action*=noiseRate;
                board.impulse[k.front.first]+=k.front.a*j;
                board.impulse[k.front.first+1]+=k.front.b*j;
            }
        }
        Stereo outgoing{},reflected{};
        board.prepare();
        team.compute([this](int index){ advance(index); });
#ifdef LOD_SLEEP
        if ((++clock&63u)==0) settle();
#endif
        Stereo s=board.finish(settings.room>0 ? &outgoing : nullptr,reflected,team);
        if (settings.room>0) {
            const float send=float(settings.room);
            if (distant) {
                // The late field depends nonlinearly on the room send.
                // Apply the array gains to the resulting pressures.
                const Stereo a=room.step({},outgoing,send);
                const Stereo b=distant->step({},outgoing,send);
                s.l+=float((1-farMix)*a.l+farMix*b.l);
                s.r+=float((1-farMix)*a.r+farMix*b.r);
            } else s=room.step(s,outgoing,send);
            s.l+=send*reflected.l;
            s.r+=send*reflected.r;
        }
        s=board.microphone(s);
        if (std::abs(s.l)+std::abs(s.r)>1.8e-7f) quiet=0;
        else if (++quiet>=settings.sampleRate/2) retireTail();
        const float gain=float(.167*settings.gain);
        return {protect(s.l*gain),protect(s.r*gain)};
    }
};

Piano::Piano(const Settings& s):impl_(std::make_unique<Impl>(validate(s))) {}
Piano::~Piano()=default;
void Piano::noteOn(int midi, int velocity) noexcept {
    if (!impl_->valid(midi)) return;
    if (velocity<=0) return noteOff(midi);
    auto& p=*impl_;
    auto& k=p.keys[midi-first];
    k.lever={};
    const double speed=.188+5.06*std::pow(p.settings.voicing.value(Velocity,std::min(velocity,127))/127.,p.settings.touch);
    p.pristine=false;
    k.strike(speed,p.soft,.00022);
    p.update();
}
void Piano::noteOff(int midi) noexcept {
    if (!impl_->valid(midi)) return;
    auto& p=*impl_;
    auto& k=p.keys[midi-first];
    if (k.lever.active) { k.lever.newtons=0; return; }
    if (!k.down) return;
    k.down=false;
    k.action+=.085f;
    k.keyImpulse-=.00049f;
    p.update();
}

void Piano::keyForce(int midi,double newtons) noexcept {
    if (!impl_->valid(midi) || !std::isfinite(newtons)) return;
    if (newtons<=0) return noteOff(midi);
    auto& p=*impl_;
    auto& k=p.keys[midi-first];
    p.pristine=false;
    k.lever.newtons=std::min(newtons,18.);
    if (!k.lever.active) {
        k.lever.active=true;
        p.update();
    }
}
double Piano::keyTravel(int midi) const noexcept {
    return impl_->valid(midi) ? impl_->keys[midi-first].lever.travel : 0;
}

void Piano::setResponse(const Voicing& v) noexcept {
    auto& p=*impl_;
    if(!v.valid())return;
    std::copy_n(v.values.begin(),14,p.settings.voicing.values.begin());
    const float lift=float(v.value(Pedal,p.cc64))/127.f;
    if(lift!=p.sustain){p.sustain=lift;p.update();}
}

void Piano::control(int cc, int value) noexcept {
    auto& p=*impl_;
    float level=std::clamp(value,0,127)/127.f;
    switch (cc) {
    case 64:
        p.cc64=std::clamp(value,0,127);
        level=float(p.settings.voicing.value(Pedal,p.cc64))/127.f;
        // The felt rail cushions the return stroke more than the lift.
        p.board.knock(float((level>p.sustain ? .00040 : .00015)*p.settings.mechanics)*(level-p.sustain));
        p.sustain=level;
        break;
    case 66:
        if ((level>=.5f)==p.sostenuto) return;
        p.sostenuto=level>=.5f;
        for (auto& k:p.keys) k.caught=p.sostenuto && k.down;
        break;
    case 67: p.soft=level; return;
    case 120: reset(); return;
    case 121:
        p.cc64=0;p.soft=p.sustain=0; p.sostenuto=false;
        for (auto& k:p.keys) k.caught=false;
        break;
    case 123:
        for (auto& k:p.keys) { k.down=false; k.lever={}; }
        break;
    default: return;
    }
    p.update();
}
void Piano::render(float* left, float* right, std::size_t frames) noexcept {
    auto& p=*impl_;
    // Subnormal floats in very long decays can stall the entire audio thread.
    // Preserve the host DAW's floating point environment across this call.
#if defined(__SSE2__) || defined(_M_X64)
    const unsigned saved=_mm_getcsr();
    _mm_setcsr(saved | 0x8040u); // flush-to-zero and denormals-are-zero
#endif
    // EXPERIMENT: once per block, let keys whose dampers have settled since the last event go reduced or leave (bits 1 and 4)
    if ((exp_::get() & 5) && p.count && !p.pristine) { const int q=p.quiet; p.update(); p.quiet=q; }
    std::size_t i=0;
    // Hosts can send neutral CC64/66/121/123 repeatedly before a note.
    // The full scale remains exactly at rest, but its clocks still run.
    if (p.pristine && p.count) {
        const int timeout=p.settings.sampleRate/2;
        const int n=int(std::min(frames,std::size_t(timeout-p.quiet)));
        p.quiet+=n;
        if (p.quiet==timeout) p.retireTail();
        else {
            p.board.advanceSilence(n);
            if (p.settings.room>0) {
                p.room.advanceSilence(n);
                if (p.distant) p.distant->advanceSilence(n);
            }
        }
    } else {
#ifdef LOD_WAKEALL
        for (;i<frames && p.live;++i) {
#else
        for (;i<frames && p.count;++i) {
#endif
            const auto s=p.step();
            left[i]=s.l; right[i]=s.r;
        }
    }
    p.team.rest();
    if (i<frames) {
        std::fill_n(left+i,frames-i,0.f);
        std::fill_n(right+i,frames-i,0.f);
    }
#if defined(__SSE2__) || defined(_M_X64)
    _mm_setcsr(saved);
#endif
}
void Piano::reset() noexcept {
    auto& p=*impl_;
    p.count=p.quiet=0;
#ifdef LOD_WAKEALL
    p.live=false; p.wakeAll=false; p.moved={}; p.holdOff=p.clock;
#endif
    p.pristine=true;
    p.forces={};
    p.cc64=0;p.soft=p.sustain=0; p.sostenuto=false;
    p.board.reset();
    p.room.reset();
    if (p.distant) p.distant->reset();
    for (auto& k:p.keys) {
        k.clear();
        k.event={};
        k.stroke=std::uint32_t(k.midi)*2946739u;
    }
}
int Piano::sampleRate() const noexcept { return impl_->settings.sampleRate; }
KeyInfo Piano::keyInfo(int midi) const noexcept {
    return impl_->valid(midi) ? impl_->keys[midi-first].info : KeyInfo{};
}
int Piano::activeKeys() const noexcept { return impl_->count; }
double Piano::stringEnergy(int midi) const noexcept {
    if (!impl_->valid(midi)) return 0;
    double sum=0;
    for (const auto& m:impl_->keys[midi-first].modes)
        for (int i=0;i<lanes;++i) sum+=m.x[i]*m.x[i]+m.v[i]*m.v[i];
    const auto& key=impl_->keys[midi-first];
    double combined=0;
    for (int j=0;j<key.info.strings;++j) {
        const auto& w=key.strings[j];
        for (int i=0;i<w.na;++i) {
            const auto& m=w.axial;
            sum+=m.x[i]*m.x[i]+m.v[i]*m.v[i];
        }
        combined+=w.strain;
        sum+=.5*std::pow(w.strain/key.beta,2)/key.axialSeries;
    }
    return .5*sum+key.supportEnergy*combined*combined;
}
Impact Piano::lastStrike(int midi) const noexcept {
    return impl_->valid(midi) ? impl_->keys[midi-first].event : Impact{};
}
double Piano::bodyEnergy() const noexcept { return impl_->board.energy(); }
double Piano::airEnergy() const noexcept { return impl_->board.airEnergy(); }
int Piano::bodyModes() const noexcept { return impl_->board.modeCount(); }
} // namespace grand
