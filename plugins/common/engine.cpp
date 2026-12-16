#include "common/engine.hpp"
#include <locale>
#include <sstream>

namespace rg {
void format(int i,float v,char* out,size_t n){
    v=params[i].clean(v);
    if(i==Preset)std::snprintf(out,n,"%ls",studio::library()[int(v)].name);
    else if(i==Quality)std::snprintf(out,n,"%s",qualityName[int(v)]);
    else if(i==Language)std::snprintf(out,n,"%s",v?"EN":"RU");
    else if(i==Extended)std::snprintf(out,n,"%s",v?"92":"88");
    else std::snprintf(out,n,"%.*f",params[i].decimals,double(v));
}
bool parse(int i,const char* text,double& value){
    if(i<0||i>=Count||!text)return false;
    if(!params[i].decimals){
        for(int v=int(params[i].low);v<=params[i].high;++v){
            char label[64]{};format(i,float(v),label,sizeof label);
            if(!std::strcmp(text,label)){value=v;return true;}
        }
    }
    // Host text may use a decimal comma. Never change the host's locale.
    std::string number(text);
    std::replace(number.begin(),number.end(),',','.');
    std::istringstream input(number);
    input.imbue(std::locale::classic());
    double x;
    if(!(input>>x)||!std::isfinite(x))return false;
    input>>std::ws;
    if(!input.eof())return false;
    value=params[i].clean(x);return true;
}
Engine::Engine(){
    for(int i=0;i<Count;++i)controls[i]=params[i].initial;
    (void)studio::library();
}
Engine::~Engine(){stop();}
void Engine::set(int i,double value){
    if(i<0||i>=Count||!std::isfinite(value))return;
    float x=params[i].clean(value);
    if(i==Preset){
        const auto& s=studio::library()[int(x)].settings;
        const double group[]={s.hardness,s.touch,s.coupling,s.decay,s.unison,s.mechanics,
            s.farMix,s.bodyMic,s.room,s.roomTime,s.treble,1000*s.damperTime,s.tuning,s.stretch};
        for(int k=Hardness;k<=Stretch;++k)controls[k]=float(group[k-Hardness]);
    }
    if(controls[i].exchange(x)!=x||i==Preset){
        if(structural(i))++changed;
        else if(i>=VoicingBase)responseDirty=true;
    }
}
void Engine::edit(int i,float x){
    set(i,x);
    if(host){
        host->edited(i,get(i));
        if(i==Preset)for(int j=Hardness;j<=Stretch;++j)host->edited(j,get(j));
    }
}
Values Engine::snapshot()const{
    Values result;
    for(int i=0;i<Count;++i)result[i]=get(i);
    return result;
}
grand::Voicing Engine::voicing()const{
    grand::Voicing result;
    for(int j=0;j<grand::AdjustmentCount;j++)result.values[j]=get(VoicingBase+j);
    return result;
}
void Engine::syncResponse(){
    if(active&&responseDirty.exchange(false))active->piano->setResponse(voicing());
}
State Engine::save()const{
    State out={'R','G','1','2',2,0,0,0};
    auto data=snapshot();
    std::memcpy(out.data()+8,data.data(),sizeof data);return out;
}
bool Engine::restore(const State& data){
    size_t bytes=stateSize(data);if(!bytes)return false;
    Values v{};
    for(int i=VoicingBase;i<Count;i++)v[i]=params[i].initial;
    std::memcpy(v.data(),data.data()+8,bytes-8);
    for(int i=0;i<Count;++i)if(!std::isfinite(v[i])||params[i].clean(v[i])!=v[i])return false;
    for(int i=0;i<Count;++i)controls[i]=v[i];
    responseDirty=true;++changed;return true;
}
grand::Settings Engine::settings(int fs,bool master)const{
    auto a=snapshot();
    grand::Settings s;
    std::copy_n(a.begin()+VoicingBase,grand::AdjustmentCount,s.voicing.values.begin());
    s.sampleRate=fs;s.tuning=a[Pitch];s.stretch=a[Stretch];s.touch=a[Touch];
    s.decay=a[Decay];s.coupling=a[Bridge];s.hardness=a[Hardness];s.unison=a[Unison];
    s.mechanics=a[Action];s.farMix=a[Far];s.bodyMic=a[Under];s.treble=std::max(.35,double(a[Treble]));
    s.room=a[Room];s.roomTime=a[Time];s.damperTime=a[Dampers]/1000.;
    s.extendedBass=a[Extended]!=0;s.gain=.45;
    constexpr int limits[]={16,24,48,256};
    int q=master?3:int(a[Quality]);
    s.partials=limits[q];s.compactBridge=q<3;s.threads=int(a[Workers]);
    return s;
}
Engine::Voice* Engine::build(unsigned rev)const{
    auto piano=std::make_unique<grand::Piano>(settings(modelRate,offline));
    return new Voice{std::move(piano),rev};
}
// Build structural changes away from the render thread. A single producer
// owns construction and reclamation. Only the audio thread swaps active.
void Engine::rebuild(unsigned rev){
    while(!quit){
        delete retired.exchange(nullptr);
        const auto next=changed.load();
        if(next!=rev && !ready.load()){
            try{
                std::unique_ptr<Voice> v(build(next));
                if(next==changed.load())ready.store(v.release());
                problem=false;
            }catch(...){problem=true;}
            rev=next;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }
}
// The physical model runs directly at all normal DAW rates. For very low
// or unusually high session rates, keep the resonator in its stable range
// and use a causal, phase-continuous bandlimited converter at the output.
static int internalRate(int fs){
    if(fs<32000)return fs*((32000+fs-1)/fs);
    if(fs<=192000)return fs;
    const int div=(fs+191999)/192000;
    return fs%div?192000:fs/div;
}
unsigned Engine::latency(double fs){
    int model=internalRate(int(fs+.5));
    return fs==model?0u:unsigned(std::ceil(20.*std::max(fs,double(model))/model));
}
void Engine::configureRate(double fs){
    modelRate=internalRate(int(fs+.5));
    // Integer microhertz keeps the conversion phase identical across splits.
    sourceHz=int64_t(modelRate)*1000000;targetHz=std::llround(fs*1000000);
    if(sourceHz==targetHz)return;
    const double delay=latency(fs)*double(modelRate)/fs;
    const double cutoff=.92*std::min(1.,double(fs)/modelRate);
    taps=2*int(std::ceil(delay))+1;
    filter.resize(256*taps);
    constexpr double pi=3.141592653589793;
    for(int p=0;p<256;p++){
        double total=0;
        for(int i=0;i<taps;i++){
            double x=i-delay+p/256.;
            double w=std::abs(x)>=delay?0:.42+.5*std::cos(pi*x/delay)+.08*std::cos(2*pi*x/delay);
            double c=w*(std::abs(x)<1.e-10?cutoff:std::sin(pi*x*cutoff)/(pi*x));
            filter[p*taps+i]=float(c);total+=c;
        }
        for(int i=0;i<taps;i++)filter[p*taps+i]/=float(total);
    }
}
void Engine::resample(float* l,float* r,int n){
    float x[512],y[512];
    while(n>0){
        int count=std::min({n,128,int(512*targetHz/sourceHz)});
        int needed=int((phase+(count-1)*sourceHz)/targetHz);
        if(needed)active->piano->render(x,y,needed);
        int at=0;
        for(int i=0;i<count;i++){
            while(phase>=targetHz){
                phase-=targetHz;head=(head+1)&2047;
                historyL[head]=x[at];historyR[head]=y[at];++at;
            }
            const float* c=filter.data()+((phase*256)/targetHz)*taps;
            double a=0,b=0;
            for(int j=0;j<taps;j++){
                a+=c[j]*historyL[(head-j)&2047];b+=c[j]*historyR[(head-j)&2047];
            }
            *l++=float(a);*r++=float(b);
            phase+=sourceHz;
        }
        n-=count;
    }
}
bool Engine::prepare(double fs,bool master){
    stop();
    if(!(fs>=1000&&fs<=768000))return false;
    rate=fs;offline=master;quit=false;problem=false;
    try{
        configureRate(fs);
        const unsigned rev=changed.load();
        active=build(rev);
        reset();
        if(!offline)worker=std::thread(&Engine::rebuild,this,rev);
        return true;
    }catch(...){stop();problem=true;return false;}
}
void Engine::stop(){
    quit=true;
    if(worker.joinable())worker.join();
    delete ready.exchange(nullptr);delete retired.exchange(nullptr);
    delete active;active=nullptr;
}
void Engine::reset(){
    meter.clear();
    if(active)active->piano->reset();
    for(auto& k:keys)k=0;
    for(auto& k:keyboard)k=0;
    std::fill_n(previous,128,0);std::fill_n(actualPedals,3,0);
    phase=targetHz;head=0;historyL.fill(0);historyR.fill(0);
    peakL=peakR=0;volume=get(Level)/.68f;
}
// Leaving or entering bypass resets the piano. Do it before the first event
// that follows, so a note at the same offset is not cleared afterwards.
void Engine::syncBypass(){
    if(muted!=(get(Bypass)>0)){muted=!muted;reset();}
}
void Engine::midi(int status,int a,int b){
    if(a<0||a>127||b<0||b>127)return;
    syncBypass();
    syncResponse();
    const int op=status&240;
    if(op==176){
        const auto id=mapped(a);
        if(id>=0){controls[id]=b/127.f;actualPedals[id-Sustain]=b;}
        if(a==120||a==123)for(auto& k:keys)k=0;
        if(a==121||a==120){
            for(int j=Sustain;j<=Soft;++j)controls[j]=0;
            std::fill_n(actualPedals,3,0);
        }
        if(active)active->piano->control(a,b);
    }else if(op==144||op==128){
        const int vel=op==144?b:0;
        if(vel)meter.strike(a,vel);
        keys[a]=vel;
        if(active)active->piano->noteOn(a,vel);
    }
}
void Engine::begin(){
    if(!active)return;
    if(panic.exchange(false)){reset();midi(176,121,0);}
    Voice* next=nullptr;
    if(offline&&changed.load()!=active->revision){
        try{next=build(changed.load());}catch(...){problem=true;}
    }else if(!retired.load())next=ready.exchange(nullptr);
    if(next){
        if(next->revision==changed.load()){
            std::swap(active,next);
            responseDirty=true;syncResponse();
            std::fill_n(actualPedals,3,0);
            for(int k=0;k<128;++k)if(int v=keys[k])active->piano->noteOn(k,v);
        }
        if(offline)delete next;else retired.store(next);
    }
    syncBypass();
    for(int k=0;k<128;++k){
        int v=keyboard[k];
        if(v!=previous[k]){previous[k]=v;midi(144,k,v);}
    }
}
void Engine::render(float* l,float* r,int n){
    if(!active||muted){
        std::fill_n(l,n,0.f);std::fill_n(r,n,0.f);return;
    }
    syncResponse();
    for(int k=0;k<3;++k){
        int value=int(std::lround(127*get(Sustain+k)));
        if(value!=actualPedals[k]){active->piano->control(pedals[k],value);actualPedals[k]=value;}
    }
    const float fs=float(rate.load());
    if(targetHz==sourceHz)active->piano->render(l,r,n);else resample(l,r,n);
    meter.measure(*active->piano);
    float v=get(Level)/.68f;
    float a=0,b=0;
    for(int i=0;i<n;++i){
        volume+=.006f*(v-volume);
        l[i]*=volume;r[i]*=volume;
        a=std::max(a,std::abs(l[i]));b=std::max(b,std::abs(r[i]));
    }
    float fade=std::exp(-float(n)/(.18f*fs));
    peakL=std::max(a,peakL.load()*fade);peakR=std::max(b,peakR.load()*fade);
}
void Engine::process(float* l,float* r,double* dl,double* dr,int start,int end){
    if(end<=start)return;
    if(l&&r){render(l+start,r+start,end-start);return;}
    float a[512],b[512];
    for(int i=start;i<end;i+=512){
        int n=std::min(512,end-i);render(a,b,n);
        if(dl&&dr){std::copy_n(a,n,dl+i);std::copy_n(b,n,dr+i);}
    }
}
}
