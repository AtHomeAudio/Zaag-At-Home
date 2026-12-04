# Zaag At Home

A free, home-grown mono zaag kick synth, built with JUCE. VST3 and Standalone on Windows, macOS and Linux, plus AU on macOS. From **At Home Audio**.

Free and open source under the GNU AGPLv3 (see [License](#license)). Made by At Home Audio, with the code written by Claude, an AI. See [Credits](#credits).

## Download and install

Get the latest version from the [Releases page](https://github.com/AtHomeAudio/Zaag-At-Home/releases). Pick the file for your system; **INSTALL.txt** inside has the details.

- **Windows:** copy `VST3\Zaag At Home.vst3` into `C:\Program Files\Common Files\VST3`, then rescan in your DAW. `Standalone\Zaag At Home.exe` runs without installing.
- **macOS** (Apple Silicon + Intel, macOS 11+): copy the VST3 to `~/Library/Audio/Plug-Ins/VST3` and the AU to `~/Library/Audio/Plug-Ins/Components`. The builds aren't notarized by Apple, so you need to run the one-time `xattr` command from INSTALL.txt, or macOS will call the plugin "damaged".
- **Linux:** copy the VST3 to `~/.vst3`.

Using it in your DAW: play **F = MIDI note 53** (F2 in Ableton, F4 in FL Studio) for the F presets. The [Kneecapped V2 pack](#kneecapped-v2-pack) has every key.

## Build from source

You need CMake 3.22+ and a C++20 compiler: Visual Studio 2022+ on Windows, Xcode on macOS, GCC or Clang on Linux. If JUCE isn't at `C:\JUCE`, CMake downloads JUCE 9.0.1 for you (or pass `-DJUCE_DIR=/path/to/JUCE`).

```powershell
cmake -S . -B build
cmake --build build --config Release
```

- **macOS:** add `-G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to the first line for a build that runs on both Apple Silicon and Intel.
- **Linux:** add `-DCMAKE_BUILD_TYPE=Release`, and install the packages listed in `.github/workflows/build.yml` first.

Built files land in `build/ZaagAtHome_artefacts/Release/` (VST3, AU, Standalone). `python tools/package.py` turns them into the same zip that goes on the Releases page, in `dist/`.

`build\Release\ZaagRender.exe <dir>` is the offline test tool. It renders every factory preset to WAV and screenshots the UI. Other modes:
- `<dir> themes`: every theme
- `<dir> random`: randomizer renders
- `x state`: state, wavetable and key-tracking checks
- `<dir> live`: runs the editor with kicks playing
- `<dir> pack`: renders the built-in pack
- `<dir> preset <file or folder> [note]`: renders .zaag files

Turn it off with `-DZAAG_BUILD_TESTS=OFF`.

## Making a release

1. Bump `VERSION` in `CMakeLists.txt` and add a section for it to `CHANGELOG.md`.
2. Commit, then tag and push: `git tag v1.2.3` and `git push origin main v1.2.3`.
3. GitHub Actions builds Windows, macOS and Linux and creates a **draft** release with the three downloads, using the CHANGELOG section as release notes. Check it on the Releases page, then publish.

Every push to `main` also runs the build. The downloads for that run are under the Actions tab, which is handy for testing before tagging.

## Signal flow

```
Sub + Osc A (sine>tri>saw>square morph) + Osc B (12 wavetables or your own)   each with a drawable level env
  -> Osc Output gain
  -> Pre EQ (4 bands) -> Main EQ (8 bands, +/-48 dB, captured motion)
  -> Waveshaper (drawn curve, 4x oversampled)
  -> Post EQ (5 bands) -> FX2 (static flanger / phaser)
  -> Stereo Space (reverb on the side channel only, side low-cut)
  -> DC blocker -> Final Clipper (drive, tube, ceiling; 4x oversampled, ceiling is a hard limit) -> Gate / Stop -> Output
```

The zaag recipe is: a raw saw/sub tone, then big narrow EQ boosts that you move over time, then hard clipping.

## How to drive it

- **EQ:** drag a band to set freq/gain. Mouse wheel changes Q; Ctrl+wheel changes the cut slope; Alt-drag sets Q. Shift-drag snaps to semitones, and **HM** snaps to harmonics of the last played note. Double-click a band to zero its gain, or double-click empty space to drop a flat band there. Right-click a band for its type (bell, cuts, shelves, notch, triple peak, comb, comb bell) or *Modulate with -> Env N*.
- **Capture motion:** arm **CAPTURE MOTION** and hold a note, then drag a Main EQ band around. The movement over one beat gets recorded and looped (bands with motion show an **M**). **MOTION** toggles playback, **CLEAR** wipes it.
- **ENV 1-4:** tempo-synced looping envelopes. **+ DST** adds a destination (any EQ band freq/gain/Q, shaper, osc levels, pitch, FX2, space, drive). Amounts are set in the **DESTINATIONS** list. EQ gain at 100% = +24 dB, freq at 100% = +4 octaves.
- **Envelope / shaper editors:** double-click adds a point, right-click removes one, drag a diamond to bend a segment, shift-drag snaps.
- **STOP** (on by default) cuts the ringing that heavy EQ + clipping leaves after note-off. Turn it off if you want the Space tail.
- Undo/redo, A/B compare and presets live in the header. User presets are saved to `Documents\ZaagAtHome\Presets` as `.zaag` files.

## Wavetables

Osc B has 12 built-in tables: Velvet, Formant, Hollow, Pulse Morph, Fibonacci, Sync Saw, Wavefold, FM Grit, Squash, Crush, Harmonic Sweep and Comb Saw. **WT Position** morphs through each one.

To use your own, click **IMPORT** on the Osc B panel, or drag a WAV/AIFF/FLAC onto the Oscillators page. It accepts:
- Serum/Vital-style tables (2048-sample frames; up to 64 frames are kept, spread evenly over the file)
- a single cycle of 8192 samples or less (resampled to 2048)

The imported table shows up as **User (imported)** and is saved inside the preset / your DAW project, so the WAV doesn't need to stay around.

## Key tracking

Every EQ band has a **Key Trk** knob (in the band strip under the EQ). At 100%, the band's frequency moves with the note you play, relative to **Key Ref** on the Oscillators page (C2 by default). This keeps the zaag peaks on the same harmonics in any key. 0% keeps the band where you put it.

## Randomizer

- **RANDOM** rolls a new patch for the ticked sections. Ranges are kept musical: low cut 25-45 Hz, 2-4 resonant peaks between 250 Hz and 4.5 kHz, sensible clipper settings, and so on.
- The arrow next to it picks the sections: oscillators, osc envelopes, main EQ, pre/post EQ, modulation (FX envelopes + routes), waveshaper, space, FX2 and clipper. Your choice is remembered.
- **Kick from key** (same menu) rolls a whole patch in a key. The EQ peaks land on harmonics of the root, are key-tracked, and Key Ref is set to the root. Play the root note (shown in the preset name, e.g. *Random kick in F#*) or move around: it stays in tune.
- Every roll is one undo step.

## Init preset

Preset menu -> **Save current sound as Init** makes the current sound your starting point. **INIT** and every new instance then load it. **Reset Init to factory** puts the original back. It's stored in `Documents\ZaagAtHome\init.zaag`.

## Kneecapped V2 pack

Built into the plugin: preset menu -> **Kneecapped V2**. Every preset is based on *Kneecapped V2 F*.

- **Kneecapped V2 C ... B**: the kick in all 12 keys. Each one is the F kick with every EQ band and the flanger delay moved by the interval, so it's the same sound at another pitch. Play the key's own note. F is MIDI 53 (the sub sits on F1, 43.7 Hz), so C = 48 (C-E are below F) and B = 59 (F#-B are above).
- **F Clipped**: the built-in clipper switched on (ceiling -0.3 dB, Stop on), ready to use without your own clipper. The others keep the original setup: clipper bypassed and peaks around +12 dBFS, so put your own clipper or limiter after them.
- **F Dry**: no Space and no flanger, for layering.
- **F Tail**: longer release and a bigger side reverb.
- **F Punch**: a fast +24 st pitch drop on the attack.
- **F Screech**: ENV 3 sweeps the 698 Hz peak every 1/16 and ENV 4 pumps the 4.2 kHz peak.
- **Any Key**: every EQ band key-tracked around F (Key Ref = F, MIDI 53). One preset stays in tune on any note, though the static flanger doesn't follow.

The pack is generated from `presets/base/Kneecapped V2 F.zaag` by `python tools/make_kneecapped_pack.py`. It writes `presets/Kneecapped V2/`, which gets compiled into the plugin on the next build.

## Look

**LOOK** in the header opens the theme editor:
- 7 built-in themes: Saw Pink, Hard Acid, Rawstyle Red, Ice, Candy, Toxic Purple and Mono
- edit any of the 6 colours (backdrop, panels, 3 accents, text) to make a custom theme, plus a slider to tone down the band colour coding
- effects: kick glow (the window edge pumps with the kick), kick shake (paused while you're dragging something), animated background (a spinning saw blade that throws sparks on every hit), the hit scope in the footer, fancy EQ (glowing curve, peak-hold spectrum, trails behind modulated bands), and optional GPU (OpenGL) drawing
- **FX intensity** scales all of the effects

These settings are shared by every instance and saved in `%APPDATA%\ZaagAtHome\ZaagAtHome.settings`.

## Credits

- **At Home Audio**: the idea, feature design and direction, sound design (including the Kneecapped V2 pack), and testing in a real DAW.
- **Code**: written by Claude (Anthropic's AI assistant), directed and tested by At Home Audio. The full source is here, along with the test tool (`tools/RenderTest.cpp`) that checks the audio, presets and UI.
- Built with [JUCE](https://juce.com). VST is a registered trademark of Steinberg Media Technologies GmbH.

## License

Copyright (C) 2026 At Home Audio

Zaag At Home is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

The full licence text is in [LICENSE](LICENSE). In short: you can use, change and share it, but anything you release that's built on it has to be open source under the same licence.

Third-party code: [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3) and the Steinberg VST3 SDK (MIT, included with JUCE).
