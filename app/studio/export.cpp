#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif
#include "studio.hpp"
#include <fstream>
#include <cmath>

namespace studio {
namespace {
struct PendingFile {
    fs::path name;
    bool published=false;
    ~PendingFile(){if(!published){std::error_code ec;fs::remove(name,ec);}}
};
void writeTag(std::ostream& out,std::uint32_t x,int count){
    while(count--){out.put(char(x&255));x>>=8;}
}
}
void Export::begin(Music music,Settings s,double speed,double tail,bool normalize,
                   const fs::path& path,bool allowOverwrite){
    if(busy||!music)return;
    join();
    progress=0;elapsed=0;result=0;cancel=false;paused=false;destination=path;error.clear();
    busy=true;
    try{worker=std::thread([=,this]{
        try{
            auto start=Clock::now();
            auto interrupted=[&]{
                if(paused){
                    const auto t=Clock::now();
                    while(paused&&!cancel)std::this_thread::sleep_for(std::chrono::milliseconds(25));
                    start+=Clock::now()-t;
                }
                return cancel.load();
            };
            auto song=music->atRate(s.sampleRate,speed);
            const Frame length=song.end+Frame(std::llround(tail*s.sampleRate));
            if(length>(0xffffffffu-36)/6)throw std::runtime_error("WAV > 4 GB");
#ifdef _WIN32
            const auto stamp=std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
            auto temp=path;temp+=L"."+stamp+L".part";
#else
            const auto stamp=std::to_string(getpid())+"-"+std::to_string(start.time_since_epoch().count());
            auto temp=path;temp+="."+stamp+".part";
#endif
            if(fs::exists(temp))throw std::runtime_error("Temporary path in use");
            PendingFile pending{temp};
            grand::Piano piano(s);
            std::ofstream out(temp,std::ios::binary);
            out.exceptions(std::ios::failbit|std::ios::badbit);
            out<<"RIFF";writeTag(out,36+length*6,4);out<<"WAVEfmt ";writeTag(out,16,4);
            writeTag(out,1,2);writeTag(out,2,2);writeTag(out,s.sampleRate,4);
            writeTag(out,6*s.sampleRate,4);writeTag(out,6,2);writeTag(out,24,2);
            out<<"data";writeTag(out,length*6,4);
            // Keep the full signal in floating point until the gain is known.
            // A second pass over a local sidecar avoids a multi-GB allocation.
#ifdef _WIN32
            wchar_t exe[32768]{};
            GetModuleFileNameW(nullptr,exe,32768);
            auto scratchDir=fs::path(exe).parent_path()/L".tmp"/L"studio";
            if(normalize)fs::create_directories(scratchDir);
            auto floatPath=scratchDir/(L"rg-"+stamp+L".pcm");
#else
            // A signed application bundle can be read-only. Keep scratch data beside the chosen WAV.
            auto floatPath=path.parent_path()/(".rg-"+stamp+".pcm");
#endif
            if(fs::exists(floatPath))throw std::runtime_error("Temporary path in use");
            PendingFile scratch{floatPath};
            std::fstream samples;
            if(normalize){
                samples.exceptions(std::ios::failbit|std::ios::badbit);
                samples.open(floatPath,std::ios::binary|std::ios::in|std::ios::out|std::ios::trunc);
            }
            constexpr int block=512;
            float l[block],r[block],lr[block*2],peak=0;
            auto emit=[&](int n,double gain){
                char bytes[block*6],*target=bytes;
                for(int j=0;j<2*n;++j){
                    auto word=std::uint32_t(std::lround(8388607.*std::clamp(lr[j]*gain,-1.,1.)));
                    for(int i=0;i<3;++i){*target++=char(word&255);word>>=8;}
                }
                out.write(bytes,n*6);
            };
            bool released=false;
            std::size_t next=0;
            for(Frame pos=0;pos<length;){
                if(interrupted())break;
                while(next<song.events.size()&&song.events[next].frame<=pos)
                    song.events[next++].apply(piano);
                if(!released && pos>=song.end){
                    piano.control(123,0);piano.control(121,0);released=true;
                }
                auto stop=released?length:song.end;
                if(next<song.events.size())stop=std::min(stop,song.events[next].frame);
                int n=int(std::min<Frame>(block,stop-pos));
                piano.render(l,r,n);
                for(int j=0;j<n;++j){
                    lr[2*j]=l[j];lr[2*j+1]=r[j];
                    if(!std::isfinite(l[j])||!std::isfinite(r[j]))throw std::runtime_error("Invalid sample");
                    peak=std::max({peak,std::abs(l[j]),std::abs(r[j])});
                }
                if(normalize)samples.write(reinterpret_cast<char*>(lr),2*n*sizeof(float));
                else emit(n,1);
                pos+=n;
                progress=double(pos)/length*(normalize?.99:1.);
                elapsed=std::chrono::duration<double>(Clock::now()-start).count();
            }
            if(normalize&&!cancel){
                samples.seekg(0);
                const double gain=peak>0?std::pow(10.,-1.5/20)/peak:1;
                for(Frame pos=0;pos<length && !interrupted();pos+=block){
                    int n=int(std::min<Frame>(block,length-pos));
                    samples.read(reinterpret_cast<char*>(lr),2*n*sizeof(float));
                    emit(n,gain);
                }
                samples.close();
            }
            out.close();
            if(cancel)result=-1;
            else{
#ifdef _WIN32
                if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|
                            (allowOverwrite?MOVEFILE_REPLACE_EXISTING:0)))
                    throw std::runtime_error("Cannot publish WAV");
#else
                if(!allowOverwrite&&fs::exists(path))throw std::runtime_error("File exists");
                fs::rename(temp,path);
#endif
                pending.published=true;progress=1;result=1;
            }
        }catch(const std::exception& e){
            const std::string what=e.what();
            error=std::wstring(what.begin(),what.end());result=-2;
        }
        busy=false;
    });}catch(...){busy=false;throw;}
}
}
