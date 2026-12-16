#include "studio.hpp"
#include <iostream>

int main() try {
    studio::Track take;
    take.song=score::note(48000,60,80,.1);
    studio::saveMidi("take.mid",take);
    return 0;
} catch(const std::exception& e){
    std::cerr<<e.what()<<'\n';
    return 1;
}
