// sekwenz: the part that plays, records and listens to the keys.
//
// Who may touch what. The notes, the project and everything below "the tick's" belong to whoever holds the lock
// (en_lock): the tick while it plays, the frame's work while it edits. Neither waits for the other: a tick that
// finds the lock taken plays its pulse with the next one, an edit that finds it taken is made a frame later. The
// key function never takes the lock: it sounds the key at once and leaves a line for the tick in a small queue.
// Those queues, the count of who sounds each note and the list of held keys are read and written only inside
// port_mask sections. Painting reads without the lock: at worst one frame shows a note half moved.
#ifndef SK_ENGINE_H
#define SK_ENGINE_H

#include "store.h"

enum { EN_SOUNDS = 24, EN_HITS = 32, EN_PLAYED = 32, EN_GEN = 12, EN_FRESH = 16, EN_OPEN = 24, EN_GROUPS = SK_LANES + 1, EN_EVENTS = 32 };
enum { EN_CLOCK_OWN = 0, EN_CLOCK_TAPE = 1, EN_CLOCK_MIDI = 2 };
// What is asked of the tick (en_command). CMD_STOP is taken first. CMD_PLAY starts the loop when nothing runs,
// and CMD_SONG the song. CMD_REC starts the loop with what is played written into it; while it runs, it switches
// that writing on and off. CMD_COUNT, with CMD_PLAY or CMD_REC at a start: a bar counted in before the loop.
// Those starts are the loop by itself, the tape standing still. Of them the screens ask for the song only (a way
// to hear it without the tape), and for CMD_REC while the loop runs: the loop itself they start with the tape.
enum { CMD_PLAY = 1, CMD_SONG = 2, CMD_STOP = 4, CMD_COUNT = 8, CMD_REC = 16 };
// With the tape it is the other way round: a pack cannot start the tape, so the unit's PLAY does, and the tick,
// which sees the tape run, starts the loop with it. What that start is to be is asked beforehand (en_ask, or the
// input inside its own masked section) and taken by the tick when the tape starts: ASK_REC what is played is
// written, ASK_COUNT a bar is counted in first, ASK_LOOP the pattern's loop and ASK_SONG the song. With neither of
// the last two it is whichever was listened to last.
enum { ASK_REC = 1, ASK_COUNT = 2, ASK_LOOP = 4, ASK_SONG = 8 };

// What the engine tells the screens (en_take).
enum {
    EV_WRITE = 1,           // shift + a key: a = the note, b = the velocity
    EV_WRITE_END = 2,       // the last of those keys (or of the step sheet's, EV_STEP) came up
    EV_MUTE = 3,            // a T key + a drum key: a = the lane, b = 1 with shift (solo)
    EV_KIND = 4,            // a part took its kind from the instrument: a = the part
    EV_PATTERN = 5,         // the pattern played changed: a = the pattern
    EV_PRINTED = 6,         // a print's pass is through: a = the part, b = 1 when more drums are to come
    EV_STARTED = 7,         // a = 1 for a print
    EV_STOPPED = 8,
    EV_FULL = 9,            // no room for another note
    EV_STEP = 10            // a key while the step sheet is open: a = the note, b = the velocity
};
struct Event {
    u8 what, a, b, c;
};

struct Sounding {
    u8 on, note, local;                         // `local`: a beat of the count-in, which never goes to midi out
    s32 cents;
    u32 off_at;
};
struct Hit {
    u8 on, note, vel;
    u16 len;
    u32 at;
};
enum { HK_WRITE = 1, HK_GEN = 2, HK_SILENT = 4, HK_RECORD = 8 };
struct HeldKey {
    u8 count, flags, vel, stamp;                // `stamp`: the run it was pressed in, so that a stop forgets it
    u8 note[SK_CHORD_MOST];
};
struct Played {
    u8 down, id, vel, count;
    u8 note[SK_CHORD_MOST];
    u32 ms;
};
struct GenKey {
    u8 id, note, vel, on;
};
struct Fresh {
    u32 track, start, until;
    u8 pitch, on;
};
struct Open {
    u32 track, start, since;
    u8 pitch, id, on;
};
struct Group {
    u32 len, pos, cycle, reach;
};

struct Engine {
    Project* pj;
    Store* st;
    Undo* un;

    // ---- single words, written by one side each
    volatile u32 lock;
    volatile u32 on_page;                       // the frame's: sekwenz's page is the one on the screen
    volatile u32 step_keys;                     // the frame's: the step sheet is open, the keys give the step its notes
    volatile u32 rec_held;                      // the input's: the record key is down
    volatile u32 arm_print;                     // the menu's: the next tape start is a print
    volatile u32 rec_always;                    // the frame's: no record key is known, so a loop that runs records, however it was started
    volatile u32 count_plan;                    // the frame's: a start asked to record (ASK_REC) counts a bar in first, as the count-in's setting has it
    volatile u32 t_held;                        // the input's: a T key is down
    volatile u32 tape_track;                    // the frame's: TRACK_*, the tape's track as far as it was seen picked. A print is on that one
    volatile u32 dirty;                         // a setting changed: the tick works its values out again
    volatile u32 run_count;                     // en_run's calls
    volatile u32 changed;                       // counts what the tick wrote into the notes
    volatile u32 wave;                          // the locks now: 4 bits which knobs, then 7 bits a knob
    volatile u32 sound[2];                      // the sound key last seen for the synth and for the drum, 1..8
    volatile u32 ticks, skipped, clock, tempo, us, host, jumps;
    volatile u32 audition;                      // the screens': a note to sound once (en_audition), taken by the tick
    volatile u32 down_note, down_count;         // the key last pressed, and how many keys are down

    // ---- inside port_mask sections
    u32 cmd;
    u32 ask;                                    // ASK_*: what the next start of the tape is to be
    u8 ref[128];                                // how many hold each note sounding: keys and the sequencer
    u32 ref_run;
    HeldKey held[2][128];
    u32 write_held;
    Played played[EN_PLAYED];
    u32 played_head, played_tail;
    GenKey gen[EN_GEN];
    u32 gen_serial;
    Event events[EN_EVENTS];
    u32 event_head, event_tail;

    // ---- the tick's, under the lock
    u8 running, tape, printing, song, done, last_song, clock_tape, have_count;
    u8 prev_ok, pass_open, print_lane, lane_step;
    u8 rec;                                     // recording: what the keys play is written into the pattern
    u32 print_seen;                             // a bit a pattern the print under way has played
    u32 run_seen, last_count;
    u32 now;                                    // pulses of the part's own time, never back
    u32 ppos;                                   // pulses since the pattern played was entered
    u32 acc;
    // a count-in under way: the pulses left of it (0: none), how many it has, a beat's, and the note it is sounded
    // with. The loop stands at its start until the count is through.
    u32 count_left, count_len, count_unit, count_note;
    u32 pattern;                                // the pattern played
    int next;                                   // the pattern to enter at the loop's end, or -1
    u32 sec, sec_rep, pass;
    s32 sec_transpose;
    u32 sec_mutes;
    u32 groups;
    Group grp[EN_GROUPS];
    u8 grp_of[SK_LANES];
    // what the feel works out to
    u32 c_track, c_kind, c_grid, c_len, c_unit, c_swing, c_micro, c_jit_t, c_jit_v, c_speed, c_groove, c_flags;
    s8 c_goff[16], c_gvel[16];
    Sounding snd[EN_SOUNDS];
    int last_slot;
    Hit hit[EN_HITS];
    Fresh fresh[EN_FRESH];
    Open open[EN_OPEN];
    u32 lock_until;
    // a slide under way
    int gl_slot;
    s32 gl_from, gl_to, gl_step;
    u32 gl_k, gl_steps;
    u32 arp_i, arp_dir, seed;
};

void en_start(Engine* e, Project* p, Store* s, Undo* u);
int en_lock(Engine* e);
void en_unlock(Engine* e);

// The base's calls.
void en_tick(Engine* e, u32 host, u32 count, u32 clock, u32 jumped, u32 tempo, u32 us);
int en_key(Engine* e, u32 host, int key, u32 note, u32 velocity, u32 down, u32 shift, u32 midi);
void en_run(Engine* e, u32 host, u32 on);

// From the screens. en_command, en_ask, en_post and en_audition need no lock; the others are called with it held.
void en_command(Engine* e, u32 cmd);
void en_ask(Engine* e, u32 set, u32 clear);     // ASK_* bits for the tape's next start: `clear` taken away, then `set` put
void en_post(Engine* e, u32 what, u32 a, u32 b);
int en_take(Engine* e, Event* out);
void en_goto(Engine* e, u32 pattern);           // now when stopped, at the loop's end when playing
void en_audition(Engine* e, u32 note, u32 velocity, u32 len);   // a short note, sounded by the next tick; needs no lock
void en_forget(Engine* e);                      // another project stands in the notes' place: stop, and keep nothing of the old

// For the screens and the song.
u32 en_pattern_len(const Project* p, u32 pattern);       // pulses
u32 en_lane(u32 pitch);
u32 en_song_count(const Engine* e);
void en_song_at(const Engine* e, u32 index, Section* out);
u32 en_lanes_used(const Engine* e, u32 part, u32 all_patterns);   // a bit a drum lane that has notes

#endif
