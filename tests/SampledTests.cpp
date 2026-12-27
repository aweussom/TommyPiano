// SPDX-License-Identifier: GPL-3.0-or-later
// SampledTests.cpp - the fully sampled grand (engine/sampled_engine.cpp): pedals, dynamics, timing
#include "../../../common/tests/TestHelpers.h"

using namespace tommy_test;

#include <catch2/catch_test_macros.hpp>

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
    setParam (p, "humanize", 0.0f); // no chance in what is measured
    setParam (p, "voicing_action", -100.0f);
    setParam (p, "voicing_resonance", -100.0f);
    setParam (p, "voicing_sympathetic", -100.0f);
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

double once (PluginProcessor& p, std::vector<Event> events, double seconds, double from, double to)
{
    const double v = level (render (p, seconds, events), from, to);
    render (p, 1.5, { cc (0.0, 64, 0), { 0.0, MidiMessage::allNotesOff (1) } });
    return v;
}
} // namespace

TEST_CASE ("Sampled grand: the pedal holds, half pedal lies between", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    auto after = [&] (int pedal) { return once (p, { cc (0.0, 64, pedal), on (0.05, 60), off (0.5, 60) }, 2.0, 1.0, 1.5); };
    const double none = after (0), quarter = after (40), half = after (50), full = after (127), key = once (p, { on (0.05, 60) }, 2.0, 1.0, 1.5);
    WARN ("a second on: no pedal " << none << ", 40 " << quarter << ", 50 " << half << ", down " << full << ", key held " << key << " dB");
    CHECK (std::abs (full - key) < 0.1);
    CHECK (none < full - 30.0);
    CHECK (none < quarter - 3.0);
    CHECK (quarter < half - 1.0);
    CHECK (half < full - 1.0);
}

TEST_CASE ("Sampled grand: every step of strength is a little louder, without jumps", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    for (const int note : { 33, 60, 85, 105 })
    {
        double before = 0, least = 1e9, most = -1e9, first = 0;
        for (int v = 5; v <= 127; v += 2)
        {
            const double now = once (p, { on (0.0, note, v), off (0.5, note) }, 0.5, 0.0, 0.5);
            if (v == 5)
                first = now;
            else
            {
                least = std::min (least, now - before);
                most = std::max (most, now - before);
            }
            before = now;
        }
        WARN ("note " << note << ": " << first << " to " << before << " dB, steps " << least << " to " << most);
        CHECK (least > -0.6);
        CHECK (most < 2.5);
        CHECK (before - first > 18.0);
    }
}

TEST_CASE ("Sampled grand: every key speaks at the same moment", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    double least = 1e9, most = 0;
    for (int note = 21; note <= 108; note += 1)
        for (const int v : { 25, 70, 120 })
        {
            const auto a = render (p, 0.4, { on (0.05, note, v), off (0.3, note) });
            render (p, 1.2, { { 0.0, MidiMessage::allNotesOff (1) } });
            float peak = 0;
            for (const float x : a.left)
                peak = std::max (peak, std::abs (x));
            size_t i = 0;
            while (std::abs (a.left[i]) < 0.05f * peak)
                ++i;
            const double ms = 1000.0 * (double (i) / 48000.0 - 0.05);
            if (ms > 14.0)
                WARN ("note " << note << " at " << v << ": " << ms << " ms");
            least = std::min (least, ms);
            most = std::max (most, ms);
        }
    WARN ("the sound is there after " << least << " to " << most << " ms");
    CHECK (most < 25.0);
}

TEST_CASE ("Sampled grand: a key struck again under the pedal does not cut the sound", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    const auto a = render (p, 1.5, { cc (0.0, 64, 127), on (0.0, 48, 100), off (0.3, 48), on (0.6, 48, 100) });
    for (double t = 0.1; t < 1.4; t += 0.02)
        CHECK (level (a, t, t + 0.02) > level (a, 0.1, 0.5) - 14.0);
}

TEST_CASE ("Sampled grand: a storm of notes under the pedal stays finite and within the voices", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    std::vector<Event> storm { cc (0.0, 64, 127) };
    for (int i = 0; i < 1500; ++i) // the keys with dampers
    {
        storm.push_back (on (0.002 * i, 21 + (i * 37) % 68, 30 + (i * 13) % 97));
        storm.push_back (off (0.002 * i + 0.001, 21 + (i * 37) % 68));
    }
    const auto a = render (p, 4.0, storm);
    WARN ("1500 notes in 3 s: load " << a.load * 100.0 << " %, worst block " << a.worst * 100.0 << " %");
    CHECK (std::isfinite (a.rms));
    CHECK (a.load < 0.6);
    const auto after = render (p, 4.0, { cc (0.0, 64, 0) });
    CHECK (level (after, 3.5, 4.0) < -80.0);
}

TEST_CASE ("Sampled grand: sympathetic resonance rings with the pedal down", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    // the difference between the same notes with and without it is the resonance alone
    auto ring = [&] (std::vector<Event> events, double from, double to) {
        std::vector<Audio> both;
        for (const float amount : { -100.0f, 0.0f })
        {
            setParam (p, "voicing_sympathetic", amount);
            REQUIRE (waitForInstrument (p));
            render (p, 0.5, {});
            both.push_back (render (p, 6.0, events));
            render (p, 3.0, { cc (0.0, 64, 0), { 0.0, MidiMessage::allNotesOff (1) } });
        }
        const double direct = level (both[0], 0.0, 2.0);
        for (size_t i = 0; i < both[0].left.size(); ++i)
        {
            both[0].left[i] = both[1].left[i] - both[0].left[i];
            both[0].right[i] = both[1].right[i] - both[0].right[i];
        }
        return level (both[0], from, to) - direct;
    };
    auto chord = [] (int pedal) {
        std::vector<Event> e { cc (0.0, 64, pedal) };
        for (const int note : { 36, 48, 55, 60, 64 })
        {
            e.push_back (on (0.05, note, 90));
            e.push_back (off (1.5, note));
        }
        return e;
    };
    const double down = ring (chord (127), 0.5, 1.5), late = ring (chord (127), 4.0, 5.0), up = ring (chord (0), 0.5, 1.5), after = ring (chord (0), 4.0, 5.0);
    WARN ("against the chord: pedal down " << down << " dB, at 4 s " << late << "; pedal up " << up << " dB, at 4 s " << after);
    CHECK (down > -34.0);
    CHECK (down < -14.0);
    CHECK (up < down - 6.0);
    CHECK (after < -70.0);
}

TEST_CASE ("Sampled upright: a harder touch is louder without a step, and a held note dies away", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    setParam (p, "instrument", float (tw::instrumentIndex ("upright_full")));
    REQUIRE (waitForInstrument (p));
    render (p, 1.0, {});
    for (const int note : { 33, 60, 85 })
    {
        double last = 0, least = 100, most = -100, first = 0;
        for (int v = 20; v <= 120; v += 4)
        {
            const double now = once (p, { on (0.05, note, v) }, 0.6, 0.05, 0.55);
            if (v == 20)
                first = now;
            else
            {
                least = std::min (least, now - last);
                most = std::max (most, now - last);
            }
            last = now;
        }
        WARN ("note " << note << ": " << first << " to " << last << " dB, steps of 4: " << least << " to " << most);
        CHECK (least > -0.5);
        CHECK (most < 3.5);
    }
    // the recording's loop is written out: no drone
    const auto a = render (p, 20.0, { on (0.05, 48, 100) });
    const double start = level (a, 0.1, 0.6), later = level (a, 10.0, 10.5), end = level (a, 19.0, 19.5);
    WARN ("C3 held: " << start << ", at 10 s " << later << ", at 19 s " << end);
    CHECK (later < start - 25.0);
    CHECK (end < later - 10.0);
}

TEST_CASE ("Sampled CP80: every strength follows the one before it, and a note dies away past the end of its recording", "[sampled]")
{
    PluginProcessor p;
    ready (p);
    setParam (p, "instrument", float (tw::instrumentIndex ("cp80")));
    REQUIRE (waitForInstrument (p));
    render (p, 1.0, {});
    for (const int note : { 34, 57, 72, 95 })
    {
        double last = once (p, { on (0.05, note, 12) }, 0.6, 0.05, 0.55), least = 100, most = -100;
        for (int v = 16; v <= 124; v += 4)
        {
            const double now = once (p, { on (0.05, note, v) }, 0.6, 0.05, 0.55);
            least = std::min (least, now - last);
            most = std::max (most, now - last);
            last = now;
        }
        WARN ("note " << note << " to " << last << " dB, steps of 4: " << least << " to " << most);
        CHECK (least > -0.8);
        CHECK (most < 3.5);
    }
    const auto a = render (p, 20.0, { on (0.05, 34, 100) }); // the recordings of A#1 are 5 to 10 seconds
    double worst = -100;
    for (double s = 1.0; s < 19.0; s += 0.25)
        worst = std::max (worst, level (a, s + 0.25, s + 0.5) - level (a, s, s + 0.25));
    WARN ("A#1 held: " << level (a, 0.1, 0.6) << ", at 19 s " << level (a, 19.0, 19.5) << "; the largest rise " << worst << " dB");
    CHECK (level (a, 19.0, 19.5) < level (a, 0.1, 0.6) - 25.0);
    CHECK (worst < 3.0);
}

TEST_CASE ("Ready: off at once when another piano is asked for, on when it can sound", "[sampled][ready]")
{
    PluginProcessor p;
    start (p, 48000.0);
    auto* ready = p.getParameters().getLast();
    REQUIRE (ready->getName (32) == "Ready");
    CHECK (!ready->isAutomatable());
    REQUIRE (waitForInstrument (p));
    render (p, 0.1, {});
    p.dispatchMidi(); // what the message thread's timer does
    CHECK (ready->getValue() > 0.5f);
    setParam (p, tw::ids::instrument, float (tw::instrumentIndex ("cp80")));
    render (p, 0.01, {});
    CHECK (ready->getValue() < 0.5f);
    for (int i = 0; i < 1000 && ready->getValue() < 0.5f; ++i)
    {
        juce::Thread::sleep (10);
        p.dispatchMidi(); // no block processed meanwhile
    }
    CHECK (ready->getValue() > 0.5f);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    CHECK (!state.toString().containsIgnoreCase ("Ready"));
}
