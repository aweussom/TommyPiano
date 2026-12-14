#pragma once
#include "piano.hpp"
#include <string_view>

namespace grand {

// Named instrument and recording setups. No preset changes MIDI events,
// tuning, sample rate, render resolution, gain or CPU scheduling.
struct Preset {
    std::string_view name, description;
    double hardness, touch, coupling, decay, unison, mechanics;
    double farMix, bodyMic, room, roomTime, treble, damperTime;

    constexpr void apply(Settings& s) const noexcept {
        s.hardness=hardness; s.touch=touch; s.coupling=coupling;
        s.decay=decay; s.unison=unison; s.mechanics=mechanics;
        s.farMics=false; s.farMix=farMix; s.bodyMic=bodyMic;
        s.room=room; s.roomTime=roomTime; s.treble=treble; s.damperTime=damperTime;
    }
};

inline constexpr Preset presets[] = {
    //                                    felt  touch   bridge decay spread action   far   lower room   RT60  HF    pad (s)
    {"concert", "Open concert grand",      1.91, 2.18,    .99, 1.30, 1.02, 1.08,    .16,  .10,  .76,  1.93, 1.24, .056},
    {"velvet",  "Soft felt, lower spot",    .57, 2.39,    .99, 1.23,  .94,  .82,    .08,  .48,  .73,  1.60,  .51, .046},
    {"chamber", "Lyrical chamber piano",  1.17, 1.98,    .96, 1.36, 1.00,  .90,    .27,  .17,  .75,  1.84, 1.04, .055},
    {"studio",  "Close, short reflections",1.33, 2.03,   1.02, 1.20,  .88,  .94,     0.,  .22,  .52,  1.27, 1.06, .084},
    {"stage",   "Full bass, clear attacks",1.55, 2.09,   1.03, 1.31,  .98, 1.05,    .10,  .37,  .71,  1.86, 1.13, .105},
    {"gallery", "Audience perspective",    1.30, 2.04,    .98, 1.25, 1.00,  .85,    .72,  .14,  .55,  1.86, 1.09, .046},
};

constexpr const Preset* findPreset(std::string_view name) noexcept {
    for (const auto& preset:presets) if (preset.name==name) return &preset;
    return nullptr;
}

} // namespace grand
