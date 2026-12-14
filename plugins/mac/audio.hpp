#pragma once
#include "apple.hpp"
namespace rg {
struct Format {
    double rate;
    uint32_t type=0x6c70636d,flags=41,bytesPerPacket=4,framesPerPacket=1,
             bytesPerFrame=4,channels=2,bits=32,reserved=0;
};
static_assert(sizeof(Format)==40);
}
