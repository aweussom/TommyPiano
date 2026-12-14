#pragma once
#include "grand/piano.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace score {
using Frame = std::uint64_t;
struct Event {
    Frame frame{};
    int type{}, key{}, value{};
    void apply(grand::Piano& piano) const noexcept;
};

struct Song {
    std::vector<Event> events;
    Frame end{};
};
Song midi(std::span<const unsigned char> data, int sampleRate);
Song demo(int sampleRate);
Song resonance(int sampleRate);
Song note(int sampleRate, int key, int velocity, double seconds);
} // namespace score
