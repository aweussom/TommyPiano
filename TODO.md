# Open

- The name.
- Sympathetic resonance lies 19 dB under the chord with the pedal down. Only measured: the ears decide (the Sympathetic control).
- CP80: not listened to yet. Whether the prolonged end of long bass notes can be heard is for the ears.
- Upright: A2 and C4 blend two recordings of different strings (correlation 0.3 and 0.5), so the touch may sound thinner in between.
- Salamander's dynamic range is the recordings' own, about 23 dB from strength 5 to 127. Wider if the ears ask for it.
- Modelled grands: single blocks run over time when played live (measured 2026-12-24 in the JJazzLab fork's VstHost, Concert Grand,
  48 kHz, dense pedalled chords of 8 keys, one run on a 32-thread PC with other programs open). Share of the block's length: median
  49-67 %, worst 118 % at 512 samples, 167 % at 256, 134 % at 128, 153 % at 64; 4 of 1313 blocks late at 512, 75 of 10500 at 64
  (Salamander: worst 9 %, none late). In a six-track band at 512 samples the host's buffer ahead hid it: 0 underruns, but the band
  load was 75 % (18.5 % with Salamander). So: fine for rendering and for a host that buffers ahead, not yet for small buffers or a
  slower PC. To try: where the peaks come from (a strike waking sleeping keys, thread wake-up, the pedal waking all keys), a voice
  limit under the pedal, fewer partials, thread priority. Only Concert Grand was measured, with no real sound card.
- Modelled grands: the hammer mass, strike point, soundboard and microphone controls of Resonant Grand's own plug-in are not on the
  panel (they would be new controls at the end). The engine reads them already (`grand_engine.cpp`), as 0.
- Modelled grands: a cheaper seated damper (one admittance per bridge point for all seated keys) is not tried; removing the seated
  keys saved 57 % on Kobold but moved a band by 3 dB (`private-notes/resonantgrand-cpu.md`).
- Upstream announces v13 with new maths: `engine/grand/README.md` says how to take it in.
