# Changelog

Measurements and checks are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## 0.23.0

- **Everything is in English**: screen, display of the MiniLab, log, documents, sources.
- Names that change on the card: personal presets are in `Presets/USER.txt` and the first personal folder is USER; the folders RHYTHM, EVOLVE and FILTER; the tables VOICE, ORGAN and CHOIR; the files in `Tables/AKWF`. Presets and settings saved by earlier versions look for the old names, and need to be converted.
- Sound and controls do not change.

## 0.22.1

- The package holds only presets that use the included tables: the 96 built-in ones and the 12 of FILTER.
- BrickTable has a licence: **GPL-3.0-only**. The text is also in the folder of the app.
- Sound and controls do not change.

## 0.22.0

- Right stick **↓**: **chorus** instead of the reverb, on every screen except while you play the pads with the console. When you release it the sound goes back to what it was. Delay, low cut and drive do not change.

## 0.21.0

- **MIDI Learn is L3 held, in every page**: now in PAD, SEQ and EQ too, on a single pad, while you play the pads and while you write a phrase. Hold it again, or move the cursor, to cancel.
- A **short click of L3** is the alternative view: pads to play, writing the phrase, spectrum. In the pages that have none it does nothing.
- **Knob 5** of the MiniLab, in the ARTURIA program, is the **volume** instead of the chorus. It also changes in saved settings, if it was still on the chorus; the chorus can be assigned again with MIDI Learn.

## 0.20.0

The right stick no longer moves filter and morph, which stay on the knobs of the MiniLab. On every screen, except while you play the pads with the console:

- **↑** sends the sound into the **delay**, **↓** into the **reverb**. When you release it the sound is dry again, and what you threw fades on its own.
- **←** removes the **lows**, **→** adds **drive**.
- The further you push, the more effect you hear; diagonally two of them join. The preset does not change.

R3 is still HOLD.

## 0.19.0

Transposition buttons together on the right, sticks swapped:

- **R1 / R2** transpose by a semitone up / down: the keys, and in the PAD page and while playing the pads, the pads. Held they go on.
- **L2** goes to the next folder of presets; in the PAD page the one of the pads, on a pad the inversion, and while playing the pads the inversion of the last one.
- **Sticks and clicks swapped everywhere.** The left one is the cursor and **L3** what is inside the page; the right one filter and morph and **R3** HOLD.
- While playing the pads the left one is timbre (expression, LFO1) and the right one pitch (bend, chord of the neighbouring pad). SELECT + L3 range of the bend, SELECT + R3 how many pads it moves by.
- In the preset menu and while writing a phrase R1, R2 and L2 stay as they were.

## 0.18.0

While playing the pads from the console the two sticks have one task each:

- **Left, pitch**: ↑ / ↓ bend, ← / → the chord of the neighbouring pad. One direction at a time, so they do not mix.
- **Right, timbre**: ↑ / ↓ **expression**, new: volume and CUTOFF together, from louder and brighter down to silence, for the pads only. ← / → how much LFO1 moves, as before.
- **L3** is HOLD, as in the other pages. How many pads the stick moves by is chosen with SELECT + L3.

## 0.17.0

A new button map, the same everywhere:

- **START** opens and closes the preset menu. It used to be a click of R3.
- **R3** is what is inside the page: in PAD you play the pads with the console, in SEQ you write the phrase, in EQ the spectrum, in the others MIDI Learn. Holding R3 is gone.
- **SELECT** saves the preset, as L2 did; in SEQ the phrase. Held alone it brings it back as it was, or brings back the preset.
- **L2 / R2** transpose the keys; in the PAD page the pads.
- **R1** goes to the next folder of presets; in the PAD page the one of the pads, and on a pad the inversion.
- In the preset menu L2 creates a folder or moves, R3 twice deletes, SELECT saves the sound there. While writing a phrase L2 twice clears it, SELECT saves it, R3 ends.
- While you play the pads START opens their menu, SELECT + R3 changes the range of the bend. There is no longer a PARAMETERS mode: it is the PAD page.
- GLIDE is an entry of the PAD page and always counts, also when you play only from the MiniLab. It used to count only in pad mode: **if you left it on, you now hear it outside too**. PAD VELOCITY and FIXED VALUE are a single entry.
- Gone: locking the controls, turning the screen off and saving the settings by hand. They are saved when you leave and when you save a preset or a phrase.
- MIDI Learn can no longer be used in the EQ and PAD pages; assignments already made stay.

## 0.16.2

- Audio: after a dropout, or right from the start, the console could ask for the blocks of sound in pairs instead of one at a time. With many voices less than half of the reserve was left, and notes came up to 4 ms later. Now the app notices, and at the first silence it restarts the audio properly. No extra delay while you play.
- The red square and the count in the SET page come from the real dropouts reported by ALSA, no longer from an estimate that gave false alarms.

## 0.16.1

- Turning the screen off and on again at once, while something was moving, left only voices, CPU and temperature. Now everything comes back.

## 0.16.0

- LFO: two new shapes, SIDECHAIN 1 and SIDECHAIN 2. They drop at once at the start of each cycle and rise again along a soft curve, like a compressor driven by the kick. The second one rises faster.
- LFO: new destination VOLUME, which moves the whole output, effects included. It is for the sidechain and, with the other shapes, for tremolo.
- Pads: chord inversions. **R1** goes to the next one, on the pad under the cursor or, while you play, on the last pad played. The pad shows the bass note, for example `C/E`.
- Pads: INVERSIONS on CLOSE chooses on its own the inversions closest to the first pad.
- In pad mode the tap tempo moves from R1 to **SELECT + X**. With the cursor on a pad the lock is SELECT + R1.
- PAD ROOT and PAD OCTAVE are a single entry, FIRST PAD. MIDI Learn no longer assigns them from there; assignments already made stay.
- Presets and settings saved before sound the same.

## 0.15.2

- Red square: plugging or unplugging the USB keyboard, and in general any system message of the console, could interrupt the sound for a few milliseconds. `launch.sh` now keeps those messages from blocking the audio, and on exit it puts everything back. In the test on the console, with continuous messages: from 20 dropouts in 10 seconds to none.

## 0.15.1

- The title at the top is always the preset of the keys, in pad mode too. The preset of the pads is below it, in orange. The same on the display of the MiniLab.
- A / B always change the preset of the keys: alone in PARAMETERS, with SELECT in pad mode. The sound of the pads is chosen with R1 in PARAMETERS, which changes folder, from the list (R3) or from PAD SOUND.
- Pad mode: L1 held raises the pads of the MiniLab too, not only those of the console.
- L2 / R2 transpose the pads in PARAMETERS too. There the preset of the keys is saved with SELECT + L2.
- Three more button maps: SEQ page, EQ page, typing a name.

## 0.15.0

- The pads can have a preset of their own, different from the one of the keys. In pad mode: SELECT + A / B changes it, SELECT + R3 opens the list. There is also PAD SOUND in the PAD page, where AS THE KEYS removes the separate sound. Until you choose it the pads sound as before.
- PAD VOLUME, in the PAD page: from -24 to +12 dB compared to the keys, when the pads have a sound of their own.
- HOLD also keeps the notes played by the keys, not only ARP and SEQ: hold a note, hold R3 and play the pads over it. New notes of the keys replace the held ones; the pads are never held. **If you had HOLD on with arpeggiator and sequencer off, you now hear the notes stay: L3 turns it off.**
- Pad mode: START goes from the pads to the parameters and back, while the held note goes on. There A / B and R1 / R2 change preset and folder of the pads. **START no longer changes the speed of LFO1**, which is already on its knob.
- SELECT + D-pad ← / → sets the tempo by 1 BPM from any page. It used to change page, like ↑ / ↓.
- Writing a phrase: R1 accent, R2 doubles the phrase, L3 repeats the previous note, SELECT + D-pad transposes the phrase or moves it by a step.
- List of presets: R1 / R2 jump by 10, the right stick ↑ / ↓ changes folder.
- In pad mode, in the list and while writing, lock and screen are SELECT + R1 / R2.
- Manual: a button map for each mode, in [docs/maps](docs/maps).
- In pad mode SELECT + L3 turns HOLD on and off. HOLD appears at the top of every page when it is on.
- SELECT + START restores only the assignments of the knobs. It used to reset the chosen phrase, buffer, bend, glide and movement of the stick too.
- A lighter engine on the console: about 20 % less for sounds with UNISON 5, without changing one sample.

## 0.14.1

- With the sequencer on and an empty phrase the keyboard and the test note were silent. Now they play as usual. The fault was there before 0.14.

## 0.14.0

- FILT: FILTER TYPE, low pass, band pass, high pass or notch, with the curve in the graph.
- EQ: EQ LEVEL, ±12 dB after the bands, to make up for what they raise.
- ARP: SWING from 50 to 75 %, for SEQ too. Triplet steps stay straight.
- SET: TUNING, the A from 430 to 450 Hz.
- SELECT held brings the preset back as it was saved, undoing the changes to the sound.
- With the initial values the presets sound exactly as in 0.13.
- SEQ: the first step lasts as long as the others; it could be up to 2.7 ms shorter.
- Red square: it now means that the sound was really interrupted, and it goes off after 5 seconds. It used to stay on for a single delay, even an inaudible one. The count is in the SET page, on AUDIO BUFFER.
- After RetroArch has been used the firmware can leave two cores out of four off until the next restart: BrickTable turns them on while it is open.
- Audio better protected from the delays of the system: while there is sound the log is no longer written to the card, the code of the sound stays in memory and its thread keeps away from the core of the interrupts. The log records what was happening at each glitch.
- Large tables load sooner: only the 8 frames needed are read from the card (worst case from 86 to 30 ms).
- An engine 3.5 % lighter.

## 0.13.0

- The filter has a complete ADSR, independent from the one of the volume. Sounds saved before sound as before.
- In the DAW program of the MiniLab the faders set the filter ADSR (DF1–DF4); in ARTURIA they stay on the volume ADSR.
- New AMP page, before FILT: volume ADSR, VELOCITY (which was in SETUP) and PAN, with the output level of the L and R channels.
- PAN is also a destination of the two LFOs. It is saved with the preset; earlier ones are at the centre.
- HOLD (L3) always says HOLD ARP AND SEQ: it counts for both, and that is its name in the ARP page too.
- FILT holds the filter only: cutoff, resonance, its envelope and how much it moves. Tables, unison and glide stay in WAVE.
- SETUP is now called SET.
- DEST of the LFOs: all the bands of the EQ can always be chosen, those that are off too (the bottom line says if they must be turned on), and the bar reaches the end.
- FILTER folder of presets: 12 new sounds built on the filter envelope.
- 26 built-in presets retouched to use it (pads, strings, brass, leads, a few basses), at the same volume. Personal presets do not change.
- The console does not go to standby while BrickTable is open.
- The app is in the folder `Apps/BrickTable` and the executable is called `bricktable`. The environment variables start with `BRICKTABLE_`.

## 0.12.4

- D-pad ↑ / ↓ reversed: ↑ goes to the previous page, ↓ to the next one.
- WAVE is the first page, OSC the second.
- The WAVE page draws the two whole wavetables in perspective, with the frame at the current position highlighted.
- No more waveforms in FILT, MOD1 and MOD2: FILT shows the response of the filter and the envelope, MOD1 and MOD2 their LFO at full width.
- New icon, in the format of the TrimUI Brick Pro apps.

## 0.12.3

- Second bank of knobs in the DAW program of the MiniLab (Shift + Pad 3): drive, filter envelope, LFO2, reverb, mix, detune, delay feedback. On the screen they are D1–D8, and they can be reassigned with MIDI Learn. The faders stay on the ADSR.
- While you hold Shift on the MiniLab the display shows its functions: BrickTable writes again only after you release it.
- Text on the display of the MiniLab in the DAW program too: BrickTable notices when the MiniLab changes program and introduces itself again.

## 0.12.2

- Text on the display of the MiniLab in the ARTURIA program too: it used to be written only for the DAW program.
- Knobs and faders of the MiniLab do the same things in the ARTURIA and DAW programs, including those assigned with MIDI Learn.
- The display also shows the pattern of the arpeggiator and the sequencer while you change them. MINILAB TEXT has two values, OFF and ON.

## 0.12.1

- At the top right: CPU used for the sound, current and highest temperature, and a red square that stays on if the CPU could not keep up even once.
- When only these values or the level move, only that part of the screen is redrawn.

## 0.12.0

- COMP in the FX page: one-knob compressor.
- REVERB and REVERB TIME: stereo reverb from 0.4 to 8 seconds, with dry lows.
- DELAY SYNC: the delay follows the BPM, from 1/32 to 1/2 with triplets and dotted ones.
- The FX page no longer shows the waveforms: twelve parameters are there instead, all on the same screen.
- Built-in presets retouched with COMP and reverb, at the same volume. Personal presets do not change.

## 0.11.0

- DRIVE in the FX page: WARM, HARD, FOLD. Clean below 150 Hz, compensated volume, saved in the preset.
- New EQ page: five bands, seven types, curve and spectrum in real time. X turns the spectrum on and off.
- MOD1 and MOD2 can move DRIVE, frequency and gain of the EQ bands.
- 67 built-in presets use DRIVE or EQ, at the same volume. Personal presets do not change.
- VELOCITY moved from FX to SETUP.
- Fixed: START on MINILAB TEXT started a MIDI Learn without a destination.

## 0.10.0

- New SEQ page: phrases of up to 128 steps, played by holding a key and transposed to it, exactly or in scale.
- Phrases are MIDI files in the `Phrases` folder. They can also be written on the console, step by step, with the keyboard.
- Encoder of the MiniLab: Shift + click turns the sequencer on, Shift + turn goes through the phrases. The tempo stays on X and in SETUP.
- Text on the display of the MiniLab 3, set in SETUP. To be verified on the controller.
- The FILTER page is now called FILT.

## 0.9.4

- Pad mode: L3 changes the distance of the left stick on notes already down too. It used to count only from the next note.

## 0.9.3

- Pad mode, controls moved: L3 chooses the distance of the left stick, R3 (short click) the range of the pitch bend, R1 is the tap tempo.
- Pad mode, START changes the division of LFO1, from 1 bar to 1/32.
- In pad mode L3 no longer does ARP HOLD and the click of R3 no longer opens the preset menu: they belong outside this mode.

## 0.9.2

- Pad mode: the SELECT + L3 combination is gone. The left stick sideways always moves the filter.
- `settings.cfg` no longer has the `left` line; if there is one, it is ignored.

## 0.9.1

- Pad mode, left stick: up and down takes the note or the chord to the next or previous pad; START chooses the distance, from 1 to 7 pads. Sideways it moves filter, morph or resonance (SELECT + L3).
- Pad mode, SELECT: glide between the pads in time with the preset, from 1/32 to 1/2. Panic moves from START to SELECT + START.
- Outside pad mode the D-pad is swapped: ← and → change the value, ↑ and ↓ the page. In the preset menu it does not change.
- `settings.cfg` has three new lines: `slide`, `shift` and `left`. Earlier files are still valid.

## 0.9.0

- Pad mode: both sticks do pitch bend (up and down) and modulation (right and left, neutral at the centre). R1 chooses the range from 1 to 24 semitones, L2 and R2 transpose the pads by a semitone. The normal functions of L2, R1 and R2 stay with SELECT.
- The second row of pads, L1 on the console or bank B on the MiniLab, is always exactly an octave above the first. It used to continue the scale from the next degree. The chromatic scale does not change.
- `settings.cfg` has a new line, `bend`. Earlier files are still valid.

## 0.8.9

- The app is called BrickTable. Folder on the card, name of the program and format of the files do not change, so presets and settings are still valid.

## 0.8.8

- The clicks of the sticks are swapped too: R3 opens the preset menu and, held, pad mode; L3 controls ARP HOLD.

## 0.8.7

- Sticks swapped: the left one moves morph and filter, the right one the cursor. The L3 and R3 clicks do not change.

## 0.8.6

- Pad mode, holding L3: D-pad and Y X B A play pads 1–8, with L1 held 9–16, always at a fixed velocity. In this mode Panic is on START.
- The preset menu opens when L3 is released.
- The log reports the drawing time of the screen.

## 0.8.5

- Y is Panic in the preset menu too: new folder, move and cancel go to SELECT.

## 0.8.4

- Y is only Panic again, everywhere. The chord of a pad is restored by holding it; SELECT + Y on the pads is gone.

## 0.8.3

- PAD page, with the cursor on a pad: Y brings it back to the chord of the scale; SELECT + Y twice brings them all back.

## 0.8.2

- R3 controls ARP HOLD. The arpeggiator is turned on with the click of the encoder or from the ARP page.

## 0.8.1

- Encoder of the MiniLab: turning it chooses the pattern of the arpeggiator instead of the preset. Click and Shift + turn do not change.

## 0.8.0

- **Two LFOs**, pages MOD1 and MOD2, with SHAPE (6), DIR (4) and destinations A, B, A+B, A/B opposite, filter, pitch. A wavetable position taken by one LFO is closed to the other.
- **Preset menu** with L3: read-only factory folders; personal folders and presets to create, rename, move and delete.
- **R3**: arpeggiator on/off in 0.8, ARP HOLD since 0.8.2.
- **Presets revised**: each preset has two LFOs with a role. LFO1 is the gesture (knobs 3 and 4, mod wheel), LFO2 the continuous movement. 32 new ones: RHYTHM and EVOLVE.
- VELOCITY moved from the MOD page to FX.
- Personal presets and settings of 0.7 stay identical.

## 0.7.0

- **LFO SYNC** in the MOD page: LFO RATE free in Hz or tied to the tempo, in 16 divisions from 4 bars to 1/32. It is saved with personal presets.

## 0.6.0

- **Controls**: left stick for the cursor in 4 directions; right stick for morph and filter; D-pad ←/→ for the pages and ↑/↓ for the value.
- **Chords for a single pad**: 20 kinds with fixed intervals, plus SCALE and NOTE. The cursor goes up from the parameters to the pads.
- **AUDIO BUFFER** in the SETUP page.
- **Personal presets**: L2 saves them in the USER group, each with its tempo.
- **Tempo** in the SETUP page, with tap tempo on X.
- **Rear buttons**: L1 test note, L2 save preset, R1 lock, R2 screen.

## 0.5.0

- **Chords with one pad**: eight kinds, built on the chosen scale.
- **Velocity of the pads**: TOUCH or FIXED, from 1 to 127.
- **SETUP page**: transposition of the keyboard, MIDI channels, note of the first pad, and the 25 keys with their real notes.
- **Transposition**: it now concerns the keys only. SELECT + D-pad up/down changes it from any page.
- **Fixed**: with the synth at rest the waveform was still that of the previous preset.
- **New files**: `bank.c` (presets from files).

## 0.4.0

- **Crackles**: in the test of 0.3 the audio was interrupted 68 times in 22 minutes. Now blocks of 256 samples, clock between 1.0 and 1.4 GHz, real-time priority, drawing of the screen apart from the engine. No more steps when preset, table or voice change.
- **Controls**: right stick for the pages; left stick for morph and filter, going back to the centre; rear buttons only to set up the app (save, screen, buffer, lock).
- **Wavetable library**: reads the WAV files of `Tables` and of its subfolders. It loads a table only when it is needed. 20 CC0 tables included.
- **Fixed**: resonance now follows the knob on a note already held too.
- **New files**: `import.c` (library), `make_akwf_tables.py` (included tables).

To be verified on the TrimUI: crackles, temperature, sticks, L2/R2, turning the screen off, encoder.

## 0.3.0

- **Power**: screen redrawn only when it changes; audio engine still in silence; slow computations done every 16 samples; more compact tables; clock limited by `launch.sh` and restored on exit; a shorter log.
- **Arpeggiator** (ARP page): keys only, timing exact to the sample.
- **Pads in scale** (PAD page): channel 10, notes from 36; 16 scales, root and octave. Independent from the arpeggiator.
- **Controls**: MiniLab for playing live, faders always on the ADSR, knob 8 on Delay mix, encoder for preset, BPM and arpeggiator, no jumps in value.
- **Sound**: 12 tables, unison, mono with glide, filter envelope; 32 new presets.
- **New files**: `tables.c` (tables), `perform.c` (pads and arpeggiator).

Measurements on the Mac, in millions of instructions per second of audio, with code generated for Cortex-A53: silence 23.3 → about 0; 4 voices 59 → 20; 8 voices 95 → 43; 16 voices 167 → 77.

Temperature and latency on the TrimUI: to be measured.

## 0.2.0

- MiniLab 3 profile: knobs CC74/71/76/77/93/18/19/16; ADSR faders CC82/83/85/17.
- CC, value, channel and destination visible outside the page of the parameter too; unassigned CCs pointed out, and the profile can be restored.
- Migration of the 0.1 settings, keeping the customisations that differ from the earlier defaults.
- S16 stereo path asking for 128 frames, explicit negotiation, attempt at the internal ALSA codec, and fallback.
- Single producer/consumer MIDI queue, processed by the callback; the reader never waits for the audio rendering.
- Formatting and I/O out of the callback; diagnostics of the timings and of the actual specifications.
- Panic of the effects without clearing large buffers during a Program Change.
- Bank of 32 original presets, first eight indices kept.
