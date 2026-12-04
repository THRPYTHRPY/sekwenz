# sekwenz

A sequencer pack for the OP-1 Field running [open-field](https://lap0573.github.io/open-field/index.html). It sits at the end of the unit's list of sequencers, for the synth and for the drum.

- Play the keys and what you play loops, snapped to time. Turn quantize down or off and it loops as you played it.
- The loop plays with the tape. While sekwenz's screen is up, PLAY starts the tape and the loop together, so you hear the tape's metronome and its tracks under what you make, and STOP stops both. REC records what you play into the grid (with one bar counted in before an empty part); the tape records nothing of it. It does this on the drum and on the synth alike.
- Lift takes your last pass out. Drop puts it back. Shift + Lift clears the part.
- On the tape screen, hold REC and press PLAY: sekwenz plays the part once through with the tape, from bar 1, and the tape records it.
- A part that was printed is kept as it is. sekwenz takes no change to it until you lift the tape's track it was printed to, or say by hand that the tape no longer holds it.

Everything else is one level down: a step sheet under the blue knob and a menu under the grey one.

sekwenz uses only the base's published interface. It changes no place of the firmware.

## What has been tested, and what has not

**Nothing here has run on an OP-1 Field yet.** Until it has, treat every statement in this file about the unit as what the code is written to do, not as what it does.

| | Status |
|---|---|
| Engine, editing, files, every screen and every menu row | 42,826 checks pass on a computer, under the address and undefined-behaviour sanitizers |
| `out/sekwenz.pack` and `out/sekwenz-plain.pack` | Compile for the unit's processor with no missing names; open-field's pack tool accepts both |
| The flows (loop, the keys' setup, REC, PLAY and STOP on sekwenz's screen and on the tape screen, the tape running with the loop, the count-in on a drum part and on a synth part, the cursor's cell, the grid, quantize off and snap to grid, clearing a part, cut and paste of a step, step sheet, menu, song, print, a printed part kept and freed by Lift, tapes, disk mode, `.mid`) | Tried in the browser simulator, which is the same code on a **guessed** unit |
| Timing, feel, sound, the tape, the real keys, the lock layer | **Not tested.** Only the unit can show these |

The simulator stands in for the unit with rules taken from open-field's papers and key numbers that are partly guesses. Passing there proves the screens and the logic, nothing else. Its tape, its metronome and what Lift does on its tape screen are stand-ins written for it: that the real tape starts when PLAY is pressed on sekwenz's screen, and that a Lift on the real tape screen reaches sekwenz, are two of the things only the unit can show.

## Putting it on the unit

You do this yourself; nothing in this repository touches a unit.

1. Open the [open-field install page](https://lap0573.github.io/open-field/index.html) in Chrome with the unit connected and click **connect**.
2. In the packs section click **+**, pick `out/sekwenz.pack`, and send the change. The unit asks: **T1** confirms, **T2** cancels.
3. On the synth, open the list of sequencers (shift + the sequencer key) and choose `sekwenz`. Do the same on the drum: the unit keeps one choice for each of the two, so sekwenz chosen on the synth alone leaves the drum on the sequencer it had.
4. Press the sequencer key to switch it on. Like every sequencer, it has to be switched on again after the unit was off; sekwenz's screen says so in red when it is off.
5. The first time, sekwenz asks you to press PLAY, then STOP, then REC, so that it knows which keys they are (see PLAY, STOP and REC, below).

**Which file.** `sekwenz.pack` carries the `sekwenz lock` layer (effect-knob locks), which needs base 47 or later. If the boot screen says a pack was left out, either update the base from the install page or use `sekwenz-plain.pack`, the same sequencer without that layer. Put one of the two on the unit, never both.

sekwenz asks the base for 4.5 MiB of working memory. If the screen says `no memory was given`, take another pack off the unit.

## First things to check on the unit

The design leans on five things open-field's papers do not settle. Each has a way round. Open **menu > project > unit check** (grey click, blue to the last row, orange click) and go through them once.

1. **REC, PLAY and STOP reach the pack, the pack can keep REC, and PLAY still starts the tape.** The keys' setup is the first half of this check: each of the three presses should move its question on, and the unit check's line then reads `play key N  stop key N  rec key N`. For the second half go to sekwenz's home screen. Press REC alone: the orange label should say `rec ready` and the tape should stay where it is. Then press PLAY: the tape should start, and the loop with it (after a count-in on an empty part). STOP should stop both.
   If a press does nothing, or REC moves the tape: grey click on the setup (`later`), or blue click on the unit check, which forgets the keys. The three are then the tape's keys on every screen. PLAY still starts the tape and the loop with it, a loop that runs records what you play, shift + orange click asks for a count-in at the next PLAY, and REC held with PLAY is a print wherever you are. If REC + PLAY then starts no print either, set **menu > print > print at next tape start** to `armed` before you start the tape. That prints without the REC key. If PLAY starts the tape and the loop does not start with it, the next check says why.
2. **The tape shows in the clock.** Start the tape on the tape screen with PLAY and come back with the sequencer key: the third line should say `clock tape` and `jumps` should have gone up by one. STOP brings back `clock own`.
   If not: sekwenz cannot follow the tape. Neither playing with the tape nor printing works then without a change to the code. This is the one check with no way round on the unit.
3. **sekwenz runs on other screens.** Go to the tape screen, play a few bars, press T1 to T4 and a sound key, come back. `off page: ticks` and `keys` should both have risen.
   If `ticks` stayed: after REC + PLAY, tap the sequencer key to return to sekwenz's screen while it prints. If `keys` stayed: choose parts on sekwenz's screen only. sekwenz then sees neither the T keys nor Lift on the tape screen, so it cannot tell which track a print went to or when it is lifted: free a printed part with **menu > print > this part on tape**.
4. **A badge can be painted on the tape screen.** Orange click switches the badge test on; the tape screen should show a small box at the top right.
   If not: progress shows on sekwenz's screen only.
5. **Holding blue while turning is comfortable.** On the home screen hold blue and turn another knob.
   If not, or if the unit does not report a held knob: shift + blue click opens the step sheet and it stays open until blue is clicked.

Blue click on the unit check forgets the three keys: they are the tape's again, and sekwenz does not ask by itself. With none known, the same click opens the keys' setup.

## The home screen

Each knob's job and value are drawn in its colour. Hold **Help** to see every control named.

| Control | Turn | Click | Hold | Shift + turn |
|---|---|---|---|---|
| Blue | the cursor's step; it stops at the pattern's first and last step | put or take the note under the cursor | step sheet | nudge the note under the cursor: one grid cell when quantize is on, a 64th note when quantize is off |
| Ochre | the cursor's note: which drum, or which pitch | on an empty pattern: a copy of the pattern before, or (drum parts) a starter groove; again for the next groove | | swing, 50 to 75% |
| Grey | the grid: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T | menu | | bars, 1 to 64; new bars repeat what the pattern held |
| Orange | pattern, 1 to 32; it lands when you stop turning | the count-in's row of the menu; with shift, ask for a count-in at the next PLAY whatever that row says (again takes it back) | | |

**PLAY, STOP and REC.** sekwenz plays with the tape, in step with it, so that the tape's metronome and what its tracks hold are heard under the pattern you are making. A pack cannot start the tape, so the start is always the unit's own PLAY. While sekwenz's screen is up and the sequencer is on:

- **PLAY** starts the tape, and the loop starts with it from its first step. What you play over it is heard and not recorded. On the song screen it is the song that starts with the tape.
- **REC** is sekwenz's alone: on this screen the tape records nothing. Pressed while nothing runs, it readies the recording. The orange label says `rec ready`, and the next PLAY starts the tape and the loop with your keys written into the grid, after one bar counted in before an empty part. REC again, or STOP, takes that back. Holding REC and pressing PLAY does both in one move. Pressed while the loop plays, REC switches recording on and off and the loop goes on.
- **STOP** stops the tape, and the loop with it.

REC alone starts nothing, because only PLAY can start the tape. The loop starts from its first step at the moment the tape starts, wherever the tape stands: sekwenz cannot read the tape's position, so put the tape where the pattern is to begin before you press PLAY.

The orange label says `recording` and the playhead is red while your keys are written; it says `playing`, with a white playhead, while they are not. On every other screen the three keys are the unit's own, as they always were: PLAY on the tape screen starts the tape, sekwenz's loop runs with it (without recording), and STOP stops both.

Three things still play without the tape, on the unit's own clock: the first note played into an empty part (see recording, below), **menu > song > play the song**, and the orange click on the song screen. STOP ends those; on sekwenz's screen the unit does not get that press, so the tape stays where it is. PLAY while one of them runs starts the tape, and the loop starts over with it.

**What sounds twice.** sekwenz plays the part on its screen whenever the loop runs, printed or not. Once a part is on the tape, the tape plays its recording as well, so a printed part that is on screen sounds twice while the tape runs. Show another part with T1 to T4, or turn that tape track down in the mixer, while you work on the next one.

**Showing sekwenz the keys.** open-field's papers give no numbers for these three keys, so sekwenz asks for them once. The first time its screen is up with the sequencer on, it says `press PLAY`, then `press STOP`, then `press REC`: press each as it is named. Orange click starts over. The answer is kept with the unit's other settings, for every project. Grey click (`later`) puts the question off, and it does not come back by itself; **menu > project > play, stop, rec keys** asks again at any time. Until sekwenz has been shown all three, they stay the tape's keys on its screen as well: PLAY starts the tape and the loop with it, a loop that runs records what you play, REC held with PLAY is a print as on the tape screen, and shift + orange click asks for a count-in at the next PLAY (or stops a loop that runs without the tape).

**The cursor is one cell of the grid:** blue chooses its step, ochre its row. Blue ticks above and below the grid mark the step, ochre marks at the two sides mark the row, and the cell where they cross is framed. A blue click puts a note in that cell, or takes away the one that is there, and touches nothing else on the step. That is how you remove one note of a chord, or add one to it. While nothing plays, the ochre knob lets you hear each row as you pass it. With a scale locked it moves through the scale's notes.

**The grid** is how wide a step is. It sets what the blue knob moves by, what a new note's length is and what recording snaps to. It never moves notes that are already there, so you can write eighths, turn to 1/16T for a triplet run, and turn back. The header shows it in grey. Each part has its own grid in each pattern.

**Timing: quantize and snap.** A note you play is kept on the nearest step of the grid together with how far from that step you played it, to 1/96 of a quarter note. Two rows of **menu > feel** decide what becomes of that:

- **quantize** says how much of that distance is taken away when the part plays. At 100%, where a part starts, every note sounds on its step. At `off: as played` it sounds where you played it. Anything between pulls it part of the way. It changes no note, so you can turn it up, down and back at any time, before or after you play. The home screen draws each note where it sounds, so a part played off the grid is seen off the grid.
- **snap notes to grid** is the one that changes the notes: every note of the part's pattern moves to the nearest step of the grid, counted from where it was played, and its played timing is forgotten. Orange turn on that row picks the grid (it is the part's grid), a click snaps, and Lift takes it back. A note half way between two steps goes to the later one.

Each part has its own quantize in each pattern, and a new pattern starts with the feel of the pattern before it. Two limits: a step holds one note of each pitch, so for rolls and flams pick a finer grid before you play (1/32T keeps hits a 48th of a bar apart); and where a snap brings two notes of one pitch onto one step, the louder one stays.

**Recording and the count-in.** While the loop records with sekwenz's screen up, what you play goes into the grid, on a drum part and on a synth part alike (**menu > part > record what I play** switches that off for a part, and REC then says so). There are three ways to begin:

- **Just play.** The first note into an empty pattern starts the loop, recording, and that note is its first beat. This one runs without the tape, since a pack cannot start it; it does not start while REC has readied a recording, or on a part that is on the tape.
- **Press REC, then PLAY.** REC readies the recording, PLAY starts the tape. On an empty part sekwenz counts one bar in while the tape already runs, and then the loop runs and records: its first step comes one bar after the place the tape started from. The screen shows the beat, large, with a mark for each beat of the bar, and the orange label says `count in`. STOP calls the count off. On a part that holds notes the loop starts at once with the tape, unless the setting below says `always`.
- **Shift + orange click, then PLAY.** The same, with a bar counted in whatever the setting says. The click again takes it back. While the tape runs the click says to stop first.

The count is one bar of the pattern's time signature, a beat to each of its beats (seven of them in 7/8), at the part's speed. The pack has no sound of its own, so the beats are played on the instrument the unit is on, with the cursor's row: the drum or the note you played last, or turned the ochre knob to. Tap the key you want to count with before you press REC. The bar's first beat is louder, and on the synth an octave up. The beats are never written into the pattern and never sent to MIDI out. The tape's own metronome, when it is on, clicks through the count and on through the loop; it is the unit's, and sekwenz has no say over it.

During the count the keys are heard and not recorded, so you can try your part against it. One exception makes the first note natural to play: a key that comes within half a grid step of the count's end is the loop's first step played early, and is recorded there with its timing, as an early note is at the loop's end. Note repeat and the arpeggiator run in time with the count and are recorded from the loop's first step on.

**menu > part > rec counts in** says when a recording readied by REC counts in. It has three settings: `on an empty part` (where it starts), `always` (every such start counts in, also before a part that holds notes, to play over what is there) and `off`. An orange click on the home screen opens the menu on this row. It is one setting for the unit, kept with the unit's other settings and not in a project. There is no count when REC is pressed while the loop already plays, none with the step sheet open, none before a PLAY without REC, and none before a print.

- **Keys:** play. See recording, above.
- **Shift + keys:** put notes at the cursor's step without playing in time. On a synth part the cursor then moves on, so a line is written key after key (after the pattern's last step it goes on at the first); on a drum part it stays, so several drums can go on one step. A key whose note is already on the step takes it away instead. **Shift + arrows** step back and forth, and stop at the pattern's ends as the blue knob does.
- **T1 to T4:** the four parts, one for each tape track. Shift + T reaches parts 5 to 8 when the project has eight. Here they pick a part and leave the tape on the track it is on; on the tape screen they pick the tape's track, and sekwenz's part follows.
- **Lift / Drop:** undo and redo. Hold a key and press Lift to remove that drum's hits (or that note) from the whole pattern. **Shift + Lift** clears the part: every note of the part you are on, in this pattern. Lift brings them back.
- **Hold blue + Lift:** cut the cursor's step: the whole chord of a synth part, the cursor's drum of a drum part. **Hold blue + Drop:** paste what was cut on the cursor's step, as often as you like. See the step sheet below.
- **Hold a T key + a drum key:** mute that drum; with shift, solo it.
- Sound keys, octave arrows and the mode keys stay the unit's own.

| To do this | Do this |
|---|---|
| Play the loop with the tape, without recording | PLAY |
| Record what you play into the grid | REC, then PLAY; on an empty part, wait for the bar, then play |
| Stop recording and keep the loop playing | REC again |
| Stop the tape and the loop | STOP |
| Count in before a part that holds notes | shift + orange click, then PLAY; or click orange and set rec counts in to always |
| Choose what the count sounds like | tap that drum or note before you press REC |
| Play the song with the tape | PLAY on the song screen |
| Play the song without the tape | menu > song > play the song, or orange click on the song screen |
| Change a part that is on the tape | on the tape screen press its track's T key, then Lift; or menu > print > this part on tape |
| Add or remove one note | blue and ochre to its cell, blue click; or shift + its key at that step |
| Remove a whole chord | blue to its step, hold blue, Lift |
| Remove one drum or one pitch everywhere | hold its key, Lift |
| Clear every note of the part | shift + Lift |
| Clear every part of the pattern | menu > pattern > clear pattern |
| Start with nothing at all | menu > project > projects, the first row: a new project |
| Keep the timing you played | menu > feel > quantize, turned down to off |
| Put the notes on the grid for good | menu > feel > snap notes to grid |
| Move or copy a step | hold blue + Lift on it (then Drop to keep it there too), move the cursor, hold blue + Drop |
| Replace a step's notes | hold blue, play the new notes |
| Nudge a note | shift + blue on it; one grid cell when quantize is on, a 64th when off |
| Change a note's length or velocity | hold blue, turn ochre or blue |
| Change the step size | turn grey |
| Change the pattern's length | shift + grey |

**Drum and synth.** sekwenz is one sequencer for both instruments, and everything above works the same on each. A part belongs to one of them: it becomes a drum part or a synth part from the instrument you are on at its first note, and the bottom line names it (`1 drum`, `2 synth`). So a project with both uses a part for each: play the drum into part 1, press the synth key, press T2, play the synth into part 2. On the other instrument a part stays silent and takes no notes, and the screen says so with both ways on: the T key of a part this instrument can use (its own, or the first free one) and the key of the instrument the part belongs to. sekwenz plays the part on screen, on the instrument the unit is on, so you hear one part at a time until the parts are printed to the tape. A MIDI keyboard is treated like the unit's keys.

## The step sheet

Hold blue: the four knobs become the settings of the step under the cursor. Let go and you are home. T1 to T3 change page while it is open. Turning a knob on an empty step puts the note there first.

**What it sets.** The notes the sheet works on are framed in blue, and the bottom line names them. On a synth part that is every note of the step (`all`), so a chord is changed as one. On a drum part it is the cursor's drum. **T4** changes that: on a synth part it goes through the chord's notes one at a time, from the lowest, and back to `all`; on a drum part it switches between the cursor's drum and every drum of the step.

While the sheet is open:

- **Lift** cuts those notes out of the step. **Drop** pastes what was cut on the cursor's step. A whole step that was cut replaces what the step held; a single note or drum only replaces its own kind. Notes cut from a drum part are not pasted into a synth part, or the other way round.
- **The keys** give the step its notes. On a synth part the first key replaces the step's notes and more keys held with it build a chord, with the length and settings the step had. After T4 chose one note, a key moves that note to the new pitch. On a drum part a key puts that drum on the step and the sheet turns to it.

Once blue is let go, Lift on its own takes either back. If the unit does not report a held knob (see the fifth check above), shift + blue click opens the sheet and keeps it open, and all of this works the same until blue is clicked.

| Page | Blue | Ochre | Grey | Orange |
|---|---|---|---|---|
| T1 | velocity | length | chance | repeats |
| T2 | nudge | when it plays (`1:2`, `first`, `not prev`, ...) | slide | chord |
| T3 | effect knob 1 | effect knob 2 | effect knob 3 | effect knob 4 |

Page T3 holds the sound's four effect knobs for that step. It works only when `sekwenz lock` is chosen as the sound's LFO (the unit's LFO list), and only in `sekwenz.pack`; the plain pack has two pages.

## The menu

Grey click. Blue moves, orange changes or does, grey goes back. It opens at the group you most likely need: at **pattern** on an empty pattern, at **print** after a print, and on the row that frees the part right after a change to a printed part was refused.

- **Part:** what the keys play (notes, 16 velocity levels, chords, transpose the pattern), chord, note repeat, arpeggiator (mode, rate, octaves, note length), scale lock and root, record what I play, rec counts in (the unit's, not the part's), notes to MIDI out, whether the part is drum or synth, unmute all drums.
- **Feel:** grid (1/4 to 1/32 and the triplets; the same as the grey knob at home), swing (the same as shift + ochre), quantize (100% down to off: as played), snap notes to grid, groove (12 templates) and its amount, humanize, part speed (1/4x to 4x), this drum's own length, time signature (4/4 to 15/8).
- **Pattern:** starter groove (32), length in bars (the same as shift + grey), euclid hits, steps and turn, random fill, copy from a pattern, move notes up or down, times in the song, clear pattern (every part's notes in it).
- **Song:** play it, edit it, or leave it as the patterns in order.
- **Print:** the print guide, times through, one drum a pass, ring out or cut at the end, print at the next tape start, this part on tape (it says whether the part is kept, on which tape track where sekwenz knows it, and a click frees it).
- **Project:** projects, 4 or 8 parts, export the pattern as `.mid`, import a `.mid`, play, stop, rec keys (the keys' setup), unit check.

**The song screen** (menu > song > edit the song): blue picks a row, ochre its pattern, grey how many times, orange its transpose. Blue click adds a row (a copy of the one you are on), Lift removes one, T1 to T4 keep a part silent in that row, PLAY plays the song from its start with the tape, orange click plays it without the tape, STOP stops it. Until you edit it, the song is the patterns in order, each once.

## Printing to the tape

1. Go to the tape screen and press the track's T key, also when the tape is on that track already: it is how sekwenz knows where the print goes. T1 to T4 bring that part up in sekwenz too.
2. There, hold REC and press PLAY. On sekwenz's own screen REC is sekwenz's and the tape records nothing, so a print is always started from the tape screen.
3. sekwenz sees the tape start with REC held and plays what you last listened to, the pattern or the song, once from bar 1. Notes ring out. Nothing you play during a print is written into the pattern.
4. A badge at the top right of the tape screen shows the part, the bar and the progress, then `done` and the next part with its instrument and sound.
5. Press STOP yourself. The pack cannot stop the tape.

Only the instrument the unit is on sounds, so each part is its own pass. The badge says `sekwenz off` if you hold REC while that instrument's sequencer is off or set to another sequencer; this needs sekwenz to know the REC key, from the keys' setup or from one earlier print.

**A printed part is kept as it is.** When a print has gone through to its end, that part is on the tape, in every pattern the print played. From then on sekwenz takes no change to it there: no note put, taken or recorded, no change to its feel or its steps, and none to the pattern's length or to the whole pattern while one of its parts is kept. Its notes are drawn in ochre, the orange label says `on tape`, its tab carries a mark, and a refused change says `on tape: lift the tape, or menu > print`. The other parts, and the same part in other patterns, stay free. A print stopped before its end keeps nothing. Undo does not reach back past a print. The project's file keeps all of this, so it holds after the unit was off.

Two things free a kept part:

- **Lift on the tape screen.** The unit takes what the tape's track holds, and sekwenz frees what was printed to that track, in every pattern, whichever part its own screen shows. The badge says `part 1 lifted`, `free to edit`. Shift + Lift there, which sekwenz takes to mean all four tracks, frees every part. Lift while a print records frees nothing.
- **menu > print > this part on tape.** A click frees the part you are on, in the pattern you are on, and leaves the tape alone. This is the one to use when you have moved the tape to an empty stretch to print the part again: sekwenz cannot see where the tape stands. A grey click right after a refused change opens the menu on this row.

What sekwenz knows of the tape here is little:

- It cannot read which tape track is selected. It goes by the T keys it has seen pressed on the tape screen. A print made before any T key was pressed there is on a track sekwenz cannot name (a Lift frees it only as long as still no T key has been pressed: the tape is then on that same track). The same goes for a part printed to two tracks, and for a print made after a T key was pressed with shift, or with one pressed while it recorded. A Lift that sekwenz cannot tell to be the part's track frees nothing; the badge says `part 1 kept` with `T2, then lift` where pressing that track's T key first settles it, or `menu frees it` where only the menu's row does.
- It cannot read where the tape stands or what a track holds. A Lift on the part's track frees the part in every pattern, though the unit lifted only one stretch of the tape, so a pattern whose stretch you left alone is then free while its print is still there. And nothing tells sekwenz that you erased, cut or dropped tape by other means, or moved to an empty stretch. Use the menu's row for those.
- After another tape was loaded, and after the unit was off, sekwenz does not know which track the tape is on until a T key is pressed on the tape screen.

## Projects and files

- sekwenz saves by itself, a moment after each change, never while the unit is in disk mode.
- Every tape keeps its own project: change the tape and its patterns come with it. A new tape gets a new project.
- A project's file also says which parts are on the tape, pattern by pattern, and on which tape track where sekwenz knew it.
- Files live in the folder `sekwenz` on the unit's drive: `name.skz` for a project, `name-p01.mid` for an exported pattern. A `.mid` file put into that folder shows under **import .mid**.
- On macOS the Finder does not mount the unit's drive. open-field's guide names an MTP client or another computer for reaching such folders; I have not tried either.
- In **projects**: orange or blue click opens, ochre click copies, Lift twice deletes, the first row makes a new one.

## Sizes

- 32 patterns in a project, each 1 to 64 bars and holding every part; 4 or 8 parts.
- 24 drums in a drum part; up to 6 notes on a synth step; 96 pulses to a quarter note.
- About 100,000 notes in a project and 16,384 in one part of one pattern; a project file of up to 1 MiB.
- Song of up to 64 rows, 99 times each.
- Undo keeps whole patterns as they were: 8 steps back, or fewer when they do not fit in 1 MiB.

The starter grooves assume this drum layout, counted from the keyboard's left key: 1 kick, 3 snare, 5 rim, 6 clap, 7 tambourine, 8 shaker, 9 closed hat, 11 open hat. On another kit the grooves hit other sounds; move them with the keys or build your own.

## Building

Needs Python 3.11 or later and `clang++`. The simulator also needs a clang that can make WebAssembly and `wasm-ld` (Homebrew: `llvm` and `lld`).

```sh
python3 build.py setup   # once: open-field, open-xy and the Blackfin tools into vendor/
python3 build.py test    # the checks on this computer; screen pictures in build/host/screens/
python3 build.py pack    # out/sekwenz.pack and out/sekwenz-plain.pack
python3 build.py sim     # out/sim/, the simulator
python3 build.py serve   # http://localhost:8377
python3 build.py all     # test, pack and sim
```

`vendor/`, `build/` and `out/` stay out of the repository. No firmware, in any form, belongs in it.

The files `sekwenz.pack` and `sekwenz-plain.pack` at the repo root are the published binaries for the [open-field](https://github.com/LaP0573/open-field) install page (copy them from `out/` after `python3 build.py pack`). Use `sekwenz.pack` when the unit's base is 47 or later (effect-knob locks); use `sekwenz-plain.pack` on an earlier base.

**The simulator.** Knobs: scroll to turn, click to press, or the computer keys `1 2 3`, `4 5 6`, `7 8 9`, `0 - =` (left, press, right). `Shift` is shift, also while a knob is turned; a press key can be held, so holding `2` and pressing `Backspace` is hold blue + Lift. Notes: `z s x d c f v b h n j m` and `q w e r t y u`. `Tab` is the sequencer key, `` ` `` Help, `,` REC, `.` PLAY, `/` STOP, `F1` to `F4` the T keys, `Backspace` Lift, `Enter` Drop. When the keys' setup asks, press `.` then `/` then `,`. The line under the unit counts every use of the base that its rules forbid; it should stay at 0.

The simulator's tape is a stand-in made for it. It runs when `.` is pressed, clicks a metronome on every beat while it runs (the **metronome** box switches the click off; **sound** has to be on to hear anything), keeps the notes of what is printed to a track and plays them back whenever it runs, and `Backspace` on its tape screen empties the track picked there. So the flow can be tried: `,` then `.` on sekwenz's screen to record over the running tape, the TAPE button, `F1`, hold `,` and press `.` to print, `/`, and back with `Tab` to find the part kept. What the stand-in tape holds is gone when the page is reloaded, while the project still says the part is on it; free it with the menu's row. None of this says how the real tape, its metronome or its Lift behave.

## Layout

- `src/core/`: the notes, playback, recording, groove, fills, song and file formats. No base calls, no standard library, no floating point, no variable division.
- `src/ui/`: the screens and the tape-screen badge.
- `src/pack/`: the callbacks the base calls, and the one switch between the two pack files.
- `host/`: a stand-in for the base, and the tests.
- `sim/`: a stand-in unit for the browser.
- `recipe.json`, `build.py`: the pack's recipe and the build.
