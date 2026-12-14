#include "common/editor.hpp"
#include "common/vst.hpp"

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace rg {
static constexpr TUID cid=INLINE_UID(0xB895AB12,0xF8124F33,0xBC4D7581,0xFC9E4A01);
static bool same(const char* x,const char* y){return x&&y&&std::memcmp(x,y,16)==0;}
template<size_t N>static void utf16(char16_t (&to)[N],const char* from){
    size_t i=0;
    for(;i+1<N&&from[i];++i)to[i]=char16_t((unsigned char)from[i]);
    to[i]=0;
}
#define RG_REFCOUNT \
    std::atomic<uint32> refs{1}; \
    uint32 PLUGIN_API addRef() override {return ++refs;} \
    uint32 PLUGIN_API release() override {auto n=--refs;if(!n)delete this;return n;}
#define RG_QUERY(T) if(same(iid,T##_iid)){*out=static_cast<T*>(this);addRef();return kResultOk;}

class View final:public IPlugView{
    IEditController* owner;
    Engine& engine;
    void* window=nullptr;
public:
    View(IEditController* c,Engine& e):owner(c),engine(e){c->addRef();}
    ~View(){removed();owner->release();}
    RG_REFCOUNT
    tresult PLUGIN_API queryInterface(const TUID iid,void** out)override{
        if(!out)return kInvalidArgument;
        *out=nullptr;RG_QUERY(FUnknown) RG_QUERY(IPlugView)
        return kNoInterface;
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type)override{
#ifdef _WIN32
        auto platform=kPlatformTypeHWND;
#else
        auto platform=kPlatformTypeNSView;
#endif
        return type&&!std::strcmp(type,platform)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString t)override{
        if(!parent||window||isPlatformTypeSupported(t)!=kResultTrue)return kResultFalse;
        try{window=openEditor(engine,parent);}catch(...){return kResultFalse;}
        return window?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API removed()override{if(window)closeEditor(window);window=nullptr;return kResultOk;}
    tresult PLUGIN_API onWheel(float)override{return kResultFalse;}
    tresult PLUGIN_API onKeyDown(char16,int16,int16)override{return kResultFalse;}
    tresult PLUGIN_API onKeyUp(char16,int16,int16)override{return kResultFalse;}
    tresult PLUGIN_API getSize(ViewRect* r)override{
        if(!r)return kInvalidArgument;
        *r=ViewRect(0,0,width,height);return kResultTrue;
    }
    tresult PLUGIN_API onSize(ViewRect*)override{return kResultOk;}
    tresult PLUGIN_API onFocus(TBool)override{return kResultOk;}
    tresult PLUGIN_API setFrame(IPlugFrame*)override{return kResultOk;}
    tresult PLUGIN_API canResize()override{return kResultFalse;}
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r)override{return getSize(r);}
};

class Instrument final:public IComponent,public IAudioProcessor,public IEditController,
                       public IMidiMapping,public IProcessContextRequirements,public EditSink{
    Engine engine;
    IComponentHandler* handler=nullptr;
    double sampleRate=48000;
    bool offline=false,enabled=false;
public:
    Instrument(){engine.host=this;}
    ~Instrument(){setComponentHandler(nullptr);}
    RG_REFCOUNT
    tresult PLUGIN_API queryInterface(const TUID iid,void** out)override{
        if(!out)return kInvalidArgument;
        *out=nullptr;
        if(same(iid,FUnknown_iid)||same(iid,IPluginBase_iid)){
            *out=static_cast<IComponent*>(this);addRef();return kResultOk;
        }
        RG_QUERY(IComponent) RG_QUERY(IAudioProcessor) RG_QUERY(IEditController)
        RG_QUERY(IMidiMapping) RG_QUERY(IProcessContextRequirements)
        return kNoInterface;
    }
    tresult PLUGIN_API initialize(FUnknown*)override{return kResultOk;}
    tresult PLUGIN_API terminate()override{setActive(0);setComponentHandler(nullptr);return kResultOk;}
    tresult PLUGIN_API getControllerClassId(TUID)override{return kResultFalse;}
    tresult PLUGIN_API setIoMode(IoMode)override{return kResultOk;}
    uint32 PLUGIN_API getProcessContextRequirements()override{return 0;}
    int32 PLUGIN_API getBusCount(MediaType t,BusDirection d)override{
        return (t==kEvent&&d==kInput)||(t==kAudio&&d==kOutput);
    }
    tresult PLUGIN_API getBusInfo(MediaType t,BusDirection d,int32 i,BusInfo& b)override{
        if(i||!getBusCount(t,d))return kInvalidArgument;
        b={};b.mediaType=t;b.direction=d;b.channelCount=t==kEvent?16:2;
        b.busType=kMain;b.flags=BusInfo::kDefaultActive;
        utf16(b.name,t==kEvent?"MIDI Input":"Stereo Out");return kResultOk;
    }
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&,RoutingInfo&)override{return kNotImplemented;}
    tresult PLUGIN_API activateBus(MediaType t,BusDirection d,int32 i,TBool)override{
        return !i&&getBusCount(t,d)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API setActive(TBool value)override{
        if(!value){engine.stop();enabled=false;return kResultOk;}
        enabled=engine.prepare(sampleRate,offline);
        return enabled?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API setState(IBStream* stream)override{
        if(!stream)return kInvalidArgument;
        State s{};int32 bytes=0;
        if(stream->read(s.data(),8,&bytes)!=kResultOk||bytes!=8)return kResultFalse;
        int32 rest=int32(stateSize(s))-8;
        return rest>0&&stream->read(s.data()+8,rest,&bytes)==kResultOk&&bytes==rest&&engine.restore(s)
            ?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API getState(IBStream* stream)override{
        if(!stream)return kInvalidArgument;
        auto s=engine.save();int32 bytes=0;
        return stream->write(s.data(),int32(s.size()),&bytes)==kResultOk&&bytes==int32(s.size())?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API setComponentState(IBStream* s)override{return setState(s);}
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*,int32 ni,SpeakerArrangement* out,int32 no)override{
        return ni==0&&no==1&&out&&out[0]==SpeakerArr::kStereo?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API getBusArrangement(BusDirection d,int32 i,SpeakerArrangement& a)override{
        if(d!=kOutput||i)return kInvalidArgument;
        a=SpeakerArr::kStereo;return kResultOk;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 s)override{return s==kSample32||s==kSample64?kResultTrue:kResultFalse;}
    uint32 PLUGIN_API getLatencySamples()override{return Engine::latency(sampleRate);}
    uint32 PLUGIN_API getTailSamples()override{return 30*sampleRate;}
    tresult PLUGIN_API setupProcessing(ProcessSetup& s)override{
        if(!(s.sampleRate>=1000&&s.sampleRate<=768000)||canProcessSampleSize(s.symbolicSampleSize)!=kResultTrue)
            return kResultFalse;
        sampleRate=s.sampleRate;offline=s.processMode==kOffline;
        return enabled?setActive(1):kResultOk;
    }
    tresult PLUGIN_API setProcessing(TBool state)override{if(!state)engine.reset();return kResultOk;}
    tresult PLUGIN_API process(ProcessData& d)override{
        const int frames=std::max(0,d.numSamples);
        float *l=nullptr,*r=nullptr;double *dl=nullptr,*dr=nullptr;
        if(d.numOutputs&&d.outputs&&d.outputs[0].numChannels==2){
            auto& out=d.outputs[0];out.silenceFlags=0;
            if(d.symbolicSampleSize==kSample32&&out.channelBuffers32){l=out.channelBuffers32[0];r=out.channelBuffers32[1];}
            if(d.symbolicSampleSize==kSample64&&out.channelBuffers64){dl=out.channelBuffers64[0];dr=out.channelBuffers64[1];}
        }
        // Merge per-parameter queues with the note stream without allocation.
        struct Point {IParamValueQueue* queue;int32 index,at;ParamValue v;};
        Point points[Count]{};
        if(auto* changes=d.inputParameterChanges){
            for(int i=0;i<changes->getParameterCount();++i){
                auto* q=changes->getParameterData(i);
                if(!q||q->getParameterId()>=Count||!q->getPointCount())continue;
                auto& p=points[q->getParameterId()];
                if(q->getPoint(0,p.at,p.v)==kResultTrue)p.queue=q;
            }
        }
        auto* events=d.inputEvents;
        const int total=events?events->getEventCount():0;
        int idx=0,pos=0;
        Vst::Event event{};
        bool have=false;
        for(;;){
            while(!have&&idx<total)have=events->getEvent(idx++,event)==kResultOk;
            int next=have?std::max(pos,event.sampleOffset):frames+1;
            for(auto& p:points)if(p.queue)next=std::min(next,std::max(pos,p.at));
            if(next>pos){
                if(!pos)engine.begin();
                engine.process(l,r,dl,dr,pos,std::min(frames,next));
                pos=next;
            }
            if(next>frames)break;
            for(int i=0;i<Count;++i){
                auto& p=points[i];
                while(p.queue&&p.at<=pos){
                    engine.set(i,params[i].plain(p.v));
                    if(++p.index>=p.queue->getPointCount()||p.queue->getPoint(p.index,p.at,p.v)!=kResultTrue)p.queue=nullptr;
                }
            }
            if(have&&event.sampleOffset<=pos){
                if(event.type==Vst::Event::kNoteOnEvent)
                    engine.midi(144,event.noteOn.pitch,std::clamp(int(127*event.noteOn.velocity+.5f),1,127));
                if(event.type==Vst::Event::kNoteOffEvent)engine.midi(128,event.noteOff.pitch,0);
                have=false;
            }
        }
        return kResultOk;
    }
    int32 PLUGIN_API getParameterCount()override{return Count;}
    tresult PLUGIN_API getParameterInfo(int32 i,ParameterInfo& p)override{
        if(i<0||i>=Count)return kInvalidArgument;
        p={};p.id=i;utf16(p.title,params[i].name);utf16(p.shortTitle,params[i].name);
        p.stepCount=params[i].decimals?0:int(params[i].high-params[i].low);
        p.defaultNormalizedValue=params[i].norm(params[i].initial);
        p.flags=ParameterInfo::kCanAutomate;
        if(i==Preset||i==Quality||i==Language)p.flags|=ParameterInfo::kIsList;
        if(i==Bypass)p.flags|=ParameterInfo::kIsBypass;
        return kResultOk;
    }
    tresult PLUGIN_API getParamStringByValue(ParamID i,ParamValue v,String128 text)override{
        if(i>=Count||!text)return kInvalidArgument;
        char s[120]{};format(i,params[i].plain(v),s,sizeof s);
        for(int j=0;j<120;++j)text[j]=char16_t(s[j]);
        return kResultOk;
    }
    tresult PLUGIN_API getParamValueByString(ParamID i,TChar* s,ParamValue& v)override{
        if(i>=Count||!s)return kInvalidArgument;
        char str[128]{};for(int j=0;s[j]&&j<127;++j)str[j]=char(s[j]);
        double f;if(!parse(i,str,f))return kResultFalse;
        v=params[i].norm(f);return kResultOk;
    }
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID i,ParamValue v)override{return i<Count?params[i].plain(v):0;}
    ParamValue PLUGIN_API plainParamToNormalized(ParamID i,ParamValue v)override{return i<Count?params[i].norm(v):0;}
    ParamValue PLUGIN_API getParamNormalized(ParamID i)override{return i<Count?params[i].norm(engine.get(i)):0;}
    tresult PLUGIN_API setParamNormalized(ParamID i,ParamValue v)override{
        if(i>=Count)return kInvalidArgument;
        engine.set(i,params[i].plain(v));return kResultOk;
    }
    tresult PLUGIN_API setComponentHandler(IComponentHandler* h)override{
        if(h)h->addRef();if(handler)handler->release();handler=h;return kResultOk;
    }
    void edited(int i,float v)override{
        if(handler){handler->beginEdit(i);handler->performEdit(i,params[i].norm(v));handler->endEdit(i);}
    }
    IPlugView* PLUGIN_API createView(FIDString t)override{
        return t&&!std::strcmp(t,ViewType::kEditor)?new(std::nothrow) View(this,engine):nullptr;
    }
    tresult PLUGIN_API getMidiControllerAssignment(int32 bus,int16 ch,CtrlNumber cc,ParamID& id)override{
        if(bus||ch<0||ch>=16||mapped(cc)<0)return kResultFalse;
        id=mapped(cc);return kResultOk;
    }
};

class Factory final:public IPluginFactory2{
public:
    RG_REFCOUNT
    tresult PLUGIN_API queryInterface(const TUID iid,void** out)override{
        if(!out)return kInvalidArgument;
        *out=nullptr;RG_QUERY(FUnknown) RG_QUERY(IPluginFactory) RG_QUERY(IPluginFactory2)
        return kNoInterface;
    }
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* f)override{
        if(!f)return kInvalidArgument;
        *f=PFactoryInfo(vendor,"","",PFactoryInfo::kNoFlags);return kResultOk;
    }
    int32 PLUGIN_API countClasses()override{return 1;}
    tresult PLUGIN_API getClassInfo(int32 i,PClassInfo* p)override{
        if(i||!p)return kInvalidArgument;
        *p=PClassInfo(cid,PClassInfo::kManyInstances,kVstAudioEffectClass,product);return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2(int32 i,PClassInfo2* p)override{
        if(i||!p)return kInvalidArgument;
        *p=PClassInfo2(cid,PClassInfo::kManyInstances,kVstAudioEffectClass,product,0,"Instrument|Piano",vendor,version,kVstVersionString);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString id,FIDString iid,void** out)override{
        if(!out)return kInvalidArgument;
        *out=nullptr;if(!same(id,cid))return kNoInterface;
        try{auto* inst=new Instrument();auto result=inst->queryInterface(iid,out);inst->release();return result;}
        catch(...){return kOutOfMemory;}
    }
};
}
extern "C" {
SMTG_EXPORT_SYMBOL IPluginFactory* PLUGIN_API GetPluginFactory(){return new(std::nothrow) rg::Factory();}
#ifdef _WIN32
SMTG_EXPORT_SYMBOL bool InitDll(){return true;}
SMTG_EXPORT_SYMBOL bool ExitDll(){return true;}
#else
SMTG_EXPORT_SYMBOL bool bundleEntry(void*){return true;}
SMTG_EXPORT_SYMBOL bool bundleExit(){return true;}
#endif
}
