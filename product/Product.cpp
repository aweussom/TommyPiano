// SPDX-License-Identifier: GPL-3.0-or-later
// Product.cpp - TommyGrand: the acoustic pianos. A fully sampled grand and upright, three pianos with a sampled attack, and a physical model.
#include <Parameters.h>

#include <hybrid_engine.h>

namespace tw::engines
{
std::unique_ptr<SoundEngine> createSampledEngine (const Setup& setup, std::string* error);
std::unique_ptr<SoundEngine> createGrandEngine (const Setup& setup, std::string* error);
} // namespace tw::engines

namespace tw
{
namespace ids
{
    inline constexpr const char* hardness = "voicing_hardness";
    inline constexpr const char* hammerMass = "voicing_hammer_mass";
    inline constexpr const char* strikePoint = "voicing_strike_point";
    inline constexpr const char* decay = "voicing_decay";
    inline constexpr const char* unison = "voicing_unison";
    inline constexpr const char* stretch = "voicing_stretch";
    inline constexpr const char* soundboard = "voicing_soundboard";
    inline constexpr const char* action = "voicing_action";
    inline constexpr const char* damper = "voicing_damper";
    inline constexpr const char* resonance = "voicing_resonance";
    inline constexpr const char* sympathetic = "voicing_sympathetic";
    inline constexpr const char* micDistance = "mic_distance";
    inline constexpr const char* micUnder = "mic_under";
    inline constexpr const char* micRoom = "mic_room";
    inline constexpr const char* micTreble = "mic_treble";
} // namespace ids

namespace
{
enum Family { Full, Sampled, Modelled, Upright };

std::unique_ptr<engines::SoundEngine> create (int family, const engines::Setup& setup, std::string* error)
{
    if (family == Full || family == Upright)
        return engines::createSampledEngine (setup, error);
    return family == Modelled ? engines::createGrandEngine (setup, error) : engines::createHybridEngine (setup, error);
}

// The place in the list is the MIDI program and the number in the host's voice table: new ones go at the end.
// The first of each piano is dry: the host's mixer has the room.
std::vector<FactoryPreset> presets()
{
    return {
        { "Salamander Grand", "salamander_full", {} }, // 0: what a new instance plays
        { "Salamander Room", "salamander_full", { { ids::reverbOn, 1 }, { ids::reverbMix, 14 }, { ids::reverbSize, 35 },
                                                    { ids::reverbDecay, 1.2f }, { ids::reverbDamping, 55 }, { ids::reverbPredelay, 8 } } },
        { "Salamander Hall", "salamander_full", { { ids::reverbOn, 1 }, { ids::reverbMix, 30 }, { ids::reverbSize, 80 },
                                                    { ids::reverbDecay, 3.0f }, { ids::reverbDamping, 42 }, { ids::reverbPredelay, 28 } } },
        { "Salamander Soft", "salamander_full", { { ids::hardness, -60 } } },
        { "Salamander Bright", "salamander_full", { { ids::hardness, 70 }, { ids::sympathetic, -40 } } },
        { "Upright Piano", "upright_full", {} }, // 5
        { "Upright Room", "upright_full", { { ids::reverbOn, 1 }, { ids::reverbMix, 15 }, { ids::reverbSize, 35 },
                                         { ids::reverbDecay, 1.2f }, { ids::reverbDamping, 55 }, { ids::reverbPredelay, 8 } } },
        { "Upright Honky-Tonk", "upright", { { ids::unison, 150 }, { ids::hardness, 80 }, { ids::tune, -12 } } },
        { "Upright Felt", "upright", { { ids::hardness, -150 }, { ids::decay, -30 }, { ids::velocityCurve, 30 } } },
        { "Splendid Grand", "splendid_hybrid", {} },
        { "Splendid Grand Hall", "splendid_hybrid", { { ids::reverbOn, 1 }, { ids::reverbMix, 24 }, { ids::reverbSize, 60 },
                                                   { ids::reverbDecay, 2.2f }, { ids::reverbDamping, 45 }, { ids::reverbPredelay, 20 } } },
        { "Salamander Light", "salamander", { { ids::reverbOn, 1 }, { ids::reverbMix, 28 }, { ids::reverbSize, 65 },
                                                { ids::reverbDecay, 2.4f }, { ids::reverbDamping, 45 }, { ids::reverbPredelay, 22 } } },
        { "Splendid Grand Intimate", "splendid_hybrid", { { ids::hardness, -100 }, { ids::velocityCurve, 30 }, { ids::humanize, 60 },
                                                           { ids::reverbOn, 1 }, { ids::reverbMix, 14 }, { ids::reverbSize, 30 },
                                                           { ids::reverbDecay, 1.0f }, { ids::reverbDamping, 60 },
                                                           { ids::reverbPredelay, 10 } } },
        { "Salamander Light Hall", "salamander", { { ids::stretch, 2 }, { ids::reverbOn, 1 }, { ids::reverbMix, 34 },
                                                      { ids::reverbSize, 88 }, { ids::reverbDecay, 3.6f },
                                                      { ids::reverbDamping, 40 }, { ids::reverbPredelay, 35 },
                                                      { ids::volume, -2 } } },
        { "Salamander Light A=432", "salamander", { { ids::tune, -31.8f }, { ids::reverbOn, 1 }, { ids::reverbMix, 24 },
                                               { ids::reverbSize, 60 }, { ids::reverbDecay, 2.2f }, { ids::reverbPredelay, 20 } } },
        { "Concert Grand", "concert", {} },
        { "Studio Grand", "studio", {} },
        { "Velvet Grand", "velvet", {} },
        { "Chamber Grand", "chamber", {} },
        { "Stage Grand", "stage", {} },
        { "Gallery Grand", "gallery", {} },
        { "Nocturne Grand", "nocturne", {} },
        { "Walnut Grand", "walnut", {} },
        { "Session Grand", "session", {} },
        { "Brass Grand", "brass", {} },
    };
}

Control knob (const char* id, const char* name, const char* label, const char* help, float lo, float hi, const char* unit, int decimals = 0)
{
    return { id, name, label, help, ControlKind::Number, lo, hi, 0.0f, unit, decimals };
}

std::vector<Module> modules()
{
    auto list = mk8Modules();
    for (auto& m : list) // nine modules: short names
        if (juce::String (m.title) == "Equalizer")
            m.title = "EQ";
        else if (juce::String (m.title) == "Compressor")
            m.title = "Comp";
    list.insert (list.end() - 1, { "Mics", ids::micDistance, "Distance", "", nullptr, false,
        { { ids::micDistance, "Distance" }, { ids::micUnder, "Underboard" }, { ids::micRoom, "Room" }, { ids::micTreble, "Treble" } } });
    return list;
}
} // namespace

const Product& product()
{
    static const Product p {
        "TommyGrand", "TOMMYGRAND", "ACOUSTIC PIANOS", "Felt, steel and spruce.",
        "Acoustic pianos for playing along: a grand and an upright sampled in full, three light pianos with a sampled attack, and a grand computed from its geometry.",
        { "Modelled grand: Resonant Grand by Nefoxya (MIT). Sampled pianos: the hybrid engine of ToneWerk by Michi71 (GPL-3.0-or-later).",
            "Recordings: Splendid Grand Piano (AKAI, public domain); Salamander Grand Piano V3 by Alexander Holm (CC BY 3.0).",
            "Upright Piano KW by Gonzalo and Roberto for FreePats (CC0)." },
        { { "Resonant Grand", "https://github.com/cyrcule/ResonantGand" }, { "FreePats", "https://freepats.zenvoid.org" } },

        "VOICING", "The character beneath the keys", "Reset to as made",
        "EFFECT CHAIN", "Microphones and reverb are independent of FX bypass",
        true, true,

        {
            { "SAMPLED GRAND", "SAMPLED GRAND", "Yamaha C5. Sixteen strengths, recorded to the last of the ring.", "FULLY SAMPLED", "Sampled",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::sympathetic, ids::resonance, ids::stretch } }, { "MECHANICS", { ids::action, ids::damper } } } },
            { "LIGHT PIANOS", "LIGHT PIANO", "A sampled attack that crossfades into computed modes.", "SAMPLED + MODES", "Hybrid: sampled attack, computed modes",
                { { "ATTACK", { ids::hardness } }, { "DECAY", { ids::decay } }, { "TUNING", { ids::unison, ids::stretch } } },
                {},
                { { ids::hardness, "Hardness: the timbre of a harder or softer strike (32 velocity steps per 100 %)." } } },
            { "MODELLED GRANDS", "MODELLED GRAND", "Hammers, strings, soundboard and air. No samples.", "PHYSICAL MODEL", "Physical model \xc2\xb7 heavy on the CPU",
                { { "HAMMER", { ids::hardness, ids::hammerMass, ids::strikePoint } }, { "STRINGS", { ids::decay, ids::unison } },
                    { "BODY", { ids::soundboard, ids::action, ids::damper } } } },
            { "UPRIGHT", "UPRIGHT", "Kawai. Two strengths, blended by the touch.", "FULLY SAMPLED", "Sampled",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::sympathetic, ids::stretch } }, { "MECHANICS", { ids::damper } } } },
        },

        // The trims bring every piano to one level (tests "[.levels]"); the last number is ToneWerk's for the MK8 chain's input
        {
            { Full, "salamander_full", "Salamander Grand", -6.5f, -4.0f },
            { Upright, "upright_full", "Upright Piano", 1.1f, -4.0f },
            { Sampled, "splendid_hybrid", "Splendid Grand", -3.0f, -3.7f },
            { Sampled, "salamander", "Salamander Light", 1.0f, -8.2f },
            { Sampled, "upright", "Upright Light", -4.0f, -4.2f },
            { Modelled, "concert", "Concert Grand", 9.5f, -4.0f },
            { Modelled, "studio", "Studio Grand", 11.0f, -4.0f },
            { Modelled, "velvet", "Velvet Grand", 8.5f, -4.0f },
            { Modelled, "chamber", "Chamber Grand", 12.0f, -4.0f },
            { Modelled, "stage", "Stage Grand", 9.0f, -4.0f },
            { Modelled, "gallery", "Gallery Grand", 11.0f, -4.0f },
            { Modelled, "nocturne", "Nocturne Grand", 9.5f, -4.0f },
            { Modelled, "walnut", "Walnut Grand", 7.5f, -4.0f },
            { Modelled, "session", "Session Grand", 8.0f, -4.0f },
            { Modelled, "brass", "Brass Grand", 11.0f, -4.0f },
        },
        {
            knob (ids::hardness, "Hardness", "Hardness", "Hardness of the hammer felt: harder is brighter, softer is rounder.", -200, 200, "%"),
            knob (ids::hammerMass, "Hammer Mass", "Mass", "Weight of the hammers: heavier strikes longer and darker.", -30, 30, "%"),
            knob (ids::strikePoint, "Strike Point", "Strike Point", "Where the hammer meets the string: changes which overtones it excites.", -20, 20, "%"),
            knob (ids::decay, "Decay", "Decay", "How long the strings ring: +100 % doubles it.", -90, 200, "%"),
            knob (ids::unison, "Unison", "Unison", "Spread of the strings of one note: more beating and shimmer.", -100, 200, "%"),
            knob (ids::stretch, "Stretch", "Stretch", "Stretch tuning about C4, in cents per octave.", -20, 20, "ct/oct", 1),
            knob (ids::soundboard, "Soundboard", "Soundboard", "How easily the bridge moves the soundboard: more is louder and shorter.", -50, 50, "%"),
            knob (ids::action, "Action Noise", "Action", "Noise of keys, dampers and pedal.", -100, 100, "%"),
            knob (ids::damper, "Damper", "Damper", "How slowly the dampers settle on the strings after the key is released.", -100, 100, "%"),
            knob (ids::micDistance, "Mic Distance", "Distance", "From the close pair of microphones towards the distant one (modelled grands).", -100, 100, "%"),
            knob (ids::micUnder, "Mic Underboard", "Underboard", "The microphone under the soundboard: warmer (modelled grands).", -100, 100, "%"),
            knob (ids::micRoom, "Mic Room", "Room", "The reflections of the room the piano stands in (modelled grands).", -100, 100, "%"),
            knob (ids::micTreble, "Mic Treble", "Treble", "The microphones' treble (modelled grands).", -100, 100, "%"),
            knob (ids::sympathetic, "Sympathetic", "Sympathetic", "Sympathetic resonance: how much the undamped strings ring along, most with the pedal down.", -100, 200, "%"),
            knob (ids::resonance, "Resonance", "Key-off Ring", "What the other strings ring on with when a key is let go.", -100, 100, "%"),
        },
        modules(), strikeCells(), presets(), {}, create,
    };
    return p;
}
} // namespace tw
