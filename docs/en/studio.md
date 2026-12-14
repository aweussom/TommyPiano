# Windows Studio

[Resonant Grand](../../README.md) · **English** · [Русский](../ru/studio.md)

## First session

1. Launch `Resonant Grand.exe` and choose **EN** or **RU** beside **ⓘ**. Studio starts in Russian and remembers the selection in `.cache/studio/language.txt` next to the executable. Windows file dialogs use the system language.
2. Press **Enter** for the demo or drag [touch.mid](../../examples/touch.mid) into the window. To audition a passage, hold **Shift** and drag on the timeline. Shift-click to clear the selection.
3. Click **A → B**, then press **Tab** to edit B. In **Acoustics**, change the far pair or underboard level. Toggle **Tab** to compare. The two slots have independent instrument settings and share the score, tempo and output level. The initial presets are Concert in A and Stage in B.
4. Try a short note with Stage. Change **Dampers** from its 105 ms preset value and listen to the release. Repeat the passage from a little before the note so earlier strings can resonate.
5. Press **Ctrl + E** to export the entire performance. The timeline selection applies only to playback.

```powershell
& '.\Resonant Grand.exe' '.\examples\touch.mid'
```

## Controls

| Action | Key or gesture |
| --- | --- |
| White keys | A S D F G H J K L |
| Black keys | W E T Y U O P |
| Octave down or up | Z / X |
| Stronger strike | Hold Shift |
| Sustain | Hold Space |
| Latch a pedal | Click Una corda / Sostenuto / Sustain |
| Play or pause | Enter |
| Stop voices and reset MIDI OUT | PANIC or Esc in the main view |
| Previous or next preset | ← / → |
| Compare A and B | Tab |
| Open or save MIDI | Ctrl + O / Ctrl + S |
| Start or stop recording | Ctrl + R |
| Export WAV | Ctrl + E |
| Adjust a knob | Drag vertically or scroll. Hold Shift for fine adjustment |
| Reset a knob | Double-click |
| MIDI tempo | Drag or scroll on 1.00× |
| Close a panel | Esc |

You can also drag across the on-screen keys. Playing near the front of a white key produces a stronger strike.

## Instrument and presets

**All presets** contains three groups of six sounds. Grand shares the [console presets](../../include/grand/presets.hpp). Intimate favours softer playing. Presence offers a range of attacks and microphone distances.

- **Action** controls hammer stiffness, touch, bridge coupling, decay, unison spread and mechanical noise.
- **Acoustics** controls the microphone mix, room reflections, reverb time, treble sensitivity and damper seating. A negative underboard level reverses polarity.
- **Setup** controls A4, stretch tuning, velocity, transposition, tempo and the 88- or 92-key range. Transposition affects the computer keyboard and MIDI input. The loaded score keeps its pitch. Notes F0–G♯0 in a MIDI file enable extended bass automatically.

Open [Workshop](../../plugins/Workshop.txt) to adjust the six curves and twelve physical controls. Preset changes retain Workshop adjustments. Mechanical changes take effect when you release a control. Rebuilding the instrument can retrigger held notes. Seeking restores held notes and pedals, while export computes the performance from the start.

A/B slots last for the session. Use **All presets → Save preset** for a persistent `.rgp` file. Drag it into Studio or select **Load preset** to recall it.

## MIDI and recording

Open **MIDI & Audio** and refresh the device list after connecting a controller. MIDI IN, MIDI OUT and Thru start disabled. Select all channels or a single channel. All input channels play one piano. Pedals use CC64, CC66 and CC67.

MIDI OUT sends on-screen and computer keyboard playing plus score events. Choose the original channels or one output channel. Enable Thru to forward an external input. If events loop back, disable Thru and press PANIC.

Studio plays SMF 0 and 1 with PPQ timing. Recording stops playback and captures notes, velocities and pedal movements. Stopping replaces the current performance with the take. **Ctrl + S** saves a take as SMF 0 at 960 PPQ. Saving an imported file preserves its original bytes, tempo map, tracks and channels.

## Live audio and export

| Mode | Rate, kHz | Maximum transverse modes per plane |
| --- | ---: | ---: |
| Economy | 32 | 16 |
| Balanced, default | 32 | 24 |
| Live | 44.1 | 24 |
| Live | 48 | 32 |
| Detailed | 48 | 64 |
| WAV | 32–192 | 32–256 |

Live output uses WinMM, stereo PCM16, four buffers and a compact bridge. The default 256 frames at 32 kHz give 32 ms of queue capacity plus driver latency. Try 128 frames for faster response or 512 for dropouts. The DSP meter shows synthesis time as a fraction of block duration. The device panel counts queue underruns.

WAV export uses the full bridge and stereo PCM24. Set the sample rate, partials, tail duration and CPU threads before starting. Normalization uses a single gain for a −1.5 dBFS peak. Disable it to keep the chosen output level and check headroom.

RIFF WAV is limited to 4 GB. Allow 6 bytes per stereo frame and another 8 per frame in `.tmp/studio` for normalization. Studio writes a `.part` file beside the destination and replaces the target after a successful export. Cancellation removes temporary export files.

[Build and test Studio](build.md) · [Physical model](physics.md)
