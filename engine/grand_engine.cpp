// SPDX-License-Identifier: GPL-3.0-or-later
// grand_engine.cpp - Resonant Grand behind the shell's SoundEngine
//
// A preset is the instrument's own voicing and microphones; the product's controls act on top of it, all at 0 the preset as made.
#include <sound_engine.h>

#include "grand/piano.hpp"
#include "grand/presets.hpp"

#include <algorithm>
#include <cmath>
#include <thread>

namespace tw::engines
{
namespace
{
    // hardness, touch, coupling, decay, unison, mechanics, far, under, room, time, treble, damper: the voices Resonant Grand's
    // own plug-in adds to the six of grand/presets.hpp (app/studio/music.cpp there)
    constexpr grand::Preset kMore[] {
        { "nocturne", "", .78, 2.38, .99, 1.41, .84, .82, .16, .34, .82, 1.97, .71, .046 },
        { "walnut", "", 1.01, 1.96, .96, 1.54, .96, .90, .14, .56, .67, 1.57, .83, .055 },
        { "session", "", 1.42, 1.87, 1.02, 1.0, .76, .94, 0., .12, 0., .8, 1.09, .084 },
        { "brass", "", 1.95, 2.04, 1.03, 1.12, 1.10, 1.05, .02, .22, .46, 1.28, 1.34, .105 },
    };

    const grand::Preset* find (const std::string& id)
    {
        for (const auto& p : kMore)
            if (p.name == id)
                return &p;
        return grand::findPreset (id);
    }

    grand::Settings settingsOf (const Setup& setup, const grand::Preset& preset)
    {
        grand::Settings s;
        preset.apply (s);
        auto twice = [&setup] (const char* id) { return std::pow (2.0, double (setup.value (id)) / 100.0); };
        auto percent = [&setup] (const char* id) { return 1.0 + double (setup.value (id)) / 100.0; };
        s.hardness = std::clamp (s.hardness * std::pow (2.0, double (setup.value ("voicing_hardness")) / 200.0), 0.5, 2.0);
        s.decay = std::clamp (s.decay * twice ("voicing_decay"), 0.5, 2.0);
        s.unison = std::clamp (s.unison * percent ("voicing_unison"), 0.0, 2.0);
        s.coupling = std::clamp (s.coupling * percent ("voicing_soundboard"), 0.0, 1.5);
        s.mechanics = std::clamp (s.mechanics * percent ("voicing_action"), 0.0, 2.0);
        s.damperTime = std::clamp (s.damperTime * twice ("voicing_damper"), 0.0, 0.2);
        s.voicing.values[grand::Mass] = std::clamp (100.0f + setup.value ("voicing_hammer_mass"), 70.0f, 130.0f);
        s.voicing.values[grand::Strike] = std::clamp (100.0f + setup.value ("voicing_strike_point"), 80.0f, 120.0f);
        s.farMix = std::clamp (s.farMix + 0.01 * setup.value ("mic_distance"), 0.0, 1.0);
        s.bodyMic = std::clamp (s.bodyMic + 0.01 * setup.value ("mic_under"), -1.0, 1.0);
        s.room = std::clamp (s.room * percent ("mic_room"), 0.0, 1.0);
        s.treble = std::clamp (s.treble * twice ("mic_treble"), 0.35, 1.5);
        // what Resonant Grand plays live ("Live"). On one thread it does not keep up (TODONT.md); four is upstream's own number
        s.partials = 24;
        s.compactBridge = true;
        s.threads = std::clamp (int (std::thread::hardware_concurrency()) / 2, 1, 4);
        s.gain = 0.45; // the level is set after the engine: its output saturates
        return s;
    }

    class GrandEngine final : public SoundEngine
    {
    public:
        GrandEngine (grand::Settings s, double trimDb) : settings_ (s), gain_ (float (std::pow (10.0, trimDb / 20.0))) {}

        // the model runs at the two common rates; the shell's resampler brings 48 kHz to any other
        double rateFor (double hostRate) const override { return std::abs (hostRate - 44100.0) < 0.5 ? 44100.0 : 48000.0; }
        void prepare (double rate) override
        {
            settings_.sampleRate = int (std::lround (rate));
            piano_ = std::make_unique<grand::Piano> (settings_);
        }
        void noteOn (int, int note, int velocity) override { piano_->noteOn (note, velocity); }
        void noteOff (int, int note) override { piano_->noteOff (note); }
        void controller (int cc, int value) override
        {
            if (cc == 64 || cc == 66 || cc == 67)
                piano_->control (cc, value);
        }
        void allNotesOff() override { piano_->control (123, 0); }
        void process (float* left, float* right, int frames) override 
        {
            piano_->render (left, right, size_t (frames));
            for (int i = 0; i < frames; ++i)
            {
                left[i] *= gain_;
                right[i] *= gain_;
            }
        }
        int activeKeys() const override { return piano_->activeKeys(); } // the whole scale: every string is coupled to the board
        int lowestKey() const override { return 21; }
        int highestKey() const override { return 108; }

    private:
        grand::Settings settings_;
        float gain_;
        std::unique_ptr<grand::Piano> piano_;
    };
} // namespace

std::unique_ptr<SoundEngine> createGrandEngine (const Setup& setup, std::string* error)
{
    const auto* preset = find (setup.preset);
    if (preset == nullptr)
    {
        if (error != nullptr)
            *error = "no such piano: " + setup.preset;
        return nullptr;
    }
    return std::make_unique<GrandEngine> (settingsOf (setup, *preset), setup.trimDb);
}
} // namespace tw::engines
