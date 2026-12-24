// SPDX-License-Identifier: GPL-3.0-or-later
// Product.cpp - TommyPiano: the acoustic pianos. A fully sampled grand, upright and electric grand, a light upright whose strings are
// computed, and ten grands computed whole (Resonant Grand's physical model).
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
    inline constexpr const char* decay = "voicing_decay";
    inline constexpr const char* unison = "voicing_unison";
    inline constexpr const char* stretch = "voicing_stretch";
    inline constexpr const char* action = "voicing_action";
    inline constexpr const char* damper = "voicing_damper";
    inline constexpr const char* resonance = "voicing_resonance";
    inline constexpr const char* sympathetic = "voicing_sympathetic";
} // namespace ids

namespace
{
enum Family { Full, Upright, Light, Electric, Modelled = 5 }; // the index into the families below (4 is Upright Dark's heading)

std::unique_ptr<engines::SoundEngine> create (int family, const engines::Setup& setup, std::string* error)
{
    if (family == Modelled)
        return engines::createGrandEngine (setup, error);
    return family == Light ? engines::createHybridEngine (setup, error) : engines::createSampledEngine (setup, error);
}

// The place in the list is the MIDI program and the number in the JJazzLab fork's voice table: new ones go at the end.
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
        { "CP80", "cp80", { { ids::sympathetic, -50 } } }, // 9
        { "CP80 Chorus", "cp80", { { ids::sympathetic, -50 }, { ids::fxOn, 1 }, { ids::panOn, 0 }, { ids::delayOn, 0 }, { ids::fxDrive, 0 }, { ids::compOn, 1 },
                                     { ids::compAmount, 30 }, { ids::chorusOn, 1 }, { ids::chorusRate, 0.6f }, { ids::chorusDepth, 1.6f } } },
        { "CP80 Bright", "cp80", { { ids::sympathetic, -50 }, { ids::hardness, 80 }, { ids::fxOn, 1 }, { ids::panOn, 0 }, { ids::delayOn, 0 }, { ids::fxDrive, 10 },
                                     { ids::compOn, 1 }, { ids::compAmount, 50 }, { ids::fxTreble, 4 }, { ids::fxBass, -2 } } },
        { "Upright Dark", "upright_dark", {} }, // 12: VSCO's other upright, darker
        { "Upright Dark Room", "upright_dark", { { ids::reverbOn, 1 }, { ids::reverbMix, 15 }, { ids::reverbSize, 35 },
                                                   { ids::reverbDecay, 1.2f }, { ids::reverbDamping, 55 }, { ids::reverbPredelay, 8 } } },
        // 14 to 23: the modelled grands (Resonant Grand's own ten voices), back on 2026-12-24 with the CPU changes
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

} // namespace

const Product& product()
{
    static const Product p {
        "TommyGrand", "TOMMYPIANO", // the first: its name until 2026-12-18, saved in projects and presets
        "ACOUSTIC PIANOS", "Felt, steel and spruce.",
        "Acoustic pianos for playing along: a grand, an upright and an electric grand, sampled in full, and ten grands computed from their geometry.",
        { "Grand: Salamander Grand Piano V3 by Alexander Holm (CC BY 3.0), a Yamaha C5. Modelled grands: Resonant Grand by Nefoxya (MIT).",
            "Upright and Upright Dark: Upright Piano Nr. 1 and Upright Piano from VSCO 2 Community Edition by Versilian Studios (CC0). CP80: Greg Sullivan (CC BY 3.0).", "Upright Light: Upright Piano KW by Gonzalo and Roberto for FreePats (CC0), in the hybrid engine of ToneWerk by Michi71 (GPL-3.0-or-later)." },
        { { "Salamander", "https://github.com/sfzinstruments/SalamanderGrandPiano" }, { "Resonant Grand", "https://github.com/cyrcule/ResonantGand" }, { "VSCO 2 CE", "https://github.com/sgossner/VSCO-2-CE" }, { "FreePats", "https://freepats.zenvoid.org" } },

        "VOICING", "The character beneath the keys", "Reset to as made",
        "EFFECT CHAIN", "Reverb is independent of FX bypass",
        true, true,

        {
            { "SAMPLED GRAND", "SAMPLED GRAND", "Yamaha C5. Sixteen strengths, recorded to the last of the ring.", "FULLY SAMPLED", "Sampled",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::sympathetic, ids::resonance, ids::stretch } }, { "MECHANICS", { ids::action, ids::damper } } } },
            { "UPRIGHT", "UPRIGHT", "VSCO's Upright Nr. 1. Three strengths, blended by the touch; two takes of each, in turn.", "FULLY SAMPLED", "Sampled",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::sympathetic, ids::stretch } }, { "MECHANICS", { ids::damper } } } },
            { "LIGHT UPRIGHT", "LIGHT UPRIGHT", "A Kawai: a sampled attack that crossfades into computed modes.", "SAMPLED + MODES", "Hybrid: sampled attack, computed modes",
                { { "ATTACK", { ids::hardness } }, { "DECAY", { ids::decay } }, { "TUNING", { ids::unison, ids::stretch } } },
                {},
                { { ids::hardness, "Hardness: the timbre of a harder or softer strike (32 velocity steps per 100 %)." } } },
            { "ELECTRIC GRAND", "ELECTRIC GRAND", "Yamaha CP80. Strings and pickups, four strengths, blended by the touch.", "FULLY SAMPLED", "Sampled",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::sympathetic, ids::stretch } }, { "MECHANICS", { ids::damper } } } },
            { "UPRIGHT DARK", "UPRIGHT DARK", "VSCO's Upright Piano: a darker, rounder upright. Three strengths, blended by the touch.", "FULLY SAMPLED", "Sampled",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::sympathetic, ids::stretch } }, { "MECHANICS", { ids::damper } } } },
            { "MODELLED GRANDS", "MODELLED GRAND", "Hammers, strings, soundboard and air, computed as you play. No samples.", "PHYSICAL MODEL",
                "Physical model \xc2\xb7 about one CPU core while it sounds",
                { { "HAMMER", { ids::hardness } }, { "STRINGS", { ids::decay, ids::unison } }, { "MECHANICS", { ids::action, ids::damper } } } },
        },

        // The trims bring every piano to one level (tests "[.levels]"); the last number is ToneWerk's for the MK8 chain's input
        {
            { Full, "salamander_full", "Salamander Grand", -6.5f, -4.0f },
            { Upright, "upright_full", "Upright Piano", 1.1f, -4.0f },
            { Light, "upright", "Upright Light", -4.0f, -4.2f },
            { Electric, "cp80", "Electric Grand CP80", -5.5f, -4.0f },
            { Upright, "upright_dark", "Upright Dark", 1.1f, -4.0f },
            { Modelled, "concert", "Concert Grand", 10.8f, -4.0f },
            { Modelled, "studio", "Studio Grand", 9.2f, -4.0f },
            { Modelled, "velvet", "Velvet Grand", 14.2f, -4.0f },
            { Modelled, "chamber", "Chamber Grand", 12.8f, -4.0f },
            { Modelled, "stage", "Stage Grand", 11.9f, -4.0f },
            { Modelled, "gallery", "Gallery Grand", 13.8f, -4.0f },
            { Modelled, "nocturne", "Nocturne Grand", 14.4f, -4.0f },
            { Modelled, "walnut", "Walnut Grand", 11.4f, -4.0f },
            { Modelled, "session", "Session Grand", 9.5f, -4.0f },
            { Modelled, "brass", "Brass Grand", 9.1f, -4.0f },
        },
        {
            knob (ids::hardness, "Hardness", "Hardness", "Hardness of the hammer felt: harder is brighter, softer is rounder.", -200, 200, "%"),
            knob (ids::decay, "Decay", "Decay", "How long the strings ring: +100 % doubles it.", -90, 200, "%"),
            knob (ids::unison, "Unison", "Unison", "Spread of the strings of one note: more beating and shimmer.", -100, 200, "%"),
            knob (ids::stretch, "Stretch", "Stretch", "Stretch tuning about C4, in cents per octave.", -20, 20, "ct/oct", 1),
            knob (ids::action, "Action Noise", "Action", "Noise of keys, dampers and pedal.", -100, 100, "%"),
            knob (ids::damper, "Damper", "Damper", "How slowly the dampers settle on the strings after the key is released.", -100, 100, "%"),
            knob (ids::sympathetic, "Sympathetic", "Sympathetic", "Sympathetic resonance: how much the undamped strings ring along, most with the pedal down.", -100, 200, "%"),
            knob (ids::resonance, "Resonance", "Key-off Ring", "What the other strings ring on with when a key is let go.", -100, 100, "%"),
        },
        mk8Modules(), strikeCells(), presets(), {}, create,
    };
    return p;
}
} // namespace tw
