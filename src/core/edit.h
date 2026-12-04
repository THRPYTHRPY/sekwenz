// sekwenz: the changes the screens make to the notes. Every one is called with the engine's lock held; the caller
// takes the undo first (un_push). `Bench` is room to rebuild one track in.
#ifndef SK_EDIT_H
#define SK_EDIT_H

#include "store.h"

struct Bench {
    Note* notes;
    u32 room;
};

// A step is the cell [start, start + grid). `lane` picks a drum's notes (0..23), a pitch + 256 picks one pitch,
// -1 takes every note of the step.
enum { ED_ANY = -1, ED_PITCH = 256 };
enum { SF_VEL, SF_LEN, SF_CHANCE, SF_REPEATS, SF_NUDGE, SF_COND, SF_SLIDE, SF_LOCK0, SF_LOCK1, SF_LOCK2, SF_LOCK3, SF_FIELDS };

int ed_step_first(const Store* s, u32 track, u32 start, u32 grid, int lane);          // the step's first note, or -1
u32 ed_step_count(const Store* s, u32 track, u32 start, u32 grid, int lane);
int ed_toggle(Store* s, u32 track, u32 start, u32 grid, u32 pitch, u32 vel, u32 drum);   // 1 put, 0 taken away, -1 no room
int ed_put(Store* s, u32 track, u32 start, u32 grid, u32 pitch, u32 vel);              // 1 put or already there, -1 no room
u32 ed_clear_lane(Store* s, const Bench* b, u32 track, int lane);                     // how many went
int ed_step_get(const Store* s, u32 track, u32 start, u32 grid, int lane, u32 field);  // of the first note, or -1
int ed_step_add(Store* s, u32 track, u32 start, u32 grid, int lane, u32 field, int by, u32 len_most);
// The step's notes of that lane: when `cells`, each start moves by `by` grid steps (micro and nudge cleared);
// otherwise each nudge moves by `by` pulses. No start may reach `len`. Answers how many moved, 0 when the step
// has none of them, -1 when a cell move would hit another note of the same pitch or there is no room.
int ed_note_nudge(Store* s, u32 track, u32 start, u32 grid, int lane, int by, u32 cells, u32 len);
void ed_step_unlock(Store* s, u32 track, u32 start, u32 grid, int lane, u32 knob);
u32 ed_step_pitches(const Store* s, u32 track, u32 start, u32 grid, u8* out);         // the step's pitches, lowest first: how many (SK_CHORD_MOST at most)
int ed_step_chord_get(const Store* s, u32 track, u32 start, u32 grid);                // the chord the step is, or -1
int ed_step_chord(Store* s, const Part* part, u32 track, u32 start, u32 grid, u32 chord);
// A synth step takes a pitch: in place of the ones it had, or (`add`) beside them. The new note has the values of
// the step's lowest one; an empty step gets a note of its own. -1 no room.
int ed_step_pitch(Store* s, u32 track, u32 start, u32 grid, u32 pitch, u32 vel, u32 add);
// One note of a step moved to another pitch, its values kept; where the step had no such note, a new one. -1 no room.
int ed_step_move(Store* s, u32 track, u32 start, u32 grid, u32 from, u32 to, u32 vel);
// A step's notes lifted out (as many as `out` holds; the rest stay), and notes that were lifted from the step at
// `from` dropped on another one. What stood in their way goes: every note of the step when `all`, else the notes of
// the same drums (`drum`) or pitches. Answers how many notes; a drop answers -1 when there was no room for all.
u32 ed_step_lift(Store* s, u32 track, u32 start, u32 grid, int lane, Note* out, u32 room);
int ed_step_drop(Store* s, u32 track, u32 start, u32 grid, const Note* in, u32 n, u32 from, u32 all, u32 drum, u32 len);

// The notes of a track that stand off the grid or carry how they were played (their `micro`): how many. And every
// one of them moved onto the grid's nearest step, counted from where it was played; the played timing is then
// forgotten, the nudge stays. `len` is the pattern's length and `end` the end of the bars it keeps (no note is
// moved to there or past it); `own` is each drum's own length (0: the pattern's), or 0 for a synth part. A note
// played just before its loop's end goes to the loop's first step. Two notes of one pitch that land on one step:
// the louder stays. Answers how many it moved, at least as many as ed_loose counted; -1 when there is no room.
u32 ed_loose(const Store* s, u32 track, u32 grid);
int ed_snap(Store* s, const Bench* b, u32 track, u32 grid, u32 len, u32 end, const u16* own);

int ed_set_bars(Project* p, Store* s, const Bench* b, u32 pattern, u32 bars);
void ed_refill(Project* p, const Store* s, u32 pattern);
int ed_copy_pattern(Project* p, Store* s, const Bench* b, u32 from, u32 to);
int ed_copy_track(Store* s, const Bench* b, u32 from, u32 to);
void ed_transpose(Store* s, u32 track, int semitones);
int ed_euclid(Store* s, const Bench* b, u32 track, u32 pitch, u32 vel, u32 drum, u32 hits, u32 steps, u32 turn, u32 grid, u32 len);
int ed_random(Store* s, const Bench* b, u32 track, const Part* part, u32 drum, u32 density, u32 grid, u32 len, u32 seed);
int ed_starter(Project* p, Store* s, const Bench* b, u32 pattern, u32 part, u32 starter);
void ed_song_write(Project* p, const Store* s);       // the song as it plays now, written out section by section

#endif
