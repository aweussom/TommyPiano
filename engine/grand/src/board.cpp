#include "board.hpp"
#include "wire_simd.hpp"
#ifdef GRAND_DETAILED
#include <instrument_hd.inc>
#else
#include <instrument.inc>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace grand::detail {
namespace {
constexpr double pi=std::numbers::pi;
static_assert(ports==model::ports && model::anchors[0]==17 && model::anchors[maxPins-1]==108);
constexpr int packs=4;
// Live mode samples the same operator at a subset of the physical pins.
constexpr int liveNotes[]={21,29,35,40,41,44,48,52,57,62,68,74,81,89,98,108};
static_assert(std::size(liveNotes)==Board::livePins);
double scatter(int i, int j) {
    const double n = std::sin(i*73.523 + j*19.177) * 43758.5453;
    return n - std::floor(n) - .5;
}
float pole(double f,int fs) {
    return float(1-std::exp(-2*pi*f/fs));
}
} // namespace


Anchor geometry(int note) {
    int i=1;
    while (note>model::scale[i][0]) ++i;
    const auto& a=model::scale[i-1];
    const auto& b=model::scale[i];
    const double t=double(note-a[0])/(b[0]-a[0]);
    auto interp=[&](int k) {
        return a[k]>0 && b[k]>0 ? a[k]*std::pow(double(b[k])/a[k],t)
                                : std::lerp(double(a[k]),double(b[k]),t);
    };
    return {interp(1),interp(2)*.001,interp(3)*.001};
}

Board::Board(int fs,double treble,double farMix,bool compact,bool room,double bodyMic) :
    pins(compact ? int(std::size(liveNotes)) : maxPins),active(pins+3),
    delay(int(std::lround(double(model::delay)*fs/model::rate))),
    flight(active,room ? 4 : 2,fs,delay),rate(float(fs)), smooth(pole(183,fs)),
    shelf(pole(1080,fs)),balance(float(treble)) {
    bank.resize(((model::count+lanes*packs-1)/(lanes*packs))*packs);
    map.resize(bank.size()*active);
    int src[ports];
    for (int k=0;k<pins;++k) src[k]=compact ? liveNotes[k]-17 : k;
    for (int k=pins;k<active;++k) src[k]=maxPins+k-pins;
    const double fraction=double(delay)/fs-double(model::delay)/model::rate;
    // Mix pressure at the two modeled spacings. Use identical gains in
    // the initial flight, the modal continuation and the room projection.
    // The aligned lower spot belongs to the near array only.
    const auto blend=[farMix](double nearValue,double farValue) {
        return (1-farMix)*nearValue+farMix*farValue;
    };
    bodyMic*=1-farMix;
    travel.resize(std::size_t(std::lround(model::roomLag*fs)));
    reflections.resize(room ? std::size(model::roomOmega) : 0);
    // Keep only the selected ports in each reflection row. The compact
    // bridge should not stream two full sets of HD coefficients per mode.
    reflectionMap.resize(reflections.size()*2*active);
    for (std::size_t i=0;i<reflections.size();++i) {
        auto& m=reflections[i];
        const double r=std::exp(double(model::roomDecay[i])/fs);
        const double t=double(model::roomOmega[i])/fs;
        m.c=float(r*std::cos(t));
        m.s=float(r*std::sin(t));
        m.l=float(blend(model::roomPickup[0][i],model::roomPickup[2][i]));
        m.r=float(blend(model::roomPickup[1][i],model::roomPickup[3][i]));
        auto* row=reflectionMap.data()+2*active*i;
        for (int k=0;k<active;++k) {
            row[k]=model::roomReal[i][src[k]];
            row[k+active]=model::roomImag[i][src[k]];
        }
    }
    for (int j=0;j<model::count;++j) {
        auto& m=bank[j/lanes];
        const int i=j%lanes;
        const double w=model::omega[j], loss=model::loss[j];
        const double r=std::exp(-loss/fs);
        m.c[i]=float(r*std::cos(w/fs));
        m.s[i]=float(r*std::sin(w/fs));
        // Continue the flight integral at this sample rate's first
        // sample after the direct, lid and floor wavefronts arrive.
        const double c=std::exp(-loss*fraction)*std::cos(w*fraction);
        const double s=std::exp(-loss*fraction)*std::sin(w*fraction);
        // A separate pressure receiver below the bass half of the
        // board is shared by the stereo pair. Superpose complete
        // impulse responses (wavefront and modal continuation).
        const double bv=bodyMic*model::belowVelocity[j];
        const double bx=bodyMic*model::belowStrain[j];
        const double lv=blend(model::leftVelocity[j],model::farLeftVelocity[j]);
        const double lx=blend(model::leftStrain[j],model::farLeftStrain[j]);
        const double rv=blend(model::rightVelocity[j],model::farRightVelocity[j]);
        const double rx=blend(model::rightStrain[j],model::farRightStrain[j]);
        m.lv[i]=float(c*(lv+bv)+s*(lx+bx));
        m.lx[i]=float(c*(lx+bx)-s*(lv+bv));
        m.rv[i]=float(c*(rv+bv)+s*(rx+bx));
        m.rx[i]=float(c*(rx+bx)-s*(rv+bv));
        // Two other outgoing directions illuminate the room, independent
        // of the listener. Their pressure never enters the direct path.
        m.hallV[i]=float(blend(model::roomV[0][j],model::roomV[2][j]));
        m.hallX[i]=float(blend(model::roomX[0][j],model::roomX[2][j]));
        m.hallW[i]=float(blend(model::roomV[1][j],model::roomV[3][j]));
        m.hallY[i]=float(blend(model::roomX[1][j],model::roomX[3][j]));
        m.fv[i]=float(c*model::frontVelocity[j]+s*model::frontStrain[j]);
        m.fx[i]=float(c*model::frontStrain[j]-s*model::frontVelocity[j]);
        m.sv[i]=float(c*model::sideVelocity[j]+s*model::sideStrain[j]);
        m.sx[i]=float(c*model::sideStrain[j]-s*model::sideVelocity[j]);
        for (int k=0;k<active;++k) {
            map[(j/(lanes*packs)*active+k)*packs+(j/lanes)%packs].phi[i]=model::port[src[k]][j];
        }
    }
    for (int k=0;k<active;++k) for (int l=0;l<=k;++l) {
        double product=0;
        for (int j=0;j<model::count;++j)
            product+=double(model::port[src[k]][j])*model::port[src[l]][j];
        gram[k][l]=gram[l][k]=float(product);
    }
    std::vector<float> path(delay);
    auto init=[&](int receiver,const auto& table,const auto& farTable) {
        for (int k=0;k<active;++k) {
            for (int t=0;t<delay;++t) {
                const double a=double(t)*model::rate/fs;
                const int i=int(a);
                auto pressure=[&](int index){
                    const double direct=blend(table[src[k]][index],farTable[src[k]][index]);
                    return receiver<2 ? float(direct+bodyMic*model::belowHead[src[k]][index]) : table[src[k]][index];
                };
                const float p=pressure(i);
                const float q=pressure(std::min(i+1,model::delay-1));
                path[t]=p+float(a-i)*(q-p);
            }
            flight.setKernel(receiver,k,path.data());
        }
    };
    init(0,model::leftHead,model::farLeftHead);
    init(1,model::rightHead,model::farRightHead);
    if (room) {
        init(2,model::frontHead,model::frontHead);
        init(3,model::sideHead,model::sideHead);
    }
}

Bridge Board::bridge(int note,double g2,double fs) const {
    if (pins==maxPins) {
        const int i=std::min(note-17,pins-2);
        return port(i,float(note-17-i),g2,fs);
    }
    // Separate bass and treble bridges. Do not interpolate across the break.
    int i=0;
    while (i+2<pins && note>liveNotes[i+1]) ++i;
    if (note==41) i=4;
    return port(i,float(note-liveNotes[i])/(liveNotes[i+1]-liveNotes[i]),g2,fs);
}

Bridge Board::bearing(int note,double g2,double fs) const {
    const float t=std::clamp((note-21)/43.5f,0.f,2.f);
    return port(pins+(t>1),t>1 ? t-1 : t,g2,fs);
}

Bridge Board::port(int i,float mix,double g2,double fs) const {
    Bridge b;
    b.first=i;
    b.b=std::clamp(mix,0.f,1.f);
    b.a=1-b.b;
    for (int k=0;k<active;++k) b.response[k]=b.a*gram[i][k]+b.b*gram[i+1][k];
    const double d2=b.a*b.response[i]+b.b*b.response[i+1];
    if (g2>0 && d2>0) {
        const double w=std::sqrt(g2*d2);
        b.xx=float((std::cos(w/fs)-1)/g2);
        b.xv=float(std::sin(w/fs)/w);
        b.vv=float((std::cos(w/fs)-1)/d2);
    }
    return b;
}

float Board::exchange(const Bridge& b,float force,float& impulseOut) noexcept {
    // Exact rotation between g.x and phi.v. Update the port projections
    // immediately, then apply their accumulated impulses to the plate once.
    const float v = b.a*velocity[b.first] + b.b*velocity[b.first+1];
    const float j = b.xv*force + b.vv*v;
    impulseOut=j;
    constexpr int livePorts=int(std::size(liveNotes))+3;
    if (active==livePorts) {
        for (int k=0;k<livePorts;++k) velocity[k]+=b.response[k]*j;
    } else {
        for (int k=0;k<ports;++k) velocity[k]+=b.response[k]*j;
    }
    return b.xx*force - b.xv*v;
}


void Board::knock(float momentum,int note) noexcept {
    const float t=note ? std::clamp((note-21)/43.5f,0.f,2.f) : 1.f;
    support[pins]+=momentum*std::max(1-t,0.f);
    support[pins+1]+=momentum*(1-std::abs(t-1));
    support[pins+2]+=momentum*std::max(t-1,0.f);
}

void Board::prepare() noexcept {
    for (int k=pins;k<active;++k) {
        cushion[k]+=smooth*(support[k]-cushion[k]);
        rail[k]+=smooth*(cushion[k]-rail[k]);
        support[k]=0;
        impulse[k]+=rail[k];
    }
}

void Board::advance(int part,bool room) noexcept {
    if (pins==maxPins) advanceBank<ports>(part,room);
    else advanceBank<int(std::size(liveNotes))+3>(part,room);
}

template<int n>
void Board::advanceBank(int part,bool room) noexcept {
    using namespace wire;
    auto& out=result[part];
    const auto first=bank.size()/packs*part/partitions*packs;
    const auto last=bank.size()/packs*(part+1)/partitions*packs;
    alignas(32) float sum[n][lanes]{},l[lanes]{},r[lanes]{},f[lanes]{},s[lanes]{};
    alignas(32) float hl[lanes]{},hr[lanes]{};
    // Advance four SIMD packs together. The independent accumulators
    // hide FMA latency. Within each projection keep the original summation
    // order, including for the velocities returned to the mechanical ports.
    const auto* projection=map.data()+first*n;
    for (std::size_t t=first;t<last;t+=packs) {
        // TommyGrand: written out for AVX2, MSVC does not vectorise the loops
        static_assert(lanes==width);
        Pack dv[packs]{};
        for (int k=0;k<n;++k) {
            const auto push=all(impulse[k]);
            for (int j=0;j<packs;++j) dv[j]=mad(push,load<Pack>(projection[k*packs+j].phi),dv[j]);
        }
        Pack velocityOf[packs];
        for (int j=0;j<packs;++j) {
            auto& m=bank[t+j];
            const auto x=load<Pack>(m.x),v=load<Pack>(m.v)+dv[j];
            auto add=[&](float* sum,const float* byV,const float* byX) {
                store(sum,mad(load<Pack>(byX),x,mad(load<Pack>(byV),v,load<Pack>(sum))));
            };
            add(l,m.lv,m.lx); add(r,m.rv,m.rx);
            add(hl,m.hallV,m.hallX); add(hr,m.hallW,m.hallY);
            add(f,m.fv,m.fx); add(s,m.sv,m.sx);
            const auto c=load<Pack>(m.c),q=load<Pack>(m.s);
            velocityOf[j]=nmad(q,x,c*v);
            store(m.v,velocityOf[j]);
            store(m.x,mad(q,v,c*x));
        }
        for (int k=0;k<n;++k) {
            auto v=load<Pack>(sum[k]);
            for (int j=0;j<packs;++j) v=mad(load<Pack>(projection[k*packs+j].phi),velocityOf[j],v);
            store(sum[k],v);
        }
        projection+=n*packs;
    }
    auto& tail=out.tail;
    tail={};
    for (int i=0;i<lanes;++i) {
        tail[0]+=l[i]; tail[1]+=r[i];
        tail[2]+=f[i]; tail[3]+=s[i];
    }
    for (int k=0;k<n;++k) {
        float s=0;
        for (int i=0;i<lanes;++i) s+=sum[k][i];
        out.velocity[k]=s;
    }
    out.hall={};
    if (room) {
        auto& q=out.hall;
        for (int i=0;i<lanes;++i) { q.l+=hl[i]; q.r+=hr[i]; }
        const auto end=reflections.size()*(part+1)/partitions;
        for (auto index=reflections.size()*part/partitions;index<end;++index) {
            auto& m=reflections[index];
            // Specialize the GCC port loop without changing Clang's
            // runtime-width reduction tree.
            constexpr int width=n;
            const auto* row=reflectionMap.data()+2*width*index;
            float x=m.x,y=m.y;
            auto xs=all(0),ys=all(0);
            int k=0;
            for (;k+8<=width;k+=8) {
                const auto push=load<Pack>(impulse.data()+k);
                xs=mad(push,load<Pack>(row+k),xs);
                ys=mad(push,load<Pack>(row+k+width),ys);
            }
            for (;k<width;++k) {
                x+=impulse[k]*row[k];
                y+=impulse[k]*row[k+width];
            }
            x+=total(xs); y+=total(ys);
            q.l+=m.l*x; q.r+=m.r*x;
            m.x=m.c*x-m.s*y; m.y=m.s*x+m.c*y;
        }
    }
}

Stereo Board::finish(Stereo* outgoing,Stereo& reflected,Team& team) noexcept {
    Flight::Signals tail{};
    Stereo q{};
    velocity={};
    for (const auto& p:result) {
        for (int k=0;k<active;++k) velocity[k]+=p.velocity[k];
        for (std::size_t k=0;k<tail.size();++k) tail[k]+=p.tail[k];
        q.l+=p.hall.l; q.r+=p.hall.r;
    }
    const auto pressure=flight.step(impulse.data(),tail,&team);
    if (outgoing) {
        // Only the reflected pressure is delayed here. There is no path
        // from the room network back to the string or bridge solver.
        reflected=travel[next];
        travel[next]=q;
        if (++next==travel.size()) next=0;
        *outgoing={rate*pressure[2],rate*pressure[3]};
    }
    impulse={};
    return {rate*pressure[0],rate*pressure[1]};
}

Stereo Board::microphone(Stereo p) noexcept {
    if (balance!=1) {
        low.l+=shelf*(p.l-low.l); low.r+=shelf*(p.r-low.r);
        p.l=low.l+balance*(p.l-low.l); p.r=low.r+balance*(p.r-low.r);
    }
    return p;
}

void Board::reset() noexcept {
    velocity=impulse=support=rail=cushion={};
    low={}; next=0;
    for (auto& m:reflections) m.x=m.y=0;
    std::fill(travel.begin(),travel.end(),Stereo{});
    flight.reset();
    for (auto& m:bank) {
        std::fill_n(m.x,lanes,0.f);
        std::fill_n(m.v,lanes,0.f);
    }
}

double Board::energy() const noexcept {
    double e=0;
    for (auto& m:bank) for (int i=0;i<lanes;++i)
        e+=.5*(m.x[i]*m.x[i]+m.v[i]*m.v[i]);
    return e;
}

double Board::airEnergy() const noexcept {
    // Cycle-averaged partition in the coupled eigenbasis.
    double e=0;
    for (int i=0;i<model::count;++i) {
        const auto& m=bank[i/lanes];
        const float x=m.x[i%lanes],v=m.v[i%lanes];
        e+=.5*(x*x+v*v)*model::airFraction[i];
    }
    return e;
}
int Board::modeCount() const noexcept { return model::count; }

Room::Room(int rate,bool farMics,double roomTime) : reflection(farMics ? .49f : .89f) {
    // Each reflection reaches the *same* stereo pair. Its inter-channel
    // delay is bounded by the actual capsule spacing divided by c.
    constexpr double earlyMs[]={7.2,12.,16.15,22.35,26.05,31.1};
    constexpr double directions[]={.82,-.66,.35,-.91,.54,-.27};
    constexpr float gains[]={.26f,.23f,.18f,.17f,.145f,.115f};
    const double separation=rate*(farMics ? model::farSpan : model::span)/340.;
    int size=1;
    while (size<rate*.034) size*=2;
    history.resize(size);
    mask=size-1;
    for (int i=0;i<6;++i) {
        const double t=earlyMs[i]*.001*rate, delta=.5*directions[i]*separation;
        walls[2*i]={int(std::round(t-delta)),gains[i]};
        walls[2*i+1]={int(std::round(t+delta)),gains[i]};
    }
    absorb=pole(3100,rate);

    constexpr double scattering[]={1.07,1.43,2.59,2.27,4.03,4.79,7.21,6.37};
    for (int i=0;i<8;++i) {
        diffusion[i].line.resize(std::size_t(std::round(scattering[i]*.001*rate)));
        diffusion[i].g=i%3 ? .61f : -.58f;
    }
    constexpr double delays[]={.01943,.02207,.02561,.02689,.02983,.03173,.03409,.03791,
                               .03941,.04231,.04471,.04753,.05111,.05479,.05837,.06317};
    for (int i=0;i<16;++i) {
        auto& p=paths[i];
        // Uniform direction cosines approximate an isotropic incident
        // field. Read each travelling wave twice, preserving its phase
        // between ears at low frequencies. Keep feedback paths unchanged.
        p.offset=separation*((2*((7*i+2)%16)+1)/16.-1);
        p.excursion=(.000075+.000055*scatter(i,31))*rate;
        p.line.resize(std::size_t(std::ceil(delays[i]*rate+p.excursion))+1);
        p.feedback=float(std::pow(.001,delays[i]/roomTime));
        const double step=2*pi*(.31+.29*scatter(i,44))/rate;
        p.stepSin=std::sin(step);
        p.stepCos=std::cos(step);
    }
    crossover=pole(135,rate);
    loss=pole(5050,rate);
}

Stereo Room::step(Stereo direct,Stereo in,float mix) noexcept {
    wallState.l+=absorb*(in.l-wallState.l);
    wallState.r+=absorb*(in.r-wallState.r);
    Stereo early{};
    for (int i=0;i<12;i+=2) {
        const auto a=history[(pos-walls[i].delay)&mask];
        const auto b=history[(pos-walls[i+1].delay)&mask];
        early.l+=walls[i].gain*(i&2 ? a.l : a.r);
        early.r+=walls[i+1].gain*(i&2 ? b.l : b.r);
    }

    // Scatter before recirculation. All-pass sections spread each input
    // over many arrival times without reshaping its steady-state spectrum.
    longWave.l+=crossover*(in.l-longWave.l);
    longWave.r+=crossover*(in.r-longWave.r);
    Stereo feed{in.l-longWave.l,in.r-longWave.r};
    for (int i=0;i<8;i+=2) {
        const float l=diffusion[i].tick(feed.l);
        const float r=diffusion[i+1].tick(feed.r);
        feed={.70710678f*(l+r),.70710678f*(l-r)};
    }
    // The scattering network also feeds the early reflections.
    history[pos]={wallState.l+.46f*feed.l,wallState.r+.46f*feed.r};
    pos=(pos+1)&mask;
    float x[16];
    float l=0,r=0;
    for (int i=0;i<16;++i) {
        auto& p=paths[i];
        // Slow, sub-millisecond decorrelation only in the late field.
        const double sine=p.rotate();
        const double offset=1+p.excursion*(1+sine);
        const auto jump=std::size_t(offset);
        auto k=p.pos+jump;
        if (k>=p.line.size()) k-=p.line.size();
        const auto next=(k+1==p.line.size()) ? 0 : k+1;
        const float y=p.line[k]+float(offset-jump)*(p.line[next]-p.line[k]);
        p.state+=loss*(y-p.state);
        x[i]=p.state;
        const double shifted=offset+std::abs(p.offset);
        const auto n=std::size_t(shifted);
        auto u=p.pos+n;
        if (u>=p.line.size()) u-=p.line.size();
        const auto v=(u+1==p.line.size()) ? 0 : u+1;
        const float z=p.line[u]+float(shifted-n)*(p.line[v]-p.line[u]);
        p.other+=loss*(z-p.other);
        const float g=(i&4 ? -.35355339f : .35355339f);
        l+=g*(p.offset>0 ? p.other : p.state);
        r+=g*(p.offset>0 ? p.state : p.other);
    }
    // Orthogonal feedback with path-dependent absorption.
    for (int stride=1;stride<16;stride*=2)
        for (int j=0;j<16;j+=stride*2)
            for (int k=j;k<j+stride;++k) {
                const float a=x[k],b=x[k+stride];
                x[k]=a+b; x[k+stride]=a-b;
            }
    for (int i=0;i<16;++i) {
        auto& p=paths[i];
        const float input=(i&2 ? feed.l : feed.r)*(i&8 ? -.35355339f : .35355339f);
        p.line[p.pos]=input+.25f*p.feedback*x[(i+5)&15];
        if (++p.pos==p.line.size()) p.pos=0;
    }
    // At the high end of the room send, bring up the diffuse field
    // without increasing the gain around the feedback loop.
    const float late=.67f+1.12f*mix*mix*mix;
    return {direct.l+reflection*mix*(early.l+late*l),direct.r+reflection*mix*(early.r+late*r)};
}

void Room::advanceSilence(int frames) noexcept {
    // All delay lines are empty. Preserve the modulation recurrence,
    // including its rounding, until the first excitation.
    pos=(pos+frames)&mask;
    for (auto& d:diffusion) d.pos=(d.pos+frames)%d.line.size();
    for (auto& p:paths) {
        p.pos=(p.pos+frames)%p.line.size();
        for (int i=0;i<frames;++i) p.rotate();
    }
}

void Room::reset() noexcept {
    pos=0;
    wallState=longWave={};
    std::fill(history.begin(),history.end(),Stereo{});
    for (auto& d:diffusion) {
        std::fill(d.line.begin(),d.line.end(),0.f);
        d.pos=0;
    }
    for (auto& p:paths) {
        std::fill(p.line.begin(),p.line.end(),0.f);
        p.state=p.other=0; p.pos=0;
        p.phaseSin=0; p.phaseCos=1;
    }
}
} // namespace grand::detail
