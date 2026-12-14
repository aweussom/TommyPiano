#include "window.hpp"
#include <fstream>
#include <stdexcept>
namespace studio {
int selftest(const fs::path& dir){
    fs::create_directories(dir);
    std::ofstream log(dir/"checks.txt");
    auto check=[&](bool ok,const char* msg){
        if(!ok)throw std::runtime_error(msg);
        log<<"OK  "<<msg<<std::endl;
    };
    auto p=std::make_unique<Studio>();
    auto& s=*p;s.testing=true;
    {
        gp::Bitmap b(256,256,PixelFormat32bppPARGB);
        {gp::Graphics g(&b);g.Clear(0);Canvas c(g);
        c.round(4,4,248,248,53,0xff1a1c1a,0xff514639);logo(c,46,46,5);}
        png(b,dir/"logo.png");
    }
    s.readLanguage(dir);
    s.switchLanguage(false);
    s.snapshot(dir/"ui.png");
    s.mouse(437,423,true);s.mouseUp();s.snapshot(dir/"workshop.png");
    auto click=[&](float x,float y){s.mouse(x*s.workshopX,146+y*s.workshopY,true);s.mouseUp();};
    check(s.workshop.open&&s.pick(820,354)==WorkArea,"Workshop reachable from piano");
    click(482,330);check(s.settings.voicing.values[3]==83,"Light touch profile");
    s.mouse(511*s.workshopX,146+156*s.workshopY,true);s.motion(511*s.workshopX,146+174*s.workshopY);s.mouseUp();
    check(s.settings.voicing.values[3]<83&&s.settings.voicing.values[3]>62,"Drag a velocity node");
    click(813,23);check(s.settings.voicing.values[3]==83,"Undo a node drag");
    click(99,296);click(482,330);s.snapshot(dir/"hammers.png");
    check(s.settings.voicing.factor(grand::Cushion)==1.19,"Felt softness control");
    s.writePreset(dir/"voice.rgp");click(928,33);s.load(dir/"voice.rgp");
    check(s.settings.voicing.values[3]==83&&s.settings.voicing.factor(grand::Cushion)==1.19,"RG2 saves curves and action");
    {std::ofstream f(dir/"basic.rgp");f<<"RG1 0 1.91 2.18 0.99 1.3 1.02 1.08 0.16 0.1 0.76 1.93 1.24 0.056 440 1 0";}
    s.load(dir/"basic.rgp");
    check(s.settings.voicing.values==grand::Voicing{}.values,"Base preset opens with neutral Workshop controls");
    click(50,22);s.applyPreset(0);s.snapshot(dir/"ui.png");
    check(s.pick(44,110)==Play&&s.pick(82,770)==Keys,"Transport and keyboard hit regions");
    for(auto [id,path]:{std::pair{Browse,"library.png"},{Devices,"devices.png"},{Bounce,"export.png"},{Info,"help.png"}}){
        s.dialog=id;s.snapshot(dir/path);
        check(s.pick(44,110)==None,"Modal shields transport");
    }
    s.dialog=0;s.roll=true;s.snapshot(dir/"roll.png");s.roll=false;
    check(s.pick(903,37)==Russian&&s.pick(946,37)==English,"Language switch hit regions");
    const auto demoTrack=s.music;
    s.change(Knob+11,.103,true);
    s.inputs.emplace_back(L"Keyboard 01");
    s.mouse(946,37,true);s.mouseUp();
    check(s.english&&s.trackTitle(s.music)==L"Étude   ·   Demo"&&s.inputs.front()==L"Off"&&
          s.inputs[1]==L"Keyboard 01"&&s.music==demoTrack&&s.settings.damperTime==.103,
          "Switch to English without resetting instrument, MIDI or transport");
    s.english=false;s.readLanguage(dir);
    check(s.english&&s.audioDevices.front()==L"Default output","Reload saved English preference");
    s.applyPreset(0);
    s.snapshot(dir/"ui-en.png");
    for(auto [id,path]:{std::pair{Info,"help-en.png"},{Browse,"library-en.png"},{Devices,"devices-en.png"},{Bounce,"export-en.png"}}){
        s.dialog=id;s.snapshot(dir/path);
    }
    s.dialog=0;s.roll=true;s.snapshot(dir/"roll-en.png");s.roll=false;
    s.section=1;s.snapshot(dir/"acoustics-en.png");s.section=2;s.snapshot(dir/"setup-en.png");s.section=0;
    s.mouse(903,37,true);s.mouseUp();
    check(!s.english&&s.inputs.front()==L"Отключён"&&s.errorText(L"No notes in MIDI file")==L"В файле MIDI нет нот",
          "Switch back to Russian including messages");
    s.english=true;s.readLanguage(dir);
    check(!s.english,"Reload saved Russian preference");
    for(int i=0;i<int(library().size());++i){
        s.applyPreset(i);s.writePreset(dir/"test.rgp");s.applyPreset(i+1);s.load(dir/"test.rgp");
        check(s.selected==i&&s.settings.hardness==library()[i].settings.hardness,"RGP save and load");
    }
    s.applyPreset(0);
    s.activate(SlotB);s.change(Knob+11,.112,true);
    s.activate(SlotA);
    check(s.selected==0&&s.settings.damperTime==.056,"Comparison A remembers Concert");
    s.activate(SlotB);check(s.settings.damperTime==.112,"Comparison B remembers custom dampers");
    s.activate(SlotA);s.activate(CopySlot);
    check(s.other.settings.damperTime==.056,"Copy A to B");
    s.record();s.change(Knob+15,-1,true);s.midiStart=s.recordStart;
    auto& wire=s.live.wire;wire.channel=3;
    wire.receive(0x91|(61<<8)|(87<<16),0);wire.receive(0x93|(61<<8)|(87<<16),0);
    wire.receive(0xb3|(64<<8)|(58<<16),18);
    std::this_thread::sleep_for(std::chrono::milliseconds(156));
    s.change(Knob+15,0,true);wire.receive(0x83|(61<<8),150);s.record();
    check(s.dirtyTake&&s.music->roll.size()==1&&s.music->roll[0].pitch==60&&
          s.music->roll[0].off>=timeline/8&&s.music->song.events[1].value==58,"MIDI input, channel filter, transpose, half pedal and take");
    saveMidi(dir/"test.mid",*s.music);s.dirtyTake=false;
    auto loaded=loadMidi(dir/"test.mid");
    check(midiWord(loaded->song.events.front(),-1)==(0x93|(60<<8)|(87<<16))&&
          midiWord(loaded->song.events[1],5)==(0xb5|(64<<8)|(58<<16)),"MIDI OUT source channel and remap");
    check(loaded->roll.size()==1&&loaded->roll[0].velocity==87&&loaded->roll[0].pitch==60&&
          loaded->song.events[1].value==58,"MIDI roundtrip");
    auto preset=s.settings;preset.threads=1;preset.sampleRate=192000;preset.compactBridge=false;
    preset.gain=.1;preset.partials=256;
    s.writer.begin(loaded,preset,1,.2,true,dir/"test.wav",true);s.writer.join();
    check(s.writer.result==1&&fs::file_size(dir/"test.wav")==44+6*(loaded->atRate(192000,1).end+38400),
          "Stereo 192 kHz 24-bit export");
    auto bytes=fs::file_size(dir/"test.wav");
    s.writer.begin(demo(),preset,1,1,true,dir/"test.wav",true);s.writer.cancel=true;s.writer.join();
    check(s.writer.result==-1&&fs::file_size(dir/"test.wav")==bytes,"Cancelled export preserves existing file");
    auto& live=s.live;
    live.start(s.settings,true);
    const int workers=int(std::clamp(std::thread::hardware_concurrency(),1u,4u));
    live.devices(-1,-1,256,workers,1);
    auto wait=[](auto ready){
        for(int i=0;i<500;++i){
            if(ready())return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };
    s.testing=false;s.live.open(demo());s.key('A',true);
    check(wait([&]{return live.keys[60]&&live.left>1e-6&&live.right>1e-6;}),"Headless live stereo and computer keyboard");
    s.key('A',false);
    wire.receive(0x93|(65<<8)|(95<<16),170);
    check(wait([&]{return live.keys[65]==95;}),"MIDI callback drives audio without GUI pump");
    wire.receive(0x83|(65<<8),340);
    check(wait([&]{return live.keys[65]==0;}),"MIDI note off");
    s.activate(Play);
    check(wait([&]{return live.playing&&live.position>.01;}),"Transport play");
    s.activate(Play);check(wait([&]{return !live.playing;}),"Transport pause");
    s.activate(Stop);check(wait([&]{return live.position==0;}),"Stop and rewind");
    live.loop=true;s.setLoop(.06,.08);s.activate(Play);
    check(wait([&]{return live.playing&&live.position>=.06;}),"Play selection");
    check(wait([&]{return live.position>.075;}),"Reach loop end");
    check(wait([&]{return live.position<.067&&live.position>=.06;}),"Loop wraps");
    s.activate(Stop);live.loop=false;s.setLoop(0,1);
    live.devices(-1,-1,512,workers,3);
    s.key('D',true);
    check(wait([&]{return live.keys[64]&&live.left>1e-5;}),"Select 48 kHz live mode and play");
    s.key('D',false);live.shutdown();
    return 0;
}
}
