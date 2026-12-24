// SPDX-License-Identifier: GPL-3.0-or-later
// GrandTests.cpp - the modelled grand (engine/grand, engine/grand_engine.cpp): it plays, the pedal holds, and at rest it costs little
#include "../../../common/tests/TestHelpers.h"

using namespace tommy_test;

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>

namespace
{
using juce::MidiMessage;
Event on (double at, int note, int velocity = 80) { return { at, MidiMessage::noteOn (1, note, juce::uint8 (velocity)) }; }
Event off (double at, int note) { return { at, MidiMessage::noteOff (1, note) }; }
Event cc (double at, int number, int value) { return { at, MidiMessage::controllerEvent (1, number, value) }; }

void ready (PluginProcessor& p)
{
    start (p, 48000.0);
    REQUIRE (waitForInstrument (p));
    setParam (p, "humanize", 0.0f);
    setParam (p, "instrument", float (tw::instrumentIndex ("concert")));
    REQUIRE (waitForInstrument (p));
    render (p, 0.5, {});
}

double level (const Audio& a, double from, double to)
{
    double sum = 0;
    const auto i0 = size_t (from * 48000), i1 = std::min (a.left.size(), size_t (to * 48000));
    for (size_t i = i0; i < i1; ++i)
        sum += double (a.left[i]) * a.left[i] + double (a.right[i]) * a.right[i];
    return 10.0 * std::log10 (sum / double (2 * (i1 - i0)) + 1e-15);
}

// how long `seconds` of sound take to compute, as a share of the time they last
double cost (PluginProcessor& p, double seconds, const std::vector<Event>& events = {})
{
    const auto t0 = std::chrono::steady_clock::now();
    render (p, seconds, events);
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / seconds;
}
} // namespace

TEST_CASE ("Modelled grand: a harder strike is louder, the pedal holds, and a let-go key falls silent", "[grand]")
{
    PluginProcessor p;
    ready (p);
    const auto soft = render (p, 3.0, { on (0.0, 60, 40), off (1.0, 60) });
    render (p, 2.0, {});
    const auto hard = render (p, 3.0, { on (0.0, 60, 110), off (1.0, 60) });
    render (p, 2.0, {});
    INFO ("soft " << level (soft, 0.05, 0.5) << " dB, hard " << level (hard, 0.05, 0.5) << " dB, after the key " << level (hard, 2.0, 3.0) << " dB");
    CHECK (level (soft, 0.05, 0.5) > -60);
    CHECK (level (hard, 0.05, 0.5) > level (soft, 0.05, 0.5) + 6);
    CHECK (level (hard, 2.0, 3.0) < level (hard, 0.05, 0.5) - 30); // the damper

    const auto held = render (p, 3.0, { cc (0.0, 64, 127), on (0.1, 60, 110), off (1.0, 60) });
    INFO ("with the pedal down, after the key: " << level (held, 2.0, 3.0) << " dB");
    CHECK (level (held, 2.0, 3.0) > level (hard, 2.0, 3.0) + 20);
    render (p, 3.0, { cc (0.0, 64, 0) });
}

// the keys that have come to rest sleep (engine/grand/README.md): before, the whole instrument ran on for 10 to 16 s after the
// last key, and for ever with the pedal down. Times depend on the machine: run by hand, `Tests.exe "[.grandcpu]"`
TEST_CASE ("Modelled grand: at rest it costs little", "[.grandcpu]")
{
    PluginProcessor p;
    ready (p);
    const double playing = cost (p, 6.0, { on (0.0, 48, 100), on (0.0, 55, 100), on (0.0, 64, 100), on (2.0, 60, 100), on (4.0, 67, 100),
                                           off (5.5, 48), off (5.5, 55), off (5.5, 64), off (5.5, 60), off (5.5, 67) });
    render (p, 4.0, {});
    const double after = cost (p, 8.0);
    render (p, 6.0, { cc (0.0, 64, 127), on (0.1, 60, 100), off (1.0, 60) });
    render (p, 20.0, {});
    const double pedal = cost (p, 8.0);
    WARN ("share of real time: playing " << playing << ", 4 to 12 s after the last key " << after << ", pedal held 26 s after a note " << pedal);
    CHECK (after < 0.5 * playing);
    render (p, 1.0, { cc (0.0, 64, 0) });
}
