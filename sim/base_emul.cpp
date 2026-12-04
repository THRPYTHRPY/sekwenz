// sekwenz's simulator: a stand-in for the unit and for open-field's base, for the browser. The pack's own code
// (src/pack, src/ui, src/core) is compiled as it is and calls the op1f_ helpers below; the page (sim.js) calls
// the sim_ functions for keys, knobs, the clock and the frame.
//
// It is written from open-field's papers (module/build_r6e_card.h, docs/level-5.md), not from the firmware, and
// where the papers say nothing it guesses, each guess marked "guess". So it shows the screens and the flow; what
// the unit really does is settled on the unit. The rules the base holds a pack to (notes only from the
// sequencer's calls, files and painting only from the frame) are held here too, and each breach is counted.
#include "build_r6e_card.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;

#define SIM_EXPORT(name) __attribute__((export_name(#name), visibility("default")))
#define SIM_IMPORT(name) __attribute__((import_module("env"), import_name(#name)))

// What the page answers.
extern "C" {
SIM_IMPORT(js_note_on) void js_note_on(u32 host, u32 note, u32 velocity);
SIM_IMPORT(js_note_off) void js_note_off(u32 host, u32 note);
SIM_IMPORT(js_note_bend) void js_note_bend(u32 host, u32 note, s32 cents);
SIM_IMPORT(js_restart) void js_restart();
SIM_IMPORT(js_click) void js_click(u32 accent);                                           // the tape's metronome: a beat, 1 for a bar's first
SIM_IMPORT(js_tape_note) void js_tape_note(u32 track, u32 host, u32 note, u32 velocity);  // a tape track played back; velocity 0 ends the note
SIM_IMPORT(js_tape_quiet) void js_tape_quiet();                                           // the tape stopped: nothing of it sounds on
SIM_IMPORT(js_log) void js_log(const char* text);
SIM_IMPORT(js_store_get) int js_store_get(const char* key, void* out, u32 room);          // bytes, -1 none, -2 too large
SIM_IMPORT(js_store_set) void js_store_set(const char* key, const void* data, u32 bytes);
SIM_IMPORT(js_store_del) int js_store_del(const char* key);                               // 1 when it was there
SIM_IMPORT(js_store_list) int js_store_list(const char* prefix, char* names, u32 room);   // how many names
}

// The pack's functions, as its recipe names them.
extern "C" {
void sekwenz_frame(const Op1fFrame* now);
int sekwenz_input(const Op1fInput* e);
void sekwenz_tick(const Op1fTick* now);
int sekwenz_key(const Op1fKey* event);
void sekwenz_run(unsigned host, unsigned how);
int sekwenz_playing(unsigned host);
void sekwenz_shown(unsigned where, unsigned how);
void sekwenz_changed(unsigned where, unsigned which, unsigned how);
void sekwenz_wave(Op1fWaveBlock* now);
}

// The card: on the unit the pack tool writes it; here only its address matters.
extern "C" const Op1fCard op1f_card_sekwenz = { OP1F_CARD_MARK, 64, 8, 1, "sekwenz", 0, 0, 0, 0, 0, 0, 0, 0 };

static const u8 FONT[95][7] = {
#include "font.inc"
};

enum { WIDE = 480, TALL = 224, MEMORY_BYTES = 4718592, TAPES = 4, TRACK_CELLS = 432, CELL_PULSES = 12, TAPE_PULSES = TRACK_CELLS * CELL_PULSES,
       TAPE_EVENTS = 4096 };
// The keys. The first lines are the base's own numbers. Record, play, stop and the sequencer key have numbers
// the papers do not give, and neither do the keys that play notes: these are guesses, and the pack must not
// lean on them.
enum { K_HELP = 0, K_METRO = 1, K_SYNTH = 2, K_DRUM = 3, K_TAPE = 4, K_MIXER = 5, K_T1 = 6, K_LIFT = 10, K_DROP = 11, K_LEFT = 36, K_RIGHT = 37,
       K_SHIFT = 38, K_CLICK = 54, K_PRESS = 61 };
enum { K_REC = 33, K_PLAY = 34, K_STOP = 35, K_SEQ = 44 };          // guess
static const u8 SOUND_KEYS[8] = { 45, 46, 47, 16, 17, 18, 19, 20 };
static const u8 NOTE_KEYS[24] = { 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 39, 40, 41, 42, 43, 48, 49, 50, 51, 52, 53, 14 };   // guess
enum { WENT_NONE = 0, WENT_PACK = 1, WENT_BOTH = 2, WENT_UNIT = 3 };

static u16 fb[WIDE * TALL];
static u8 memory[MEMORY_BYTES] __attribute__((aligned(32)));

static struct Unit {
    u32 ms, frame;
    u32 mode;                   // 0 synth, 1 drum, 2 tape, 3 mixer
    u32 inst;                   // the instrument the unit is on
    u32 seq_screen;             // the sequencer's screen is up
    u32 seq_on[2];
    u32 notice_until;           // the unit's "sequencer off" notice
    u32 shift;
    u32 sound[2];
    int octave;
    u32 tempo;                  // beats a minute in hundredths
    u32 pulse, count, jumped;
    u32 tape_playing, tape_rec, rec_held, tape_track, tape_pos, tape;
    u32 metro;                  // the metronome clicks while the tape runs
    u32 tape_told;              // what `changed` must be told at the next frame, or 0
    u32 tape_ready;
    u32 disk;
    u32 shown_how, shown_where;
    u32 in_frame, in_call;      // the pack's frame function runs; one of its sequencer's calls runs
    u32 breaches, refused;
    u8 went[128];
    u8 knob_down[4], knob_turned[4];
    u8 pack_note[128];          // the notes the pack began
    u8 own_note[24], own_on[24], key_taken[24];
    u8 cells[4][TRACK_CELLS];   // what was recorded on each tape track, a cell CELL_PULSES long
    u32 wave_knob[4];           // the four effect values as the wave left them, 0..32767
    u32 wave_moved;
} unit;

// What the stand-in tape holds. The unit's tape records sound; this one records the notes that sounded, a track's
// in the order they came, and plays them back with the page's stand-in sounds whenever it runs. Guess, all of it:
// enough to hear a printed part from the tape while the next one is made.
struct TapeEvent {
    u16 pos;                    // the pulse of the tape it came at
    u8 note;
    u8 how;                     // the velocity, 0 for a note's end; 128 more for the drum
};
static TapeEvent tape_ev[4][TAPE_EVENTS];
static u32 tape_n[4], tape_at[4];   // how many a track holds, and the next one to play
static u8 tape_open[128];           // the synth's notes the recording has begun and not ended
static u32 tape_opens;

// ---------------------------------------------------------------- small things

static u32 text_len(const char* s) {
    u32 n = 0;
    while (s[n]) ++n;
    return n;
}

static void text_put(char* out, u32 room, const char* a, const char* b) {
    u32 at = 0;
    while (*a && at + 1 < room) out[at++] = *a++;
    while (b && *b && at + 1 < room) out[at++] = *b++;
    out[at] = 0;
}

static void number_put(char* out, u32 n) {
    char digits[12];
    u32 k = 0;
    do {
        digits[k++] = (char)('0' + n % 10u);
        n /= 10u;
    } while (n && k < sizeof digits);
    u32 at = 0;
    while (k) out[at++] = digits[--k];
    out[at] = 0;
}

static void breach(const char* what) {
    ++unit.breaches;
    js_log(what);
}

// ---------------------------------------------------------------- what sounds, and what the tape keeps of it

static void tape_keep(u32 host, u32 note, u32 velocity) {
    if (!unit.tape_playing || !unit.tape_rec || note > 127u) return;
    u32 t = unit.tape_track & 3u, pos = unit.tape_pos;
    if (host == 1u) {                                      // a drum hit: it ends by itself
        if (velocity == 0 || pos >= (u32)TAPE_PULSES || tape_n[t] + tape_opens >= (u32)TAPE_EVENTS) return;
    } else if (velocity) {                                 // a note: kept only where its end has room too
        if (pos >= (u32)TAPE_PULSES || tape_open[note] || tape_n[t] + tape_opens + 2u > (u32)TAPE_EVENTS) return;
        tape_open[note] = 1;
        ++tape_opens;
    } else {
        if (!tape_open[note]) return;
        tape_open[note] = 0;
        --tape_opens;
        if (pos >= (u32)TAPE_PULSES) pos = (u32)TAPE_PULSES - 1u;
    }
    TapeEvent* e = &tape_ev[t][tape_n[t]++];
    e->pos = (u16)pos;
    e->note = (u8)note;
    e->how = (u8)((velocity & 127u) | (host == 1u ? 128u : 0u));
}

static void sound_on(u32 host, u32 note, u32 velocity) {
    js_note_on(host, note, velocity);
    tape_keep(host, note, velocity);
}

static void sound_off(u32 host, u32 note) {
    js_note_off(host, note);
    tape_keep(host, note, 0);
}

// A recording ends: the notes still held end on the tape where it stopped.
static void tape_close() {
    for (u32 n = 0; n < 128u; ++n) {
        if (tape_open[n]) tape_keep(0, n, 0);
    }
}

static void tape_clear(u32 track) {
    for (u32 i = 0; i < (u32)TRACK_CELLS; ++i) unit.cells[track][i] = 0;
    tape_n[track] = tape_at[track] = 0;
}

static void tape_stop() {
    if (unit.tape_playing && unit.tape_rec) tape_close();
    unit.tape_playing = 0;
    unit.tape_rec = 0;
    js_tape_quiet();
}

// ---------------------------------------------------------------- the helpers of the base

extern "C" void op1f_log(int level, const char* file, int line, const char* format, ...) {
    js_log(format);
}

extern "C" unsigned op1f_ms() {
    return unit.ms;
}

extern "C" unsigned op1f_mask() {
    return 0;
}

extern "C" void op1f_unmask(unsigned) {
}

extern "C" void* op1f_memory(const Op1fCard* card, unsigned ask) {
    if (card != &op1f_card_sekwenz || ask != 1u) return 0;
    return unit.frame > 18u ? memory : 0;                  // the base clears it over its first frames
}

extern "C" int op1f_page_stand_in(const Op1fCard* card, unsigned ask, void* document) {
    if (!unit.in_frame) {
        breach("breach: op1f_page_stand_in outside the frame");
        return 0;
    }
    return card == &op1f_card_sekwenz && ask == 0u && !document;
}

static int may_sound() {
    if (!unit.in_call) {
        breach("breach: a note helper outside the sequencer's calls");
        return 0;
    }
    return unit.seq_on[unit.inst] != 0;
}

extern "C" int op1f_note_on(const Op1fCard*, unsigned note, unsigned velocity, unsigned) {
    if (!may_sound()) return 0;
    if (note > 127u || velocity == 0 || velocity > 127u || unit.pack_note[note]) {
        ++unit.refused;
        return 0;
    }
    unit.pack_note[note] = 1;
    sound_on(unit.inst, note, velocity);
    return 1;
}

extern "C" int op1f_note_off(const Op1fCard*, unsigned note, unsigned) {
    if (!may_sound()) return 0;
    if (note > 127u || !unit.pack_note[note]) {
        ++unit.refused;
        return 0;
    }
    unit.pack_note[note] = 0;
    sound_off(unit.inst, note);
    return 1;
}

extern "C" int op1f_note_bend(const Op1fCard*, unsigned note, int cents) {
    if (!may_sound()) return 0;
    if (unit.inst != 0u || note > 127u || !unit.pack_note[note]) return 0;
    js_note_bend(unit.inst, note, cents < -4800 ? -4800 : cents > 4800 ? 4800 : cents);
    return 1;
}

extern "C" int op1f_seq_restart(const Op1fCard*) {
    if (!may_sound()) return 0;
    if (unit.tape_playing) return 0;                       // guess: the tape's clock is not set back
    unit.pulse = 0;
    unit.jumped = 1;
    js_restart();
    return 1;
}

static void box(int x, int y, int w, int h, u32 colour) {
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < TALL; ++yy) {
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < WIDE; ++xx) fb[yy * WIDE + xx] = (u16)colour;
    }
}

static int text(int x, int y, const char* s, u32 colour, int scale) {
    if (!s || scale < 1 || scale > 8) return 0;
    int n = (int)text_len(s);
    if (n > 128) n = 128;
    for (int i = 0; i < n; ++i) {
        u32 c = (u8)s[i];
        if (c < 0x20u || c > 0x7eu) c = '?';
        const u8* rows = FONT[c - 0x20u];
        for (int r = 0; r < 7; ++r) {
            for (int b = 0; b < 5; ++b) {
                if (rows[r] & (0x10 >> b)) box(x + i * 6 * scale + b * scale, y + r * scale, scale, scale, colour);
            }
        }
    }
    return n ? (n * 6 - 1) * scale : 0;
}

static int may_paint(void* canvas) {
    if (!canvas) return 0;
    if (!unit.in_frame || canvas != (void*)fb) {
        breach("breach: painting outside the frame");
        return 0;
    }
    return 1;
}

extern "C" void op1f_paint_box(void* canvas, int x, int y, int w, int h, unsigned colour) {
    if (may_paint(canvas)) box(x, y, w, h, colour);
}

extern "C" void op1f_paint_line(void* canvas, int x0, int y0, int x1, int y1, int width, unsigned colour) {
    if (!may_paint(canvas)) return;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy, half = width / 2;
    for (int guard = 0; guard < 2000; ++guard) {
        box(x0 - half, y0 - half, width, width, colour);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

extern "C" int op1f_paint_text(void* canvas, int x, int y, const char* s, unsigned colour, int scale) {
    if (!s || scale < 1 || scale > 8) return 0;
    int n = (int)text_len(s);
    if (canvas && may_paint(canvas)) text(x, y, s, colour, scale);
    return n ? (n * 6 - 1) * scale : 0;
}

// The files: the page keeps them, a name "f<folder>/<file>".
static int file_key(unsigned folder, const char* name, char* out, u32 room) {
    if (folder > 1u) return OP1F_NO_FOLDER;
    u32 n = name ? text_len(name) : 0;
    if (n == 0 || n > 39u || name[0] == '.') return OP1F_BAD_NAME;
    for (u32 i = 0; i < n; ++i) {
        if (name[i] == '/' || name[i] == '\\') return OP1F_BAD_NAME;
    }
    text_put(out, room, folder ? "f1/" : "f0/", name);
    return 0;
}

static int in_frame(const char* what) {
    if (unit.in_frame) return 1;
    breach(what);
    return 0;
}

extern "C" int op1f_read(const Op1fCard*, unsigned folder, const char* name, void* buffer, unsigned room) {
    char key[64];
    if (!in_frame("breach: op1f_read outside the frame")) return OP1F_NOT_NOW;
    int bad = file_key(folder, name, key, sizeof key);
    if (bad) return bad;
    int got = js_store_get(key, buffer, room);
    return got == -1 ? OP1F_NO_FILE : got == -2 ? OP1F_TOO_LARGE : got;
}

extern "C" int op1f_write(const Op1fCard*, unsigned folder, const char* name, const void* data, unsigned bytes) {
    char key[64];
    if (!in_frame("breach: op1f_write outside the frame")) return OP1F_NOT_NOW;
    if (unit.disk) return OP1F_NOT_NOW;
    int bad = file_key(folder, name, key, sizeof key);
    if (bad) return bad;
    if (bytes > 1048576u) return OP1F_TOO_LARGE;
    js_store_set(key, data, bytes);
    return (int)bytes;
}

extern "C" int op1f_list(const Op1fCard*, unsigned folder, char* names, unsigned room) {
    if (!in_frame("breach: op1f_list outside the frame")) return OP1F_NOT_NOW;
    if (folder > 1u) return OP1F_NO_FOLDER;
    return js_store_list(folder ? "f1/" : "f0/", names, room);
}

extern "C" int op1f_remove(const Op1fCard*, unsigned folder, const char* name) {
    char key[64];
    if (!in_frame("breach: op1f_remove outside the frame")) return OP1F_NOT_NOW;
    if (unit.disk) return OP1F_NOT_NOW;
    int bad = file_key(folder, name, key, sizeof key);
    if (bad) return bad;
    return js_store_del(key) ? 0 : OP1F_NO_FILE;
}

// The tape's value: the page keeps it too, a name "tape/<number>".
static void tape_key(char* out, u32 room) {
    char n[12];
    number_put(n, unit.tape);
    text_put(out, room, "tape/", n);
}

extern "C" int op1f_value_get(const Op1fCard*, unsigned where, unsigned which, const char* key, char* out, unsigned room) {
    char name[32];
    if (!in_frame("breach: op1f_value_get outside the frame")) return OP1F_NOT_NOW;
    if (where != (unsigned)OP1F_KEEP_TAPE || which != 0u) return OP1F_BAD_NAME;
    if (!unit.tape_ready) return OP1F_NOT_NOW;
    tape_key(name, sizeof name);
    if (room == 0) return OP1F_TOO_LARGE;
    int got = js_store_get(name, out, room - 1u);
    if (got == -1) return OP1F_NO_FILE;
    if (got == -2) return OP1F_TOO_LARGE;
    out[got] = 0;
    return got;
}

extern "C" int op1f_value_set(const Op1fCard*, unsigned where, unsigned which, const char* key, const char* value) {
    char name[32];
    if (!in_frame("breach: op1f_value_set outside the frame")) return OP1F_NOT_NOW;
    if (where != (unsigned)OP1F_KEEP_TAPE || which != 0u) return OP1F_BAD_NAME;
    if (!unit.tape_ready || unit.tape_told) return OP1F_NOT_NOW;      // a tape was loaded and the pack has not been told yet
    tape_key(name, sizeof name);
    if (!value) {
        js_store_del(name);
        return 0;
    }
    if (text_len(value) > (u32)OP1F_VALUE_MOST) return OP1F_TOO_LARGE;
    js_store_set(name, value, text_len(value));
    return 0;
}

// ---------------------------------------------------------------- the sequencer's calls

static void call_run(u32 host, u32 how) {
    unit.in_call = 1;
    sekwenz_run(host, how);
    unit.in_call = 0;
    if (how == (u32)OP1F_RUN_STOP) {                       // the base ends every note the pack left sounding
        for (u32 n = 0; n < 128u; ++n) {
            if (unit.pack_note[n]) {
                unit.pack_note[n] = 0;
                sound_off(host, n);
            }
        }
    }
}

static void own_notes_off() {
    for (u32 i = 0; i < 24u; ++i) {
        if (unit.own_on[i]) {
            unit.own_on[i] = 0;
            sound_off(unit.inst, unit.own_note[i]);
        }
    }
}

static void set_instrument(u32 inst) {
    if (inst == unit.inst) return;
    own_notes_off();
    if (unit.seq_on[unit.inst]) call_run(unit.inst, OP1F_RUN_STOP);     // the unit changes instrument
    for (u32 i = 0; i < 24u; ++i) unit.key_taken[i] = 0;
    unit.inst = inst;
    unit.count = 0;
}

// A recording begins on the tape's track: from here on the track holds what sounds now, and no longer what it held.
static void tape_record() {
    u32 t = unit.tape_track & 3u, cell = unit.tape_pos / (u32)CELL_PULSES;
    for (u32 i = cell; i < (u32)TRACK_CELLS; ++i) unit.cells[t][i] = 0;
    tape_n[t] = tape_at[t];
    for (u32 n = 0; n < 128u; ++n) tape_open[n] = 0;
    tape_opens = 0;
    unit.tape_rec = 1;
    js_tape_quiet();
}

static void tape_start() {
    unit.tape_playing = 1;
    unit.tape_rec = 0;
    unit.tape_pos = 0;                                     // the sim's tape always starts at its beginning
    unit.pulse = 0;
    unit.jumped = 1;
    for (u32 t = 0; t < 4u; ++t) tape_at[t] = 0;
    if (unit.rec_held) tape_record();
    js_restart();
}

// What the unit itself does with a key the pack let go on.
static void unit_key(u32 key, u32 down) {
    if (key == (u32)K_SHIFT) return;
    if (key == (u32)K_REC) {
        unit.rec_held = down;
        if (down && unit.tape_playing && !unit.tape_rec) tape_record();
        return;
    }
    if (!down) return;
    if (key == (u32)K_SYNTH || key == (u32)K_DRUM) {
        set_instrument(key - (u32)K_SYNTH);
        unit.mode = unit.inst;
        unit.seq_screen = 0;
    } else if (key == (u32)K_TAPE || key == (u32)K_MIXER) {
        unit.mode = key - (u32)K_SYNTH;
        unit.seq_screen = 0;
    } else if (key == (u32)K_SEQ) {
        if (!unit.seq_screen) {                            // the sequencer's screen comes up; guess: and it is switched on
            unit.seq_screen = 1;
            unit.mode = unit.inst;
            if (!unit.seq_on[unit.inst]) {
                unit.seq_on[unit.inst] = 1;
                unit.count = 0;
                call_run(unit.inst, OP1F_RUN_ON);
            }
        } else if (unit.seq_on[unit.inst]) {               // on its screen the key switches it off and on
            unit.seq_on[unit.inst] = 0;
            unit.notice_until = unit.ms + 1200u;
            call_run(unit.inst, OP1F_RUN_STOP);
            for (u32 i = 0; i < 24u; ++i) unit.key_taken[i] = 0;
        } else {
            unit.seq_on[unit.inst] = 1;
            unit.notice_until = 0;
            unit.count = 0;
            call_run(unit.inst, OP1F_RUN_ON);
        }
    } else if (key == (u32)K_PLAY) {
        if (!unit.tape_playing) tape_start();
    } else if (key == (u32)K_STOP) {
        tape_stop();
    } else if (key >= (u32)K_T1 && key < (u32)K_T1 + 4u) {
        if (unit.mode == 2u && !unit.seq_screen && !unit.tape_rec) unit.tape_track = key - (u32)K_T1;
    } else if (key == (u32)K_LIFT) {
        // guess: Lift on the tape's screen takes what the track holds, all of this short tape; with shift, every track
        if (unit.mode == 2u && !unit.seq_screen && !unit.tape_rec) {
            for (u32 t = 0; t < 4u; ++t) {
                if (unit.shift || t == unit.tape_track) tape_clear(t);
            }
            js_tape_quiet();
        }
    } else if (key == (u32)K_LEFT || key == (u32)K_RIGHT) {
        if (unit.mode < 2u) {
            unit.octave += key == (u32)K_RIGHT ? 1 : -1;
            if (unit.octave < -3) unit.octave = -3;
            if (unit.octave > 3) unit.octave = 3;
        }
    } else {
        for (u32 i = 0; i < 8u; ++i) {
            if (key == SOUND_KEYS[i] && unit.mode < 2u) unit.sound[unit.inst] = i + 1u;
        }
    }
}

static int offer(u32 what, u32 key, int turn, u32 thread) {
    Op1fInput e;
    e.bytes = 40;
    e.what = what;
    e.key = key;
    e.turn = turn;
    e.mode = unit.seq_screen ? 7u : unit.mode;
    e.screen = unit.seq_screen ? 70u : unit.mode + 1u;
    e.shift = unit.shift;
    e.mine = unit.seq_screen;
    e.record = 0;
    e.thread = thread;
    unit.in_call = 1;                                      // an input function may begin and end notes
    int answer = sekwenz_input(&e);
    unit.in_call = 0;
    return answer;
}

static void key_event(u32 key, u32 down, u32 thread) {
    if (key > 127u) return;
    if (down) {
        if (unit.went[key]) return;                        // already down
        if (key == (u32)K_SHIFT) unit.shift = 1;
        int answer = offer(unit.shift && key != (u32)K_SHIFT ? OP1F_DOWN_SHIFT : OP1F_DOWN, key, 0, thread);
        unit.went[key] = (u8)(answer == 0 ? WENT_UNIT : answer == (int)OP1F_SEEN ? WENT_BOTH : WENT_PACK);
        if (unit.went[key] != (u8)WENT_PACK) unit_key(key, 1);
    } else {
        u32 went = unit.went[key];
        if (!went) return;
        unit.went[key] = 0;
        if (key == (u32)K_SHIFT) unit.shift = 0;
        if (went == (u32)WENT_PACK || went == (u32)WENT_BOTH) offer(OP1F_UP, key, 0, thread);
        if (went != (u32)WENT_PACK) unit_key(key, 0);
    }
}

// ---------------------------------------------------------------- what the page calls

extern "C" SIM_EXPORT(sim_start) void sim_start(u32 tempo) {
    unit.tempo = tempo ? tempo : 12000u;
    unit.inst = 1;
    unit.mode = 1;
    unit.sound[0] = unit.sound[1] = 1;
    unit.metro = 1;                                        // guess: on, so that the tape is heard to run
    unit.tape_told = OP1F_KEPT_START;
}

extern "C" SIM_EXPORT(sim_key) void sim_key(u32 key, u32 down) {
    key_event(key, down ? 1u : 0u, key >= 13u && key <= 53u ? 0u : 1u);
}

// A key of the keyboard, 0 to 23 from the left.
extern "C" SIM_EXPORT(sim_note) void sim_note(u32 index, u32 down, u32 velocity) {
    if (index >= 24u) return;
    u32 key = NOTE_KEYS[index];
    if (down) {
        if (unit.went[key]) return;
        int answer = offer(unit.shift ? OP1F_DOWN_SHIFT : OP1F_DOWN, key, 0, 0);
        unit.went[key] = (u8)(answer == 0 ? WENT_UNIT : answer == (int)OP1F_SEEN ? WENT_BOTH : WENT_PACK);
        if (unit.went[key] == (u8)WENT_PACK) return;
        int note = 53 + (int)index + 12 * unit.octave;
        if (note < 0 || note > 127) return;
        if (velocity == 0 || velocity > 127u) velocity = 100;
        if (unit.seq_on[unit.inst]) {
            Op1fKey k = { 32, OP1F_DOWN, unit.inst, (int)index, (u32)note, velocity, unit.shift, OP1F_FROM_KEYS };
            unit.in_call = 1;
            int took = sekwenz_key(&k);
            unit.in_call = 0;
            if (took) {
                unit.key_taken[index] = 1;
                return;
            }
        }
        unit.own_note[index] = (u8)note;                   // the instrument plays it itself
        unit.own_on[index] = 1;
        sound_on(unit.inst, (u32)note, velocity);
    } else {
        u32 went = unit.went[key];
        if (!went) return;
        unit.went[key] = 0;
        if (went == (u32)WENT_PACK || went == (u32)WENT_BOTH) offer(OP1F_UP, key, 0, 0);
        if (unit.key_taken[index]) {
            unit.key_taken[index] = 0;
            if (unit.seq_on[unit.inst]) {
                Op1fKey k = { 32, OP1F_UP, unit.inst, (int)index, (u32)(53 + (int)index + 12 * unit.octave), 0, 0, OP1F_FROM_KEYS };
                unit.in_call = 1;
                sekwenz_key(&k);
                unit.in_call = 0;
            }
        }
        if (unit.own_on[index]) {
            unit.own_on[index] = 0;
            sound_off(unit.inst, unit.own_note[index]);
        }
    }
}

extern "C" SIM_EXPORT(sim_turn) void sim_turn(u32 knob, int steps) {
    if (knob > 3u || steps == 0) return;
    if (unit.knob_down[knob]) unit.knob_turned[knob] = 1;
    offer(OP1F_TURN, knob, steps * 1024, 1);
}

// A knob pressed down and let go. Let go unturned, the firmware makes a click: a down and then an up.
extern "C" SIM_EXPORT(sim_knob) void sim_knob(u32 knob, u32 down) {
    if (knob > 3u) return;
    if (down) {
        if (unit.knob_down[knob]) return;
        unit.knob_down[knob] = 1;
        unit.knob_turned[knob] = 0;
        key_event((u32)K_PRESS + knob, 1, 1);
    } else {
        if (!unit.knob_down[knob]) return;
        unit.knob_down[knob] = 0;
        key_event((u32)K_PRESS + knob, 0, 1);
        if (!unit.knob_turned[knob]) {
            key_event((u32)K_CLICK + knob, 1, 1);
            key_event((u32)K_CLICK + knob, 0, 1);
        }
    }
}

// One pulse of the clock, 96 a quarter note.
extern "C" SIM_EXPORT(sim_pulse) void sim_pulse() {
    if (unit.tape_playing) {
        // the metronome, a click a beat while the tape runs, and what the tracks hold (the one recorded now does not play)
        if (unit.metro && unit.tape_pos % 96u == 0) js_click(unit.tape_pos % 384u == 0);
        for (u32 t = 0; t < 4u; ++t) {
            if (unit.tape_rec && t == unit.tape_track) continue;
            while (tape_at[t] < tape_n[t] && tape_ev[t][tape_at[t]].pos <= unit.tape_pos) {
                const TapeEvent* e = &tape_ev[t][tape_at[t]++];
                js_tape_note(t, e->how >> 7, e->note, e->how & 127u);
            }
        }
        if (unit.tape_rec) {
            u32 sounding = 0;
            for (u32 n = 0; n < 128u && !sounding; ++n) sounding = unit.pack_note[n];
            for (u32 i = 0; i < 24u && !sounding; ++i) sounding = unit.own_on[i];
            u32 cell = unit.tape_pos / (u32)CELL_PULSES;
            if (sounding && cell < (u32)TRACK_CELLS) unit.cells[unit.tape_track][cell] = 1;
        }
        ++unit.tape_pos;
    }
    if (unit.seq_on[unit.inst]) {
        Op1fTick t;
        t.bytes = 32;
        t.host = unit.inst;
        t.pulse = unit.pulse;
        t.count = unit.count++;
        t.tempo = unit.tempo;
        t.us = 60000000u / (unit.tempo * 96u / 100u);
        t.clock = unit.tape_playing ? (u32)OP1F_CLOCK_TAPE : (u32)OP1F_CLOCK_OWN;
        t.jumped = unit.jumped;
        unit.jumped = 0;
        unit.in_call = 1;
        sekwenz_tick(&t);
        unit.in_call = 0;
        // the lock layer's wave, a block of the sound that plays: here once a pulse, on four stand-in knobs
        Op1fWaveBlock w;
        for (u32 i = 0; i < sizeof w; ++i) ((u8*)&w)[i] = 0;
        w.bytes = OP1F_WAVE_BYTES;
        w.place = unit.inst ? (u32)OP1F_PLACE_DRUM + unit.sound[1] - 1u : unit.sound[0] - 1u;
        w.frames = 64;
        w.on = 1;
        w.effect_count = 4;
        for (u32 k = 0; k < 4u; ++k) {
            w.effect_values[k] = 16384;
            w.effect_low[k] = 0;
            w.effect_high[k] = 32767;
        }
        sekwenz_wave(&w);
        unit.wave_moved = 0;
        for (u32 k = 0; k < 4u; ++k) {
            int v = w.effect_values[k] < 0 ? 0 : w.effect_values[k] > 32767 ? 32767 : w.effect_values[k];
            unit.wave_knob[k] = (u32)v;
            if (v != 16384) unit.wave_moved |= 1u << k;
        }
    }
    if (++unit.pulse >= 48u) unit.pulse = 0;
}

extern "C" SIM_EXPORT(sim_tempo) void sim_tempo(u32 tempo) {
    if (tempo >= 4000u && tempo <= 20000u) unit.tempo = tempo;
}

// Another tape: 0 the next one (switched to), 1 a new one, 2 a copy of this one.
extern "C" SIM_EXPORT(sim_tape) void sim_tape(u32 how) {
    char from[32], to[32], value[512];
    tape_key(from, sizeof from);
    int got = js_store_get(from, value, sizeof value);
    tape_stop();
    if (how == 0u) {
        unit.tape = (unit.tape + 1u) % (u32)TAPES;
        unit.tape_told = OP1F_KEPT_LOADED;
    } else {
        unit.tape = (unit.tape + 1u) % (u32)TAPES;
        tape_key(to, sizeof to);
        if (how == 2u && got > 0) js_store_set(to, value, (u32)got);
        else js_store_del(to);
        unit.tape_told = OP1F_KEPT_MADE;
    }
    for (u32 t = 0; t < 4u; ++t) tape_clear(t);            // the sim keeps what a tape holds for the one in the unit only
}

// The metronome: a click a beat while the tape runs.
extern "C" SIM_EXPORT(sim_metro) void sim_metro(u32 on) {
    unit.metro = on ? 1u : 0u;
}

extern "C" SIM_EXPORT(sim_disk) void sim_disk(u32 on) {
    unit.disk = on ? 1u : 0u;
}

// What the page shows beside the screen.
extern "C" SIM_EXPORT(sim_state) u32 sim_state(u32 what) {
    switch (what) {
    case 0: return unit.seq_screen ? 7u : unit.mode;
    case 1: return unit.inst;
    case 2: return unit.seq_on[unit.inst];
    case 3: return unit.tape_playing;
    case 4: return unit.tape_rec;
    case 5: return unit.tape_track;
    case 6: return unit.tape;
    case 7: return unit.tempo;
    case 8: return unit.breaches;
    case 9: return unit.refused;
    case 10: return unit.sound[unit.inst];
    case 11: return (u32)(unit.octave + 3);
    case 12: return unit.wave_moved;
    case 13: return unit.shift;
    case 14: return unit.disk;
    case 15: return (u32)sekwenz_playing(unit.inst);
    case 16: return unit.metro;
    case 17: return unit.tape_pos / 384u + 1u;             // the tape's bar
    default: return 0;
    }
}

extern "C" SIM_EXPORT(sim_wave_knob) u32 sim_wave_knob(u32 knob) {
    return unit.wave_knob[knob & 3u];
}

// ---------------------------------------------------------------- the unit's own screens, drawn plainly

#define RGB(r, g, b) OP1F_COLOUR(r, g, b)
static const u32 INK = RGB(0xcd, 0xd0, 0xc2), DIM = RGB(0x6a, 0x6e, 0x70), DARK = RGB(0x2a, 0x2e, 0x32), RED = RGB(0xe5, 0x28, 0x17),
                 BLUE = RGB(0x5a, 0x90, 0xc8), OCHRE = RGB(0xc8, 0x92, 0x58);

static void unit_screen() {
    box(0, 0, WIDE, TALL, 0);
    if (unit.seq_screen) return;                           // the base's blank page: the pack paints it all
    char line[48], n[12];
    if (unit.mode < 2u) {
        text(24, 30, unit.mode ? "DRUM" : "SYNTH", INK, 5);
        number_put(n, unit.sound[unit.inst]);
        text_put(line, sizeof line, "sound ", n);
        text(24, 84, line, DIM, 2);
        text(24, 112, unit.seq_on[unit.inst] ? "sequencer: sekwenz, on" : "sequencer: sekwenz, off", unit.seq_on[unit.inst] ? OCHRE : DIM, 2);
        text(24, 150, "the unit's own screen (a stand-in)", DARK, 2);
        text(24, 176, "press the sequencer key", DIM, 2);
    } else if (unit.mode == 2u) {
        text(12, 8, "TAPE", INK, 2);
        number_put(n, unit.tape + 1u);
        text_put(line, sizeof line, "tape ", n);
        text(72, 8, line, DIM, 2);
        if (unit.tape_rec) text(160, 8, "REC", RED, 2);
        else if (unit.tape_playing) text(160, 8, "PLAY", INK, 2);
        for (u32 t = 0; t < 4u; ++t) {
            int y = 48 + (int)t * 38;
            number_put(n, t + 1u);
            text(12, y + 8, n, t == unit.tape_track ? INK : DIM, 2);
            box(36, y, TRACK_CELLS, 30, t == unit.tape_track ? RGB(0x20, 0x24, 0x28) : RGB(0x10, 0x12, 0x14));
            for (u32 i = 0; i < (u32)TRACK_CELLS; ++i) {
                if (unit.cells[t][i]) box(36 + (int)i, y + 4, 1, 22, t == unit.tape_track ? OCHRE : DIM);
            }
        }
        u32 cell = unit.tape_pos / (u32)CELL_PULSES;
        if (cell < (u32)TRACK_CELLS) box(36 + (int)cell, 44, 1, 156, unit.tape_rec ? RED : INK);
        for (u32 bar = 0; bar * 384u < (u32)TRACK_CELLS * (u32)CELL_PULSES; ++bar) box(36 + (int)(bar * 384u / (u32)CELL_PULSES), 198, 1, 4, DIM);
        number_put(n, unit.tape_pos / 384u + 1u);
        text_put(line, sizeof line, "bar ", n);
        text(12, 204, line, DIM, 2);
        text(unit.metro ? 326 : 314, 204, unit.metro ? "metronome on" : "metronome off", unit.metro ? DIM : DARK, 2);
    } else {
        text(24, 30, "MIXER", INK, 5);
        text(24, 150, "the unit's own screen (a stand-in)", DARK, 2);
    }
}

// The unit's "sequencer off" notice: the frame darkened, the notice over it.
static void notice() {
    for (u32 i = 0; i < (u32)(WIDE * TALL); ++i) fb[i] = (u16)((fb[i] >> 2) & 0x39e7u);
    box(150, 86, 180, 52, 0);
    box(150, 86, 180, 2, INK);
    box(150, 136, 180, 2, INK);
    text(174, 100, "SEQ OFF", INK, 3);
}

// One frame. Answers where the picture lies: 480 by 224 pixels of sixteen bits.
extern "C" SIM_EXPORT(sim_frame) const u16* sim_frame(u32 ms) {
    unit.ms = ms;
    ++unit.frame;
    unit.tape_ready = unit.frame > 3u;
    u32 covered = unit.seq_screen && unit.notice_until && (s32)(unit.notice_until - unit.ms) > 0;
    u32 how = unit.seq_screen ? (u32)OP1F_SHOWN_UP | (unit.seq_on[unit.inst] ? 0u : (u32)OP1F_SHOWN_OFF) | (covered ? (u32)OP1F_SHOWN_COVERED : 0u) : 0u;
    if (how != unit.shown_how || (how && unit.inst != unit.shown_where)) {
        unit.shown_how = how;
        unit.shown_where = unit.inst;
        sekwenz_shown(unit.inst, how);
    }
    if (unit.tape_ready && unit.tape_told) {
        u32 told = unit.tape_told;
        unit.tape_told = 0;
        sekwenz_changed(OP1F_KEEP_TAPE, 0, told);
    }
    unit_screen();
    Op1fFrame f;
    f.bytes = 40;
    f.frame = unit.frame;
    f.ms = unit.ms;
    f.mode = unit.seq_screen ? 7u : unit.mode;
    f.screen = unit.seq_screen ? 70u : unit.mode + 1u;
    f.shift = unit.shift;
    f.popup = 0;
    f.page = unit.seq_screen ? &op1f_card_sekwenz : 0;
    f.disk = unit.disk;
    f.canvas = fb;
    unit.in_frame = 1;
    sekwenz_frame(&f);
    unit.in_frame = 0;
    if (covered) notice();
    return fb;
}
