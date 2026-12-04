// sekwenz: what a project is made of. Plain data, no pointers: a project lies in the pack's working memory and is
// written to its file field by field (codec.cpp).
#ifndef SK_MODEL_H
#define SK_MODEL_H

#include "sk.h"

enum {
    SK_PPQ = 96,                    // pulses a quarter note, the unit's clock
    SK_PARTS = 8,                   // a project shows 4 or 8 of them
    SK_PATTERNS = 32,
    SK_TRACKS = SK_PATTERNS * SK_PARTS,
    SK_BARS_MOST = 64,
    SK_LANES = 24,                  // the drum's keys
    SK_KEY_FIRST = 53,              // the note of the keyboard's first key at the unit's own octave (F)
    SK_SECTIONS = 64,
    SK_REPEATS_MOST = 99,
    SK_PASSES_MOST = 16,            // a print's times through the pattern
    SK_NOTE_CAP = 100000,           // the notes of a whole project
    SK_TRACK_MOST = 16384,          // the notes of one part of one pattern
    SK_CHORD_MOST = 6,              // notes of a synth step
    SK_UNDO_MOST = 8,
    SK_LOCKS = 4                    // the effect's knobs
};

enum { KIND_NONE = 0, KIND_SYNTH = 1, KIND_DRUM = 2 };          // a part's kind: the instrument's number + 1
enum { KEYS_NOTES = 0, KEYS_LEVELS = 1, KEYS_CHORD = 2, KEYS_TRANSPOSE = 3, KEYS_MODES = 4 };
enum { ARP_OFF = 0, ARP_UP = 1, ARP_DOWN = 2, ARP_UPDOWN = 3, ARP_RANDOM = 4, ARP_PLAYED = 5, ARP_MODES = 6 };

// A note. `start` is where it stands on the grid; `micro` is how far from there it was played, kept so that the
// tightness can be changed later; `nudge` is the step sheet's.
enum { NF_RATCHET = 7, NF_SLIDE = 8, NF_LOCK0 = 16, NF_LOCKS = 0xf0 };
struct Note {
    u32 start;                      // pulses from the pattern's start
    u16 len;                        // pulses, 1 or more
    u8 pitch, vel;                  // 0..127, 1..127
    s8 micro, nudge;                // pulses
    u8 chance;                      // 1..100 percent
    u8 cond;                        // a play condition (COND_NAMES)
    u8 flags;                       // NF_RATCHET: repeats - 1; NF_SLIDE; NF_LOCK0 << knob
    u8 lock[SK_LOCKS];              // 0..127 for each locked knob
    u8 spare[3];
};                                  // 20 bytes

// How one part of one pattern feels.
struct Feel {
    u8 grid;                        // GRID_PULSES
    u8 swing;                       // 50..75 percent
    u8 tight;                       // 0..100: how far what was played is pulled to the grid
    u8 groove;                      // 0 none, 1.. a template
    u8 groove_amount;               // 0..100
    u8 human;                       // 0..100
    u8 speed;                       // SPEED_NUM
    u8 spare;
};

struct Track {
    Feel feel;
    u16 lane_len[SK_LANES];         // a drum's own length in pulses; 0 follows the pattern
};                                  // 56 bytes

struct Pattern {
    u8 bars;                        // 1..64; 0 until the pattern is first opened
    u8 filled;                      // the bars that hold what was made or copied: at least `bars`
    u8 sig;                         // SIG_NUM, SIG_UNIT
    u8 printed;                     // a bit a part: that part of this pattern is on the tape. It is not changed until
                                    // the tape's track is lifted, or the owner says the tape is empty where it stands
    Track track[SK_PARTS];
};

// What belongs to a part whatever the pattern.
struct Part {
    u8 kind;                        // KIND_*
    u8 sound;                       // the sound key (1..8) last pressed when its first note came; 0 unknown
    u8 sel;                         // the note last played: the drum selected, the note the blue click writes
    u8 sel_vel;
    u8 keys;                        // KEYS_*
    u8 chord;                       // chord memory's chord
    u8 repeat;                      // note repeat: RATE_PULSES
    u8 arp, arp_rate, arp_octaves, arp_gate;
    u8 scale, root;                 // scale lock: 0 off; the root 0..11
    u8 record;                      // what is played goes into the loop
    u8 midi_out;
    s8 transpose;                   // set by the keys in KEYS_TRANSPOSE
    u32 mute, solo;                 // a bit a drum lane
};                                  // 24 bytes

struct Section {
    u8 pattern, repeats;
    s8 transpose;
    u8 mutes;                       // a bit a part
};

enum { SK_MAGIC = 0x5a574b53u /* "SKWZ" */, SK_VERSION = 1 };

// Which of the tape's tracks: 1 to 4 once a T key was seen to pick one on the tape's screen. Before the first such
// key it is the track the tape stood on when sekwenz started or the tape was changed, whichever that is
// (TRACK_START: one and the same track until a T key comes, and no track a later run knows: a file holds it as
// not known). TRACK_LOST: not known.
enum { TRACK_NONE = 0, TRACK_START = 5, TRACK_LOST = 255 };

struct Project {
    u8 parts;                       // 4 or 8
    u8 pattern, part;               // the ones shown
    u8 song_len;                    // 0: the patterns in order, each once
    u8 passes;                      // a print's passes of the pattern
    u8 lanes;                       // print one drum a pass
    u8 tail;                        // 1 notes ring out after a print, 0 they are cut
    u8 printed;                     // a bit a part: printed since it last changed (the print guide's "on tape")
    u8 on_track[SK_PARTS];          // TRACK_*: the tape's track a part was printed to; TRACK_NONE while no pattern has
                                    // it on the tape, TRACK_LOST when its prints went to more than one
    Part part_of[SK_PARTS];
    Pattern pat[SK_PATTERNS];
    Section song[SK_SECTIONS];
};

// ---------------------------------------------------------------- the tables (data.cpp)

enum { GRIDS = 7, SIGS = 14, SPEEDS = 7, CONDS = 16, SCALES = 14, CHORDS = 16, RATES = 7, GROOVES = 12, STARTERS = 32, STARTER_ROWS = 8 };
enum { COND_FIRST = 12, COND_NOT_FIRST = 13, COND_PREV = 14, COND_NOT_PREV = 15 };
enum { CHORD_SCALE_3 = 14, CHORD_SCALE_4 = 15 };

extern const u8 GRID_PULSES[GRIDS];            // a grid's number is what a project file holds
extern const char* const GRID_NAMES[GRIDS];
extern const u8 GRID_ORDER[GRIDS];             // the grids as a knob steps through them: the longest step first
extern const u8 SIG_NUM[SIGS];
extern const u8 SIG_UNIT[SIGS];                 // pulses a beat of the signature
extern const char* const SIG_NAMES[SIGS];
extern const u8 SPEED_NUM[SPEEDS];              // in quarters: 4 is the tape's speed
extern const char* const SPEED_NAMES[SPEEDS];
extern const u8 COND_A[CONDS];
extern const u8 COND_B[CONDS];
extern const char* const COND_NAMES[CONDS];
extern const u16 SCALE_MASK[SCALES];            // bit n: the semitone n above the root is in the scale
extern const char* const SCALE_NAMES[SCALES];
extern const u8 CHORD_NOTES[CHORDS][SK_CHORD_MOST];   // semitones above the root, the root left out; 0 ends
extern const char* const CHORD_NAMES[CHORDS];
extern const u8 RATE_PULSES[RATES];             // 0 off
extern const char* const RATE_NAMES[RATES];
extern const char* const KEYS_NAMES[KEYS_MODES];
extern const char* const ARP_NAMES[ARP_MODES];
extern const char* const NOTE_NAMES[12];

struct Groove {
    const char* name;
    s8 time[16];                    // pulses, for each sixteenth of a bar
    s8 vel[16];
};
extern const Groove GROOVE_TABLE[GROOVES];

// A starter groove: rows of sixteen steps, 'X' loud, 'x' played, 'o' soft, '.' nothing. `key` counts the drum's keys.
struct StarterRow {
    u8 key;
    const char* steps;
};
struct Starter {
    const char* name;
    u8 swing;
    StarterRow row[STARTER_ROWS];   // a row with no steps ends the list
};
extern const Starter STARTER_TABLE[STARTERS];

u32 sk_bar_pulses(u32 sig);
u32 sk_grid_move(u32 grid, int by);                // the grid `by` places on in GRID_ORDER
void sk_project_fresh(Project* p);
void sk_pattern_open(Project* p, u32 pattern);      // gives a pattern its first length and feel
u32 sk_scale_fit(u32 scale, u32 root, u32 pitch);    // the pitch, or the nearest note of the scale under it
u32 sk_chord(const Part* part, u32 chord, u32 root, u8* out);   // the chord's notes on a root; answers how many

#endif
