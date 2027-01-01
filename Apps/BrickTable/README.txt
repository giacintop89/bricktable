# BrickTable 0.23.0

Standalone wavetable synth for the TrimUI Brick Pro with the original TrimUI OS firmware, made for the Arturia MiniLab 3 over USB MIDI. The engine, the harmonic tables and the presets are its own.

## Installation and first use

1. Copy the `Apps/BrickTable` folder into the `Apps` folder of the microSD card, keeping this structure: `Apps/BrickTable/launch.sh`.
2. Eject the card from the computer and leave the USB Storage mode of the TrimUI.
3. Connect the MiniLab 3 with a data cable to the **rear HOST** USB-C port of the Brick Pro. The bottom port is for charging and for connecting the console to a computer.
4. Open **Apps → BrickTable**. When the controller is found, `USB MIDI: midiC...` appears.
5. On the MiniLab 3 choose the **ARTURIA** program with Shift + Pad 3. **DAW** is the second bank of knobs.
6. Play the keyboard. The volume also follows the audio settings of the console; the output is the audio output of the TrimUI.

The channel starts as OMNI, so it receives from every MIDI channel. The MiniLab 3 must send standard MIDI notes and CCs. To reassign the knobs use MIDI Learn; with a USER template, set the controls to absolute CC 0–127 in MIDI Control Center.

## Controls of the TrimUI

The complete maps, one for each mode, are in [docs/maps](maps):
[normal](maps/1-normal.png), [PAD page](maps/2-pad-page.png), [playing the pads](maps/3-playing-pads.png), [SEQ page](maps/4-seq-page.png), [writing a phrase](maps/5-writing-phrase.png), [EQ page](maps/6-eq-page.png), [preset menu](maps/7-preset-menu.png), [typing a name](maps/8-typing-name.png).

| Control | Action |
|---|---|
| Left stick | Moves the cursor in 4 directions. Held, it keeps moving |
| D-pad ↑ / ↓ | Previous / next page: WAVE, OSC, AMP, FILT, MOD1, MOD2, FX, EQ, ARP, SEQ, PAD, SET |
| D-pad → / ← | Raises / lowers the selected parameter; held it repeats, and speeds up after about a second |
| A / B | Next / previous preset; held it repeats |
| START | Opens / closes the preset menu |
| L3 (click of the left stick), short | The alternative view of the page: in PAD you play the pads with the console, in SEQ you write the phrase, in EQ you turn the spectrum on or off. In the other pages it does nothing |
| L3 held | MIDI Learn on the selected parameter, in every page: then move a knob. Hold it again, or move the cursor, to cancel |
| SELECT, pressed and released | Saves the preset of the keys, with its tempo: see *Personal presets*. In the SEQ page it saves the phrase |
| SELECT, held alone for almost a second | Brings the preset back as it was saved and undoes every change to the sound. The notes being played stop. Pads, arpeggiator and transposition stay. In the SEQ page it brings the phrase back as it was saved. It does not work while you play the pads from the console, in the menu, or while you write a phrase |
| R3 (click of the right stick) | HOLD on / off: the notes of the keys, the arpeggio or the SEQ phrase go on when you release the keys. The keys you press next replace them; the pads are never held. When it is on, HOLD is written at the top. Turning it off stops everything |
| Right stick ↑ / ↓ | Sends the sound into the delay / adds chorus |
| Right stick ← / → | Removes the lows / adds drive |
| X | Tap tempo: tap in time at least twice |
| Y | Panic: silences every voice and the tails of the effects (SELECT + START while you play the pads from the console). Held with the cursor on a pad, it brings its chord back to the scale |
| SELECT held + START | Brings the knobs of the MiniLab 3 back to their initial assignments and saves. The other settings do not change |
| SELECT held + D-pad ↑ / ↓ | Transposes the keyboard by a semitone |
| SELECT held + D-pad ← / → | Tempo −1 / +1 BPM, from any page; held it repeats |
| SELECT held + Y | Resets the transposition |
| SELECT held + A / B | Next / previous group of presets |
| MENU / HOME | Leaves and saves the settings |

The settings (current sound, pads, arpeggiator and MIDI assignments) are saved on their own when you leave, and every time you save a preset or a phrase.

The right stick is a gesture: the further you push, the more effect you hear. When you release it the sound goes back to what it was, and only the repeats of the delay remain. It does not change the preset, and it works even when the preset has those effects at zero. Diagonally it joins two of them.

- **Delay**: its time comes from DELAY TIME and DELAY SYNC, in the FX page. The repeats fade on their own.
- **Chorus**: it adds to the one of the preset, and at the end of the travel it goes beyond 100 % of CHORUS. It widens the sound to both sides.
- **Low cut**: at the end of the travel it cuts below 500 Hz. When you release it the lows come back all at once.
- **Drive**: it adds to the one of the preset, with its DRIVE TYPE.

It acts on the sound of the keys. If the pads have a sound of their own, that one is not touched. While you play the pads with the console the right stick does something else: see below.

The rear buttons:

| Button | Action |
|---|---|
| L1, held | Test note, an A, to check audio and arpeggiator without a controller. In the PAD page it plays the pad under the cursor, or the first one |
| R1 / R2 | Transpose the keys by a semitone up / down; held they go on. In the PAD page they transpose the pads: it is the same value as FIRST PAD, so scale and chords follow. Notes already down do not change |
| L2 | Next folder of presets (BASE, CLASSIC, RHYTHM…), then it starts again. In the PAD page it changes the folder of the sound of the pads; with the cursor on a pad, its inversion |

In the preset menu and while you write a phrase the rear buttons do something else: see below.

### Playing the pads with the console (L3 in the PAD page)

In the PAD page press L3: the D-pad and the Y X B A buttons become eight pads, with the button written on each. Another L3 goes back to the parameters; a note kept by HOLD goes on. They let you play without the MiniLab, or together with it. They use the same scale, octave and chords as the pads of the MiniLab, even when PAD CHANNEL is OFF.

| Button | ← | ↑ | ↓ | → | Y | X | B | A |
|---|---|---|---|---|---|---|---|---|
| Pad | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| With L1 held | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 |

- **L1 held** raises the pads of the MiniLab too, both rows: by an octave, or by eight semitones with CHROMATIC. It counts for the pads you press while you hold it.
- The buttons of the console do not feel how hard you press: they play with the number of PAD VELOCITY. If it is TOUCH they play at 100: the number is written at the bottom when the cursor is on that entry.
- **The upper row is the same as the lower one, an octave above.** With seven-note scales the last pad below and the first one above are the same note. This is also true of bank B of the MiniLab. Only with CHROMATIC do the sixteen pads go on semitone by semitone, otherwise four notes would be left out.
- **The right stick is pitch, the left one is timbre.** When you release them everything goes back to what it was.
- **Right stick ↑ / ↓**: bend, up and down. It acts on everything that sounds, the keys of the MiniLab included; if the pads have a sound of their own, only on that.
- **Right stick ← / →**: takes the note to the one of the previous or next pad. With chords, each voice goes to the matching note of the previous or next chord, including the kind chosen for that pad. It acts on the pads only, not on the keys. Bend and neighbouring pad do not mix: the direction you push the most counts.
- **Left stick ↑ / ↓**: expression. Up, the pads become louder and brighter; down, softer and darker, all the way to silence. It moves volume and CUTOFF together (two octaves each way). It always acts on the pads only: a note of the keys kept by HOLD does not move, even with AS THE KEYS.
- **Left stick ← / →**: how much LFO1 moves. More to the right, less to the left until it stops; the speed does not change. It acts like the bend.
- **R3** turns HOLD on and off, as in the other pages.
- **R1 / R2** transpose the pads by a semitone up / down.
- **L2** goes to the next inversion of the last pad played, from the MiniLab too. If you are holding it, the new one sounds at once: see *Inversions*.
- **START** opens the preset menu to choose the sound of the pads.
- **SELECT** saves the preset of the keys. Held alone it does nothing, so the held note does not stop.

With SELECT held:

| Control | Action |
|---|---|
| A / B | Next / previous preset of the keys |
| X | Tap tempo: hold SELECT and tap X at least twice. LFOs in time, glide and arpeggiator follow it |
| Y | Resets the transposition of the keys |
| START | **Panic**, because here Y plays a note |
| L3 | Range of the bend: 1, 2, 3, 5, 7, 12 or 24 semitones. It only concerns the right stick of the console: the strip of the MiniLab stays at 2 |
| R3 | How many pads the right stick ← / → moves by: 1, 2, 3, 4, 5 or 7 (an octave in seven-note scales). It counts at once, for the notes you are holding too |
| D-pad | ↑ / ↓ transposes the keys, ← / → changes the tempo |

When the app starts the buttons are always commands.

### Another sound on the pads

The pads can play a different preset from the one of the keys, over a held note too:

1. Turn HOLD on with R3, play a note or a chord on the keys and release: it stays.
2. Go to the PAD page. The note goes on.
3. Choose the sound of the pads: L2 changes folder and the PAD SOUND entry goes through the presets one by one. Or press L3 to play and then START: in the menu A loads, L1 tries it, START closes.
4. Play the pads of the MiniLab or the buttons of the console.

- The large name at the top is always the preset of the keys. In the PAD page, if the pads have a sound of their own, its name is below it in orange. The same on the display of the MiniLab.
- In the other pages the pads keep their sound. A / B always change only the one of the keys; while you play the pads from the console, where they are notes, SELECT + A / B. Going all the way left in PAD SOUND you find **AS THE KEYS**, which removes the separate sound. It is saved with the settings.
- The sound of the pads can only be recalled: knobs, faders, strips and pedal of the MiniLab stay on the one of the keys. To edit it, load it on the keys, change it and save it with SELECT. SELECT always saves the sound of the keys, from the menu of the pads too.
- **PAD VOLUME**, in the PAD page, raises or lowers the pads compared to the held note. It does not touch the preset and it stays when you choose another one.
- Scale, octave, chords and velocity of the pads do not change with the preset. There is a single tempo, the one of the keys.
- There are 16 voices in all. When they run out, the pads take notes from the pads and never from those held by the keys: if these are 16, the pads do not sound.

### Preset menu (START)

The folders are on the left, the presets of the folder on the right. The **factory** ones are read only: BASE, CLASSIC, RHYTHM, EVOLVE and FILTER. The **personal** ones are yours: USER at first, then as many as you create, up to 32. While the menu is open the Arturia keeps playing. START closes it.

| Control | On the folders | On the presets |
|---|---|---|
| D-pad | Moves; → enters the presets | Moves; ← goes back to the folders |
| Left stick ↑ / ↓ | Previous / next folder | The same, staying among the presets |
| R1 / R2 | Up / down by 10 folders | Up / down by 10 presets |
| A | Opens | Loads the preset without closing: you can try many in a row |
| B | Closes the menu | Goes back to the folders |
| X | Renames the personal folder | Renames the personal preset |
| L2 | Creates a personal folder | Moves the personal preset: choose the folder and press A |
| L3, twice | Deletes the personal folder, if it is empty | Deletes the personal preset |
| SELECT | Saves the current sound in this personal folder | The same |

To type a name, up to 14 characters: stick or D-pad choose the letter, A types it, B deletes, START confirms, SELECT cancels, L3 closes the menu without saving. Y is still Panic here. Two presets cannot have the same name.

### Personal presets

SELECT saves the current sound, the two LFOs, the effects, the EQ and the tempo.

- Starting from a factory preset it makes a copy with a number: `ACID 303` becomes `ACID 303 2`. The original does not change. The copy goes to the first personal folder, or to the one open in the menu.
- Starting from a personal preset it updates it. If another personal folder is open in the menu, it makes a copy there.
- When you recall it, its tempo comes back too. Factory presets leave the tempo as it is.
- They are in the file `Presets/USER.txt`: copy it to keep a backup.

For MIDI Learn: select a parameter, hold L3 for a little more than half a second and move a knob. The assignments are saved when you leave. It works in every page, also on the chord of a single pad, while you play the pads and while you write a phrase; not in the preset menu. Some entries cannot be assigned, and the app says so: PHRASE, BASE KEY, STEP and LENGTH in SEQ, FIRST PAD, PAD VELOCITY, GLIDE, PAD SOUND and PAD VOLUME in PAD, BAND and SPECTRUM in EQ, AUDIO BUFFER and MINILAB TEXT in SET. An assignment concerns the CC number, on every channel the MIDI filter lets through. Sustain and system messages keep their function.

## Pads in scale (PAD page)

The pads of the MiniLab 3 send chromatic notes on channel 10: from 36 (C1) to 43 in bank A, from 44 to 51 in bank B (Shift + Pad 2). BrickTable turns them into the degrees of the chosen scale. The keyboard is not touched.

| Parameter | Meaning |
|---|---|
| FIRST PAD | Note of the first pad: the root of the scale with its octave, from C-1 to B6 (C3 = note 60, as on the MiniLab). One step is a semitone |
| PAD SCALE | Chromatic, major, minor, harmonic and melodic minor, dorian, phrygian, lydian, mixolydian, locrian, major and minor pentatonic, blues, whole tone, spanish, hirajoshi |
| PAD CHORD | OFF: one note per pad. Otherwise each pad plays a chord: see below |
| INVERSIONS | MANUAL: every chord starts from its root, except those you change. CLOSE: the app chooses the inversions closest to the first pad. See *Inversions* |
| PAD VELOCITY | TOUCH: how hard you hit counts. A number from 1 to 127: every hit has that strength. From TOUCH, → goes back to the number; beyond 127, or below 1, it goes back to TOUCH |
| GLIDE | Each pad slides from the one played before, in 1/32, 1/16, 1/8, 1/4 or 1/2, in time; OFF at first. It works for the pads of the MiniLab and of the console. It is saved with the settings, not with the preset. For the keys there is MONO GLIDE, in the WAVE page |
| PAD SOUND | AS THE KEYS, or a preset for the pads only: see *Another sound on the pads* |
| PAD VOLUME | From -24 to +12 dB compared to the keys, when the pads have a sound of their own |

The page shows the note of each pad. When you hit one, the bottom line shows for example `PAD D1 (38) > D#2  VEL 96`. If nothing appears when you hit a pad, that pad is sending on another channel: change PAD CHANNEL in the SET page.

### Chords with a single pad

With PAD CHORD each pad plays the chord built on its own degree, using the notes of the scale. In C major with TRIAD the pads give C, D min, E min, F, G, A min, B dim, C. The page shows the name of the chord on each pad.

| Kind | Notes |
|---|---|
| TRIAD | Root, third, fifth |
| SEVENTH / NINTH | Triad plus seventh, or plus seventh and ninth |
| SIXTH | Triad plus sixth |
| SUS2 / SUS4 | Second or fourth instead of the third |
| FIFTH | Root, fifth, octave |
| OPEN TRIAD | The third moved an octave above |

**A different chord for a single pad**

1. In the PAD page take the cursor to the pads with the left stick, going up past the first row of parameters. From there you can also hit a pad on the Arturia to select it.
2. Choose the chord with D-pad ← / →. L1 lets you hear it.
3. Holding Y for almost a second brings the pad back to the chord of the scale, without the inversion chosen by hand.

SCALE follows PAD CHORD. NOTE plays a single note. The other kinds have fixed intervals, even outside the scale: MAJ, MIN, DIM, AUG, MAJ7, 7, MIN7, MIN7B5, DIM7, MINMAJ7, MAJ9, 9, MIN9, 6, MIN6, ADD9, SUS2, SUS4, 7SUS4, 5. They also work with PAD CHORD OFF. On the screen the chords chosen by hand are green, those of the scale orange. They are saved with the settings.

**Inversions**

An inversion plays the same chord with another note in the bass. It lets you go from one chord to the next without leaps.

- **Automatic**: with INVERSIONS on CLOSE each chord takes the inversion closest to the one of the first pad of its row. In C major with TRIAD, F becomes C F A, G becomes B D G and A min becomes C E A.
- **By hand**: take the cursor to a pad and press **L2**. Each press goes to the next higher inversion, then starts again from the lowest: INVERSION 1 and 2 BELOW (an octave lower), ROOT POSITION, INVERSION 1 and 2. With four notes there is a third one as well.
- **While you play** the pads with the console: play a pad, then L2. It changes the last pad you played.
- Those chosen by hand take precedence over CLOSE. Holding Y with the cursor on the pad removes them.
- On the pad the bass note comes after the slash: `C/E` is C with E in the bass. Green if you chose it, orange if it is automatic.
- The ninth never goes to the bass. While you play, the right stick ← / → takes you to the neighbouring chord with its inversion. Inversions are saved with the settings.

- Five-note scales, blues and hirajoshi take the missing notes from the seven-note scale that contains them. With CHROMATIC each pad plays the chord of the major scale.
- Chords sound whole with mono presets too. Polyphony is still 16 voices.
- The keyboard and the arpeggiator do not change.

## Keyboard settings (SET page)

The page shows the 25 keys of the MiniLab with the note each one really plays.

| Parameter | Meaning |
|---|---|
| TEMPO | 40–240 BPM, for the arpeggiator, the sequencer and the LFOs that are IN TIME. You can also tap it with X from any page |
| TRANSPOSE | From -24 to +24 semitones. It only concerns the keys and the arpeggiator: the pads stay in their key. When it is not zero it appears at the top of every page |
| MIDI CHANNEL | Channel the keyboard is heard on. OMNI: all of them |
| PAD CHANNEL | MIDI channel the pads arrive on: 10 from the factory, different from the one of the keyboard, so the app can tell them apart. OFF: no remapping, the pads stay chromatic. ALL: remaps the 16 notes of the pads from any channel, the keyboard included |
| PAD 1 MIDI | MIDI note sent by the first pad, 36 from the factory. With 36 the first pad plays the root; each unit less moves all the pads up by a degree |
| AUDIO BUFFER | 128, 256 or 512 samples: lower responds sooner, higher protects from crackles. The audio stops for an instant |
| TUNING | The A, from 430 to 450 Hz, to play with instruments that are not at 440. It concerns every preset |
| MINILAB TEXT | Text on the display of the MiniLab: see below |

## Arpeggiator (ARP page)

It is separate from the pads: it arpeggiates the keys only. The pads always play directly, over the arpeggio too.

| Parameter | Values |
|---|---|
| ARP MODE | OFF, UP, DOWN, UP/DOWN, RANDOM, AS PLAYED, CHORD |
| ARP STEP | 1/4, dotted 1/8, 1/8, 1/8 triplet, 1/16, 1/16 triplet, 1/32 |
| ARP OCTAVES | 1–4 |
| ARP GATE | Length of the notes, 5–100 %. At 100 % the notes are tied and mono presets slide |
| SWING | From 50 to 75 %: of two notes the first gets longer and the second comes later. 50 % is straight, 67 % is triplet. It works for ARP and for SEQ; triplet steps stay straight |
| HOLD | The notes, the arpeggio or the SEQ phrase go on after you release; a new chord replaces the previous one. It is the same as R3 |

With the arpeggiator on, the sustain pedal works as HOLD. The tempo is internal: it does not follow MIDI clock. Keep the arpeggiator of the MiniLab off (Shift + Pad 1), otherwise the two add up. With a mono preset, keys and pads compete for the only voice, unless the pads have a sound of their own.

The ARP and PAD settings stay when you change preset, and are saved with the settings. Those of ARP can be assigned with MIDI Learn.

## Sequencer (SEQ page)

Hold a key and the phrase runs, transposed to that key. Release it and it stops, or it goes on with HOLD (R3). The pads stay free, to play over it. You turn it on with **Shift + click of the encoder** and choose the phrase with **Shift + turn**, from any page. Arpeggiator and sequencer use the same keys, so turning one on turns the other off. If the phrase is empty the keys play as usual, even with SEQUENCER on.

| Parameter | What it does |
|---|---|
| PHRASE | The phrase in use. Number 0 is the new one, still without a name |
| SEQUENCER | On / off |
| SEQ TRANSP. | EXACT: every note moves by the same semitones. IN SCALE: every note keeps its degree and follows the root of FIRST PAD and PAD SCALE |
| NEW KEY | CONTINUES: when you change key the phrase goes on from where it is. RESTARTS: it starts again from the first step |
| BASE KEY | The key that plays the phrase as it is written |
| STEP | Length of a step: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 |
| SEQ GATE | Length of the notes, 5–100 %. At 100 % they are tied and mono presets slide |
| LENGTH | From 1 to 128 steps |

**Phrases from the computer.** Copy `.mid` files into `Apps/BrickTable/Phrases`. The step is worked out from the notes; the base key is the tonic of the key signature or, without one, the first note. Up to 128 steps and 4 notes per step are read; the drum channel is ignored. The tempo of the file becomes the one of BrickTable, unless a phrase is already playing.

**Writing a phrase.** In the SEQ page press L3:

| Control | Action |
|---|---|
| Keys of the MiniLab, or pads | Write the note, or the chord, and go to the next step |
| Left stick ← / → | Previous / next step |
| Left stick ↑ / ↓ | Note an octave up / down |
| D-pad ↑ / ↓ | Note a semitone up / down; on an empty step it creates one |
| D-pad ← / → | Shorter / longer note |
| A | Rest |
| B | Goes back and deletes |
| X | Tie: extends the previous note over this step |
| R3 | Repeats the previous note, or chord, with the same length and moves on |
| R1 | Accent: the note under the cursor, or the last one written before it, plays louder. R1 again removes it. On the screen accented notes are white |
| R2 | Doubles the phrase: 16 steps become 32, with the second half equal to the first. Up to 128 |
| SELECT held + D-pad ↑ / ↓ | Transposes the whole phrase by a semitone |
| SELECT held + D-pad ← / → | Moves the whole phrase by a step; the last one becomes the first |
| L1, held | Plays the phrase |
| L2, twice | Clears the phrase |
| SELECT | Saves: choose the name and press START. A name already in use replaces that file |
| L3 | End |
| START | End, and opens the preset menu |

You hear the accent when VELOCITY, in the AMP page, is above zero, and if you are not already playing the key at full strength. Without its accent the note goes back to normal strength, not to the one you played it with. When you move the phrase, a note that goes past the last step is shortened.

An unsaved phrase is not lost: it stays at number 0, even after you close the app. If another one takes its place, it ends up in `Phrases` as `DRAFT 1`, `DRAFT 2`…

## Text on the display of the MiniLab

On the display of the MiniLab 3 BrickTable writes the preset and phrase in use, the parameter you are moving with its value, and the step you are writing. MINILAB TEXT, in the SET page, controls it:

- ON: the text appears both in the ARTURIA and in the DAW program. In DAW the first line has room for ten letters.
- OFF: the MiniLab shows its own texts again.

Arturia does not document these messages: the format comes from its scripts for Ableton Live and Reason and from tests by the community.

## The two LFOs (MOD1 and MOD2 pages)

They are identical and independent. The box at the top draws the LFO of the page: shape, direction and depth.

| Parameter | Values |
|---|---|
| RATE | Speed: see SYNC |
| SYNC | FREE: in Hz, from 0.05 to 12. IN TIME: divisions of the TEMPO in SET, from 4 bars (of 4/4) to 1/32, with dotted and triplet ones. If you change the tempo or tap it with X, the LFO follows |
| SHAPE | SINE, TRIANGLE, SAW, SQUARE, SIDECHAIN 1 and 2 (they drop at once and rise again: see below), RANDOM (a new value at each cycle, in steps), DRIFT (random, but it flows from one value to the next) |
| DIR | UP AND DOWN: around the value of the parameter. DOWN AND UP: the same, upside down. UP ONLY and DOWN ONLY: it moves to one side only, starting from the value of the parameter |
| DEPTH | Depth |
| DEST | A/B OPPOSITE (A rises while B falls), WT A ONLY, WT B ONLY, WT A+B (together, in the same direction), FILTER, PITCH, PAN, VOLUME, DRIVE, EQ1–EQ5 FREQ, EQ1–EQ5 GAIN |

**Each wavetable position can have one LFO only.** If one takes A and B, the other keeps all the other destinations; if it takes only A, B is left for the other. Entries in use are skipped and, with the cursor on DEST, the bottom line says who holds them. All the other destinations can be shared: the two movements add up. If you choose an EQ band that is off, the bottom line says it must be turned on in the EQ page.

**PAN, VOLUME, DRIVE and EQ** move for all the voices together. At DEPTH 100 %, with PAN at CENTER, the sound goes from all the way left to all the way right; VOLUME goes from silence to double, effects included; DRIVE swings by ±50 points, the frequency of a band by 4 octaves and its gain by 18 dB, up and down. GAIN does nothing in the cuts and in NOTCH, which have none: the bottom line says this too.

- SAW rises; with DOWN AND UP it falls. For a filter that closes on every eighth: SAW, DOWN ONLY, IN TIME 1/8, FILTER.
- Going from FREE to IN TIME, the speed stays as close as possible.
- IN TIME, the LFO starts again from the beginning when you play after silence.
- **LFO1 is the one under your hands**: knob 3 speed, knob 4 depth, and the mod wheel adds depth. In the factory presets it is therefore the vibrato of almost all the leads and keys, the wobble of the basses, the colour of the pads. LFO2 is the movement that goes on its own.

### Simulated sidechain

The sound drops on each beat and rises again, as if a kick drum were driving it. It takes one LFO, which gives up the movement it was making: LFO2 is usually the better choice, so vibrato, stick and mod wheel stay on LFO1. In MOD2:

1. DEST: VOLUME.
2. SHAPE: SIDECHAIN 1, wide, or SIDECHAIN 2, faster. DIR stays UP AND DOWN.
3. SYNC: IN TIME, RATE: 1/4.
4. DEPTH: 70–80 % for a strong effect, 100 % to reach silence. You can also set it from the MiniLab, with knob 4 of the second bank.

With SIDECHAIN 1 the volume is back to full at 80 % of the cycle, with SIDECHAIN 2 at 35 %: at 120 BPM, with 1/4, after 400 and 175 ms. With DOWN AND UP or UP ONLY the volume rises on the beat instead.

To play in time with an external kick, tap the TEMPO with X and play the first note on the beat: the cycle starts there. On FILTER the same shapes close the filter on the beat, without lowering the volume. Keys and pads with two presets each have their own LFOs: to lower them together, set the sidechain in both presets.

## Load and temperature

At the top right, below the voices, on every page:

| Indicator | Meaning |
|---|---|
| CPU | How much of the available time goes into computing the sound, averaged over the last second. Beyond 100 % the sound breaks up |
| Degrees | Temperature of the hottest point of the chip now; MAX is the highest since the start. The battery is not included |
| Small square | Red for 5 seconds when the sound has really been interrupted, not when it only came close. How many times it happened is in the SET page, with the cursor on AUDIO BUFFER; changing the buffer starts again from zero |

The CPU percentage turns orange above 75 %: then you need fewer voices, UNISON at 1 or one effect less. If the CPU is low and the square lights up often, choose a larger AUDIO BUFFER.

## Effects (FX page)

They work once on all the voices, in this order: DRIVE, COMP, chorus, delay, reverb, EQ. At 0 an effect does not touch the sound and does not use the processor.

| Parameter | Values |
|---|---|
| COMP | One-knob compressor, 0–100 %. It brings loud and soft notes closer: a bass keeps the same place in the mix |
| CHORUS | Amount. It has no knob of its own: assign it with MIDI Learn |
| DELAY MIX | Amount |
| DELAY TIME | Free, in milliseconds, or a division from 1/32 to 1/2, triplets and dotted ones included |
| FEEDBACK | How many repeats |
| DELAY SYNC | FREE / IN TIME: follows the BPM, with tap tempo too |
| REVERB | Amount, 0–100 %. The low frequencies stay dry |
| REVERB TIME | From 0.4 to 8 seconds |

- Live with a bass: COMP between 30 and 50 %, REVERB at zero.
- If a division is too long for the memory of the delay, it is halved.
- VOLUME and STEREO are at the bottom of the page.

## DRIVE (FX page)

It saturates the sound, after the filter and before the other effects. Below 150 Hz the sound stays clean: a bass gains grit without losing weight.

| Parameter | Values |
|---|---|
| DRIVE | Amount, 0–100 %. At 0 the sound is not touched |
| DRIVE TYPE | WARM: soft, like a valve. HARD: distortion. FOLD: the wave folds back on itself, metallic |

- The volume is compensated. At high values some difference remains: sounds that decay get longer and seem louder.
- A distorted chord generates extra notes, as on an amplifier. For sounds that are both clean and gritty use single notes, fifths or octaves.
- Open the filter less and raise the resonance: DRIVE creates the harmonics that are missing.

## Equalizer (EQ page)

Five bands on the whole sound, effects included, saved with the preset. The graph shows the total curve in green, the chosen band in orange and, behind them, the spectrum of what you hear.

| Parameter | Values |
|---|---|
| BAND | The one shown in the other fields, from 1 to 5 |
| EQ | ON / OFF: to compare the sound with and without it |
| TYPE | OFF, BELL, LOW SHELF, HIGH SHELF, LOW CUT, HIGH CUT, NOTCH |
| FREQ | From 20 Hz to 20 kHz |
| GAIN | From -18 to +18 dB. In the cuts it chooses the slope, 12 or 24 dB per octave |
| Q | From 0.3 (wide) to 12 (narrow) |
| SPECTRUM | ON / OFF, with a short press of **L3** too |
| EQ LEVEL | ±12 dB on the whole sound, after the bands: if you raise them and the meter in AMP goes red, lower it here. It is saved with the preset and turns off with the EQ |

- Moving the GAIN of a band that is off turns it on as BELL.
- The fields of the bands can be assigned to a knob with MIDI Learn, holding L3: for example FREQ and GAIN.
- **To make a bass cut through the mix**: remove 2–4 dB at 250 Hz and add 3–5 between 1 and 2 kHz. For a pad that covers the others: LOW CUT at 110 Hz.
- The spectrum is computed ten times a second, only with this page open, by a process with the lowest priority. If the audio engine uses more than half of its time, it pauses.

## Volume (AMP page)

On the left the output level of the L and R channels, in dB; on the right the volume envelope.

| Parameter | Values |
|---|---|
| ATTACK, DECAY, SUSTAIN, RELEASE | The volume envelope: the four faders of the MiniLab in the ARTURIA program |
| VELOCITY | How much the strength of your playing counts: at 0 % every note has the same volume |
| PAN | From L 100 % to R 100 %. It moves the whole sound, effects included, at constant volume; what is on the other side moves, it is not lost |

- The mark that stays lit is the highest level of the last second.
- **Orange** (above −12 dB) and **red** (above −6 dB): the output starts rounding the peaks. If you do not want that, lower VOLUME in the FX page.
- For an auto-pan choose PAN as the DEST of an LFO (MOD1 and MOD2 pages).

## Filter (FILT page)

On the left the response of the filter: the bright line is the CUTOFF, the faint one the point where the envelope takes it. On the right the filter envelope.

| Parameter | Values |
|---|---|
| CUTOFF, RESONANCE | Frequency from 70 Hz to 14 kHz, and how much it stands out |
| FILTER ENV | How much the envelope moves the cutoff: ±100 % is ±5 octaves, at 0 the envelope has no effect |
| FILTER TYPE | LOW PASS, BAND PASS, HIGH PASS, NOTCH (removes around the CUTOFF). The graph shows the shape. It is saved with the preset |
| FILTER ATT., FILTER DECAY, FILTER SUST., FILTER REL. | The envelope, independent from the one of the volume: the four faders of the MiniLab in the DAW program |

- **A bass that bites**: CUTOFF at 200–400 Hz, FILTER ENV at +40–60 %, attack at minimum, decay at 150–250 ms, sustain at 0.
- **A thin voice that cuts**: BAND PASS with CUTOFF between 800 Hz and 2 kHz; HIGH PASS for a pad that leaves room for the bass.
- **A pad that opens**: low CUTOFF, FILTER ENV at +50 %, long attack, sustain at 60–80 %.
- Presets saved before 0.13 sound as before: the filter attack takes the value of the volume one, the sustain is 0 and the release lasts as long as the decay. From there on they are set separately.

## Glide (WAVE page)

MONO GLIDE at zero (`POLY`) leaves the synth polyphonic. Raising it makes the synth monophonic, and tied notes slide from one to the next in a time from 5 ms to 1 s. When you release the last note it goes back to the one still held.

## Wavetables (WAVE page)

The two boxes show the whole tables in perspective: the first frame in front, the last one at the back. The brightest line is the frame at the current position (WT A and WT B, OSC page). The movement of the LFOs is not shown.

TABLE A and TABLE B choose among the 12 built-in tables and all the WAV files found in the folder `Apps/BrickTable/Tables`, subfolders included.

- **To add some**: copy the files into the folder from a computer and restart the app. Up to 1012 files, in order of folder and name.
- **Formats**: 16, 24 or 32 bit WAV, mono or stereo. Tables with 2048 samples per frame, or a single cycle of any usable length. Of each table 8 evenly spaced frames are kept, and the position fades between them.
- **To browse them**: hold D-pad → or ←. The folder and the position appear at the bottom. The table loads when you stop; meanwhile the previous one keeps playing.
- **Saving**: the saved sound remembers the table by its file name. If the file is missing, it uses BASE.
- **Included tables**: `Tables/AKWF` holds 20 made from Adventure Kid Waveforms, in the public domain (CC0).

Presets of other synths cannot be loaded: they describe another engine.

## Sound engine

- 16 voices of polyphony, sensitive to velocity.
- Two wavetable oscillators, each with 12 built-in tables of 8 frames (BASE, PULSE, SYNC, VOICE, FM, FM BELL, DIGITAL 80, ORGAN, GROWL, 8 BIT, CHOIR, FOLD) plus the imported ones, at 9 band levels; sine sub and noise.
- Unison with 1, 3 or 5 oscillators; mono mode with glide.
- 2-pole resonant filter, low pass, band pass, high pass or notch, with its own ADSR (±5 octaves); volume ADSR.
- Two LFOs with 8 shapes and 4 directions, free or in time, assignable to wavetable position A, B or both, filter, pitch, pan, volume, DRIVE and EQ.
- DRIVE with three characters, 2× oversampled, and a five-band equalizer with spectrum.
- One-knob compressor, chorus, stereo delay free or in time, reverb.
- Detune, transposition and stereo control.
- **12 sounds built on the filter envelope**, in `Presets/FILTER.txt`, folder FILTER: basses, leads, brass, pads, strings.
- **96 built-in presets**: 32 BASE, 32 CLASSIC (recreations of famous sounds), 16 RHYTHM (movements in time), 16 EVOLVE (two slow, independent LFOs). The complete list is in `docs/PRESETS.md` in the repository.
- Note On/Off, running status, velocity, pitch bend ±2 semitones, modulation strip CC1, sustain CC64, volume CC7, expression CC11, Program Change 0–127, All Notes Off and All Sound Off.
- Detection and reconnection of raw ALSA MIDI ports; unplugging the controller silences the voices, so no note hangs.

## MiniLab 3: live controls

The Arturia is for playing, the TrimUI for setting up. The controls of the MiniLab always do the same thing, on any page. There are two banks of knobs, one for each program of the MiniLab: **ARTURIA** and **DAW**. Shift + Pad 3 goes from one to the other, and the display shows which is active. The faders are the volume ADSR in ARTURIA and the filter ADSR in DAW. Encoder, keys and pads do the same things in both. In a USER program it depends on how you set it up.

| Knob | ARTURIA | DAW |
|---|---|---|
| 1 | Cutoff (CC 74) | Drive (CC 86) |
| 2 | Resonance (CC 71) | Filter envelope (CC 87) |
| 3 | LFO1 speed (CC 76) | LFO2 speed (CC 89) |
| 4 | LFO1 depth (CC 77) | LFO2 depth (CC 90) |
| 5 | Volume (CC 93) | Reverb (CC 110) |
| 6 | Wavetable position A (CC 18) | Mix between the two oscillators (CC 111) |
| 7 | Wavetable position B (CC 19) | Detune (CC 116) |
| 8 | Delay mix (CC 16) | Delay feedback (CC 117) |

| Fader | ARTURIA: volume | DAW: filter |
|---|---|---|
| 1 | Attack (CC 82) | Attack (CC 14) |
| 2 | Decay (CC 83) | Decay (CC 15) |
| 3 | Sustain (CC 85) | Sustain (CC 30) |
| 4 | Release (CC 17) | Release (CC 31) |

The CCs in this table are those of the ARTURIA program:

| Control | CC | Function |
|---|---:|---|
| Encoder, turn | 114 | Pattern of the arpeggiator: UP, DOWN, UP/DOWN, RANDOM, AS PLAYED, CHORD. With the arpeggiator off it chooses the one it will start with |
| Encoder, Shift + turn | 112 | Goes through the phrases in the `Phrases` folder |
| Encoder, click | 115 | Arpeggiator on / off, in the chosen pattern. If SEQ is on it turns it off. Presets are changed from the TrimUI, with A/B, L2 or START |
| Encoder, Shift + click | 113 | Sequencer on / off |
| Pads | notes, channel 10 | The scale chosen in the PAD page |

- **The faders are always the two ADSRs**: MIDI Learn cannot move them.
- **The knobs can be reassigned with MIDI Learn**, those of the DAW bank too, for example to have ARP STEP or MONO GLIDE under your fingers. SELECT held + START restores the initial ones.
- **Next to each parameter** the screen shows the control that moves it: K1–K8 for the knobs in ARTURIA, D1–D8 in DAW, F1–F4 for the faders in ARTURIA, DF1–DF4 in DAW.
- **No jumps in value**: after a preset change, knobs and faders start from the current value and move it in proportion to the travel left. At the end of the travel you always reach 0 or 100 %.

Arturia does not document the values sent by the encoder: the app recognises the two most common relative formats. If nothing happens when you turn it, note the CC and the value shown at the bottom.

The control received is always visible: channel, CC, value and destination. Unknown CCs show `NOT ASSIGNED`. If knob 3 makes no audible difference because the LFO depth is zero, `RAISE K4` appears; for LFO2 it is `RAISE D4`.

The generic aliases CC73/75/79/72 for the ADSR and CC91 for the delay still work. Pitch bend and modulation strip keep their functions, and so does the sustain pedal.

## Settings and diagnostics

### Standby

With BrickTable open the console does not go to standby on its own, even if you only play from the MiniLab and never touch its buttons. A short press of the power button turns the screen off but does not suspend. When you leave the app everything goes back to what it was: to let the console rest, leave.

### Power and heat

- The screen is redrawn only when something changes, at most 15 times a second.
- When nothing sounds and the tails are over, the audio engine computes nothing.
- `launch.sh` keeps the CPU between about 1.0 and 1.4 GHz (the maximum is 2 GHz) and restores the values of the firmware on exit. Below 1 GHz the audio could crackle.
- `launch.sh` turns on the CPU cores that the firmware has left off, and on exit it puts them back as they were.
- `launch.sh` keeps system messages, for example when you plug or unplug the USB keyboard, from interrupting the sound. This too goes back to what it was on exit.
- A short press of the power button turns the screen off while you play.
- The log stays in memory while you play and is copied to `bricktable.log`, in the folder of the app, when you leave: if you switch the console off without leaving, it is lost. It holds two reports. `BRICKTABLE_DEBUG=1` adds one every 5 seconds.

If the audio crackles, set AUDIO BUFFER, in the SET page, to 512; if you want less delay, go down to 128. The choice is kept. In `launch.sh`, `BRICKTABLE_MAX_KHZ` at `0` leaves the CPU to the firmware.

The log records the temperature at the start and on exit, when the firmware exposes it.

Sound and MIDI Learn are saved in `settings.cfg`. The settings of 0.2 and 0.3 are loaded. Since 0.2 only knob 8, now Delay mix, and the faders, back on the ADSR, have changed. The configuration of 0.1 is migrated automatically: old defaults are corrected, and custom assignments different from the defaults are kept. The first migration keeps `settings-v1.cfg.bak`. The saved patch, envelope included, is still available.

Building, audio path and measurements are in `docs/DEVELOPMENT.md` in the repository.

## References and dependencies

- [Arturia MiniLab 3](https://www.arturia.com/products/hybrid-synths/minilab-3/overview): class-compliant USB MIDI controller.
- [MiniLab 3 manual](https://downloads.arturia.net/products/minilab-3/manual/minilab-3_Manual_1_0_5_EN.pdf): MIDI operation and controllers.
- [TrimUI Brick Pro](https://trimui.net/products/trimui-brick-pro-with-128gb-sd-card): ports and platform.
- [Technical resources for TrimUI](https://github.com/sydilaxe/Trimui-Brick-Resources): input, audio and building.
- [SDL2 ALSA backend](https://github.com/libsdl-org/SDL/blob/release-2.30.9/src/audio/alsa/SDL_alsa_audio.c) and [ALSA diagnostics](https://docs.kernel.org/sound/designs/procfile.html).
- [Adventure Kid Waveforms](https://www.adventurekid.se/akrt/waveforms/adventure-kid-waveforms/): CC0 waveforms of the tables in `Tables/AKWF`.
- [SDL2](https://libsdl.org): SDL2 2.30.9 headers included in `source/vendor/SDL2`, with the original licence in `source/vendor/SDL2-LICENSE.txt`.

## Licence

BrickTable is free software under the GPL-3.0-only licence, without any warranty. The text is in `LICENSE.txt`, in the folder of the app; the source code is at <https://github.com/giacintop89/bricktable>.
