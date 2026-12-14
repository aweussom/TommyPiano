#include "audio.hpp"

// Audio Component plug-in interface (AUv2, MusicDevice). The head of the
// returned object is the four-field C table, never a C++ vtable.
@protocol AUCocoaUIBase
-(unsigned)interfaceVersion;
-(NSView*)uiViewForAudioUnit:(void*)unit withSize:(NSSize)size;
@end
@interface NefoxyaGrand12Factory:NSObject<AUCocoaUIBase>
@end

namespace rg::au {
using U=uint32_t;
using Status=int32_t;
using PropertyListener=void(*)(void*,void*,U,U,U);
struct AudioBuffer { U channels,bytes;float* data; };
struct Output { U count;AudioBuffer buffer[2]; };
using Callback=Status(*)(void*,U*,const void*,U,U,Output*);
struct ParameterAddress{void* unit;U id,scope,element;};
extern "C" Status AUParameterListenerNotify(void*,void*,const ParameterAddress*);
extern "C" Status AudioUnitGetProperty(void*,U,U,U,void*,U*);
constexpr U linkID=0x52473132,type=0x61756d75,subtype=0x52477264,maker=0x4e666f78;
constexpr Status badProperty=-10879,badParam=-10878,badElement=-10877,badScope=-10866,
    badValue=-10851,noInit=-10867,formatError=-10868,readonly=-10865,initFail=-10875;
struct ParamInfo {
    char name[52];void* unitName;U clump;void* cfName;
    U unit;float min,max,def;U flags;
};
static_assert(sizeof(ParamInfo)==104&&offsetof(ParamInfo,unit)==80);
struct PresetInfo { int32_t number;NSString* name; };
struct Cocoa { NSURL* url;NSString* name; };
struct Notice:EditSink {
    void* instance{};
    void edited(int i,float)override{
        ParameterAddress addr{instance,U(i),0,0};
        if(instance)AUParameterListenerNotify(nullptr,nullptr,&addr);
    }
};
struct Listen { U prop;PropertyListener fn;void* ctx; };
struct Notify {Callback fn;void* ctx;};
struct Data {
    Notice host;
    std::shared_ptr<Engine> engine=std::make_shared<Engine>();
    std::vector<Listen> listeners;
    std::vector<Notify> notifications;
    std::vector<float> memory;
    Format format{44100};
    U limit=4096,allocate=1,offline=0;
    std::atomic<int> error{};
    bool initialized=false;
    studio::MidiQueue midi;
    studio::MidiPacket events[4096]{};
    void changed(U id,U scope=0,U element=0){
        auto copy=listeners;
        for(auto& l:copy)if(l.prop==id)l.fn(l.ctx,host.instance,id,scope,element);
    }
    void clear(){
        studio::MidiPacket item;while(midi.pop(item)){}
        engine->reset();
    }
    ~Data(){engine->host=nullptr;engine->stop();}
};
struct Unit;
using Method=void(*)();
Method lookup(int16_t);
Status open(Unit*,void*);
Status close(Unit*);
struct Unit {
    Status (*start)(Unit*,void*)=open;
    Status (*end)(Unit*)=close;
    Method (*find)(int16_t)=lookup;
    void* reserved=nullptr;
    Data* state=nullptr;
};
static_assert(offsetof(Unit,state)==4*sizeof(void*));
Status open(Unit* u,void* instance){
    try{
        u->state=new Data;u->state->host.instance=instance;
        u->state->engine->host=&u->state->host;
        return 0;
    }catch(...){return initFail;}
}
Status close(Unit* u){delete u->state;delete u;return 0;}
Status initialize(Unit* u){
    auto& d=*u->state;if(d.initialized)return 0;
    try{d.memory.resize(size_t(d.limit)*2);}catch(...){return initFail;}
    d.initialized=d.engine->prepare(d.format.rate,d.offline);
    return d.initialized?0:initFail;
}
Status uninitialize(Unit* u){
    auto& d=*u->state;d.initialized=false;d.engine->stop();d.clear();return 0;
}
Status reset(Unit* u,U,U){u->state->clear();return 0;}
Status info(Unit*,U prop,U scope,U el,U* size,uint8_t* writable){
    if(scope>2)return badScope;
    if(prop!=11&&scope!=0&&!(scope==2&&(prop==2||prop==8||prop==51||prop==30)))return badScope;
    if(el&&prop!=4&&prop!=16)return badElement;
    U n=4;bool write=false;
    switch(prop){
    case 0:case 50:n=sizeof(id);write=true;break;
    case 2:n=8;write=true;break;
    case 3:n=Count*sizeof(U);break;
    case 4:if(el>=Count)return badParam;n=sizeof(ParamInfo);break;
    case 8:n=sizeof(Format);write=true;break;
    case 11:case 13:case 22:case 1000:break;
    case 20:case 12:n=8;break;
    case 14:case 21:case 37:case 51:write=true;break;
    case 16:if(el!=Preset&&el!=Language&&el!=Quality)return badProperty;n=sizeof(id);break;
    case 30:case linkID:n=sizeof(void*);break;
    case 31:n=sizeof(Cocoa);break;
    case 36:n=sizeof(PresetInfo);write=true;break;
    default:return badProperty;
    }
    if(size)*size=n;if(writable)*writable=write;return 0;
}
Status get(Unit* u,U p,U s,U el,void* out,U* size){
    if(!size)return -50;
    U n;auto err=info(u,p,s,el,&n,nullptr);if(err)return err;
    if(!out){*size=n;return 0;}
    if(*size<n){*size=n;return -50;}
    *size=n;auto& d=*u->state;auto& e=*d.engine;
    auto put=[&](auto v){std::memcpy(out,&v,sizeof v);};
    @autoreleasepool {
        switch(p){
        case linkID:put(&d.engine);break;
        case 0:case 50:{
            auto state=e.save();
            auto* dict=@{@"version":@0,@"type":@(type),@"subtype":@(subtype),@"manufacturer":@(maker),
                  @"name":str(studio::library()[int(e.get(Preset))].name),
                  @"data":[NSData dataWithBytes:state.data() length:state.size()]};
            put([dict retain]);break;
        }
        case 2:put(d.format.rate);break;
        case 3:for(U i=0;i<Count;++i)static_cast<U*>(out)[i]=i;break;
        case 4:{
            const auto& para=params[el];ParamInfo x{};
            std::snprintf(x.name,sizeof x.name,"%s",para.name);
            x.unit=para.decimals?0:1;x.min=para.low;x.max=para.high;x.def=para.initial;x.flags=0xc0000000;
            put(x);break;
        }
        case 8:put(d.format);break;
        case 11:put(U(s==1?0:1));break;
        case 12:put(Engine::latency(d.format.rate)/d.format.rate);break;
        case 13:put(U(2<<16));break; // SInt16 input=0, output=2 (little-endian)
        case 14:put(d.limit);break;
        case 16:{
            id names[18]{};int count=int(params[el].high)+1;
            for(int i=0;i<count;++i){char buf[64]{};format(el,i,buf,sizeof buf);names[i]=str(buf);}
            put([[NSArray arrayWithObjects:names count:count]retain]);break;
        }
        case 20:put(30.);break;
        case 21:put(U(e.get(Bypass)));break;
        case 22:put(d.error.exchange(0));break;
        case 30:put([@"Stereo" retain]);break;
        case 31:{
            auto* bundle=[NSBundle bundleForClass:[NefoxyaGrand12Factory class]];
            put(Cocoa{[[bundle bundleURL]retain],[@"NefoxyaGrand12Factory" retain]});break;
        }
        case 36:{int idx=int(e.get(Preset));put(PresetInfo{idx,[str(studio::library()[idx].name)retain]});break;}
        case 37:put(d.offline);break;
        case 51:put(d.allocate);break;
        case 1000:put(U(1));break;
        default:return badProperty;
        }
    }
    return 0;
}
Status set(Unit* u,U p,U s,U el,const void* ptr,U size){
    U n;uint8_t write;auto err=info(u,p,s,el,&n,&write);if(err)return err;
    if(!write)return readonly;if(!ptr||size!=n)return badValue;
    auto& d=*u->state;auto& e=*d.engine;
    U number=0;if(n==4)std::memcpy(&number,ptr,4);
    if((p==2||p==8||p==14||p==51)&&d.initialized)return -10849;
    @autoreleasepool{
        switch(p){
        case 0:case 50:{
            auto* dict=*static_cast<NSDictionary* const*>(ptr);
            if(![dict isKindOfClass:[NSDictionary class]])return badValue;
            NSData* data=[dict objectForKey:@"data"];State state{};
            if(![data isKindOfClass:[NSData class]]||([data length]!=state.size()&&[data length]!=oldSize))return badValue;
            std::memcpy(state.data(),[data bytes],[data length]);
            if(stateSize(state)!=[data length]||!e.restore(state))return badValue;
            d.host.edited(-1,0);break;
        }
        case 8:case 2:{
            Format f=d.format;
            if(p==2)std::memcpy(&f.rate,ptr,8);else std::memcpy(&f,ptr,sizeof f);
            if(!(f.rate>=1000&&f.rate<=768000)||f.type!=0x6c70636d||f.bits!=32||f.channels!=2||
               (f.flags&63)!=41||f.framesPerPacket!=1||f.bytesPerPacket!=4||f.bytesPerFrame!=4)return formatError;
            d.format=f;break;
        }
        case 14:if(number<1||number>1048576)return badValue;d.limit=number;break;
        case 21:e.set(Bypass,number!=0);break;
        case 36:{
            int index=static_cast<const PresetInfo*>(ptr)->number;if(index<0||index>=18)return badValue;
            e.set(Preset,index);d.host.edited(-1,0);break;
        }
        case 37:if(d.offline!=(number!=0)){
            d.offline=number!=0;
            if(d.initialized){uninitialize(u);if(initialize(u))return initFail;}
        }break;
        case 51:d.allocate=number!=0;break;
        default:return readonly;
        }
    }
    d.changed(p,s,el);return 0;
}
Status addListener(Unit* u,U p,PropertyListener fn,void* ctx){
    if(!fn)return -50;
    try{u->state->listeners.push_back({p,fn,ctx});return 0;}catch(...){return -108;}
}
Status removeListener(Unit* u,U p,PropertyListener fn){
    std::erase_if(u->state->listeners,[=](Listen x){return x.prop==p&&x.fn==fn;});return 0;
}
Status removeSpecific(Unit* u,U p,PropertyListener fn,void* ctx){
    std::erase_if(u->state->listeners,[=](Listen x){return x.prop==p&&x.fn==fn&&x.ctx==ctx;});return 0;
}
Status addNotify(Unit* u,Callback fn,void* ctx){
    if(!fn)return -50;
    try{u->state->notifications.push_back({fn,ctx});return 0;}catch(...){return -108;}
}
Status removeNotify(Unit* u,Callback fn,void* ctx){
    std::erase_if(u->state->notifications,[=](Notify x){return x.fn==fn&&x.ctx==ctx;});return 0;
}
Status readParameter(Unit* u,U id,U scope,U el,float* value){
    if(id>=Count||!value||scope||el)return badParam;
    *value=u->state->engine->get(id);return 0;
}
Status writeParameter(Unit* u,U id,U scope,U el,float value,U offset){
    if(id>=Count||scope||el||!std::isfinite(value))return badParam;
    auto& d=*u->state;
    if(!offset||!d.initialized){d.engine->set(id,value);return 0;}
    int raw;std::memcpy(&raw,&value,4);
    return d.midi.push({offset,0,-1,int(id),raw})?0:-10863;
}
Status midi(Unit* u,U status,U a,U b,U offset){
    auto& d=*u->state;
    if(!d.initialized)return noInit;
    if(!d.midi.push({offset,0,int(status&255),int(a&127),int(b&127)})){d.engine->panic=true;return -10863;}
    return 0;
}
Status render(Unit* u,U* flags,const void* timestamp,U bus,U frames,Output* out){
    auto& d=*u->state;
    if(!d.initialized)return noInit;
    if(bus)return badElement;
    if(frames>d.limit)return d.error=-10874;
    if(!out||out->count!=2)return d.error=-50;
    for(int k=0;k<2;++k){
        auto& b=out->buffer[k];
        if(!b.data&&d.allocate)b.data=d.memory.data()+k*d.limit;
        else if(b.bytes<4*frames||!b.data)return d.error=-50;
        b.bytes=frames*4;b.channels=1;
    }
    U mask=flags?*flags:0;
    for(auto& hook:d.notifications){
        U value=mask|4;hook.fn(hook.ctx,&value,timestamp,bus,frames,out);
    }
    float* l=out->buffer[0].data;float* r=out->buffer[1].data;
    auto& e=*d.engine;e.begin();
    U count=0,pos=0;
    while(count<std::size(d.events)&&d.midi.pop(d.events[count])){d.events[count].epoch=count;++count;}
    std::sort(d.events,d.events+count,[](auto x,auto y){return x.ms==y.ms?x.epoch<y.epoch:x.ms<y.ms;});
    for(U i=0;i<count;++i){
        auto& item=d.events[i];U stop=std::min(item.ms,frames);
        if(stop>pos)e.render(l+pos,r+pos,stop-pos);
        if(item.type==-1){float f;std::memcpy(&f,&item.value,4);e.set(item.key,f);}
        else e.midi(item.type,item.key,item.value);
        pos=stop;
    }
    if(pos<frames)e.render(l+pos,r+pos,frames-pos);
    mask&=~16u;if(flags)*flags=mask;
    for(auto& hook:d.notifications){U value=mask|8;hook.fn(hook.ctx,&value,timestamp,bus,frames,out);}
    return 0;
}
Method lookup(int16_t op){
    switch(op){
#define ENTRY(num,fun) case num:return reinterpret_cast<Method>(fun)
    ENTRY(1,initialize);ENTRY(2,uninitialize);ENTRY(3,info);ENTRY(4,get);ENTRY(5,set);
    ENTRY(6,readParameter);ENTRY(7,writeParameter);ENTRY(9,reset);ENTRY(10,addListener);
    ENTRY(11,removeListener);ENTRY(14,render);ENTRY(15,addNotify);ENTRY(16,removeNotify);
    ENTRY(18,removeSpecific);ENTRY(0x101,midi);
#undef ENTRY
    default:return nullptr;
    }
}
}
namespace rg {NSView* sharedView(std::shared_ptr<Engine> engine);}
@implementation NefoxyaGrand12Factory
-(unsigned)interfaceVersion{return 0;}
-(NSString*)description{return @"Resonant Grand";}
-(NSView*)uiViewForAudioUnit:(void*)unit withSize:(NSSize)size{
    std::shared_ptr<rg::Engine>* owner=nullptr;uint32_t bytes=sizeof owner;
    if(rg::au::AudioUnitGetProperty(unit,rg::au::linkID,0,0,&owner,&bytes)||!owner)return nil;
    try{return [rg::sharedView(*owner)autorelease];}catch(...){return nil;}
}
@end
extern "C" __attribute__((visibility("default"))) void* ResonantGrandFactory(const void*){
    return new(std::nothrow) rg::au::Unit;
}
