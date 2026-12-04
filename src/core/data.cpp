// sekwenz: the tables, and the few functions that only read them. Every groove here was written for this pack.
#include "model.h"

const u8 GRID_PULSES[GRIDS] = { 48, 24, 12, 32, 16, 96, 8 };
const char* const GRID_NAMES[GRIDS] = { "1/8", "1/16", "1/32", "1/8T", "1/16T", "1/4", "1/32T" };
const u8 GRID_ORDER[GRIDS] = { 5, 0, 3, 1, 4, 2, 6 };

const u8 SIG_NUM[SIGS] = { 4, 3, 2, 5, 6, 7, 5, 6, 7, 9, 11, 12, 13, 15 };
const u8 SIG_UNIT[SIGS] = { 96, 96, 96, 96, 96, 96, 48, 48, 48, 48, 48, 48, 48, 48 };
const char* const SIG_NAMES[SIGS] = { "4/4", "3/4", "2/4", "5/4", "6/4", "7/4", "5/8", "6/8", "7/8", "9/8", "11/8", "12/8", "13/8", "15/8" };

const u8 SPEED_NUM[SPEEDS] = { 1, 2, 3, 4, 6, 8, 16 };
const char* const SPEED_NAMES[SPEEDS] = { "1/4x", "1/2x", "3/4x", "1x", "1.5x", "2x", "4x" };

const u8 COND_A[CONDS] = { 0, 1, 2, 1, 2, 3, 1, 2, 3, 4, 1, 5, 0, 0, 0, 0 };
const u8 COND_B[CONDS] = { 0, 2, 2, 3, 3, 3, 4, 4, 4, 4, 8, 8, 0, 0, 0, 0 };
const char* const COND_NAMES[CONDS] = { "always", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4", "1:8", "5:8",
                                        "first", "not 1st", "prev", "not prev" };

const u16 SCALE_MASK[SCALES] = {
    0xfff,          // off
    0xab5,          // major            0 2 4 5 7 9 11
    0x5ad,          // minor            0 2 3 5 7 8 10
    0x6ad,          // dorian           0 2 3 5 7 9 10
    0x5ab,          // phrygian         0 1 3 5 7 8 10
    0xad5,          // lydian           0 2 4 6 7 9 11
    0x6b5,          // mixolydian       0 2 4 5 7 9 10
    0x56b,          // locrian          0 1 3 5 6 8 10
    0x9ad,          // harmonic minor   0 2 3 5 7 8 11
    0xaad,          // melodic minor    0 2 3 5 7 9 11
    0x295,          // major pentatonic 0 2 4 7 9
    0x4a9,          // minor pentatonic 0 3 5 7 10
    0x4e9,          // blues            0 3 5 6 7 10
    0x555           // whole tone       0 2 4 6 8 10
};
const char* const SCALE_NAMES[SCALES] = { "off", "major", "minor", "dorian", "phrygian", "lydian", "mixolydian", "locrian", "harm minor",
                                          "mel minor", "major penta", "minor penta", "blues", "whole tone" };

const u8 CHORD_NOTES[CHORDS][SK_CHORD_MOST] = {
    { 0, 0, 0, 0, 0, 0 },           // one note
    { 4, 7, 0, 0, 0, 0 },           // major
    { 3, 7, 0, 0, 0, 0 },           // minor
    { 3, 6, 0, 0, 0, 0 },           // dim
    { 4, 8, 0, 0, 0, 0 },           // aug
    { 2, 7, 0, 0, 0, 0 },           // sus2
    { 5, 7, 0, 0, 0, 0 },           // sus4
    { 4, 7, 11, 0, 0, 0 },          // maj7
    { 3, 7, 10, 0, 0, 0 },          // min7
    { 4, 7, 10, 0, 0, 0 },          // 7
    { 4, 7, 11, 14, 0, 0 },         // maj9
    { 3, 7, 10, 14, 0, 0 },         // min9
    { 7, 0, 0, 0, 0, 0 },           // fifth
    { 12, 0, 0, 0, 0, 0 },          // octave
    { 0, 0, 0, 0, 0, 0 },           // the scale's triad
    { 0, 0, 0, 0, 0, 0 }            // the scale's seventh
};
const char* const CHORD_NAMES[CHORDS] = { "one note", "major", "minor", "dim", "aug", "sus2", "sus4", "maj7", "min7", "7", "maj9", "min9",
                                          "fifth", "octave", "scale 3", "scale 4" };

const u8 RATE_PULSES[RATES] = { 0, 96, 48, 32, 24, 16, 12 };
const char* const RATE_NAMES[RATES] = { "off", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const char* const KEYS_NAMES[KEYS_MODES] = { "notes", "16 levels", "chords", "transpose" };
const char* const ARP_NAMES[ARP_MODES] = { "off", "up", "down", "up-down", "random", "as played" };
const char* const NOTE_NAMES[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

const Groove GROOVE_TABLE[GROOVES] = {
    { "push",      { 0, 0, 0, 0, -2, 0, 0, 0, 0, 0, 0, 0, -2, 0, 0, 0 },      { 0, -4, 0, -4, 8, -4, 0, -4, 0, -4, 0, -4, 8, -4, 0, -4 } },
    { "lazy",      { 0, 0, 1, 0, 3, 0, 1, 0, 0, 0, 1, 0, 3, 0, 1, 0 },        { 4, -6, 0, -6, 6, -6, 0, -6, 4, -6, 0, -6, 6, -6, 0, -6 } },
    { "drunk",     { 0, 5, 2, 5, 0, 5, -1, 5, 0, 5, 2, 5, 0, 5, -1, 5 },      { 6, -12, 0, -12, 4, -12, 0, -12, 6, -12, 0, -12, 4, -12, 0, -12 } },
    { "shuffle",   { 0, 6, 0, 6, 0, 6, 0, 6, 0, 6, 0, 6, 0, 6, 0, 6 },        { 6, -18, 0, -18, 6, -18, 0, -18, 6, -18, 0, -18, 6, -18, 0, -18 } },
    { "boom bap",  { 0, 4, 0, 4, 2, 4, 0, 4, 0, 4, 0, 4, 2, 4, 0, 4 },        { 10, -14, 0, -14, 12, -14, 0, -14, 6, -14, 0, -14, 12, -14, 0, -14 } },
    { "funk",      { 0, -1, 0, 3, 0, -1, 0, 3, 0, -1, 0, 3, 0, -1, 0, 3 },    { 12, -6, 0, 6, 0, -6, 8, -6, 0, -6, 8, -6, 0, -6, 0, -6 } },
    { "house",     { 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 2, 0 },        { 4, -16, 14, -16, 4, -16, 14, -16, 4, -16, 14, -16, 4, -16, 14, -16 } },
    { "samba",     { 0, 3, 3, 1, 0, 3, 3, 1, 0, 3, 3, 1, 0, 3, 3, 1 },        { 10, -10, -4, 4, 10, -10, -4, 4, 10, -10, -4, 4, 10, -10, -4, 4 } },
    { "garage",    { 0, 7, 0, 7, 0, 7, 0, 7, 0, 7, 0, 7, 0, 7, 0, 7 },        { 4, -10, 0, 10, 4, -10, 0, -10, 4, -10, 0, 10, 4, -10, 0, -10 } },
    { "trap",      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },        { 10, -20, -6, -20, 4, -20, -6, -20, 10, -20, -6, -20, 4, -20, -6, -20 } },
    { "one drop",  { 0, 0, 3, 0, 0, 0, 3, 0, 0, 0, 3, 0, 0, 0, 3, 0 },        { -8, -8, 8, -8, -8, -8, 8, -8, 16, -8, 8, -8, -8, -8, 8, -8 } },
    { "accent",    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },        { 16, -16, 0, -16, 16, -16, 0, -16, 16, -16, 0, -16, 16, -16, 0, -16 } }
};

// The drum's keys these rows use, counted from the keyboard's first: 0 kick, 2 snare, 4 rim, 5 clap, 6 tambourine,
// 7 shaker, 8 closed hat, 10 open hat. That is how the unit's own kits are laid out; on another kit the hits fall
// on other sounds and can be moved.
enum { KICK = 0, SNARE = 2, RIM = 4, CLAP = 5, TAMB = 6, SHAKER = 7, HAT = 8, OPEN = 10 };
#define END { 0, 0 }
const Starter STARTER_TABLE[STARTERS] = {
    { "four floor", 50, { { KICK, "X...X...X...X..." }, { HAT, "..x...x...x...x." }, { CLAP, "....x.......x..." }, END } },
    { "house", 50, { { KICK, "X...X...X...X..." }, { HAT, "x.x.x.x.x.x.x.x." }, { OPEN, "..X...X...X...X." }, { CLAP, "....X.......X..." }, END } },
    { "deep house", 54, { { KICK, "X...X...X...X..." }, { RIM, "..x..x....x..x.." }, { OPEN, "..x...x...x...x." }, { SHAKER, "xoxoxoxoxoxoxoxo" },
                          { CLAP, "....X.......X..." }, END } },
    { "techno", 50, { { KICK, "X...X...X...X..." }, { HAT, "..x...x...x...x." }, { SHAKER, "oooooooooooooooo" }, { CLAP, "....x.......x..." },
                      { RIM, "...x......x....." }, END } },
    { "minimal", 50, { { KICK, "X...X...X...X..." }, { RIM, ".......x........" }, { HAT, "..x...x...x...x." }, { CLAP, "............X..." }, END } },
    { "boom bap", 58, { { KICK, "X.........X..x.." }, { SNARE, "....X.......X..." }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "boom bap 2", 60, { { KICK, "X..x......X....." }, { SNARE, "....X.......X..o" }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "hip hop", 56, { { KICK, "X......x..X....." }, { SNARE, "....X.......X..." }, { HAT, "x.xxx.x.x.xxx.x." }, END } },
    { "lo-fi", 62, { { KICK, "X.....x..x......" }, { SNARE, "....X.......X..." }, { HAT, "x.x.x.x.x.x.x.xo" }, { RIM, "..........o....." }, END } },
    { "trap", 50, { { KICK, "X.....x...x....." }, { CLAP, "........X......." }, { HAT, "x.x.x.x.x.x.xxxx" }, END } },
    { "trap 2", 50, { { KICK, "X..x......x..x.." }, { SNARE, "........X......." }, { HAT, "xxx.x.x.xxx.x.xx" }, { OPEN, "......x........." }, END } },
    { "drill", 50, { { KICK, "X..x......X....." }, { SNARE, "....X.........X." }, { HAT, "x..x..x.x..x..x." }, END } },
    { "funk", 52, { { KICK, "X..x..x...x..x.." }, { SNARE, "....X..o.o..X..o" }, { HAT, "x.x.x.x.x.x.x.x." }, { OPEN, "..............x." }, END } },
    { "funk 2", 52, { { KICK, "X.x....x.xx....." }, { SNARE, "....X..o....X..." }, { HAT, "XoxoXoxoXoxoXoxo" }, END } },
    { "disco", 50, { { KICK, "X...X...X...X..." }, { SNARE, "....X.......X..." }, { HAT, "x...x...x...x..." }, { OPEN, "..X...X...X...X." }, END } },
    { "rock", 50, { { KICK, "X.......x.x....." }, { SNARE, "....X.......X..." }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "rock 2", 50, { { KICK, "X..x....x.x....." }, { SNARE, "....X.......X..." }, { HAT, "X.x.X.x.X.x.X.x." }, END } },
    { "motown", 50, { { KICK, "X.....x.x.....x." }, { SNARE, "X...X...X...X..." }, { TAMB, "x.x.x.x.x.x.x.x." }, END } },
    { "one drop", 54, { { KICK, "........X......." }, { RIM, "........X......." }, { HAT, "o.X.o.X.o.X.o.X." }, END } },
    { "steppers", 50, { { KICK, "X...X...X...X..." }, { RIM, "........X......." }, { HAT, "..x...x...x...x." }, END } },
    { "two step", 50, { { KICK, "X.........X....." }, { SNARE, "....X.......X..." }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "jungle", 50, { { KICK, "X.....x...x....." }, { SNARE, "....X..o.o..X..o" }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "garage", 62, { { KICK, "X.........x....." }, { SNARE, "....X.......X..." }, { HAT, "..x...x...x...x." }, { SHAKER, "x.ox.ox.x.ox.ox." }, END } },
    { "break", 50, { { KICK, "X.x.......x....." }, { SNARE, "....X..o.o..X..." }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "break 2", 50, { { KICK, "X.x.......xx...." }, { SNARE, "....X..x.x..X..x" }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "bossa", 50, { { KICK, "X..xX..xX..xX..x" }, { RIM, "x..x..x...x.x..." }, { HAT, "oooooooooooooooo" }, END } },
    { "samba", 50, { { KICK, "X..xX..xX..xX..x" }, { RIM, "x.x..x.x.x.x..x." }, { SHAKER, "xoxxxoxxxoxxxoxx" }, END } },
    { "afro", 52, { { KICK, "X.....x.x.....x." }, { SNARE, "....X.......X..." }, { RIM, "..x..x....x..x.." }, { SHAKER, "x.xxx.xxx.xxx.xx" }, END } },
    { "dembow", 50, { { KICK, "X...X...X...X..." }, { SNARE, "...x..x....x..x." }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "dancehall", 50, { { KICK, "X.....x.X.....x." }, { SNARE, "...x..x....x..x." }, { HAT, "x.x.x.x.x.x.x.x." }, END } },
    { "electro", 50, { { KICK, "X.....x...x....." }, { SNARE, "....X.......X..." }, { HAT, "x.x.x.x.x.x.x.x." }, { CLAP, "............x..." }, END } },
    { "shuffle", 66, { { KICK, "X.........x....." }, { SNARE, "....X.......X..." }, { HAT, "XoxoXoxoXoxoXoxo" }, END } }
};
#undef END

u32 sk_bar_pulses(u32 sig) {
    if (sig >= (u32)SIGS) sig = 0;
    return (u32)SIG_NUM[sig] * (u32)SIG_UNIT[sig];
}

u32 sk_grid_move(u32 grid, int by) {
    int at = 3;                                           // a number no grid has: 1/16's place
    for (int i = 0; i < (int)GRIDS; ++i) {
        if (GRID_ORDER[i] == grid) at = i;
    }
    return GRID_ORDER[sk_clamp(at + by, 0, GRIDS - 1)];
}

static void feel_first(Feel* f) {
    f->grid = 1;
    f->swing = 50;
    f->tight = 100;
    f->groove = 0;
    f->groove_amount = 100;
    f->human = 0;
    f->speed = 3;
    f->spare = 0;
}

void sk_project_fresh(Project* p) {
    sk_zero(p, sizeof *p);
    p->parts = 4;
    p->passes = 1;
    p->tail = 1;
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
        Part* q = &p->part_of[i];
        q->sel = 60;
        q->sel_vel = 100;
        q->chord = 1;
        q->arp_rate = 4;
        q->arp_octaves = 1;
        q->arp_gate = 50;
        q->record = 1;
        q->midi_out = 1;
    }
    sk_pattern_open(p, 0);
}

void sk_pattern_open(Project* p, u32 pattern) {
    if (pattern >= (u32)SK_PATTERNS) return;
    Pattern* at = &p->pat[pattern];
    if (at->bars != 0) return;
    const Pattern* before = pattern > 0 && p->pat[pattern - 1].bars != 0 ? &p->pat[pattern - 1] : 0;
    at->bars = before ? before->bars : 1;
    at->filled = at->bars;
    at->sig = before ? before->sig : 0;
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
        if (before) at->track[i].feel = before->track[i].feel;
        else feel_first(&at->track[i].feel);
        for (u32 k = 0; k < (u32)SK_LANES; ++k) at->track[i].lane_len[k] = 0;
    }
}

u32 sk_scale_fit(u32 scale, u32 root, u32 pitch) {
    if (scale == 0 || scale >= (u32)SCALES || pitch > 127u) return pitch;
    u32 rel = sk_umod(pitch + 120u - sk_umod(root, 12), 12);
    u32 mask = SCALE_MASK[scale];
    while (!((mask >> rel) & 1u) && pitch > 0) {
        --pitch;
        rel = rel == 0 ? 11u : rel - 1u;
    }
    return pitch;
}

// The note `degrees` steps of the scale above a pitch that is in the scale.
static u32 scale_up(u32 scale, u32 root, u32 pitch, u32 degrees) {
    u32 mask = SCALE_MASK[scale == 0 || scale >= (u32)SCALES ? 1 : scale];
    u32 rel = sk_umod(pitch + 120u - sk_umod(root, 12), 12);
    while (degrees > 0 && pitch < 127u) {
        ++pitch;
        rel = rel == 11u ? 0 : rel + 1u;
        if ((mask >> rel) & 1u) --degrees;
    }
    return pitch;
}

u32 sk_chord(const Part* part, u32 chord, u32 root, u8* out) {
    u32 n = 0;
    if (root > 127u) root = 127u;
    out[n++] = (u8)root;
    if (chord >= (u32)CHORDS) return n;
    if (chord == (u32)CHORD_SCALE_3 || chord == (u32)CHORD_SCALE_4) {
        u32 scale = part->scale ? part->scale : 1u;
        u32 base = sk_scale_fit(scale, part->root, root);
        out[0] = (u8)base;
        u32 most = chord == (u32)CHORD_SCALE_4 ? 3u : 2u;
        for (u32 k = 1; k <= most; ++k) {
            u32 p = scale_up(scale, part->root, base, k * 2u);
            if (p <= 127u && p != out[n - 1]) out[n++] = (u8)p;
        }
        return n;
    }
    for (u32 k = 0; k < (u32)SK_CHORD_MOST - 1u; ++k) {
        u32 step = CHORD_NOTES[chord][k];
        if (step == 0) break;
        if (root + step <= 127u) out[n++] = (u8)(root + step);
    }
    return n;
}
