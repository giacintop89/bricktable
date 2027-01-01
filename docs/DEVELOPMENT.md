# Development

## Folders

| Folder | Contents |
|---|---|
| `Apps/BrickTable` | The app, ready to copy to the card, with its presets and CC0 tables |
| `source` | C sources; `vendor/SDL2` holds the headers only |
| `tests` | Tests of the engine, of the MIDI queue and of the whole app |
| `tools` | Programs that made the presets, the tables and the icon |
| `docs` | Manual, list of presets, screenshots, button maps |

| Source | Task |
|---|---|
| `app.c` | Screen, controls, MIDI, text on the display of the MiniLab |
| `audio.c` | Opening the audio device |
| `synth.c`, `tables.c` | Voices, LFOs, chorus, delay; built-in tables |
| `effects.c` | DRIVE, COMP, reverb, EQ |
| `perform.c`, `phrase.c` | Pads, arpeggiator, sequencer, sum of the two sounds; phrases in MIDI files |
| `control.c`, `midi_queue.h` | Controls of the MiniLab, MIDI Learn, settings; MIDI queue |
| `presets.c`, `bank.c`, `import.c` | Built-in presets; presets from files; WAV tables |

## Building

```sh
python3 -m venv .venv
.venv/bin/python -m pip install ziglang==0.14.1
.venv/bin/python build.py trimui   # Apps/BrickTable/bricktable, with the manual beside it
python3 build.py mac               # build/BrickTable-mac; SDL2 from Homebrew, or in SDL2_PREFIX
python3 build.py test              # engine and MIDI queue, a few seconds
python3 build.py test-app          # every control, with a virtual joystick: a few minutes
python3 build.py png               # makes docs/screenshots again
python3 docs/maps.py               # makes docs/maps again, after the screenshots; needs Google Chrome
python3 build.py zip               # dist/BrickTable-VERSION-TrimUI.zip
```

SDL2 is loaded from the firmware; the small library used for linking is not included in the app. The version is set in `source/audio.c` and `source/app.c`.

Keys of the desktop version: arrows, `[` / `]` preset, TAB / Backspace page, L Learn, S save, M preset menu, V save preset, A arpeggiator, R restore profile, Z undo the changes to the preset, space test note, P panic, ESC quit.

With the card mounted on `/Volumes/SDCARD`, `./install.sh` makes a backup in `backup/`, updates the app and verifies the copy, without touching the presets and settings of the user.

## Low latency path

BrickTable asks for **S16 stereo, 48 kHz and 256 frames**, and lets the device negotiate the actual rate and size. If it does not open, it tries longer periods, up to 1024 frames. What it obtains is written in the log and shown on the screen. On ALSA it looks for the internal codec in `/proc/asound`, tries `hw`, `plughw`, then `default`; if the card cannot be identified it uses the default path. The float format of the engine is converted in the callback in fixed blocks, without an extra audio queue in the app.

MIDI events go through a queue between reader and callback, so the reader never waits for the lock of the rendering. Overflow or unplugging cause a flush and a panic. Panic invalidates the tails of the effects logically, which avoids clearing large buffers during a Program Change.

**256 frames at 48 kHz last 5.3 ms; this is not the whole latency from key to speaker.** That one needs a physical measurement. Long attacks of the pads also change when the sound starts; the attack time is always shown in the header.

To try it: choose INIT with A/B, take fader 1 to its minimum, use the speaker or the jack, play single notes and then chords. If there are dropouts, raise AUDIO BUFFER in the SET page. To keep a custom firmware routing or Bluetooth, set `BRICKTABLE_AUDIO_DEVICE=default` in the launcher. The same variable also accepts a specific ALSA name.

The log `Apps/BrickTable/bricktable.log` holds the SDL version, the device and format obtained, the period of the callback and, when available, the ALSA `hw_params`. It adds the longest DSP time, long gaps between callbacks, the wait of MIDI events and overflows. These counters **do not measure the delay to the DAC**. Do not change the card from a computer while the app is running.

## Two sounds

The sound of the pads is a second complete `BTSynth` (`BTPerform.pads`), with its own effects, LFOs and tables: drive and compressor are not linear, so if they were shared the pads would change the held note. While `apart` is 0 the pads use the engine of the keys and the second one stays still. `bt_perform_render` adds the two before the final limiting (`bt_render_raw`), as a single engine would. `strike` shares out the 16 voices. Tables already read by one engine are copied to the other without reading the card again. It costs 6.5 MB of memory.

## Checks

### 0.23.0

- The engine does not change: texts, names of files, folders and tables, documents.
- `test` and `test-app`: no errors. Not tried on the console yet.

### 0.22.1

- The engine does not change: only the presets of the package, texts and documents. `test-app` now uses the FILTER presets and one preset for each included table.

### 0.22.0

- The stick pushed down raises the chorus (`sweep` in `BTThrow`), without a second effect: it comes in when the line is full, 21 ms, otherwise it would make a step. The thrown reverb is gone: 0.3 MB less per engine.
- With the stick at rest the samples are the same as in 0.19.0, bit for bit, on the 96 presets.

### 0.21.0

- L3 acts on release (`INNER`); held for 600 ms it is `LEARN`. In the preset menu it stays immediate, because there is nothing to assign there. Opening the menu with L3 down cancels it.
- Knob 5: VOLUME. Files with `banks` below 3 lose the assignment of CC 93 only if it was CHORUS, the old default.
- `test-app`: Learn tried in EQ, SEQ, PAD, ARP, SET and WAVE, on a pad, while playing and while writing: 0 errors.

### 0.20.0

- `stick` is now drive / low cut and delay / reverb. The thrown delay and reverb are in `BTThrow`, apart from those of the preset: what was thrown goes on after the release without touching DELAY MIX and REVERB. It costs 1.3 MB per engine.
- With the stick at rest the engine gives the same samples as 0.19.0: 96 presets, random notes, the same result bit for bit on the Mac and **on the console**, and the same CPU. On the console, with 16 voices of the INIT preset: 7.6 % at rest, 7.8 low cut, 8.0 delay, 8.3 drive, 8.7 delay and drive together, 8.8 reverb.
- In the test every gesture is heard, after the release the energy is back within 2 %, the tails fade and the engine goes back to rest.

### 0.19.0

- R1 and R2 transpose, L2 changes folder and inversion: `shoulder` and `trigger_command`. The repeat (`sliding`) now works for a button too, R1; it stops on release, or if what the button controls changes.
- Sticks and clicks swapped: `lean[0]` (left) is cursor, expression and modulation, `lean[1]` (right) filter, morph, bend and neighbouring pad. `INNER` is L3. The engine does not change.
- `test-app`: 0 errors, also with R1 and R2 held together and changing page with R1 held. Delay of the pads on the Mac 2.8 ms on average, 5.1 at most.

### 0.18.0

- Sticks in `apply_sticks`: four values in `touch` (bend, modulation, neighbouring pad, expression). The axis of the left stick changes only if the other one exceeds it by 4000 out of 32767.
- Expression is in `render_voice` and concerns only the voices started by a pad (`v->pad`): up, gain to 1.8 and CUTOFF to +2 octaves; down, squared gain to 0 and −2 octaves. It goes through the same smoothing as the other gestures.
- In the test the keys stay equal within 2 % of energy, the pads reach zero and come back as they were. Not tried on the console yet.

### 0.17.0

- The buttons are read in three functions of `app.c`: `button_command`, `shoulder` (R1) and `trigger_command` (L2, R2). They depend on the page, the menu, the writing of the phrase and the pads played from the console. The `INNER` command (R3) chooses in `action` according to the page.
- `app.play` counts only in the PAD page: while playing, the D-pad is notes and the page does not change.
- `test-app` drives the app with a virtual joystick over the whole new map: 0 errors. Delay from button to note on the Mac 3.2 ms on average, 6.1 at most.

### 0.16.2

- A session of 21 minutes counted 4175 dropouts and a single `underrun` line from ALSA. With 16 voices the callbacks came in pairs: a wait of 9.4 ms, then 1.3.
- Cause: if ALSA recovers from an underrun with a block half written, SDL writes only the rest, and from then on the writes end off the boundary of the periods. If the offset is shorter than a callback, the thread wakes up every two periods. Reproduced on the console by shifting the writes by 32 frames. The output does not run dry: the reserve on waking goes from 6.7 ms on average to 2.7.
- At the start the audio thread woke up about four times per block, and reading the position of the driver often can give an underrun even without delays: at least three in 200 s. After the first recovery of ALSA it wakes up once. Why it does so is deduced, not read in the kernel source.
- Remedy (`audio_callback`): at the start, after an underrun or after four pairs, at the fourth silent callback the thread waits 2 periods + 3 ms. The output runs dry while there is only silence, and starts again from a whole block.
- Dropouts are counted from `snd_pcm_recover`, with `snd_lib_error_set_handler`. The deliberate restart does not count. Outside Linux the estimate from the timings remains.

| Console, 16 voices, output muted | Before | After |
|---|---:|---:|
| Offset of 32 frames: dropouts reported, none real | 969 | 0 |
| The same, after the first silence: smallest reserve on waking | 2.2 ms | 6.4 ms |
| 479 callbacks made too long on purpose: dropouts counted | not measured | 479 |
| 240 s without disturbance: dropouts / pairs | not measured | 0 / 0 |

- Limit: with a note in HOLD silence does not come, and the restart waits. **Not tried**: the MiniLab connected (it uses the port of adb) and listening to the restart.

### 0.16.1

- Turning the screen back on within 2 s of the last drawing started only the partial redraw of the indicators, on a screen just cleared; every partial redraw put off the complete one. `screen(0)` now always asks for it. `test-app` reproduces it: it failed before, it passes now.

### 0.16.0

- Without SIDECHAIN 1 and 2 and VOLUME the engine gives the same samples as 0.15.2: 96 presets with UNISON 1, 3 and 5, random notes, bend, morph and LFOs, the same result bit for bit on the Mac.
- The saved values of SHAPE and DEST keep their meaning: the new entries use values that could not be chosen before (`bt_lfo_shape`, `place`).
- SIDECHAIN 1 on VOLUME, 120 BPM, 1/4, DEPTH 100 %, on the sound: below 5 % in the first 10 ms from the beat, half level after 200 ms, above 97 % after 400 ms, no step between one sample and the next. Of SIDECHAIN 2 the curve is verified. Tried **by measurement, not by ear**.
- Inversions: `chord_turn` takes each voice to the next note of the chord, so an open chord stays open; the ninth stays still. CLOSE (`turn_of`) chooses the inversion with the smallest sum of the distances between each note and the closest one of the other chord, both ways, compared to the first pad of the row. On a tie the one closest to the root position wins.
- The tests check every scale, kind of chord, octave and inversion: same notes of the chord, from the bass up, within the MIDI limits. Also the change with the pad held, without stuck notes. Not tried on the console yet.

### 0.15.2

- Two sounds together have nothing to do with the red square: in 300 s of real use with two presets the longest block is 2575 µs out of 5333. The dropouts recorded in the last three sessions all fall, to the hundredth of a second, on `USB disconnect` in the kernel log.
- Cause: the firmware starts the kernel with `console=ttyS0,115200 loglevel=8`. Each line of about 100 characters keeps the serial port busy for 9 ms, with interrupts off on the core that writes it. If it is the first one, the interrupt that asks for more audio (`dma-controller`) waits, and the reserve is two blocks, 10.7 ms.
- `launch.sh` sets the console level to 1 (`/proc/sys/kernel/printk`: `dmesg` stays complete) and moves that interrupt to the third core. The previous values are in `/tmp/bricktable-kernel.state`: they come back on exit, or at the next start after a killed session.
- Test on the console: 10 s of silence with SDL, blocks of 256, a thread like the one of the app, kernel messages (`sysrq m`) written by the first core every 1.2 s:

| Kernel console | Audio interrupt | Longest wait | Dropouts |
|---|---|---:|---:|
| 8, as it was | first core | 41.5 ms | 20 |
| 8 | third core | 27.0 ms | 5 |
| 1 | first core | 6.6 ms | 0 |
| 1 | third core | 6.3 ms | 0 |

- With the internal memory read continuously and the console at 1, two tests of 20 s: longest wait 8.2 and 6.6 ms on the first core, 6.3 and 6.5 on the third.
- Really unplugging the keyboard with 0.15.2 is **not tried yet**. In the log, `Kernel console` and `Audio interrupt` say whether the two settings were accepted.

### 0.15

- Engine of the keys identical to 0.14.1: 96 presets with UNISON 1, 3 and 5, random notes, bend, morph and LFOs, the same result bit for bit **on the console**.
- UNISON computed in a single pass (`oscillators`). On the console, µs per block of 256 (5333 µs), heaviest sound with UNISON 5, three or more alternated tests:

| 16 voices | Before | After |
|---|---:|---:|
| Keys, no effects | 823 | 602 |
| Keys, all the effects | 1005 | 784 |
| 8 keys + 8 pads with two sounds, no effects | 868 | 625 |
| 8 keys + 8 pads with two sounds, all the effects on both | 1276 | 1028 |

- The held note does not change by one sample, whatever the pads do. Random events: never more than 16 voices, limited output, no stuck notes.
- The delay of the pads of the console while the tables of the neighbouring presets are read is **not measured**: to be safe, reading waits a second after the last hit.

### 0.14

- With FILTER TYPE, EQ LEVEL, SWING and TUNING at their initial values 110 presets give the same samples as 0.13.
- The four curves of the filter are measured on the sound: less than 0.05 dB from the formula.
- On the console, at 1.0–1.4 GHz and with 16 voices: on average 13 % of the time of a block of 256, 27 % for the heaviest sound. The isolated glitches of about 16 ms seen in 0.13 are therefore not computation; the cause was not proved then (see 0.15.2). They do coincide with two cores out of four being off: the earlier sessions have none, and all the interrupts are on the first core. Now `launch.sh` turns the cores on. In the log each `GLITCH` line says whether the thread was working (cpu close to the time it took), was waiting for the card (first number of `pages`) or for memory (second), or was suspended.
- `BRICKTABLE_AUDIO_CPU0=1` leaves the first core to the audio thread too.
- Tables: `bt_import_wav` reads only the 8 frames in use (`bt_table_frame`). On 103 tables of the card, with an empty cache: average from 32 to 20 ms, longest from 86 to 30 ms, contents identical bit for bit.
- `-flto` in the executable for the console: worst case of the engine from 1032 to 994 µs per block (three alternated tests). Of 110 presets 96 are identical, the others differ by 2·10⁻⁷ at most, below the step of the 16 bit output.
- `load_tables` and `phrase_scroll` take the audio lock only when there is something to do.
- The log separates the drawing time into CPU and `present`, counts the tables read and gives the times of the glitches on the clock of `dmesg`. The log of a killed session ends up in `bricktable-prev.log`.

### 0.13

- With the filter envelope at its default values the engine sounds like 0.12: 98 presets compared sample by sample, largest difference −50 dB on a single one.
- Retouched and new presets: volume matched within 0.15 dB and colour over time checked **by measurement, not by ear**.

### 0.12

- With COMP and REVERB at zero and the delay free the engine gives the same samples as 0.11.
- Length of the reverb measured at 48 and 96 kHz; a tail that fades completely.
- Retouched presets: volume matched **by measurement, not by ear**.
- Cost on the Mac: reverb like 2.1 voices, COMP like 0.8, all the effects together like 7.3. Not measured on the console yet.

### 0.11

- With DRIVE at zero and a flat EQ the engine gives the same samples as 0.9.4, preset by preset.
- Curves of the EQ: at most 0.05 dB between computed and measured.
- Retouched presets: volume matched **by measurement, not by ear**.
- Cost on the Mac: DRIVE like 2.3 voices, EQ with five bands like 3.2, all together with an LFO like 6.

### 0.8

- Tests of the engine, of the importer (including 3000 damaged files), of the pads, the arpeggiator, the settings, the two LFOs and the folders, also with AddressSanitizer and UndefinedBehaviorSanitizer.
- Every control, preset menu included, tried on the Mac with a virtual joystick.
- Presets: volume matched and effect of each LFO checked by measurement, **not by ear**.
- Settings and personal presets of 0.7 read without differences.
- 0.7 on the TrimUI: almost 8 minutes, one audio dropout at the start, CPU from 39.2 to 37.9 °C.
- Not tried on the console yet: preset menu, R3, L3 and second LFO.
