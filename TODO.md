# Open

- The name.
- Sympathetic resonance lies 19 dB under the chord with the pedal down. Only measured: the ears decide (the Sympathetic control).
- CP80: not listened to yet. Whether the prolonged end of long bass notes can be heard is for the ears.
- Upright: A2 and C4 blend two recordings of different strings (correlation 0.3 and 0.5), so the touch may sound thinner in between.
- Salamander's dynamic range is the recordings' own, about 23 dB from strength 5 to 127. Wider if the ears ask for it.
- Modelled grands (back 2026-12-24): not played live in a host yet, only rendered. To check: late blocks at 256 samples beside a
  full band, and the thread count (now half the cores, four at most). Thread priority and pinning are untried.
- Modelled grands: the hammer mass, strike point, soundboard and microphone controls of Resonant Grand's own plug-in are not on the
  panel (they would be new controls at the end). The engine reads them already (`grand_engine.cpp`), as 0.
- Modelled grands: a cheaper seated damper (one admittance per bridge point for all seated keys) is not tried; removing the seated
  keys saved 57 % on Kobold but moved a band by 3 dB (`private-notes/resonantgrand-cpu.md`).
- Upstream announces v13 with new maths: `engine/grand/README.md` says how to take it in.
