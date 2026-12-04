# Changelog

## 1.0.0 - first public release

A free, open-source mono zaag kick synth: VST3 and Standalone on Windows, macOS and Linux, plus AU on macOS.

### Sound
- Three oscillators: a sub (6 shapes), Osc A (sine/triangle/saw/square morph) and Osc B (wavetable). Each has its own drawable level envelope.
- 12 built-in wavetables (Velvet, Formant, Hollow, Pulse Morph, Fibonacci, Sync Saw, Wavefold, FM Grit, Squash, Crush, Harmonic Sweep, Comb Saw), and you can import your own: Serum/Vital-style 2048-sample frames or a single cycle. Imported tables are saved inside your preset or project.
- Pre (4 bands), Main (8 bands, ±48 dB) and Post (5 bands) EQs with bell, cut, shelf, notch, triple-peak, comb and comb-bell types.
- Capture motion: record a Main EQ band moving over one beat and loop it.
- Key tracking: any EQ band can follow the note you play, so zaag peaks stay on the same harmonics in every key.
- 4 tempo-synced, drawable FX envelopes with 16 modulation routes.
- 4x oversampled waveshaper with a drawn curve, static flanger/phaser, side-only reverb, and a 4x oversampled final clipper whose ceiling is a hard limit.

### Workflow
- Randomizer: tick which sections it may change. "Kick from key" rolls a whole patch with its EQ peaks tuned to a key.
- Save any sound as your own Init.
- Undo/redo, A/B compare, user presets.

### Presets
- 5 factory presets.
- The Kneecapped V2 pack: one kick in all 12 keys, plus Clipped, Dry, Tail, Punch, Screech and Any Key (key-tracked) versions.

### Look
- 7 themes and a colour editor.
- Optional effects: kick glow, kick shake, an animated saw-blade background, a scope of the last kick, glowing EQ curves with peak-hold and band trails, and GPU drawing.
