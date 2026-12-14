#include "window.hpp"
#include <fstream>
#include <cwctype>
#include <iomanip>
#include <stdexcept>

namespace studio {
namespace {
constexpr int ccs[]={67,66,64};
constexpr std::wstring_view mapping=L"AWSEDFTGYHUJKOLP";
void CALLBACK receiveMidi(HMIDIIN,UINT kind,DWORD_PTR userdata,DWORD_PTR data,DWORD_PTR stamp){
    auto* input=reinterpret_cast<MidiInput*>(userdata);
    if(kind==MIM_DATA||kind==MIM_MOREDATA)input->receive(unsigned(data),unsigned(stamp));
    else if(kind==MIM_ERROR)input->overflow=true;
}
static double roundTo(double value,double step){const double scale=std::round(1./step);return std::round(value*scale)/scale;}
static std::wstring unicode(const char* txt){
    std::wstring out;
    while(*txt)out+=wchar_t(static_cast<unsigned char>(*txt++));
    return out;
}
static Str extension(fs::path p){
    auto s=p.extension().wstring();
    for(auto& c:s)c=wchar_t(std::towlower(c));
    return s;
}
}
void Studio::deviceLabels(){
    auto label=[](std::vector<Str>& list,const wchar_t* name){
        if(list.empty())list.emplace_back(name);
        else list.front()=name;
    };
    label(audioDevices,tr(L"Системный выход",L"Default output"));
    label(inputs,tr(L"Отключён",L"Off"));
    label(outputs,tr(L"Отключён",L"Off"));
}
void Studio::readLanguage(const fs::path& folder){
    languageFile=folder/L".cache"/L"studio"/L"language.txt";
    std::ifstream in(languageFile);
    std::string choice;
    english=bool(in>>choice)&&choice=="en";
    deviceLabels();
}
void Studio::switchLanguage(bool useEnglish){
    if(english==useEnglish)return;
    english=useEnglish;
    deviceLabels();
    notice.clear();noticeEnd=0;
    invalidate();
    if(languageFile.empty())return;
    std::error_code ec;
    fs::create_directories(languageFile.parent_path(),ec);
    std::ofstream out(languageFile);
    out<<(english?"en":"ru")<<'\n';
    out.close();
    if(ec||!out)msg(tr(L"Язык изменён только для этого сеанса",L"Language changed for this session only"));
}
Str Studio::errorText(Str detail)const{
    if(english)return detail;
    static constexpr Text messages[]={
        {L"Файл MIDI отсутствует или больше 64 МБ",L"MIDI file is missing or larger than 64 MB"},
        {L"Не удалось прочитать MIDI",L"MIDI read failed"},
        {L"В файле MIDI нет нот",L"No notes in MIDI file"},
        {L"Слишком большой интервал между событиями",L"MIDI time gap too long"},
        {L"Неполный файл MIDI",L"Truncated MIDI file"},
        {L"Некорректные данные MIDI",L"Invalid MIDI data byte"},
        {L"Неверный интервал или длина события MIDI",L"Invalid MIDI delta or length"},
        {L"Нет события MIDI",L"Missing MIDI event"},
        {L"Неверная длина события темпа",L"Invalid tempo length"},
        {L"Нулевой темп MIDI",L"Zero MIDI tempo"},
        {L"Недопустимый статус MIDI",L"Invalid MIDI status"},
        {L"Слишком много событий MIDI",L"Too many MIDI events"},
        {L"Не найден заголовок MIDI",L"Expected MThd"},
        {L"Нужен файл MIDI формата 0 или 1 с разметкой PPQ",L"Expected MIDI format 0 or 1 with PPQ timing"},
        {L"Длительность MIDI превышает шесть часов",L"MIDI exceeds six hours"},
        {L"Некорректный заголовок пресета",L"Invalid RGP header"},
        {L"Недопустимое значение параметра",L"Invalid RGP parameter"},
        {L"Неверный диапазон клавиатуры",L"Invalid RGP range"},
        {L"Размер WAV превышает 4 ГБ",L"WAV > 4 GB"},
        {L"Временный файл занят",L"Temporary path in use"},
        {L"Недопустимое значение аудиосигнала",L"Invalid sample"},
        {L"Не удалось сохранить WAV",L"Cannot publish WAV"}
    };
    for(const auto& item:messages)if(detail==item.en)return item.ru;
    return detail;
}
void Studio::resize(int w,int h){
    scale=std::max(.01f,std::min(w/W,h/H));
    ox=(w-W*scale)/2;oy=(h-H*scale)/2;
}
void Studio::invalidate(){if(window)InvalidateRect(window,nullptr,FALSE);}
void Studio::msg(Str text,double seconds){notice=std::move(text);noticeEnd=now()+seconds;invalidate();}
void Studio::commit(){if(!testing)live.instrument(settings);}
void Studio::applyVoicing(const grand::Voicing& v){
    if(settings.voicing.values==v.values)return;
    const bool structural=!std::equal(v.values.begin()+14,v.values.end(),settings.voicing.values.begin()+14);
    settings.voicing=v;modified=true;
    if(structural)commit();
    else if(!testing){
        Command cmd(Command::Response);cmd.settings=settings;live.send(cmd);
    }
    invalidate();
}
void Studio::applyPreset(int n){
    int size=int(library().size());selected=(n+size)%size;
    // Preserve the keyboard range selected by the player.
    const auto extended=settings.extendedBass;
    const auto voicing=settings.voicing;
    settings=library()[selected].settings;
    settings.extendedBass=extended;settings.voicing=voicing;
    custom.clear();modified=voicing.values!=grand::Voicing{}.values;commit();invalidate();
}
double Studio::get(int id)const{
    const auto& s=settings;
    const double values[]={s.hardness,s.touch,s.coupling,s.decay,s.unison,s.mechanics,
        s.farMix,s.bodyMic,s.room,s.roomTime,s.treble,s.damperTime,s.tuning,s.stretch,
        double(velocity),double(transpose),live.tempo,double(s.extendedBass)};
    if(id==Volume)return live.volume;
    if(id==Tempo)return live.tempo;
    return values[id-Knob];
}
void Studio::change(int id,double v,bool finish){
    if(id==Volume){live.volume=float(std::clamp(v,0.,1.));invalidate();return;}
    if(id==Tempo)id=Knob+16;
    int i=id-Knob;
    const auto& d=knob(i);v=std::clamp(roundTo(v,d.step),d.lo,d.hi);
    auto& s=settings;
    double* vars[]={&s.hardness,&s.touch,&s.coupling,&s.decay,&s.unison,&s.mechanics,
        &s.farMix,&s.bodyMic,&s.room,&s.roomTime,&s.treble,&s.damperTime,&s.tuning,&s.stretch};
    if(i<14){*vars[i]=v;modified=true;}
    if(i==14)velocity=int(v);
    if(i==15){transpose=int(v);live.wire.transpose=transpose;}
    if(i==16)live.tempo=v;
    if(i==17){settings.extendedBass=v>.5;modified=true;}
    if(finish&&(i<14||i==17))commit();
    invalidate();
}
int Studio::pick(float x,float y,Rect* box)const{
    for(auto it=hits.rbegin();it!=hits.rend();++it)if(it->r.Contains(x,y)){
        if(box)*box=it->r;
        return it->id;
    }
    return None;
}
void Studio::inputEvent(int type,int key,int value,bool ext,Clock::time_point when){
    int op=type&240;
    if(op==144||op==128){
        if(op==144&&value){
            if(trails.size()>511)trails.erase(trails.begin(),trails.begin()+128);
            trails.push_back({key,value,now(),0});
        }else for(auto& t:trails)if(t.key==key&&!t.end)t.end=now();
    }
    if(recording&&when>=recordStart){
        const Frame f=Frame(std::llround(std::chrono::duration<double>(when-recordStart).count()*timeline));
        capture.events.push_back({f,type,key,value});
    }
    if(!testing&&!ext)live.input(type,key,value);
}
void Studio::pedal(int i,bool value){
    pedals[i]=value;inputEvent(176,ccs[i],value?127:0);
}
void Studio::drainMidi(){
    MidiPacket packet;
    while(live.wire.visual.pop(packet)){
        if(packet.epoch!=live.wire.epoch.load())continue;
        inputEvent(packet.type,packet.key,packet.value,true,midiStart+std::chrono::milliseconds(packet.ms));
    }
    if(live.wire.overflow.exchange(false)){allOff();msg(tr(L"Сбой MIDI IN. Ноты остановлены",L"MIDI input error. All notes stopped."));}
}
void Studio::stopNotes(){
    if(mouseNote>=0)inputEvent(128,mouseNote,0);
    mouseNote=-1;
    for(int& k:held)if(k){inputEvent(128,k-1,0);k=0;}
    if(pedalKey){inputEvent(176,64,pedals[2]?127:0);pedalKey=false;}
}
void Studio::allOff(){
    stopNotes();
    for(auto& t:trails)if(!t.end)t.end=now();
    std::fill_n(pedals,3,0);
    ++live.wire.epoch;
    if(recording){inputEvent(176,64,0);inputEvent(176,123,0);}
    if(!testing)live.send(Command(Command::Panic));
}
void Studio::key(int vk,bool down){
    if(vk<0||vk>255)return;
    if(!down){
        if(held[vk]){inputEvent(128,held[vk]-1,0);held[vk]=0;}
        if(vk==VK_SPACE&&pedalKey){inputEvent(176,64,pedals[2]?127:0);pedalKey=false;}
        return;
    }
    if(vk==VK_ESCAPE){
        if(popup)popup=0;
        else if(dialog)dialog=0;
        else if(workshop.open&&!roll)workshop.open=false;
        else allOff();
        invalidate();return;
    }
    if(GetKeyState(VK_CONTROL)&0x8000){
        if(vk=='O')activate(MidiOpen);
        if(vk=='S')activate(MidiSave);
        if(vk=='R')activate(Rec);
        if(vk=='E')activate(Bounce);
        return;
    }
    if(dialog&&dialog!=Browse)return;
    if(vk==VK_TAB){activate(slotB?SlotA:SlotB);return;}
    if(vk==VK_RETURN){if(dialog==Browse)dialog=0;else activate(Play);return;}
    if(vk==VK_SPACE){if(!pedalKey){pedalKey=true;inputEvent(176,64,127);}return;}
    if(vk=='Z'||vk=='X'){activate(vk=='Z'?OctDown:OctUp);return;}
    if(vk==VK_LEFT||vk==VK_RIGHT){activate(vk==VK_LEFT?Previous:Next);return;}
    auto i=mapping.find(wchar_t(vk));
    if(i==Str::npos||held[vk])return;
    int n=octave+int(i)+transpose;
    if(n<(settings.extendedBass?17:21)||n>108)return;
    held[vk]=n+1;
    inputEvent(144,n,(GetKeyState(VK_SHIFT)&0x8000)?std::min(127,velocity+32):velocity);
}
void Studio::setLoop(double from,double to){
    loopFrom=from;loopTo=to;
    Command c(Command::Region);c.amount=from;c.end=to;
    if(!testing)live.send(c);
    invalidate();
}
void Studio::mouse(float x,float y,bool down){
    if(!down)return;
    int id=pick(x,y,&dragBox);
    if(popup){
        if(id>=Option)selectOption(id-Option);
        popup=0;invalidate();return;
    }
    if(dialog&&id==None)return;
    if(id==WorkArea){
        auto v=settings.voicing;
        workshop.down(x/workshopX,(y-146)/workshopY,v);applyVoicing(v);
        if(workshop.grab>=0){drag=id;if(window)SetCapture(window);}
        invalidate();return;
    }
    if(id==Keys||id==Seek||id==Volume||id==Tempo||(id>=Knob&&id<Knob+18)){
        if(id==Knob+17){change(id,1-get(id),true);return;}
        if(id==Seek&&recording)return;
        drag=id;dragX=x;dragY=y;
        if(id==Seek){
            marking=(GetKeyState(VK_SHIFT)&0x8000)!=0;
            dragStart=std::clamp(double((x-dragBox.X)/dragBox.Width),0.,1.);
        }else if(id!=Keys)dragStart=get(id);
        if(window)SetCapture(window);
        if(id==Keys||id==Seek||id==Volume)motion(x,y);
        return;
    }
    activate(id);
}
void Studio::motion(float x,float y){
    int id=pick(x,y);
    int h=id==Keys?noteAt(x,y):-1;
    if(hot!=id||h!=hoverKey){hot=id;hoverKey=h;invalidate();}
    if(window)SetCursor(LoadCursorW(nullptr,drag>=Knob&&drag<Choice?IDC_SIZENS:id?IDC_HAND:IDC_ARROW));
    if(!drag)return;
    if(drag==WorkArea){workshop.move(x/workshopX,(y-146)/workshopY);invalidate();return;}
    if(drag==Keys){
        int key=noteAt(x,y);
        if(key!=mouseNote){
            if(mouseNote>=0)inputEvent(128,mouseNote,0);
            mouseNote=key;
            if(key>=0)inputEvent(144,key,std::clamp(velocity+int((y-744)/4),1,127));
        }
    }else if(drag==Seek||drag==Volume){
        double v=std::clamp(double((x-dragBox.X)/dragBox.Width),0.,1.);
        if(drag==Seek){preview=v;invalidate();}
        else change(Volume,v,false);
    }else{
        const auto& d=knob(drag==Tempo?16:drag-Knob);
        double speed=(GetKeyState(VK_SHIFT)&0x8000)?.001:.005;
        change(drag,dragStart+(dragY-y+.4*(x-dragX))*speed*(d.hi-d.lo),false);
    }
}
void Studio::mouseUp(){
    const int id=drag;drag=0;
    if(id==WorkArea){auto v=settings.voicing;workshop.up(v);applyVoicing(v);}
    if(mouseNote>=0)inputEvent(128,mouseNote,0);
    mouseNote=-1;
    if(id==Seek){
        if(marking){
            if(std::abs(preview-dragStart)*music->song.end<timeline*.20){
                setLoop(0,1);msg(tr(L"Повтор всей пьесы",L"Looping the entire track"));
            }else{
                live.loop=true;
                setLoop(std::min(preview,dragStart),std::max(preview,dragStart));
            }
        }else{
            if(preview<loopFrom||preview>=loopTo)live.loop=false;
            live.position=preview;
            if(!testing){Command seek(Command::Seek);seek.amount=preview;live.send(seek);}
        }
        marking=false;
    }
    if(id>=Knob&&id<Knob+18&&id!=Knob+16&&dragStart!=get(id))change(id,get(id),true);
    if(window&&GetCapture()==window)ReleaseCapture();
    invalidate();
}
void Studio::scroll(float x,float y,int steps){
    if(popup){
        firstOption=std::clamp(firstOption-steps,0,std::max(0,int(options.size())-9));
    }else{
        int id=pick(x,y);
        if(id==WorkArea){
            auto v=settings.voicing;
            workshop.wheel(x/workshopX,(y-146)/workshopY,steps,v);applyVoicing(v);
        }else if(id==Volume||id==Tempo)change(id,get(id)+steps*.025,true);
        else if(id>=Knob&&id<Knob+18){
            auto& d=knob(id-Knob);
            change(id,get(id)+steps*d.step,true);
        }else if(id==Browse)applyPreset(selected-steps);
    }
    invalidate();
}
void Studio::record(){
    if(!recording){
        if(!mayDiscard())return;
        allOff();live.send(Command(Command::Stop));capture={};
        live.tempo=1;recordStart=Clock::now();recording=true;
        msg(tr(L"Идёт запись   ·   Ctrl + R для завершения",L"Recording   ·   Press Ctrl + R to stop"));return;
    }
    drainMidi();allOff();recording=false;
    std::stable_sort(capture.events.begin(),capture.events.end(),[](auto& a,auto& b){return a.frame<b.frame;});
    capture.end=capture.events.empty()?0:capture.events.back().frame+timeline/8;
    auto take=performance(std::move(capture));
    if(take->roll.empty()){msg(tr(L"Нет сыгранных нот",L"No notes recorded"));return;}
    dirtyTake=true;music=take;live.open(music);loopFrom=0;loopTo=1;
    msg(tr(L"Исполнение записано   ·   Ctrl + S для сохранения",L"Performance recorded   ·   Press Ctrl + S to save"));
}
bool Studio::mayDiscard(){
    return !dirtyTake || MessageBoxW(window,tr(L"Есть несохранённая запись MIDI. Продолжить без сохранения?",L"You have an unsaved MIDI recording. Continue without saving?"),
        L"Resonant Grand",MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2)==IDYES;
}
void Studio::activate(int id){
    if(id>=Choice&&id<Choice+int(library().size())){applyPreset(id-Choice);dialog=0;}
    if(id>=AudioSelect&&id<=Tail&&id!=Forward){
        menu(id,dragBox);invalidate();return;
    }
    switch(id){
    case Russian:case English:switchLanguage(id==English);break;
    case SlotA:case SlotB:
        if(slotB!=(id==SlotB)){
            slotB=!slotB;workshop.undoPage=-1;
            std::swap(settings,other.settings);std::swap(selected,other.selected);
            std::swap(custom,other.custom);std::swap(modified,other.modified);
            commit();
        }
        break;
    case CopySlot:
        other={settings,selected,custom,modified};
        msg(slotB?tr(L"Настройки B скопированы в A",L"Copied settings from B to A"):tr(L"Настройки A скопированы в B",L"Copied settings from A to B"));break;
    case Previous:case Next:applyPreset(selected+(id==Next?1:-1));break;
    case OpenWorkshop:workshop.open=true;break;
    case Reset:settings.voicing={};workshop.undoPage=-1;applyPreset(selected);break;
    case Perform:case Roll:roll=id==Roll;break;
    case Felt:case Space:case Setup:section=id-Felt;break;
    case Soft:case Sost:case Damper:{
        int i=id==Soft?0:id==Sost?1:2;pedal(i,!pedals[i]);break;}
    case OctDown:case OctUp:octave=std::clamp(octave+(id==OctUp?12:-12),24,84);break;
    case Browse:case Info:case Bounce:case Devices:
        if(id==Bounce&&recording){msg(tr(L"Сначала завершите запись",L"Stop recording first"));break;}
        if(id==Devices)scan();
        popup=0;dialog=id;break;
    case Close:popup=dialog=0;break;
    case Stop:
        if(recording)record();
        else {allOff();live.send(Command(Command::Stop));}
        break;
    case Panic:allOff();msg(tr(L"Все ноты остановлены",L"All notes stopped"));break;
    case Play:
        std::fill_n(pedals,3,0);
        if(recording){record();break;}
        stopNotes();
        live.send(Command(live.playing?Command::Pause:Command::Play));break;
    case Repeat:
        live.loop=!live.loop;
        if(live.loop&&(loopFrom>0||loopTo<1))setLoop(loopFrom,loopTo);
        break;
    case Rec:record();break;
    case MidiOpen:case MidiSave:
        if(recording){msg(tr(L"Завершите запись кнопкой REC",L"Press REC to stop recording first"));break;}
        file(id==MidiSave);break;
    case VoiceSave:case VoiceOpen:file(id==VoiceSave,true);break;
    case Normal:normalize=!normalize;break;
    case Render:bounce();break;
    case Cancel:writer.cancel=true;break;
    case HoldJob:writer.paused=!writer.paused;break;
    case OpenResult:
        if(!writer.destination.empty())ShellExecuteW(window,L"open",writer.destination.parent_path().c_str(),nullptr,nullptr,SW_SHOW);
        break;
    case Forward:
        if(live.thru)allOff();
        live.thru=!live.thru;break;
    case Refresh:scan();connectIn();live.devices(audio,midiOut,buffer,liveThreads,mode);msg(tr(L"Список устройств обновлён",L"Device list updated"));break;
    }
    invalidate();
}
void Studio::scan(){
    audioDevices.clear();inputs.clear();outputs.clear();deviceLabels();
    for(UINT i=0;i<waveOutGetNumDevs();++i){
        WAVEOUTCAPSW caps{};waveOutGetDevCapsW(i,&caps,sizeof caps);audioDevices.emplace_back(caps.szPname);
    }
    for(UINT i=0;i<midiInGetNumDevs();++i){
        MIDIINCAPSW caps{};midiInGetDevCapsW(i,&caps,sizeof caps);inputs.emplace_back(caps.szPname);
    }
    for(UINT i=0;i<midiOutGetNumDevs();++i){
        MIDIOUTCAPSW caps{};midiOutGetDevCapsW(i,&caps,sizeof caps);outputs.emplace_back(caps.szPname);
    }
    if(audio+1>=int(audioDevices.size()))audio=-1;
    if(midiIn+1>=int(inputs.size()))midiIn=-1;
    if(midiOut+1>=int(outputs.size()))midiOut=-1;
}
void Studio::disconnect(){
    if(input){midiInStop(input);midiInReset(input);midiInClose(input);input=nullptr;}
}
void Studio::connectIn(){
    disconnect();allOff();
    midiStart=Clock::now();
    if(midiIn>=0&&(midiInOpen(&input,UINT(midiIn),DWORD_PTR(receiveMidi),DWORD_PTR(&live.wire),CALLBACK_FUNCTION)||midiInStart(input))){
        disconnect();midiIn=-1;msg(tr(L"MIDI-вход недоступен",L"MIDI input unavailable"));
    }
}
void Studio::menu(int id,Rect box){
    popup=id;chosen=0;options.clear();
    auto numbers=[&](std::initializer_list<int> values,int current,Str suffix=L""){
        for(auto v:values){if(v==current)chosen=int(options.size());options.push_back(std::to_wstring(v)+suffix);}
    };
    switch(id){
    case AudioSelect:options=audioDevices;chosen=audio+1;break;
    case InputSelect:options=inputs;chosen=midiIn+1;break;
    case OutputSelect:options=outputs;chosen=midiOut+1;break;
    case InChan:case OutChan:
        chosen=1+(id==InChan?inChannel:live.outChannel.load());
        options.push_back(id==InChan?tr(L"Все каналы",L"All channels"):tr(L"Исходный канал",L"Original channel"));
        for(int i=1;i<=16;++i)options.push_back(tr(L"Канал ",L"Channel ")+std::to_wstring(i));
        break;
    case Mode:chosen=mode;for(auto& v:modes)options.emplace_back(tr(v.name));break;
    case Buffer:numbers({128,256,512,1024},buffer);break;
    case Rate:numbers({32000,44100,48000,88200,96000,176400,192000},sampleRate,tr(L" Гц",L" Hz"));break;
    case Quality:numbers({32,64,128,192,256},partials);break;
    case Tail:numbers({0,1,2,3,4,5,6,8,12},int(tail),tr(L" с",L" s"));break;
    case Threads:numbers({1,2,3,4,5,6,7,8},dialog==Devices?liveThreads:renderThreads);break;
    }
    firstOption=std::clamp(chosen-4,0,std::max(0,int(options.size())-9));
    float h=std::min(9,int(options.size()))*38+10;
    popupBox=Rect(box.X,std::min(box.GetBottom()+5,H-h-14),box.Width,h);
}
void Studio::selectOption(int i){
    auto n=[&]{return std::stoi(options[i]);};
    switch(popup){
    case AudioSelect:audio=i-1;break;
    case InputSelect:midiIn=i-1;connectIn();return;
    case OutputSelect:midiOut=i-1;break;
    case InChan:allOff();inChannel=i-1;live.wire.channel=inChannel;return;
    case OutChan:allOff();live.outChannel=i-1;return;
    case Mode:mode=i;break;
    case Buffer:buffer=n();break;
    case Rate:sampleRate=n();return;
    case Quality:partials=n();return;
    case Tail:tail=n();return;
    case Threads:if(dialog==Devices)liveThreads=n();else {renderThreads=n();return;}break;
    }
    live.devices(audio,midiOut,buffer,liveThreads,mode);
}

fs::path Studio::choose(int kind,bool save){
    stopNotes();
    static const wchar_t* filters[]={L"MIDI (*.mid, *.midi)\0*.mid;*.midi\0",
        L"Resonant Grand (*.rgp)\0*.rgp\0",L"WAV (*.wav)\0*.wav\0"};
    static const wchar_t* extensions[]={L"mid",L"rgp",L"wav"};
    wchar_t path[32768]{},exe[32768]{};
    GetModuleFileNameW(nullptr,exe,32768);
    auto dir=fs::path(exe).parent_path();
    if(kind!=1&&fs::is_directory(dir/L"test_sample"))dir/=L"test_sample";
    if(save){
        Str name=kind==1?presetName():trackTitle(music)+(kind==2?L" - "+presetName():L" - MIDI");
        for(auto& c:name)if(c<32 || std::wstring_view(L"/\\:<>\"|?*").find(c)!=Str::npos)c='-';
        name=name.substr(0,170)+L"."+extensions[kind];name.copy(path,name.size());
    }
    OPENFILENAMEW p{};p.lStructSize=sizeof p;p.hwndOwner=window;p.lpstrFilter=filters[kind];
    p.lpstrTitle=kind==2?tr(L"Экспорт WAV",L"Export WAV"):
        kind==1?(save?tr(L"Сохранить пресет",L"Save preset"):tr(L"Загрузить пресет",L"Load preset")):
        (save?tr(L"Сохранить MIDI",L"Save MIDI"):tr(L"Открыть MIDI",L"Open MIDI"));
    p.lpstrFile=path;p.nMaxFile=32768;p.lpstrDefExt=extensions[kind];p.lpstrInitialDir=dir.c_str();
    p.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_EXPLORER|
        (save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!(save?GetSaveFileNameW(&p):GetOpenFileNameW(&p)))return {};
    const auto ext=extension(path);
    if(ext!=Str(L".")+extensions[kind]&&!(kind==0&&ext==L".midi")){
        msg(tr(L"Нужно расширение .",L"Required file extension is .")+Str(extensions[kind]));return {};
    }
    return path;
}
void Studio::writePreset(const fs::path& path)const{
    std::ofstream out(path);
    out.exceptions(std::ios::badbit|std::ios::failbit);
    out<<"RG2 "<<selected<<' '<<std::setprecision(12);
    for(int i=0;i<14;++i)out<<get(Knob+i)<<' ';
    out<<int(settings.extendedBass)<<'\n';
    for(float value:settings.voicing.values)out<<value<<' ';
    out<<'\n';
    out.close();
}
void Studio::file(bool save,bool voice){
    try{
        const auto path=choose(voice?1:0,save);
        if(path.empty())return;
        if(!save){load(path);return;}
        if(voice){
            writePreset(path);custom=path.stem().wstring();modified=false;dialog=0;
        }else{
            saveMidi(path,*music);dirtyTake=false;
        }
        msg(tr(L"Сохранено   ·   ",L"Saved   ·   ")+path.filename().wstring());
    }catch(const std::exception& e){msg(tr(L"Ошибка файла   ·   ",L"File error   ·   ")+errorText(unicode(e.what())),6);}
}
void Studio::load(const fs::path& path){
    try{
        const auto ext=extension(path);
        if(ext==L".rgp"){
            int base=0,extended=0;std::string magic;
            std::ifstream src(path);
            if(!(src>>magic>>base)||(magic!="RG1"&&magic!="RG2")||base<0||base>=int(library().size()))
                throw std::runtime_error("Invalid RGP header");
            double params[14]{};
            for(int i=0;i<14;++i){
                const auto& d=knob(i);
                if(!(src>>params[i])||!std::isfinite(params[i])||params[i]<d.lo||params[i]>d.hi)
                    throw std::runtime_error("Invalid RGP parameter");
            }
            if(!(src>>extended)||(extended!=0&&extended!=1))throw std::runtime_error("Invalid RGP range");
            grand::Voicing voicing;
            if(magic=="RG2"){
                for(float& v:voicing.values)if(!(src>>v))throw std::runtime_error("Incomplete voicing");
                if(!voicing.valid())throw std::runtime_error("Invalid voicing");
            }
            selected=base;settings=library()[selected].settings;
            settings.voicing=voicing;workshop.undoPage=-1;
            for(int i=0;i<14;++i)change(Knob+i,params[i],false);
            settings.extendedBass=extended;
            custom=path.stem().wstring();modified=false;commit();
        }else{
            if(ext!=L".mid"&&ext!=L".midi"){msg(tr(L"Поддерживаются MIDI и пресеты .rgp",L"Supported files are MIDI and .rgp presets"));return;}
            if(recording){msg(tr(L"Сначала завершите запись",L"Stop recording first"));return;}
            auto next=loadMidi(path);
            if(!mayDiscard())return;
            allOff();music=next;loopFrom=0;loopTo=1;dirtyTake=false;live.tempo=1;live.position=0;
            if(!settings.extendedBass&&std::any_of(music->roll.begin(),music->roll.end(),
                [](const auto& k){return k.pitch>=17&&k.pitch<21;})){
                settings.extendedBass=true;commit();
            }
            live.open(music);
        }
        dialog=popup=0;msg(tr(L"Открыт   ·   ",L"Opened   ·   ")+path.filename().wstring());
    }catch(const std::exception& e){msg(tr(L"Ошибка чтения   ·   ",L"Read error   ·   ")+errorText(unicode(e.what())),6);}
}
void Studio::bounce(){
    if(writer.busy||recording)return;
    const auto path=choose(2,true);
    if(path.empty())return;
    Settings s=settings;
    s.threads=renderThreads;s.partials=partials;s.sampleRate=sampleRate;s.compactBridge=false;
    s.gain=normalize?.1:.45*live.volume.load()/.68;
    exportMusic=music;jobVoice=presetName();exportSeen=0;
    writer.begin(music,s,live.tempo,tail,normalize,path,fs::exists(path));
}
void Studio::tick(){
    drainMidi();
    double t=now();
    if(!writer.busy&&!exportSeen&&writer.result!=0){
        writer.join();exportMusic.reset();exportSeen=writer.result.load();
        if(exportSeen==1)msg(tr(L"Готово   ·   ",L"Exported   ·   ")+writer.destination.filename().wstring(),6);
        else if(exportSeen==-1)msg(tr(L"Рендер отменён",L"Export cancelled"));
        else msg(tr(L"Ошибка WAV   ·   ",L"WAV error   ·   ")+errorText(writer.error),8);
    }
    if(!notice.empty()&&noticeEnd<=t){notice.clear();invalidate();}
    const bool sustain=live.cc[64]>=64;
    bool animate=live.playing||recording||displayL>.0001f||displayR>.0001f||!trails.empty();
    for(int i=17;i<=108;++i){
        int v=live.keys[i];
        if(v)glow[i]=.53f+.47f*v/127;
        else if(glow[i]>.005f)glow[i]*=sustain?.979f:.86f;
        else glow[i]=0;
        if(glow[i])animate=true;
    }
    std::erase_if(trails,[t](const auto& trail){return trail.end&&t-trail.end>2.65;});
    displayL=live.left;displayR=live.right;
    if(animate||t>=nextRefresh){invalidate();nextRefresh=t+(writer.busy?.2:.8);}
}
}
