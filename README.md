<p align="center">
  <img src="docs/media/logo.png" width="72" alt="">
</p>
<h1 align="center">Resonant Grand</h1>
<p align="center">
  <strong>A physically modelled concert grand for your keyboard and your DAW.</strong><br>
  Windows &amp; macOS  ·  Standalone  ·  VST3  ·  CLAP  ·  Audio Unit
</p>
<p align="center">
  <a href="https://cyrcule.github.io/ResonantGand/">Listening room</a> &nbsp; / &nbsp;
  <a href="#download">Download</a> &nbsp; / &nbsp;
  <a href="#workshop">Workshop</a> &nbsp; / &nbsp;
  <a href="docs/en/physics.md">Inside the piano</a> &nbsp; / &nbsp;
  <a href="README.ru.md" lang="ru">Русский</a>
</p>

## CPU usage in v12.1 and what’s coming in v13

I’ve received several reports of high CPU usage, especially on macOS. [Version 12.1](#download) should help, particularly when playing live with the plug-in window open. The piano uses the same physical model and sound settings.

For **v13**, I’m reworking some of the maths behind the simulation. My goal is to bring CPU usage down to a fraction of what it is today. You may hear a slight change in tone or feel a difference in how the piano responds to your playing.

## Listen

[Play 18 original piano pieces](https://cyrcule.github.io/ResonantGand/) or [compare all 18 presets](https://cyrcule.github.io/ResonantGand/#compare/concert) on the same phrase. Follow the keys and pedals as the music plays. Download any performance as MP3 or MIDI, or open **Preset details** for the settings and Studio preset files.

**One étude, three perspectives.** Start with the quiet opening. At **0:08** the bass steps forward and the right hand climbs an octave. At **0:16** listen for the last three notes hanging over the strings as the pedal comes up.

| [![Concert · Play the étude](docs/media/concert.svg)](docs/media/concert.mp3?raw=true) | [![Velvet · Play the étude](docs/media/velvet.svg)](docs/media/velvet.mp3?raw=true) | [![Gallery · Play the étude](docs/media/gallery.svg)](docs/media/gallery.mp3?raw=true) |
| :--- | :--- | :--- |
| [**Concert**](docs/media/concert.mp3?raw=true) · An open lid, a bright attack and a long, singing treble. | [**Velvet**](docs/media/velvet.mp3?raw=true) · Softer felt and a closer listen to the underside of the soundboard. | [**Gallery**](docs/media/gallery.mp3?raw=true) · Step back into the audience with the distant pair at 72%. |

Open a card for the stereo MP3. To switch presets mid-phrase, [download the source ZIP](https://github.com/cyrcule/ResonantGand/archive/refs/heads/main.zip), extract it and open [docs/listen.html](docs/listen.html) in a browser.

<details>
<summary>How the demos were made</summary>

All three use the same [84-note score and pedal movements](app/score.cpp) and the [factory settings](include/grand/presets.hpp). The HD engine rendered stereo 24-bit PCM at 96 kHz with up to 256 partials per plane. Each take received a single gain adjustment to −18 LUFS, then was encoded at 48 kHz and 320 kb/s. No external EQ, compression or reverb was added.

To recreate the source WAVs in PowerShell, use the [build guide](docs/en/build.md) to set up the toolchain.

```powershell
.\build.ps1 -Detailed
foreach ($preset in 'concert', 'velvet', 'gallery') {
    .\build-hd\piano.exe demo "$preset.wav" --preset $preset --rate 96000 --partials 256 --gain 0.1 --threads 3 --tail 3.5
}
```

</details>

[![Windows Studio playing Étude with Concert selected and the Acoustics panel open](docs/media/studio-en.png)](docs/en/studio.md)

## Download

Download a ZIP below and extract it. The model runs on the CPU. All coefficients ship with the instrument, so you can play without a sample library or an internet connection.

| Download | In the box | First note |
| --- | --- | --- |
| [**↓ Windows x64**](https://github.com/cyrcule/ResonantGand/releases/latest/download/Resonant-Grand-v12-Windows.zip) · AVX2 + FMA | Studio, VST3, CLAP | Launch `Resonant Grand.exe` and press **Enter**. |
| [**↓ macOS 13+**](https://github.com/cyrcule/ResonantGand/releases/latest/download/Resonant-Grand-v12-macOS.zip) · Apple Silicon or Intel x86-64-v3 | App, Audio Unit, VST3, CLAP | Open `Resonant Grand.app` and choose **Play**. |

[Release notes](https://github.com/cyrcule/ResonantGand/releases/latest) · [SHA-256](https://github.com/cyrcule/ResonantGand/releases/latest/download/SHA256SUMS.txt) · [Windows installation](plugins/Windows.txt) · [macOS installation](plugins/macOS.txt)

In your DAW, add **Nefoxya / Resonant Grand** to an instrument track. The macOS bundles are signed ad hoc and have no Apple notarization. Gatekeeper or your host may block them.

## Workshop

**Start with any of 18 presets.** Shape the instrument with six curves with seven points each and twelve mechanical controls. A change to the felt alters how the hammer compresses during the strike. A change to the dampers alters how long the strings keep moving when your fingers lift.

| [![Editing the velocity S-curve in Workshop](docs/media/velocity-en.png)](docs/media/velocity-en.png) | [![Hammer settings and a live contact reading](docs/media/hammers-en.png)](docs/media/hammers-en.png) |
| --- | --- |
| **Find your touch.** Map the response of your keyboard and half-pedal. Adjust tuning, unison spread, felt stiffness and decay across registers. | **Voice the hammers.** Change the mass, crown radius and strike position. Read peak force, contact time and felt compression for the note you just played. |

**Try it in [Windows Studio](docs/en/studio.md).** Drop in [voicing.mid](examples/voicing.mid). Copy **A → B**, switch to B with **Tab**, then pick **Workshop → Hammers → Velvet**. Replay the phrase and switch back to A. Keep the microphones fixed and listen to the first instant of each note.

[Workshop reference](plugins/Workshop.txt) · [How the hammer meets the strings](docs/en/physics.md)

## From a take to a master

[![Playing the built-in étude in the Windows Studio piano roll](docs/media/roll-en.png)](docs/en/studio.md)

- **Play and record.** Connect a MIDI keyboard or play from your computer keyboard. Capture the notes and all three pedals. In Studio, hold **Shift** and drag on the timeline to rehearse a passage.
- **Place the listener.** Blend the near and distant stereo pairs with the microphone below the soundboard. Adjust the room reflections and decay while the performance stays the same.
- **Render.** Save the MIDI performance or export stereo 24-bit WAV at up to 192 kHz. In Studio, set the tail length to leave space for the last chord.

## Inside the piano

Strike a note twice and the second blow meets strings already in motion. Hold the sustain pedal and the bridge carries energy through the soundboard to other strings. Copper-wound bass strings, the flex of the hammer shank and the air under the lid all contribute to the signal.

Explore the [physical model, references and limitations](docs/en/physics.md), from the nonlinear contact solver to the virtual microphones.

<details>
<summary>Build Studio and render your own MIDI file</summary>

On Windows, install CMake 3.20+, Ninja, MinGW-w64 with `g++` and `windres`, and Python 3 with [NumPy](requirements.txt). Build and launch Studio from the repository root in PowerShell.

```powershell
.\build.ps1 -Studio
& '.\Resonant Grand.exe'
```

The console renderer can also inspect the strike at middle C.

```powershell
.\build.ps1
.\build\piano.exe presets
.\build\piano.exe render examples\touch.mid touch.wav --preset concert --peak-db -1.5
.\build\piano.exe inspect 60 92
```

After the console build, `play.cmd` opens the live MIDI player. See [building, testing and releasing](docs/en/build.md) for all targets and GitHub Actions.

[Public API](include/grand) · [Model generator](model) · [Engine](src) · [Studio and MIDI](app) · [Plug-ins](plugins) · [Tests](tests)

</details>

---

[Studio guide](docs/en/studio.md) · [Build and releases](docs/en/build.md) · [Third-party notices](THIRD_PARTY.md) · [Русский](README.ru.md)

© Nefoxya 2026 v12.1 Public release
