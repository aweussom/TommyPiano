#include "studio.hpp"
#include "../pending_output.hpp"
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace studio {
const std::vector<Voice>& library(){
    static const std::vector<Voice> voices=[]{
        std::vector<Voice> bank;
        auto add=[&](const wchar_t* name,const wchar_t* group,Text description,
                     const char* parent,double hardness=0,double time=0,double mic=0,double base=0,
                     double send=0,double color=0,double touch=0,double decay=0,double spread=1){
            Settings v;
            grand::findPreset(parent)->apply(v);
            if(hardness){
                v.hardness=hardness; v.roomTime=time; v.farMix=mic; v.bodyMic=base;
                v.room=send; v.treble=color; v.touch=touch; v.decay=decay; v.unison=spread;
            }
            bank.push_back({name,group,description,v});
        };
        add(L"Concert",L"GRAND",{L"Открытый рояль  /  Большой зал",L"Open lid  /  Concert hall"},"concert");
        add(L"Chamber",L"GRAND",{L"Камерная сцена  /  Мягкая середина",L"Chamber stage  /  Warm midrange"},"chamber");
        add(L"Stage",L"GRAND",{L"Плотный бас  /  Ясная атака",L"Full bass  /  Clear attack"},"stage");
        add(L"Studio",L"GRAND",{L"Ближняя пара  /  Короткая комната",L"Close pair  /  Short room decay"},"studio");
        add(L"Velvet",L"GRAND",{L"Мягкий войлок  /  Нижний микрофон",L"Soft felt  /  Underboard mic"},"velvet");
        add(L"Gallery",L"GRAND",{L"Из зала  /  Дальняя пара",L"Audience view  /  Distant pair"},"gallery");
        add(L"Nocturne",L"INTIMATE",{L"Тихое туше  /  Тёплая дека",L"Gentle touch  /  Warm soundboard"},"velvet",.78,1.97,.16,.34,.82,.71,2.38,1.41,.84);
        add(L"Linen",L"INTIMATE",{L"Матовый тембр  /  Почти без зала",L"Muted tone  /  Minimal room sound"},"velvet",.56,.91,.01,.28,.34,.63,2.09,1.14,.72);
        add(L"Walnut",L"INTIMATE",{L"Нижний регистр  /  Долгий резонанс",L"Deep bass  /  Long resonance"},"chamber",1.01,1.57,.14,.56,.67,.83,1.96,1.54,.96);
        add(L"Upriver",L"INTIMATE",{L"Лёгкое туше  /  Близкий звук",L"Light touch  /  Close sound"},"studio",.98,1.28,.04,.14,.45,.97,1.67,1.13,.89);
        add(L"Library",L"INTIMATE",{L"Небольшой зал  /  Тёмная окраска",L"Small hall  /  Dark tone"},"chamber",.90,1.12,.33,.2,.58,.75,2.21,1.19,1.04);
        add(L"Amber",L"INTIMATE",{L"Мягкий верх  /  Раскрытая середина",L"Soft treble  /  Open midrange"},"concert",1.26,1.8,.18,.27,.68,.86,2.03,1.46,1.11);
        add(L"Brass",L"PRESENCE",{L"Жёсткий войлок  /  Чёткий акцент",L"Firm felt  /  Crisp accents"},"stage",1.95,1.28,.02,.22,.46,1.34,2.04,1.12,1.10);
        add(L"Glass",L"PRESENCE",{L"Звонкий верх  /  Долгое отражение",L"Bright treble  /  Long reflections"},"concert",1.74,2.38,.26,.02,.79,1.36,2.28,1.40,.77);
        add(L"Session",L"PRESENCE",{L"Без отражений  /  Точный ритм",L"Dry sound  /  Precise articulation"},"studio",1.42,.8,0,.12,0,1.09,1.87,1.0,.76);
        add(L"Colonnade",L"PRESENCE",{L"Каменный зал  /  Широкое поле",L"Stone hall  /  Wide stereo image"},"gallery",1.55,2.71,.56,.12,.87,1.11,2.09,1.31,1.04);
        add(L"Front Row",L"PRESENCE",{L"Первый ряд  /  Полный спектр",L"Front row  /  Full spectrum"},"concert",1.72,1.92,.34,.26,.62,1.15,1.91,1.26,.91);
        add(L"Midnight",L"PRESENCE",{L"Дальняя сцена  /  Тянущиеся аккорды",L"Distant stage  /  Lingering chords"},"gallery",.82,2.9,.8,.42,.90,.76,2.15,1.72,1.21);
        return bank;
    }();
    return voices;
}

void Track::index(){
    int last[128];
    std::fill_n(last,128,-1);
    roll.clear();
    for(const auto& e:song.events) {
        const int op=e.type&240,k=e.key;
        if(op==176&&(k==120||k==123)){
            for(int& i:last)if(i>=0){roll[i].off=e.frame;i=-1;}
        }
        if(op==128||op==144) {
            if(last[k]>=0)roll[last[k]].off=e.frame;
            last[k]=-1;
            if(op==144 && e.value>0){
                last[k]=int(roll.size());
                roll.push_back({e.frame,song.end,k,e.value});
            }
        }
    }
}

score::Song Track::atRate(int rate,double tempo) const {
    // Reparse the original tempo map at the requested rate for export.
    auto data=original.empty()?song:score::midi(original,rate);
    const double scale=(original.empty()?double(rate)/timeline:1.)/tempo;
    if(scale!=1){
        data.end=Frame(std::llround(data.end*scale));
        for(auto& e:data.events)e.frame=Frame(std::llround(e.frame*scale));
    }
    return data;
}

Music loadMidi(const fs::path& path){
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    const auto size=in.tellg();
    if(size<0 || size>64*1024*1024)throw std::runtime_error("MIDI file is missing or larger than 64 MB");
    auto t=std::make_shared<Track>();
    t->name=path.stem().wstring();
    t->original.resize(std::size_t(size));
    if(!in.seekg(0).read(reinterpret_cast<char*>(t->original.data()),size))
        throw std::runtime_error("MIDI read failed");
    t->song=score::midi(t->original,timeline);
    t->index();
    if(t->roll.empty())throw std::runtime_error("No notes in MIDI file");
    return t;
}
Music demo(){
    auto t=std::make_shared<Track>();
    t->example=true; t->song=score::demo(timeline); t->index(); return t;
}
Music performance(score::Song song){
    auto t=std::make_shared<Track>();
    t->song=std::move(song);
    t->index();
    return t;
}

std::vector<unsigned char> midiFile(const score::Song& song){
    std::vector<unsigned char> b{'M','T','h','d',0,0,0,6,0,0,0,1,3,192,'M','T','r','k',0,0,0,0};
    auto delta=[&](Frame n){
        if(n>0x0FFFFFFF)throw std::runtime_error("MIDI time gap too long");
        unsigned char part[4];int i=0;
        part[i++]=n&127;
        while((n>>=7))part[i++]=(n&127)|128;
        while(i)b.push_back(part[--i]);
    };
    Frame last=0;
    // 960 PPQ at 120 BPM. One tick is exactly 25 samples at 48 kHz.
    auto advance=[&](Frame frame){
        const auto tick=(frame+12)/25;
        delta(tick-last);last=tick;
    };
    for(const auto& e:song.events){
        const int op=e.type&240;
        if(op!=144 && op!=128 && op!=176)continue;
        advance(e.frame);
        b.push_back(e.type);b.push_back(e.key);b.push_back(e.value);
    }
    advance(song.end);
    b.insert(b.end(),{255,47,0});
    for(int i=0;i<4;++i)b[21-i]=((b.size()-22)>>(8*i))&255;
    return b;
}
void saveMidi(const fs::path& path,const Track& take){
    const auto b=take.original.empty()?midiFile(take.song):take.original;
    output::PendingOutput pending(path);
    std::ofstream out(pending.path(),std::ios::binary);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    out.write(reinterpret_cast<const char*>(b.data()),b.size());
    out.close();
    pending.publish();
}
}
