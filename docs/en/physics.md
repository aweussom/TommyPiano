# Physical model

[Resonant Grand](../../README.md) · **English** · [Русский](../ru/physics.md)

The engine models the hammer, strings, soundboard and air under the lid. Vibrating strings drive the soundboard through the bridge. The moving soundboard in turn excites other strings. This exchange of energy explains why a single strike can ring across several registers when the dampers are raised.

The [model generator](../../model/solve.py) computes natural frequencies, mode shapes and propagation to virtual microphones. During playback the [engine](../../src/piano.cpp) keeps the state of all strings, solves the contact problems and exchanges forces with the [body model](../../src/board.cpp) at each step. No recorded notes enter the signal path.

## From key to hammer

[Piano](../../include/grand/piano.hpp) accepts two kinds of input.

- `noteOn` marks the instant of escapement. The Velocity curve maps the incoming MIDI velocity to `v`. Before the soft pedal acts, the initial speed is `0.188 + 5.06 (v/127)^touch` m/s. The default `touch` exponent is 2.04 and can vary by preset.
- `keyForce` applies up to 18 N at the front of the key. The engine integrates the motion of a lever with a ratio of 4.8 and reflected inertia. Key dip is 10 mm and escapement occurs at 9.65 mm. Applied force determines the time from the start of the press to the strike.

The hammer has a translational coordinate and two damped bending modes of the shank. Three patches on the rounded crown can touch each wire. A shared hammer couples up to nine patches in a unison. Newton iteration solves their compressions together at each contact substep. The contact rate is `fs × ceil(96000/fs)`, where `fs` is the instrument sample rate in hertz.

For a positive compression `d`, the force at one patch follows

```text
F = K d^p (1 + (d/d₀)²) (1 + 0.78 s / √(1 + s²))
```

`K` includes stiffness and load sharing, `p` controls nonlinearity and `d₀` sets the onset of felt densification. The variable `s` is proportional to the difference between the current compression and its lagged estimate. This gives different forces during loading and unloading. The force vanishes on separation. A repeated strike meets the vibrating strings at their current positions.

## Scale and strings

The [scale](../../model/scale.csv) specifies speaking length, effective bending diameter, linear mass density and bridge coordinates. Positive lengths, diameters and masses are interpolated logarithmically between anchor notes. A zero in the mass column denotes plain steel. MIDI notes 17, 21 and 108 use estimated anchors.

| MIDI range | Wires per key | Behaviour |
| --- | ---: | --- |
| 17–28 | 1 | Notes 17–20 require extended bass |
| 29–46 | 2 | Unison detuning produces beats |
| 47–108 | 3 | The segment behind the bridge is also modelled from MIDI 60 up |

The engine uses densities of 7,850 kg/m³ for steel and 8,960 kg/m³ for copper. Young’s modulus for steel is 202 GPa. On a wound string, the engine estimates the diameter of the core and an equivalent single-layer copper helix from mass and bending stiffness. The core carries the axial load.

For length `L`, linear mass density `μ`, bending stiffness `EI` and fundamental `f₁`, the reference tension `T`, inharmonicity coefficient `B` and partial frequency `fₙ` are

```text
T  = μ (2 L f₁)² − π² EI / L²
B  = π² EI / (T L²)
fₙ = n f₁ √((1 + B n²) / (1 + B))
```

Each wire moves in two transverse planes. The engine selects up to `partials` modes per plane using a frequency limit of `min(18000, 0.415 fs)` Hz. The two polarizations have slightly different frequencies. Decay depends on viscous air drag, bending losses and energy transferred to the supports. The segment behind the bridge has up to five modes.

Bending increases the arc length and changes the tension. Axial strain includes the sum of the squared slopes in both planes. The engine uses up to 32 transverse modes per plane below `0.21 fs` to drive up to four longitudinal modes. Longitudinal stress acts back on transverse motion. In HD, shared support compliance couples the additional forces on the wires of a unison.

## Dampers and pedals

When a key is released, the damper descends at a finite speed. Initially the wire may touch the felt for only part of each cycle. The contact area then grows. `damperTime` sets the seating time constant, while the return control changes the speed of descent. Bass dampers take longer to seat. Strings from MIDI 90 up have no dampers.

| Controller | Effect |
| --- | --- |
| CC64, sustain | The half-pedal curve sets damper lift. Intermediate values allow partial contact |
| CC66, sostenuto | Latches the dampers of keys held when the pedal engages |
| CC67, una corda | Changes impact speed and stiffness and reduces the load on the first wire in a two- or three-wire unison |

While the instrument sounds, the engine updates the whole scale, including damped strings. Re-pedalling retains residual motion. Body and room resonances continue to decay across Note Off events.

## Soundboard, case and air

The soundboard is an orthotropic spruce plate with a thickness of 6–9 mm. Its density is 390 kg/m³. The elastic moduli along and across the grain are 11.6 and 0.9 GPa. The model includes bending and shear in 15 ribs and two bridge branches. Four additional coordinates describe vertical displacement, two rocking motions and twist of the case.

The air cavity under the lid is `0.225 + 0.69 x` m high. Air density is set to 1.29 kg/m³ and sound speed to 340 m/s. Acoustic pressure acts on the plate and the normal velocity of the plate drives the air. Robin boundary conditions approximate the inertia of the exterior air at the two openings.

| Model property | Standard build | HD |
| --- | ---: | ---: |
| Plate basis | 38 × 52 | 46 × 64 |
| Cavity footprint | Rectangular | Follows the soundboard |
| Air basis functions | 421 | 891 |
| Coupled modes below 15.5 kHz | 2,053 | 3,280 |
| First three coupled frequencies, Hz | 33.1 · 48.0 · 55.4 | 33.6 · 47.8 · 55.6 |
| Room mode cutoff, Hz | 180 | 210 |

The frequencies in the table are calculated values. In energy coordinates the conservative part of the system takes the form `q′ = Dv`, `v′ = −Dᵀq`. The generator solves the eigenvalue problem for `DᵀD`. It estimates material losses, radiation and leakage through the openings for each mode. The damping matrix omits off-diagonal terms.

The full layout has 92 points on the bridge and three action rail seats. The `compactBridge` option interpolates coupling across 16 bridge points. In both layouts motion feeds back to the strings. The layout is selected at runtime. The build determines the basis for the soundboard and air.

## Stereo signal and room

The [propagation solver](../../src/flight.cpp) uses the first 15 ms of the response computed at 96,000 samples per second. The same coupled modes supply the remaining response from their evolving state. The generator accounts for aperture flow, surface radiation and reflections from the lid and floor.

- `farMix` blends the pressures at the near and far stereo pairs. Capsule spacings are 32.9 and 18.4 cm. `farMics` selects the far pair alone.
- `bodyMic` adds one shared signal from below the bass side of the soundboard to the near pair. Its delay is aligned at A1. Negative gain reverses polarity.
- The room field combines low-frequency modes, six early reflections and a network of 16 delay lines. `roomTime` controls the decay of the late diffuse field. With `room = 0`, the instrument cavity, lid and floor remain active.
- After microphone response and gain, the output is linear up to an absolute level of 0.70 full scale. Higher levels saturate smoothly. WAV normalization is a separate step.

## Checks and limitations

```powershell
.\build\piano.exe inspect 60 40
.\build\piano.exe inspect 60 112
.\build\piano.exe inspect 33 92 --room 0
```

`inspect` reports the calculated reference wire tension, total impact force across the unison and energy after 100 ms. Body energy already includes the estimated contribution of the air. The [tests](../../tests/test.cpp) cover energy transfer, damping, repeated strikes and the independence of string motion from microphone selection.

The model describes a design geometry. The felt profile, supports, action noise and room acoustics include estimated parameters. The absolute sound pressure level has no microphone calibration. Validation against an individual piano requires measured scale dimensions, impact forces, bridge mobility and responses recorded under known conditions.

### Further reading

- [Chabassier and Duruflé, RT-0425](https://inria.hal.science/hal-00688679) — instrument parameters and scale.
- [Horváth and Szalai](https://past.isma-isaac.be/downloads/isma2016/papers/isma2016_0229.pdf) — bending stiffness of wound strings.
- [Bank and Sujbert](https://doi.org/10.1121/1.1868212) — transverse and longitudinal coupling.
- [Stulov](https://doi.org/10.1121/1.411912) — felt hysteresis.
- [Chabassier, Chaigne and Joly](https://doi.org/10.1121/1.4809649) — coupled simulation of strings, soundboard and air.
