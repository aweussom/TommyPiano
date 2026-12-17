#pragma once

#include <cstddef>
#include <memory>
#include "voicing.hpp"

namespace grand {

struct Settings {
    int sampleRate = 48000;       // 32000..192000 Hz
    double tuning = 440;          // A4, 415..466 Hz
    double stretch = 1;           // 0..1.5, 0 = equal temperament for the center string
    double unison = 1;            // 0..2, tuning spread between strings of a note
    double hardness = 1;          // 0.5..2, felt stiffness multiplier
    double coupling = 1;          // 0..1.5, bridge mobility multiplier
    double decay = 1;             // 0.5..2, internal and residual bridge decay time multiplier
    double room = 0.78;           // 0..1, reflected field
    double mechanics = 1;         // 0..2, keybed and damper noise
    double gain = 1;              // 0..8
    bool extendedBass = false;    // enable four additional strings F0..G#0
    int partials = 128;           // 16..256 per transverse plane, also bandwidth limited
    double treble = 1;            // 0.35..1.5, optional microphone high-frequency sensitivity
    bool farMics = false;         // select the distant direct receiver pair
    double touch = 2.04;          // 1..3, MIDI velocity exponent, no effect on keyForce
    bool compactBridge = false;  // 16 interpolated points for live playback
    int threads = 1;              // 1..8 including the caller. Use 1 for live audio.
    double bodyMic = .20;         // -1..1, lower microphone with the near pair
    double farMix = 0;            // 0..1, pressure fraction of the distant pair. farMics forces 1.
    double damperTime = .046;     // 0..0.2 s, time constant for felt seating after contact
    Voicing voicing{};
    double roomTime = 1.72;       // 0.4..3 s, nominal late diffuse field RT60
};

struct KeyInfo {
    int strings;
    int modes;                    // both polarizations, duplex segments and axial modes
    double frequency;             // uncoupled center fundamental in Hz
    double length;                // m
    double tension;               // N
    double inharmonicity;
    double hammerMass;            // kg
    double strikePosition;       // fraction of length
    double coreDiameter;          // steel, m
    double windingDiameter;       // copper helix wire, m, zero for plain wire
    double linearDensity;         // kg/m
    double longitudinal;          // first longitudinal resonance, Hz
};

struct Impact {
    double energy{};        // kinetic energy at escapement in J
    double peakForce{};     // total contact force across the choir in N
    double compression{};   // maximum compression of any contact in m
    double contactTime{};   // accumulated time in contact, s
    double impulse{};       // total normal impulse in N s
    double shankDeflection{}; // peak elastic displacement at the crown in flight, m
    double shoulderImpulse{}; // impulse on the two outer patches, N s
};

// Call from a single host thread. Construction validates Settings and
// allocates all storage. Dispatch events between renders. With threads=1
// render has no locks, I/O or dynamic allocations. Offline teams synchronize
// at each sample and sleep between calls.
class Piano {
public:
    explicit Piano(const Settings& settings = {});
    ~Piano();
    Piano(const Piano&) = delete;
    Piano& operator=(const Piano&) = delete;

    void noteOn(int midi, int velocity) noexcept;    // 21..108 (17..108 with extendedBass), 0 = noteOff
    void noteOff(int midi) noexcept;
    // Alternative to noteOn: force at the front of a physical key, held until
    // updated. Set to zero to release. Includes travel time before escapement.
    void keyForce(int midi, double newtons) noexcept; // 0..18 N
    double keyTravel(int midi) const noexcept;        // m in force mode
    // Update the two performance curves without replacing vibrating strings.
    void setResponse(const Voicing&) noexcept;
    void control(int cc, int value) noexcept;        // 64, 66, 67, 120, 121, 123
    void render(float* left, float* right, std::size_t frames) noexcept;
    void reset() noexcept;                          // silence including room tails

    int sampleRate() const noexcept;
    KeyInfo keyInfo(int midi) const noexcept;        // {} outside the keyboard
    double stringEnergy(int midi) const noexcept; // J, both planes and axial strain
    Impact lastStrike(int midi) const noexcept;
    double bodyEnergy() const noexcept;             // J, plate + case + air
    double airEnergy() const noexcept;              // modal estimate, J
    int bodyModes() const noexcept;
    int activeKeys() const noexcept;                 // all coupled keys while sound is active

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace grand
