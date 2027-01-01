# BrickTable

A wavetable synth for the **TrimUI Brick Pro**, made for playing live with an **Arturia MiniLab 3** connected over USB.

![WAVE page](docs/screenshots/1-wave.png)

- Two wavetable oscillators, 16 voices, a filter of four types with its own envelope, and two LFOs
- Drive with three characters, compressor, chorus, delay in time and reverb
- Five-band graphic equalizer, with a real-time spectrum
- 96 built-in presets, plus personal ones in folders you can rename
- 12 built-in tables, 20 CC0 tables and an importer for WAV wavetables, single cycle or with many frames
- Arpeggiator with swing, and independent pads in scale, with chords chosen pad by pad
- Sequencer: phrases from MIDI files or written on the console, transposed to the key you press, exactly or in scale
- Pads without a controller: the D-pad and Y X B A play them
- Two sounds together: HOLD keeps the notes of the keys, and the pads play over them with another preset
- On the display of the MiniLab: preset, the parameter you move and its value

| | |
|---|---|
| ![Oscillators](docs/screenshots/2-osc.png) | ![Effects](docs/screenshots/7-fx.png) |
| ![Equalizer](docs/screenshots/8-eq.png) | ![Sequencer](docs/screenshots/11-seq-write.png) |
| ![Pads with a preset of their own](docs/screenshots/17-pad-sound.png) | ![PAD page](docs/screenshots/12-pad.png) |

## Installation

Copy `Apps/BrickTable` into the `Apps` folder of the microSD card and open **Apps → BrickTable**.

## Buttons, mode by mode

| | |
|---|---|
| ![Normal](docs/maps/1-normal.png) | ![PAD page](docs/maps/2-pad-page.png) |
| ![Playing the pads](docs/maps/3-playing-pads.png) | ![SEQ page](docs/maps/4-seq-page.png) |
| ![Writing a phrase](docs/maps/5-writing-phrase.png) | ![EQ page](docs/maps/6-eq-page.png) |
| ![Preset menu](docs/maps/7-preset-menu.png) | ![Typing a name](docs/maps/8-typing-name.png) |

## Documents

- [Manual](docs/MANUAL.md): every control, page by page
- [Button maps](docs/maps): what each button does, one map for each mode
- [Presets](docs/PRESETS.md): list and description of the sounds
- [Changelog](CHANGELOG.md): what changes in each version
- [Development](docs/DEVELOPMENT.md): folders, building, tests, audio path, measurements

## Licence

BrickTable is free software under the **GPL-3.0-only** licence: you may use it, change it and redistribute it, keeping the source code available under the same licence. Details and third-party parts are in [LICENSE](LICENSE) and [LICENSING.md](LICENSING.md).

The included waveforms come from [Adventure Kid Waveforms](https://www.adventurekid.se/akrt/waveforms/adventure-kid-waveforms/) (CC0), the headers from [SDL2](https://libsdl.org) (zlib).

TrimUI, Arturia and MiniLab are trademarks of their respective owners. BrickTable is an independent project, not affiliated with them.
