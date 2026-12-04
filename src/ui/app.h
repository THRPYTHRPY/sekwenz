// sekwenz: the screens and what the keys and knobs do on them.
//
// Three calls come from the unit, on three threads. app_input (a key, a knob) only notes what happened: it keeps
// which keys are down, tells the engine the two things it must know at once (a T key is held, the record key is
// held) and leaves a line for the frame. app_frame does everything else: the edits, the files, the picture.
// What the two share is read and written inside port_mask sections.
//
// Playing, stopping and recording are the unit's own three keys. The base's papers give them no numbers, so the
// owner shows sekwenz once which they are (the keys' setup, SCR_KEYS). The loop plays with the tape, in step with
// it, so that the tape's metronome and tracks are heard: PLAY is left to the unit, which starts the tape, and the
// tick starts the loop when it sees the tape run (a pack cannot start the tape itself). REC, while sekwenz's page
// is up and the sequencer is on, is sekwenz's: it records what is played into the loop, and the tape records
// nothing. STOP is the unit's while the tape runs. Everywhere else, and until they are shown, all three stay the
// tape's. The orange knob's click is the count-in's.
//
// What was printed to the tape is kept as it is: that part of that pattern takes no change until the owner lifts
// the tape's track it was printed to (Lift on the tape screen) or says by hand that the tape no longer holds it
// (the menu's row). Where the tape stands, which of its tracks is picked and what is on it are not a pack's to
// read: the track is the one a T key was last seen to pick on the tape's screen (on sekwenz's page the T keys
// pick a part, and the tape stays where it is). A Lift that cannot be known to be the part's track frees nothing.
#ifndef SK_APP_H
#define SK_APP_H

#include "../core/codec.h"
#include "../core/engine.h"
#include "../core/port.h"

// The keys as the firmware counts them.
enum { K_HELP = 0, K_T1 = 6, K_T4 = 9, K_LIFT = 10, K_DROP = 11, K_LEFT = 36, K_RIGHT = 37, K_SHIFT = 38, K_CLICK = 54, K_PRESS = 61 };
enum { IN_DOWN = 1, IN_DOWN_SHIFT = 2, IN_UP = 3, IN_TURN = 4 };
enum { IN_PASS = 0, IN_TAKEN = 1, IN_SEEN = 2 };              // what app_input answers
enum { MODE_SYNTH = 0, MODE_DRUM = 1, MODE_TAPE = 2, MODE_MIXER = 3, MODE_SEQ = 7 };
enum { SHOWN_UP = 1, SHOWN_OFF = 2, SHOWN_COVERED = 4 };
enum { TAPE_LOADED = 1, TAPE_START = 4, TAPE_MADE = 6 };

enum { SCR_HOME, SCR_MENU, SCR_SONG, SCR_FILES, SCR_CHECK, SCR_GUIDE, SCR_KEYS };
enum { APP_NAME = 24, APP_NAMES = 2048, APP_QUEUE = 32, APP_LINES = 8, APP_MSG = 40, APP_CLIP = 32 };
enum { JOB_NONE, JOB_OPEN, JOB_NEW, JOB_COPY, JOB_DELETE, JOB_EXPORT, JOB_IMPORT, JOB_LIST };
enum { FILES_PROJECTS, FILES_MIDI };
enum { BADGE_NONE, BADGE_PRINTING, BADGE_DONE, BADGE_FREED, BADGE_KEPT };
enum { IE_PAGE = 1, IE_ASKED = 2, IE_UNASKED = 4 };            // an InEvent's flags, under the mode << 4
enum { COUNT_OFF, COUNT_EMPTY, COUNT_ALWAYS, COUNT_MODES };   // when REC counts a bar in before the loop
enum { LEARN_PLAY, LEARN_STOP, LEARN_REC, LEARN_KEYS };       // the keys' setup asks for them in this order

// The memory the app works in, handed over at its start.
struct AppMem {
    Note* pool;
    u32 pool_cap;
    u32* undo;
    u32 undo_words;
    Note* bench;
    u32 bench_room;
    u8* file;
    u32 file_room;
};

struct InEvent {
    // flags: IE_PAGE the page was up; IE_ASKED, IE_UNASKED the input took REC as asking that the next start records,
    // or as taking that back (nothing ran); the mode << 4
    u8 what, key, shift, flags;
    u32 ms;
};
struct KeyLine {
    u8 key, what, mode, flags;                  // flags: 1 the page was up, 2 the key thread, 4 shift
};

struct App {
    Project pj;
    Store st;
    Undo un;
    Engine en;
    Bench bench;
    AppMem mem;

    // ---- the input's, inside port_mask sections
    u32 held[4];                                // a bit a key that is down
    InEvent q[APP_QUEUE];
    u32 q_head, q_tail;
    s32 turned[4];
    KeyLine line[APP_LINES];
    u32 lines;
    u8 rec_key, play_key, stop_key, cand_rec, cand_play;   // 255: not known
    u8 took;                                    // the arrows whose down was taken
    u32 ours[4];                                // a bit a key whose down was taken as sekwenz's play, stop or record, or as an
                                                // answer of the keys' setup: its up is sekwenz's too, and such a REC is not the tape's
    u32 cand_ms;                                // when the second of the two went down
    u8 asleep;                                  // the record key is held on the tape screen and no tick comes: sekwenz is off there

    // ---- single words from the base's other calls
    volatile u32 shown, where;                  // what the sequencer's `shown` said
    volatile u32 tape_note;                     // the tape's file changed: TAPE_*

    // ---- the frame's
    u32 ms, mode, frames;
    u8 mine, screen, help, booted;
    u32 cur, cur_ms;                            // the step the blue knob stands on, in pulses
    u32 view_bar;
    // the knobs pressed
    u8 press_on, press_long, press_turned, press_clicked, synth_on, real_clicks;
    u32 press_ms[4], synth_ms[4];
    // the step sheet
    u8 sheet, sheet_page, sheet_latched, sheet_used;
    u8 sheet_flip;                              // T4: it sets the other of "this note" and "every note of the step"
    u8 step_n;                                  // the keys pressed in it since the last of them came up
    u8 sheet_sel;                               // the cursor's note when it opened, or the last key pressed in it
    // a step lifted, for Drop
    u8 clip_n, clip_all, clip_drum;
    u32 clip_from;
    Note clip[APP_CLIP];
    // the cursor was moved over an empty pattern: the hints give way to it for a while
    u8 aim;
    u32 aim_ms;
    // the T keys
    u8 t_used, wrote;
    // the pattern being picked
    int pick;
    u32 pick_ms;
    // one undo a gesture
    u32 gest_id, gest_ms, gest_serial;
    char msg[APP_MSG];
    u32 msg_ms;
    // a change was refused because the part is on the tape: for a while the menu opens on the row that frees it
    u8 kept;
    u32 kept_ms;
    // the count-in (COUNT_*): the owner's way of working, kept with the unit's settings and not with a project
    u8 count_in;
    // the keys' setup: the key it asks for now (LEARN_*), the answers so far, and whether it was put off (then it
    // no longer comes up by itself; the menu's row and the unit check still open it)
    u8 learn, keys_later;
    u8 learn_key[LEARN_KEYS];
    // a starter groove still untouched: the next click swaps it
    u8 starter_on, starter_next;
    u32 starter_track, starter_serial;
    // saving
    u32 edits, saved, seen, change_ms, unsaved_ms;
    char name[APP_NAME], last[APP_NAME];
    u8 keeps, link_set, settings_dirty, job;
    u32 tape_tries, saves, name_n;
    char job_name[40];
    // the menu
    u8 menu_sel, menu_top;
    u8 eu_hits, eu_steps, eu_turn, rnd_density, copy_from, starter_pick;
    u32 rnd_seed;
    // the song's screen
    u8 song_row, song_top;
    // the files' screen
    u8 files_kind, files_sel, files_top, files_sure;
    u32 file_n;
    char names[APP_NAMES];
    // the unit check
    u32 tick_last, tick_ms, ticks_off, keys_off;
    u8 badge_test, off_key;
    // a print's badge on the tape screen
    u8 badge, badge_part, badge_more;
    u32 badge_ms;
};

void app_start(App* a, const AppMem* m);
u32 app_input(App* a, u32 what, u32 key, s32 turn, u32 mode, u32 shift, u32 mine, u32 thread);
void app_shown(App* a, u32 where, u32 how);
void app_tape(App* a, u32 how);
void app_frame(App* a, void* canvas, u32 mode, u32 mine, u32 disk);

// ---- shared by the screens' files
static inline Part* a_part(App* a) { return &a->pj.part_of[a->pj.part & (SK_PARTS - 1)]; }
static inline Pattern* a_pattern(App* a) { return &a->pj.pat[a->pj.pattern < (u8)SK_PATTERNS ? a->pj.pattern : 0]; }
static inline Feel* a_feel(App* a) { return &a_pattern(a)->track[a->pj.part & (SK_PARTS - 1)].feel; }
static inline u32 a_track(const App* a) { return sk_track(a->pj.pattern, a->pj.part & (SK_PARTS - 1)); }
static inline u32 a_grid(App* a) { return GRID_PULSES[a_feel(a)->grid < (u8)GRIDS ? a_feel(a)->grid : 1]; }
static inline u32 a_len(const App* a) { return en_pattern_len(&a->pj, a->pj.pattern); }
static inline u32 a_serial(const App* a) { return a->edits + a->en.changed; }
u32 a_inst(const App* a);                       // the instrument the unit is on: 0 the synth, 1 the drum
u32 a_kind(App* a);                             // the part's kind, taken from the instrument when it has none
int a_part_for(const App* a, u32 inst);         // a part that instrument can use: its first, else the first with no kind yet; -1 for none
void a_say(App* a, const char* text);
void a_changed(App* a);                         // after any change to the project
void a_notes(App* a);                           // after a change to the part's notes: it is no longer what was printed
void a_undo(App* a);                            // before a change: the pattern as it is, for Lift
void a_gesture(App* a, u32 id);                 // the same, once for a run of changes of one kind
void a_snap(App* a);                            // the cursor back onto the grid and inside the pattern
void a_job(App* a, u32 job, const char* name);
enum { G_TOGGLE = 1, G_WRITE, G_SWING, G_BARS, G_CLEAR, G_START, G_STEP, G_NUDGE, G_SHEET = 16, G_MENU = 64, G_SONG = 200 };
static inline u32 a_keys_known(const App* a) { return a->play_key != 255 && a->stop_key != 255 && a->rec_key != 255; }
u32 a_can_record(App* a);                       // what the keys play can go into the part shown: its recording is on, it is this instrument's, and it is not on the tape
u32 a_recording(App* a);                        // and it does, now: the loop runs and records
u32 a_counts_in(App* a);                        // a start asked to record would count a bar in before the loop
u32 a_asked(const App* a);                      // ASK_REC, ASK_COUNT: what the tape's next start is asked to be
void a_count_start(App* a);                     // shift + the orange click: the next start counts a bar in and records; again: no longer; a loop of sekwenz's own: stop
u32 a_on_tape(App* a);                          // the part shown, in the pattern shown, was printed: it is kept as it is
u32 a_free(App* a);                             // before a change to that part's notes or feel: 1 when it may be made, else it says why not
u32 a_free_pattern(App* a);                     // the same before a change to the whole pattern: no part of it is on the tape
void a_unlock(App* a, u32 parts, u32 everywhere);   // those parts (a bit a part) are no longer on the tape: in the pattern shown, or in every pattern
void a_keys_open(App* a);                       // the keys' setup, from its first question
void a_swing(App* a, int steps);                // the home screen's and the menu's
void a_bars(App* a, int steps);
void a_grid_move(App* a, int steps);

// menu.cpp: the menu, the song's screen, the files' screen
enum { MI_HEAD = 0, MI_KEYS, MI_CHORD, MI_REPEAT, MI_ARP, MI_ARP_RATE, MI_ARP_OCT, MI_ARP_GATE, MI_SCALE, MI_ROOT, MI_RECORD, MI_COUNT, MI_MIDI_OUT, MI_KIND,
       MI_UNMUTE,
       MI_GRID, MI_SWING, MI_TIGHT, MI_SNAP, MI_GROOVE, MI_GROOVE_AMT, MI_HUMAN, MI_SPEED, MI_LANE_LEN, MI_SIG,
       MI_BARS, MI_EU_HITS, MI_EU_STEPS, MI_EU_TURN, MI_RANDOM, MI_STARTER, MI_COPY, MI_SHIFT_NOTES, MI_TIMES, MI_CLEAR,
       MI_SONG_PLAY, MI_SONG_EDIT, MI_SONG_AUTO,
       MI_GUIDE, MI_PASSES, MI_LANES, MI_TAIL, MI_ARM, MI_UNLOCK,
       MI_FILES, MI_PARTS, MI_EXPORT, MI_IMPORT, MI_TRANSPORT, MI_CHECK };
struct MenuRow {
    u8 id, group;
    const char* label;
};
u32 menu_rows();
const MenuRow* menu_row(u32 i);
void menu_open(App* a);
void menu_open_at(App* a, u32 id);              // on one of its rows
void menu_value(App* a, u32 id, SkText* t);
void menu_turn(App* a, u32 knob, int steps, u32 shift);
void menu_click(App* a, u32 knob);
void song_turn(App* a, u32 knob, int steps);
void song_click(App* a, u32 knob);
void song_key(App* a, u32 key, u32 shift);
void song_mute(App* a, u32 part);
void files_open(App* a, u32 kind);
void files_turn(App* a, u32 knob, int steps);
void files_click(App* a, u32 knob);
void files_key(App* a, u32 key);
const char* files_name(const App* a, u32 index);   // a file of the folder, or 0
u32 files_rows(const App* a);                   // the rows of the files' screen
const char* files_row(const App* a, u32 row);   // the file a row stands for; 0 for "new project"

// draw.cpp
void draw_page(App* a, void* canvas);
void draw_badge(App* a, void* canvas);
void draw_asleep(void* canvas);

// The step sheet's fields: what the four knobs set on each of its pages.
enum { SHEET_PAGES = 3, SHEET_CHORD = 100 };
static inline u32 a_sheet_pages() { return port_layer() ? (u32)SHEET_PAGES : (u32)SHEET_PAGES - 1u; }   // the last page is the lock layer's
u32 sheet_field(u32 page, u32 knob);
int sheet_lane(App* a);                         // the notes of the step it sets: a drum, one pitch (+ ED_PITCH) or ED_ANY
static inline u32 a_shift(const App* a) { return (a->held[1] >> (K_SHIFT - 32)) & 1u; }
// The kind a part is shown as before it has one: the instrument's.
static inline u32 a_kind_shown(const App* a) {
    u32 kind = a->pj.part_of[a->pj.part & (SK_PARTS - 1)].kind;
    return kind != (u32)KIND_NONE ? kind : a_inst(a) + 1u;
}
// The hints of an empty pattern are up (and the grid under them stays bare).
static inline u32 a_hinting(const App* a) { return st_count(&a->st, a_track(a)) == 0 && !a->sheet && !a->aim; }

#endif
