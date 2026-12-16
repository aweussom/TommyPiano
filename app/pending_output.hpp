#pragma once
#include <chrono>
#include <filesystem>
#include <stdexcept>

namespace output {
namespace fs=std::filesystem;

// Reserve a private name on the destination filesystem. Only a successful
// close followed by publish() may replace the user's previous file.
class PendingOutput {
    fs::path destination,directory;
public:
    explicit PendingOutput(const fs::path& target):destination(target){
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(int i=0;i<32;++i){
            directory=target.parent_path()/(".rg-"+std::to_string(stamp)+"-"+std::to_string(i));
            if(fs::create_directory(directory))return;
        }
        throw std::runtime_error("Cannot reserve a temporary output directory");
    }
    PendingOutput(const PendingOutput&)=delete;
    PendingOutput& operator=(const PendingOutput&)=delete;
    fs::path path()const{return directory/"output.part";}
    fs::path scratch()const{return directory/"samples.pcm";}
    void publish(){fs::rename(path(),destination);}
    ~PendingOutput(){
        std::error_code ec;
        fs::remove(scratch(),ec);
        fs::remove(path(),ec);
        fs::remove(directory,ec);
    }
};
}
