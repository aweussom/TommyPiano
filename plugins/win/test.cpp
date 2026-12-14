#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "common/vst.hpp"
#include "common/engine.hpp"
#include <clap/clap.h>
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <chrono>
#include <thread>
// Respect the CPU budget of small build runners in both hosts.
const int workers=int(std::clamp(std::thread::hardware_concurrency(),1u,4u));
using namespace Steinberg;
using namespace Steinberg::Vst;
static void check(bool ok,const char* s){if(!ok){printf("FAIL %s\n",s);std::exit(2);}printf("OK  %s\n",s);fflush(stdout);}
#define REF uint32 PLUGIN_API addRef()override{return 1;} uint32 PLUGIN_API release()override{return 1;} tresult PLUGIN_API queryInterface(const TUID,void**)override{return kNoInterface;}
struct Events:IEventList{
    REF
    Vst::Event ev{};bool has=false;
    int32 PLUGIN_API getEventCount()override{return has;}
    tresult PLUGIN_API getEvent(int32 i,Vst::Event& e)override{e=ev;return !i&&has?kResultTrue:kResultFalse;}
    tresult PLUGIN_API addEvent(Vst::Event&)override{return kNotImplemented;}
};
struct Memory:IBStream {
    REF
    std::vector<char> data;size_t pos=0;
    tresult PLUGIN_API read(void* b,int32 n,int32* r)override{
        n=int(std::min<size_t>(n,data.size()-pos));std::memcpy(b,data.data()+pos,n);pos+=n;if(r)*r=n;return kResultOk;
    }
    tresult PLUGIN_API write(void* b,int32 n,int32* r)override{
        auto x=(char*)b;data.insert(data.end(),x,x+n);if(r)*r=n;return kResultOk;
    }
    tresult PLUGIN_API seek(int64,int32,int64*)override{return kNotImplemented;}
    tresult PLUGIN_API tell(int64*)override{return kNotImplemented;}
};
constexpr int N=256,blocks=128;
float l[N],r[N];float* frames[2]={l,r};
std::vector<float> output;
template<class F> void play(F send){
    double left=0,right=0,stereo=0,tail=0;float peak=0;
    output.clear();auto start=std::chrono::steady_clock::now();
    for(int k=0;k<blocks;++k){
        std::fill_n(l,N,NAN);std::fill_n(r,N,NAN);
        send(k);
        for(int i=0;i<N;++i){
            if(!std::isfinite(l[i]+r[i])||(k==0&&i<109&&(l[i]!=0||r[i]!=0)))check(false,"finite audio + onset offset");
            left+=l[i]*l[i];right+=r[i]*r[i];stereo+=std::abs(l[i]-r[i]);peak=std::max(peak,std::abs(l[i]));
            if(k>=50)tail+=l[i]*l[i];
            output.push_back(l[i]);output.push_back(r[i]);
        }
    }
    double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    printf("    48 kHz, 256 frames, peak %.6g, L2 %.6g R2 %.6g, release %.6g, %.2fx realtime\n",peak,left,right,tail,N*blocks/48000./elapsed);
    check(left>0&&right>0&&stereo>0&&tail>0&&peak<1,"stereo audio, note offset 109, note off and resonant tail");
}
void vst(HWND parent){
    auto path="release/v12/Windows/Resonant Grand.vst3/Contents/x86_64-win/Resonant Grand.vst3";
    HMODULE h=LoadLibraryA(path);check(h,"VST3 load");
    auto init=(bool(*)())GetProcAddress(h,"InitDll");auto get=(IPluginFactory*(*)())GetProcAddress(h,"GetPluginFactory");
    check(init&&init()&&get,"VST3 entry");auto* f=get();PClassInfo info{};
    check(f&&f->countClasses()==1&&!f->getClassInfo(0,&info),"VST3 class");
    IComponent* c=nullptr;IAudioProcessor* a=nullptr;IEditController* ui=nullptr;IMidiMapping* midi=nullptr;
    check(!f->createInstance(info.cid,IComponent_iid,(void**)&c)&&!c->initialize(nullptr)&&
        !c->queryInterface(IAudioProcessor_iid,(void**)&a)&&!c->queryInterface(IEditController_iid,(void**)&ui)&&
        !c->queryInterface(IMidiMapping_iid,(void**)&midi),"VST3 component, processor, controller and MIDI");
    ParamID pedal=0;
    check(!midi->getMidiControllerAssignment(0,0,64,pedal)&&pedal==19,"VST3 CC64");
    Memory state;
    check(ui->getParameterCount()==78&&!ui->setParamNormalized(0,2./17)&&!c->getState(&state)&&
        !ui->setParamNormalized(0,0)&&!c->setState(&state)&&std::abs(ui->getParamNormalized(0)-2./17)<1e-6,"VST3 Stage preset and recall");
    Memory old;old.data.assign(state.data.begin(),state.data.begin()+104);old.data[4]=1;
    auto nearValue=[&](int i,double x){return std::abs(ui->getParamNormalized(i)-x)<1e-5;};
    Memory newer;
    check(!ui->setParamNormalized(27,.75)&&!ui->setParamNormalized(66,.9)&&!ui->setParamNormalized(77,.4)
        &&!c->getState(&newer)&&!c->setState(&old)&&nearValue(27,.5)&&nearValue(66,20./45)&&nearValue(77,100./220),
        "VST3 base state resets curves and hammer");
    check(!c->setState(&newer)&&nearValue(27,.75)&&nearValue(66,.9)&&nearValue(77,.4),"VST3 workshop recall");
    state.pos=0;check(!c->setState(&state),"VST3 return to neutral response");
    if(parent){
        auto* v=ui->createView("editor");check(v&&!v->attached(parent,kPlatformTypeHWND),"VST3 attach GUI");
        v->removed();v->release();
    }
    check(!ui->setParamNormalized(rg::Workers,rg::params[rg::Workers].norm(workers)),"VST3 worker count");
    ProcessSetup setup{kRealtime,kSample32,N,48000};
    check(!a->setupProcessing(setup)&&!c->setActive(1)&&!a->setProcessing(1),"VST3 activate");
    Events list;AudioBusBuffers buf{};buf.numChannels=2;buf.channelBuffers32=frames;
    ProcessData data;data.numSamples=N;data.outputs=&buf;data.numOutputs=1;data.inputEvents=&list;
    play([&](int k){
        list.has=k==0||k==33;list.ev.type=k?Vst::Event::kNoteOffEvent:Vst::Event::kNoteOnEvent;
        list.ev.sampleOffset=109;list.ev.noteOn.pitch=60;list.ev.noteOn.velocity=95.f/127;
        if(a->process(data)!=kResultOk)check(false,"VST3 process");
    });
    a->setProcessing(0);c->setActive(0);
    for(int idx=0;idx<18;idx++){
        Memory m;
        if(ui->setParamNormalized(0,idx/17.)||ui->setParamNormalized(pedal,.533)||
           c->getState(&m)||ui->setParamNormalized(pedal,0)||c->setState(&m)||
           std::abs(ui->getParamNormalized(pedal)-.533)>1e-6||
           std::abs(ui->getParamNormalized(0)-idx/17.)>1e-6)check(false,"preset recall");
    }
    check(true,"VST3 all 18 presets + sustain state");
    ProcessSetup offline{kOffline,kSample64,N,96000};
    check(!a->setupProcessing(offline)&&!c->setActive(1)&&!a->setProcessing(1)&&!a->getLatencySamples(),
          "VST3 96 kHz offline HD, 64-bit buffers");
    double xl[N]{},xr[N]{},*channels[]={xl,xr};
    data.processMode=kOffline;data.symbolicSampleSize=kSample64;buf.channelBuffers64=channels;
    list.ev.type=Vst::Event::kNoteOnEvent;list.ev.sampleOffset=0;
    list.ev.noteOn.pitch=45;list.ev.noteOn.velocity=.92;
    double sum=0;
    for(int j=0;j<20;j++){
        list.has=j==0;
        if(a->process(data))check(false,"VST3 offline");
        for(int i=0;i<N;i++)sum+=std::abs(xl[i])+std::abs(xr[i]);
    }
    check(std::isfinite(sum)&&sum>0,"VST3 HD nonzero and finite");
    a->setProcessing(0);c->setActive(0);c->terminate();midi->release();ui->release();a->release();c->release();f->release();
    ((bool(*)())GetProcAddress(h,"ExitDll"))();FreeLibrary(h);
}
void claptest(HWND parent){
    auto path="release/v12/Windows/Resonant Grand.clap";
    auto h=LoadLibraryA(path);check(h,"CLAP load");
    auto* entry=(const clap_plugin_entry_t*)GetProcAddress(h,"clap_entry");
    check(entry&&entry->init(path),"CLAP entry");
    auto* f=(const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    clap_host_t host{CLAP_VERSION,nullptr,"Test host","Nefoxya","","1",[](const clap_host_t*,const char*)->const void*{return nullptr;}};
    auto* p=f->create_plugin(f,&host,f->get_plugin_descriptor(f,0)->id);
    check(p&&p->init(p),"CLAP instance");
    auto* params=(const clap_plugin_params_t*)p->get_extension(p,CLAP_EXT_PARAMS);
    auto* state=(const clap_plugin_state_t*)p->get_extension(p,CLAP_EXT_STATE);
    auto* gui=(const clap_plugin_gui_t*)p->get_extension(p,CLAP_EXT_GUI);
    check(params&&state&&gui&&params->count(p)==78,"CLAP extensions");
    if(parent){
        clap_window_t w{};w.api=CLAP_WINDOW_API_WIN32;w.win32=parent;
        check(gui->create(p,w.api,false)&&gui->set_parent(p,&w)&&gui->show(p),"CLAP attach GUI");
        gui->destroy(p);
    }
    clap_input_events_t in{nullptr,[](const clap_input_events_t* x)->uint32_t{return x->ctx?1:0;},
        [](const clap_input_events_t* x,uint32_t){return static_cast<const clap_event_header_t*>(x->ctx);}};
    clap_event_param_value_t v{};v.header={sizeof(v),0,0,CLAP_EVENT_PARAM_VALUE,0};v.value=2;
    in.ctx=&v;params->flush(p,&in,nullptr);
    Memory mem;
    clap_ostream_t out{&mem,[](const clap_ostream_t* o,const void* b,uint64_t n)->int64_t{
        int m=int(std::min<uint64_t>(9,n));((Memory*)o->ctx)->write((void*)b,m,nullptr);return m;}};
    clap_istream_t is{&mem,[](const clap_istream_t* o,void* b,uint64_t n)->int64_t{
        int m=int(std::min<uint64_t>(7,n));((Memory*)o->ctx)->read(b,m,&m);return m;}};
    check(state->save(p,&out),"CLAP save 9 bytes per write");
    v.value=4;params->flush(p,&in,nullptr);double a=0;
    check(state->load(p,&is)&&params->get_value(p,0,&a)&&a==2,"CLAP restore 7 bytes per read");
    Memory old;old.data.assign(mem.data.begin(),mem.data.begin()+104);old.data[4]=1;
    v.param_id=77;v.value=165;params->flush(p,&in,nullptr);
    Memory newer;out.ctx=&newer;check(state->save(p,&out),"CLAP save end of extended parameter range");
    is.ctx=&old;
    check(state->load(p,&is)&&params->get_value(p,77,&a)&&a==100,"CLAP base state resets Workshop controls");
    is.ctx=&newer;
    check(state->load(p,&is)&&params->get_value(p,77,&a)&&a==165,"CLAP workshop recall");
    is.ctx=&mem;mem.pos=0;check(state->load(p,&is),"CLAP return to neutral response");
    v.param_id=rg::Workers;v.value=workers;params->flush(p,&in,nullptr);
    check(p->activate(p,48000,1,N)&&p->start_processing(p),"CLAP activate");
    clap_audio_buffer_t bus{};bus.channel_count=2;bus.data32=frames;
    clap_process_t d{};d.audio_outputs=&bus;d.audio_outputs_count=1;d.frames_count=N;d.in_events=&in;
    clap_event_midi_t ev{{sizeof(ev),109,0,CLAP_EVENT_MIDI,0},0,{144,60,95}};
    play([&](int k){in.ctx=k==0||k==33?&ev:nullptr;ev.data[0]=k?128:144;
        if(p->process(p,&d)==CLAP_PROCESS_ERROR)check(false,"CLAP process");});
    ev.data[0]=176;ev.data[1]=64;ev.data[2]=57;in.ctx=&ev;p->process(p,&d);
    check(params->get_value(p,19,&a)&&std::abs(a-57./127)<1e-6,"CLAP MIDI half pedal");
    p->stop_processing(p);p->deactivate(p);p->destroy(p);entry->deinit();FreeLibrary(h);
}
int main(int argc,char**){
    HWND w=nullptr;
    if(argc>1){w=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1100,700,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);check(w,"Hidden parent");}
    vst(w);auto a=output;claptest(w);
    check(a==output,"VST3 and CLAP frame-exact match");
    if(w)DestroyWindow(w);
}
