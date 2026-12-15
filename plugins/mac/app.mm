#include "audio.hpp"
#if !__has_include(<Cocoa/Cocoa.h>)
@interface NSApplication:NSObject
+(instancetype)sharedApplication;
-(BOOL)setActivationPolicy:(NSInteger)p;
-(void)setMainMenu:(NSMenu*)m;
-(void)setDelegate:(id)x;
-(void)activateIgnoringOtherApps:(BOOL)v;
-(void)run;
-(void)terminate:(id)sender;
@end
@interface NSMenu:NSObject
-(id)addItemWithTitle:(NSString*)t action:(SEL)a keyEquivalent:(NSString*)key;
-(void)setSubmenu:(NSMenu*)m forItem:(id)item;
@end
@interface NSSavePanel:NSWindow
+(instancetype)savePanel;
-(void)setNameFieldStringValue:(NSString*)name;
-(void)setAllowedFileTypes:(NSArray*)extensions;
-(NSURL*)URL;
-(NSInteger)runModal;
@end
@interface NSOpenPanel:NSSavePanel
+(instancetype)openPanel;
@end
@interface NSPopUpButton:NSView
-(instancetype)initWithFrame:(NSRect)f pullsDown:(BOOL)v;
-(void)addItemWithTitle:(NSString*)t;
-(void)selectItemAtIndex:(NSInteger)i;
-(NSInteger)indexOfSelectedItem;
@end
@interface NSAlert:NSObject
-(void)setMessageText:(NSString*)s;
-(void)setInformativeText:(NSString*)s;
-(id)addButtonWithTitle:(NSString*)s;
-(void)setAccessoryView:(NSView*)v;
-(NSInteger)runModal;
@end
#endif
namespace rg {
using namespace studio;
struct Buffer {
    unsigned capacity;void* data;unsigned bytes;void* user;
    unsigned descCap;void* desc;unsigned count;
};
static_assert(offsetof(Buffer,bytes)==16);
extern "C" {
int AudioQueueNewOutput(const Format*,void(*)(void*,void*,Buffer*),void*,void*,void*,unsigned,void**);
int AudioQueueAllocateBuffer(void*,unsigned,Buffer**);
int AudioQueueEnqueueBuffer(void*,Buffer*,unsigned,const void*);
int AudioQueueStart(void*,const void*);
int AudioQueueStop(void*,bool);
int AudioQueueDispose(void*,bool);
using Port=uint32_t;
int MIDIClientCreate(NSString*,void*,void*,Port*);
int MIDIInputPortCreate(Port,NSString*,void(*)(const void*,void*,void*),void*,Port*);
int MIDIOutputPortCreate(Port,NSString*,Port*);
int MIDIPortConnectSource(Port,Port,void*);
int MIDIPortDisconnectSource(Port,Port);
int MIDIPortDispose(Port);
int MIDIClientDispose(Port);
size_t MIDIGetNumberOfSources();
Port MIDIGetSource(size_t);
size_t MIDIGetNumberOfDestinations();
Port MIDIGetDestination(size_t);
extern NSString* const kMIDIPropertyDisplayName;
int MIDIObjectGetStringProperty(Port,NSString*,NSString**);
void* MIDIPacketListInit(void*);
void* MIDIPacketListAdd(void*,size_t,void*,uint64_t,size_t,const unsigned char*);
int MIDISend(Port,Port,const void*);
}
struct Session:Standalone {
    static constexpr int block=256,rate=32000;
    Engine engine;
    Export exporter;
    Music music=demo();
    void* queue=nullptr;
    MidiQueue input;
    Port client{},in{},out{},source{};
    std::atomic<Port>destination{};
    std::atomic<bool>play{},rec{},overflow{};
    std::atomic<double>position{};
    std::mutex guard;
    score::Song take,sequence;
    size_t cursor{};
    Frame frame{};
    int keys[128]{},controls[3]{};
    bool en()const{return engine.get(Language)>0;}
    bool playing()const override{return play;}
    bool recording()const override{return rec;}
    double progress()const override{return exporter.busy?exporter.progress.load():position.load();}
    std::wstring title()const override{
        if(!queue)return en()?L"Audio unavailable":L"Аудиовыход недоступен";
        if(overflow)return en()?L"MIDI buffer full":L"Буфер MIDI заполнен";
        if(rec)return en()?L"Recording MIDI":L"Запись MIDI";
        if(exporter.busy)return L"WAV    /    "+std::to_wstring(int(100*progress()))+L" %";
        if(exporter.result==-2)return (en()?L"WAV error  ":L"Ошибка WAV  ")+exporter.error;
        if(exporter.result==1&&!play)return en()?L"WAV saved":L"WAV сохранён";
        if(music->example)return en()?L"Demo performance":L"Демонстрация";
        if(music->name.empty())return en()?L"MIDI recording":L"Запись MIDI";
        return music->name;
    }
    static void receive(const void* packets,void* context,void*){
        auto& self=*static_cast<Session*>(context);
        auto* p=static_cast<const unsigned char*>(packets);
        uint32_t count;std::memcpy(&count,p,4);p+=4;
        for(uint32_t n=0;n<count;++n){
            uint16_t len;std::memcpy(&len,p+8,2);p+=10;
            int status=0,a=-1;
            for(int j=0;j<len;++j){
                int b=p[j];if(b>=248)continue;
                if(b>=128){status=b;a=-1;continue;}
                int op=status&240;if(op!=144&&op!=128&&op!=176)continue;
                if(a<0){a=b;continue;}
                if(!self.input.push({0,0,status,a,b})){self.overflow=true;self.engine.panic=true;}
                a=-1;
            }
            p+=len;
#ifdef __aarch64__
            p=reinterpret_cast<const unsigned char*>((uintptr_t(p)+3)&~uintptr_t(3));
#endif
        }
    }
    void send(int op,int key,int value){
        auto port=destination.load();if(!port||!out)return;
        alignas(8) unsigned char storage[320],message[]={uint8_t(op),uint8_t(key),uint8_t(value)};
        if(MIDIPacketListAdd(storage,sizeof storage,MIDIPacketListInit(storage),0,3,message))
            MIDISend(out,port,storage);
    }
    void capture(int op,int key,int value){
        if(!rec)return;
        if(take.events.size()>=take.events.capacity()){overflow=true;return;}
        take.events.push_back({take.end,op,key,value});
    }
    void silence(){
        for(int channel=0;channel<16;++channel){
            send(176+channel,64,0);send(176+channel,66,0);send(176+channel,123,0);
        }
        engine.panic=true;
    }
    void audio(float* left,float* right){
        std::unique_lock lock(guard,std::try_to_lock);
        if(!lock){engine.render(left,right,block);return;}
        if(engine.panic.load())silence();
        engine.begin();
        for(int k=0;k<128;++k){
            int v=engine.keyboard[k];
            if(v!=keys[k]){keys[k]=v;send(144,k,v);capture(144,k,v);}
        }
        for(int j=0;j<3;++j){
            int v=int(std::lround(127*engine.get(Sustain+j)));
            if(v!=controls[j]){controls[j]=v;send(176,pedals[j],v);capture(176,pedals[j],v);}
        }
        MidiPacket p;
        while(input.pop(p)){
            engine.midi(p.type,p.key,p.value);capture(p.type,p.key,p.value);
            if((p.type&240)==176&&mapped(p.key)>=0)controls[mapped(p.key)-Sustain]=p.value;
        }
        int pos=0;
        if(play){
            while(cursor<sequence.events.size()&&sequence.events[cursor].frame<frame+block){
                const auto& e=sequence.events[cursor++];
                int next=int(e.frame-frame);
                if(next>pos)engine.render(left+pos,right+pos,next-pos);
                pos=next;
                engine.midi(e.type,e.key,e.value);send(e.type,e.key,e.value);
                if((e.type&240)==176&&mapped(e.key)>=0)controls[mapped(e.key)-Sustain]=e.value;
            }
        }
        engine.render(left+pos,right+pos,block-pos);
        if(play){
            frame+=block;position=double(frame)/std::max<Frame>(1,sequence.end);
            if(frame>=sequence.end){
                play=false;engine.midi(176,123,0);engine.midi(176,121,0);
                for(int ch=0;ch<16;++ch){send(176+ch,64,0);send(176+ch,66,0);send(176+ch,123,0);}
            }
        }
        if(rec)take.end+=block*timeline/rate;
    }
    static void fill(void* context,void* queue,Buffer* buffer){
        auto& s=*static_cast<Session*>(context);
        float l[block]{},r[block]{};
        try{s.audio(l,r);}catch(...){s.engine.problem=true;}
        auto* data=static_cast<float*>(buffer->data);
        for(int i=0;i<block;++i){data[2*i]=l[i];data[2*i+1]=r[i];}
        buffer->bytes=8*block;
        if(AudioQueueEnqueueBuffer(queue,buffer,0,nullptr))s.engine.problem=true;
    }
    bool start(){
        if(!MIDIClientCreate(@"Resonant Grand",nullptr,nullptr,&client)){
            MIDIInputPortCreate(client,@"Grand In",receive,this,&in);
            MIDIOutputPortCreate(client,@"Grand Out",&out);
        }
        Format format{rate,0x6c70636d,9,8,1,8};
        if(!engine.prepare(rate,false)||AudioQueueNewOutput(&format,fill,this,nullptr,nullptr,0,&queue))return false;
        for(int n=0;n<4;++n){
            Buffer* b=nullptr;if(AudioQueueAllocateBuffer(queue,8*block,&b))return false;
            fill(this,queue,b);
        }
        return !AudioQueueStart(queue,nullptr);
    }
    void shutdown(){
        exporter.cancel=true;exporter.join();
        if(queue){AudioQueueStop(queue,true);AudioQueueDispose(queue,true);}
        silence();
        if(source)MIDIPortDisconnectSource(in,source);
        if(in)MIDIPortDispose(in);
        if(out)MIDIPortDispose(out);
        if(client)MIDIClientDispose(client);
        queue=nullptr;source=in=out=client=0;destination=0;
        engine.stop();
    }
    ~Session(){shutdown();}
    void alert(NSString* message){
        auto* a=[[[NSAlert alloc]init]autorelease];
        [a setMessageText:@"Resonant Grand"];[a setInformativeText:message];[a runModal];
    }
    void ports(){
        if(!in||!out){alert(en()?@"CoreMIDI is unavailable":@"CoreMIDI недоступен");return;}
        auto* a=[[[NSAlert alloc]init]autorelease];
        [a setMessageText:en()?@"MIDI input and output":@"Вход и выход MIDI"];
        auto* view=[[[NSView alloc]initWithFrame:NSRect{{0,0},{360,80}}]autorelease];
        NSPopUpButton* boxes[2];std::vector<Port> devices[2];
        for(int i=0;i<2;++i){
            auto* box=boxes[i]=[[[NSPopUpButton alloc]initWithFrame:NSRect{{0,43.-43*i},{360,32}} pullsDown:NO]autorelease];
            [view addSubview:box];devices[i].push_back(0);
            [box addItemWithTitle:i?@"OUT   /   —":@"IN   /   —"];
            size_t count=i?MIDIGetNumberOfDestinations():MIDIGetNumberOfSources();
            for(size_t j=0;j<count;++j){
                Port port=i?MIDIGetDestination(j):MIDIGetSource(j);if(!port)continue;
                NSString* name=nil;MIDIObjectGetStringProperty(port,kMIDIPropertyDisplayName,&name);
                auto text=std::string(i?"OUT   ":"IN   ")+std::to_string(j+1)+"   /   "+(name?[name UTF8String]:"MIDI");
                [name release];[box addItemWithTitle:str(text.c_str())];
                if(port==(i?destination.load():source))[box selectItemAtIndex:devices[i].size()];
                devices[i].push_back(port);
            }
        }
        [a setAccessoryView:view];[a addButtonWithTitle:@"OK"];[a addButtonWithTitle:en()?@"Cancel":@"Отмена"];
        if([a runModal]!=1000)return;
        auto src=devices[0].at([boxes[0]indexOfSelectedItem]);
        auto dest=devices[1].at([boxes[1]indexOfSelectedItem]);
        if(source)MIDIPortDisconnectSource(in,source);
        {std::lock_guard lock(guard);silence();destination=dest;source=0;}
        if(src){
            if(!MIDIPortConnectSource(in,src,nullptr))source=src;
            else alert(en()?@"Cannot connect MIDI source":@"Не удалось подключить MIDI-вход");
        }
    }
    void action(int n)override{
        try{
            if(n==5){ports();return;}
            if(rec&&n!=2){alert(en()?@"Stop recording first":@"Завершите запись");return;}
            if(n==0){
                auto* panel=[NSOpenPanel openPanel];[panel setAllowedFileTypes:@[@"mid",@"midi"]];
                if([panel runModal]!=1)return;
                auto track=loadMidi([[[panel URL]path]fileSystemRepresentation]);
                std::lock_guard lock(guard);play=false;engine.panic=true;position=0;music=track;
            }else if(n==1){
                auto song=music->atRate(rate,1);
                std::lock_guard lock(guard);engine.panic=true;
                std::swap(sequence,song);frame=0;cursor=0;position=0;play=!play;
            }else if(n==2){
                if(!rec){
                    score::Song s;s.events.reserve(262144);
                    std::lock_guard lock(guard);play=false;engine.panic=true;
                    std::swap(s,take);overflow=false;position=0;rec=true;
                }else{
                    score::Song s;
                    {std::lock_guard lock(guard);rec=false;std::swap(take,s);}
                    if(!s.events.empty()){
                        for(int ch=0;ch<16;++ch){s.events.push_back({s.end,176+ch,64,0});s.events.push_back({s.end,176+ch,123,0});}
                        music=performance(std::move(s));
                    }
                }
            }else if(n==3||n==4){
                if(n==4&&exporter.busy){
                    auto* a=[[[NSAlert alloc]init]autorelease];[a setMessageText:en()?@"Cancel WAV export?":@"Отменить экспорт WAV?"];
                    [a addButtonWithTitle:en()?@"Continue":@"Продолжить"];[a addButtonWithTitle:en()?@"Cancel export":@"Остановить"];
                    if([a runModal]==1001)exporter.cancel=true;
                    return;
                }
                auto* p=[NSSavePanel savePanel];[p setAllowedFileTypes:n==3?@[@"mid"]:@[@"wav"]];
                [p setNameFieldStringValue:n==3?@"Resonant Grand.mid":@"Resonant Grand.wav"];
                if([p runModal]!=1)return;
                auto path=[[[p URL]path]fileSystemRepresentation];
                if(n==3)saveMidi(path,*music);
                else{
                    auto s=engine.settings(192000,true);s.gain=.1;
                    exporter.begin(music,s,1,5,true,path,true);
                }
                return;
            }
            if(!exporter.busy)exporter.result=0;
        }catch(const std::exception& e){alert(str(e.what()));}
    }
};
}
@interface GrandApplicationDelegate:NSObject { @public rg::Session* session; }
@end
@implementation GrandApplicationDelegate
-(void)applicationWillTerminate:(id)sender{if(session)session->shutdown();}
-(BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app{return YES;}
@end
int main(){
    @autoreleasepool{
        auto* app=[NSApplication sharedApplication];[app setActivationPolicy:0];
        auto* delegate=[[GrandApplicationDelegate alloc]init];[app setDelegate:delegate];
        auto* menu=[[[NSMenu alloc]init]autorelease];
        id item=[menu addItemWithTitle:@"Resonant Grand" action:nullptr keyEquivalent:@""];
        auto* sub=[[[NSMenu alloc]init]autorelease];
        [sub addItemWithTitle:@"Quit Resonant Grand" action:@selector(terminate:) keyEquivalent:@"q"];
        [menu setSubmenu:sub forItem:item];[app setMainMenu:menu];
        auto session=std::make_unique<rg::Session>();delegate->session=session.get();
        auto* window=[[NSWindow alloc]initWithContentRect:NSRect{{0,0},{rg::width,rg::height}} styleMask:7 backing:2 defer:NO];
        [window setReleasedWhenClosed:NO];[window setTitle:@"Resonant Grand    /    Nefoxya 2026 v12.1 Public release"];
        auto* view=rg::makeView(session->engine,session.get());
        [window setContentView:view];[window center];[window makeFirstResponder:view];
        [window makeKeyAndOrderFront:nil];[app activateIgnoringOtherApps:YES];
        if(!session->start()){
            if(session->queue){rg::AudioQueueDispose(session->queue,true);session->queue=nullptr;}
            session->alert(@"Не удалось запустить звук  /  Audio startup failed");
        }
        [app run];
        [window setContentView:nil];[view release];[window release];[app setDelegate:nil];[delegate release];
    }
    return 0;
}
