#include "common/editor.hpp"
#include <clap/clap.h>

namespace rg {
namespace {
using P=const clap_plugin_t*;
#ifdef _WIN32
constexpr auto api=CLAP_WINDOW_API_WIN32;
#else
constexpr auto api=CLAP_WINDOW_API_COCOA;
#endif
static const char* features[]={CLAP_PLUGIN_FEATURE_INSTRUMENT,CLAP_PLUGIN_FEATURE_SYNTHESIZER,
    CLAP_PLUGIN_FEATURE_STEREO,nullptr};
const clap_plugin_descriptor_t desc={CLAP_VERSION,"com.nefoxya.resonant-grand",product,vendor,
    "","","",version,"Acoustic grand piano · Nefoxya 2026 v12.1 Public release",features};

struct Instrument:EditSink {
    clap_plugin_t pub{};
    const clap_host_t* host;
    const clap_host_params_t* hp=nullptr;
    Engine engine;
    std::array<std::atomic<uint32_t>,(Count+31)/32> dirty{};
    void* view=nullptr;
    bool offline=false,active=false,created=false;
    void edited(int i,float)override{
        dirty[i/32].fetch_or(1u<<(i%32));
        if(hp&&hp->request_flush)hp->request_flush(host);
    }
    void flush(const clap_output_events_t* out){
        if(!out)return;
        uint32_t changes=0;
        for(int i=0;i<Count;++i){
            if(i%32==0)changes=dirty[i/32].exchange(0);
            if(!(changes&(1u<<(i%32))))continue;
            clap_event_param_value_t v{};
            v.header={sizeof(v),0,CLAP_CORE_EVENT_SPACE_ID,CLAP_EVENT_PARAM_VALUE,CLAP_EVENT_IS_LIVE};
            v.param_id=i;v.value=engine.get(i);v.note_id=v.channel=v.port_index=v.key=-1;
            if(!out->try_push(out,&v.header))dirty[i/32].fetch_or(1u<<(i%32));
        }
    }
    void apply(const clap_event_header_t* h){
        if(!h||h->space_id!=CLAP_CORE_EVENT_SPACE_ID)return;
        if(h->type==CLAP_EVENT_MIDI&&h->size>=sizeof(clap_event_midi_t)){
            const auto* d=reinterpret_cast<const clap_event_midi_t*>(h)->data;
            engine.midi(d[0],d[1],d[2]);
        }else if(h->type<=CLAP_EVENT_NOTE_CHOKE&&h->size>=sizeof(clap_event_note_t)){
            const auto& n=*reinterpret_cast<const clap_event_note_t*>(h);
            if(n.key<0){if(h->type!=CLAP_EVENT_NOTE_ON)engine.midi(176,123,0);}
            else engine.midi(144,n.key,h->type==CLAP_EVENT_NOTE_ON?std::clamp(int(n.velocity*127+.5),1,127):0);
        }else if(h->type==CLAP_EVENT_PARAM_VALUE&&h->size>=sizeof(clap_event_param_value_t)){
            auto& e=*reinterpret_cast<const clap_event_param_value_t*>(h);
            if(e.param_id<Count)engine.set(int(e.param_id),e.value);
        }
    }
    void destroyUI(){if(view)closeEditor(view);view=nullptr;created=false;}
    ~Instrument(){destroyUI();}
};
Instrument& self(P p){return *static_cast<Instrument*>(p->plugin_data);}
uint32_t ports(P,bool input){return input?0:1;}
const clap_plugin_audio_ports_t audioPorts={ports,
    [](P,uint32_t i,bool input,clap_audio_port_info_t* info){
        if(i||input||!info)return false;
        *info={};info->id=0;std::strcpy(info->name,"Stereo Out");
        info->flags=CLAP_AUDIO_PORT_IS_MAIN|CLAP_AUDIO_PORT_SUPPORTS_64BITS;
        info->channel_count=2;info->port_type=CLAP_PORT_STEREO;info->in_place_pair=CLAP_INVALID_ID;return true;
    }};
const clap_plugin_note_ports_t notePorts={
    [](P,bool input)->uint32_t{return input?1:0;},
    [](P,uint32_t i,bool input,clap_note_port_info_t* info){
        if(i||!input||!info)return false;
        *info={};info->id=0;std::strcpy(info->name,"MIDI Input");
        info->supported_dialects=CLAP_NOTE_DIALECT_CLAP|CLAP_NOTE_DIALECT_MIDI;
        info->preferred_dialect=CLAP_NOTE_DIALECT_MIDI;return true;
    }};
const clap_plugin_params_t parameters={
    [](P)->uint32_t{return Count;},
    [](P,uint32_t i,clap_param_info_t* info){
        if(i>=Count||!info)return false;
        *info={};info->id=i;auto& m=params[i];std::strcpy(info->name,m.name);
        info->min_value=m.low;info->max_value=m.high;info->default_value=m.clean(m.initial);
        info->flags=CLAP_PARAM_IS_AUTOMATABLE|CLAP_PARAM_REQUIRES_PROCESS;
        if(!m.decimals)info->flags|=CLAP_PARAM_IS_STEPPED;
        if(i==Preset||i==Quality||i==Language)info->flags|=CLAP_PARAM_IS_ENUM;
        if(i==Bypass)info->flags|=CLAP_PARAM_IS_BYPASS;return true;
    },
    [](P p,clap_id i,double* v){if(i>=Count||!v)return false;*v=self(p).engine.get(i);return true;},
    [](P,clap_id i,double v,char* out,uint32_t n){if(i>=Count||!n||!out)return false;format(i,float(v),out,n);return true;},
    [](P,clap_id i,const char* s,double* v){return v&&i<Count&&parse(i,s,*v);},
    [](P p,const clap_input_events_t* in,const clap_output_events_t* out){
        auto& inst=self(p);
        if(in)for(uint32_t i=0;i<in->size(in);++i)inst.apply(in->get(in,i));
        inst.flush(out);
    }};
const clap_plugin_state_t state={
    [](P p,const clap_ostream_t* stream){
        auto s=self(p).engine.save();
        for(size_t n=0;n<s.size();){
            auto wrote=stream->write(stream,s.data()+n,s.size()-n);if(wrote<=0)return false;n+=size_t(wrote);
        }
        return true;
    },
    [](P p,const clap_istream_t* stream){
        State s{};
        size_t n=0;
        auto fill=[&](size_t until){
            if(!until)return false;
            while(n<until){
                auto read=stream->read(stream,s.data()+n,until-n);
                if(read<=0||size_t(read)>until-n)return false;
                n+=size_t(read);
            }
            return true;
        };
        if(!fill(8)||!fill(stateSize(s)))return false;
        auto& inst=self(p);
        if(!inst.engine.restore(s))return false;
        if(inst.hp&&inst.hp->rescan)inst.hp->rescan(inst.host,CLAP_PARAM_RESCAN_VALUES);
        return true;
    }};
const clap_plugin_render_t renderMode={
    [](P){return false;},
    [](P p,clap_plugin_render_mode m){
        auto& s=self(p);
        if(m!=CLAP_RENDER_REALTIME&&m!=CLAP_RENDER_OFFLINE)return false;
        s.offline=m==CLAP_RENDER_OFFLINE;
        return !s.active||s.engine.prepare(s.engine.rate,s.offline);
    }};
const clap_plugin_latency_t latency={[](P p)->uint32_t{return Engine::latency(self(p).engine.rate);}};
const clap_plugin_tail_t tail={[](P p)->uint32_t{return self(p).engine.rate*30;}};
bool supported(P,const char* name,bool floating){return !floating&&name&&std::strcmp(api,name)==0;}
const clap_plugin_gui_t gui={
    supported,
    [](P,const char** name,bool* floating){*name=api;*floating=false;return true;},
    [](P p,const char* name,bool floating){
        if(!supported(p,name,floating)||self(p).created)return false;
        self(p).created=true;return true;
    },
    [](P p){self(p).destroyUI();},
    [](P,double scale){return scale==1;},
    [](P,uint32_t* w,uint32_t* h){*w=width;*h=height;return true;},
    [](P){return false;},
    [](P,clap_gui_resize_hints_t*){return false;},
    [](P,uint32_t* w,uint32_t* h){*w=width;*h=height;return true;},
    [](P,uint32_t w,uint32_t h){return w==width&&h==height;},
    [](P p,const clap_window_t* w){
        auto& s=self(p);if(!s.created||s.view||!w||!supported(p,w->api,false)||!w->ptr)return false;
        try{s.view=openEditor(s.engine,w->ptr);if(s.view)showEditor(s.view,false);}catch(...){return false;}
        return s.view!=nullptr;
    },
    [](P,const clap_window_t*){return false;},
    [](P,const char*){},
    [](P p){if(!self(p).view)return false;showEditor(self(p).view,true);return true;},
    [](P p){if(!self(p).view)return false;showEditor(self(p).view,false);return true;}
};
const void* extension(P,const char* name){
    if(!name)return nullptr;
    if(!std::strcmp(name,CLAP_EXT_AUDIO_PORTS))return &audioPorts;
    if(!std::strcmp(name,CLAP_EXT_NOTE_PORTS))return &notePorts;
    if(!std::strcmp(name,CLAP_EXT_PARAMS))return &parameters;
    if(!std::strcmp(name,CLAP_EXT_STATE))return &state;
    if(!std::strcmp(name,CLAP_EXT_RENDER))return &renderMode;
    if(!std::strcmp(name,CLAP_EXT_LATENCY))return &latency;
    if(!std::strcmp(name,CLAP_EXT_TAIL))return &tail;
    if(!std::strcmp(name,CLAP_EXT_GUI))return &gui;
    return nullptr;
}
clap_process_status process(P p,const clap_process_t* d){
    if(!d||!d->audio_outputs_count||d->audio_outputs[0].channel_count!=2)return CLAP_PROCESS_ERROR;
    auto& inst=self(p);auto& bus=d->audio_outputs[0];
    const auto* q=d->in_events;
    bus.constant_mask=0;inst.flush(d->out_events);
    int pos=0;
    auto until=[&](int end){
        if(end<=pos)return;
        if(!pos)inst.engine.begin();
        auto f=bus.data32;auto g=bus.data64;
        inst.engine.process(f?f[0]:nullptr,f?f[1]:nullptr,g?g[0]:nullptr,g?g[1]:nullptr,pos,end);
        pos=end;
    };
    if(q)for(uint32_t i=0;i<q->size(q);++i){
        auto* h=q->get(q,i);if(!h)continue;
        until(std::min(h->time,d->frames_count));inst.apply(h);
    }
    until(d->frames_count);return CLAP_PROCESS_CONTINUE;
}
P create(const clap_plugin_factory_t*,const clap_host_t* host,const char* id){
    if(!host||!id||std::strcmp(id,desc.id)||!clap_version_is_compatible(host->clap_version))return nullptr;
    try{
        auto* s=new Instrument;s->host=host;s->engine.host=s;
        s->pub={&desc,s,
            [](P p){
                auto& s=self(p);
                if(s.host->get_extension)s.hp=static_cast<const clap_host_params_t*>(s.host->get_extension(s.host,CLAP_EXT_PARAMS));
                return true;
            },
            [](P p){delete &self(p);},
            [](P p,double rate,uint32_t,uint32_t){
                auto& s=self(p);
                if(!(rate>=1000&&rate<=768000))return false;
                s.active=s.engine.prepare(rate,s.offline);return s.active;
            },
            [](P p){self(p).engine.stop();self(p).active=false;},
            [](P p){return self(p).active;},[](P){},[](P p){self(p).engine.reset();},
            process,extension,[](P){}};
        return &s->pub;
    }catch(...){return nullptr;}
}
const clap_plugin_factory_t factory={
    [](const clap_plugin_factory_t*)->uint32_t{return 1;},
    [](const clap_plugin_factory_t*,uint32_t i){return i?nullptr:&desc;},create};
}
}
extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry={
    CLAP_VERSION,[](const char*){return true;},[](){},
    [](const char* id)->const void*{return id&&!std::strcmp(id,CLAP_PLUGIN_FACTORY_ID)?&rg::factory:nullptr;}
};
