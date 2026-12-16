#include "studio.hpp"
#include <iostream>

int main(){
    studio::Export writer;
    auto music=studio::performance(score::note(studio::timeline,60,90,.1));
    writer.begin(music,grand::Settings{},1,0,true,"take.wav",false);
    writer.join();
    if(writer.result!=1){
        std::wcerr<<writer.error<<L'\n';
        return 1;
    }
    return 0;
}
