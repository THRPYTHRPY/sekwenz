// sekwenz: the pictures. Everything is painted anew each frame from what the app holds; nothing here changes it.
#include "app.h"

static const u32 C_WHITE = PORT_RGB(0xe6, 0xe8, 0xdc), C_GREY = PORT_RGB(0xa2, 0xa4, 0xa6), C_MID = PORT_RGB(0x6a, 0x6e, 0x72),
                 C_DARK = PORT_RGB(0x37, 0x3d, 0x42), C_DIM = PORT_RGB(0x1c, 0x20, 0x24), C_BLUE = PORT_RGB(0x7f, 0xb1, 0xe3),
                 C_BLUE_DIM = PORT_RGB(0x3c, 0x60, 0x87), C_OCHRE = PORT_RGB(0xc9, 0x9c, 0x5a), C_OCHRE_DIM = PORT_RGB(0x8a, 0x65, 0x3c),
                 C_RED = PORT_RGB(0xe5, 0x48, 0x27), C_RED_DIM = PORT_RGB(0x8c, 0x30, 0x1c), C_COLUMN = PORT_RGB(0x14, 0x24, 0x36),
                 C_CELL = PORT_RGB(0x26, 0x44, 0x66);
static const u32 KNOB[4] = { C_BLUE, C_OCHRE, C_GREY, C_RED };
static const u32 KNOB_DIM[4] = { C_BLUE_DIM, C_OCHRE_DIM, C_MID, C_RED_DIM };

enum { GX = 40, GW = 432, GY = 50, GH = 124, STRIP_Y = 181, FOOT_Y = 197, LIST_Y = 30, HINT_Y = 207 };

static int width(const char* s, int scale) {
    u32 n = sk_len(s);
    return n ? (int)(6u * n - 1u) * scale : 0;
}

static void put(void* c, int x, int y, const char* s, u32 colour, int scale) {
    if (s && s[0]) port_text(c, x, y, s, colour, scale);
}

static void put_mid(void* c, int mid, int y, const char* s, u32 colour, int scale) {
    put(c, mid - (width(s, scale) >> 1), y, s, colour, scale);
}

static void put_right(void* c, int right, int y, const char* s, u32 colour, int scale) {
    put(c, right - width(s, scale), y, s, colour, scale);
}

static void outline(void* c, int x, int y, int w, int h, u32 colour) {
    port_box(c, x, y, w, 1, colour);
    port_box(c, x, y + h - 1, w, 1, colour);
    port_box(c, x, y, 1, h, colour);
    port_box(c, x + w - 1, y, 1, h, colour);
}

// One knob's value and its name under it, in the knob's colour, in the knob's quarter of the screen's top.
static void knob_cell(void* c, u32 knob, const char* label, const char* value) {
    int mid = 60 + 120 * (int)knob;
    if (sk_len(value) > 6u) put_mid(c, mid, 7, value, KNOB[knob], 2);
    else put_mid(c, mid, 3, value, KNOB[knob], 3);
    put_mid(c, mid, 29, label, KNOB_DIM[knob], 2);
}

static void part_text(App* a, u32 i, SkText* t, u32 brief) {
    const Part* p = &a->pj.part_of[i];
    tx_u(t, i + 1u);
    if (p->kind == (u8)KIND_NONE) return;
    if (brief) {
        tx_c(t, p->kind == (u8)KIND_DRUM ? 'd' : 's');
    } else {
        tx_s(t, p->kind == (u8)KIND_DRUM ? " drum" : " synth");
        if (p->sound) tx_c(t, ' ');
    }
    if (p->sound) tx_u(t, p->sound);
}

// ---------------------------------------------------------------- the home screen

static void step_text(App* a, SkText* t) {
    u32 bar = sk_bar_pulses(a_pattern(a)->sig), at = sk_udiv(a->cur, bar);
    tx_u(t, at + 1u);
    tx_c(t, '.');
    tx_u(t, sk_udiv(a->cur - at * bar, a_grid(a)) + 1u);
}

// What the four knobs turn: the cursor's step and note, the grid, the pattern. With shift held, blue shows the
// note's nudge, ochre the swing and grey the bars.
static void home_top(App* a, void* c) {
    char text[16];
    SkText t;
    Feel* f = a_feel(a);
    Pattern* pat = a_pattern(a);
    Part* part = a_part(a);
    u32 shift = a_shift(a), drum = a_kind_shown(a) == (u32)KIND_DRUM;
    tx_start(&t, text, sizeof text);
    if (shift) {
        int lane = drum ? (int)en_lane(part->sel) : (int)part->sel + (int)ED_PITCH;
        int at = ed_step_first(&a->st, a_track(a), a->cur, a_grid(a), lane);
        if (at < 0) {
            tx_s(&t, "-");
        } else if (f->tight) {
            step_text(a, &t);                             // a cell move: the step it stands on
        } else {
            int v = st_notes_c(&a->st, a_track(a))[at].nudge;
            if (v > 0) tx_c(&t, '+');
            tx_i(&t, v);
        }
        knob_cell(c, 0, "nudge", text);
    } else {
        step_text(a, &t);
        knob_cell(c, 0, "step", text);
    }
    tx_start(&t, text, sizeof text);
    if (shift) {
        tx_u(&t, f->swing);
        tx_c(&t, '%');
    } else if (drum) {
        tx_u(&t, en_lane(part->sel) + 1u);
    } else {
        tx_note(&t, part->sel);
    }
    knob_cell(c, 1, shift ? "swing" : drum ? "drum" : "note", text);
    tx_start(&t, text, sizeof text);
    if (shift) tx_u(&t, pat->bars ? pat->bars : 1u);
    else tx_s(&t, GRID_NAMES[f->grid < (u8)GRIDS ? f->grid : 1]);
    knob_cell(c, 2, !shift ? "grid" : pat->bars > 1 ? "bars" : "bar", text);
    tx_start(&t, text, sizeof text);
    // what the loop does; while nothing runs: what the tape's next start is asked to be, or that the part is on the tape
    const char* label = a->en.printing ? "printing" : !a->en.running ? (a_asked(a) ? "rec ready" : a_on_tape(a) ? "on tape" : "pattern")
                                                    : a->en.count_left ? "count in" : a_recording(a) ? "recording" : a->en.song ? "song" : "playing";
    if (a->pick >= 0) {
        tx_u(&t, (u32)a->pick + 1u);
        label = "go to";
    } else if (a->en.next >= 0 && a->en.running) {
        tx_u(&t, (u32)a->en.next + 1u);
        label = "next";
    } else {
        tx_u(&t, a->pj.pattern + 1u);
    }
    knob_cell(c, 3, label, text);
}

static void sheet_top(App* a, void* c) {
    static const char* const LABELS[SHEET_PAGES][4] = {
        { "velocity", "length", "chance", "repeats" },
        { "nudge", "plays", "slide", "chord" },
        { "fx blue", "fx ochre", "fx grey", "fx orange" },
    };
    u32 track = a_track(a), g = a_grid(a), page = a->sheet_page < (u8)SHEET_PAGES ? a->sheet_page : 0;
    int lane = sheet_lane(a);
    for (u32 knob = 0; knob < 4u; ++knob) {
        char text[16];
        SkText t;
        tx_start(&t, text, sizeof text);
        u32 field = sheet_field(page, knob);
        int v = field == (u32)SHEET_CHORD ? ed_step_chord_get(&a->st, track, a->cur, g) : ed_step_get(&a->st, track, a->cur, g, lane, field);
        if (ed_step_first(&a->st, track, a->cur, g, lane) < 0) {
            tx_c(&t, '-');
        } else if (field == (u32)SHEET_CHORD) {
            tx_s(&t, a_part(a)->kind != (u8)KIND_SYNTH ? "-" : v < 0 ? "own" : CHORD_NAMES[v < (int)CHORDS ? v : 0]);
        } else if (field == (u32)SF_LEN) {
            u32 tenths = sk_udiv((u32)v * 10u, g), whole = sk_udiv(tenths, 10);
            tx_u(&t, whole);
            tx_c(&t, '.');
            tx_u(&t, tenths - whole * 10u);
        } else if (field == (u32)SF_CHANCE) {
            tx_u(&t, (u32)v);
            tx_c(&t, '%');
        } else if (field == (u32)SF_REPEATS) {
            tx_c(&t, 'x');
            tx_u(&t, (u32)v);
        } else if (field == (u32)SF_NUDGE) {
            if (v > 0) tx_c(&t, '+');
            tx_i(&t, v);
        } else if (field == (u32)SF_COND) {
            tx_s(&t, COND_NAMES[v >= 0 && v < (int)CONDS ? v : 0]);
        } else if (field == (u32)SF_SLIDE) {
            tx_s(&t, a_part(a)->kind != (u8)KIND_SYNTH ? "-" : v ? "on" : "off");
        } else if (v < 0) {
            tx_s(&t, "-");
        } else {
            tx_u(&t, (u32)v);
        }
        knob_cell(c, knob, LABELS[page][knob], text);
    }
}

static u32 lane_silent(const Part* part, u32 lane) {
    return part->solo ? !((part->solo >> lane) & 1u) : (part->mute >> lane) & 1u;
}

// A note by how hard it is played; the notes of a part that is on the tape, and so kept as it is, in the tape's ochre.
static u32 note_colour(const Note* n, u32 silent, u32 kept) {
    if (silent) return C_DARK;
    if (kept) return n->vel >= 100 ? C_OCHRE : C_OCHRE_DIM;
    return n->vel >= 100 ? C_WHITE : n->vel >= 64 ? C_GREY : C_MID;
}

// What PLAY does now that a recording is asked of the tape's next start.
static const char* ready_text(App* a) {
    return (a_asked(a) & ASK_COUNT) || a_counts_in(a) ? "PLAY: count in, record with the tape" : "PLAY: record with the tape";
}

static u32 in_lane(const Note* n, int lane) {
    if (lane < 0) return 1;
    if (lane >= (int)ED_PITCH) return n->pitch == (u32)(lane - (int)ED_PITCH);
    return en_lane(n->pitch) == (u32)lane;
}

// How far from its step a note is drawn, in pixels: where it sounds, by its nudge and by what the feel's quantize
// leaves of how it was played, worked out as the engine does. `keep` is that share in 256ths, `xs` a pulse's width
// in 65536ths of a pixel. Swing, groove and humanize are heard and not drawn.
static int note_shift(const Note* n, u32 keep, u32 xs) {
    int off = sk_clamp((s32)n->nudge + (((s32)n->micro * (s32)keep + 128) >> 8), -47, 47);
    return off < 0 ? -(int)(((u32)-off * xs) >> 16) : (int)(((u32)off * xs) >> 16);
}

// The pattern's bar in sight. The cursor is a cell of it: the blue knob's column and the ochre knob's row, marked
// in their colours at the grid's edges. A blue click puts or takes the note of that cell.
static void home_grid(App* a, void* c) {
    Part* part = a_part(a);
    Pattern* pat = a_pattern(a);
    u32 index = a->pj.part & (SK_PARTS - 1), track = a_track(a), count = st_count(&a->st, track);
    const Note* notes = st_notes_c(&a->st, track);
    u32 bar = sk_bar_pulses(pat->sig), from = a->view_bar * bar, to = from + bar, g = a_grid(a);
    u32 unit = SIG_UNIT[pat->sig < (u8)SIGS ? pat->sig : 0], xs = sk_udiv((u32)GW << 16, bar);
    u32 drum = a_kind_shown(a) == (u32)KIND_DRUM, bare = a_hinting(a), kept = a_on_tape(a);
    u32 keep = sk_udiv((100u - (u32)sk_min(a_feel(a)->tight, 100)) * 256u, 100);
#define PX(p) (GX + (int)((((u32)(p) - from) * xs) >> 16))

    // The rows. A drum part: one for each drum in use and for the cursor's, the lowest key at the bottom. A synth
    // part: a piano roll over the notes in use and the cursor's.
    u32 used = 0, rows = 0, lo = part->sel, hi = part->sel;
    u8 row_of[SK_LANES];
    int rh, top, cy;                                      // a row's height, where the top row starts, the cursor's row
    if (drum) {
        used = en_lanes_used(&a->en, index, 0) | (1u << en_lane(part->sel));
        for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) {
            row_of[lane] = (u8)rows;
            if ((used >> lane) & 1u) ++rows;
        }
        rh = (int)sk_udiv(GH, rows);
        if (rh > 20) rh = 20;
        top = GY + ((GH - (int)rows * rh) >> 1);
        cy = top + ((int)rows - 1 - (int)row_of[en_lane(part->sel)]) * rh;
    } else {
        for (u32 i = 0; i < count; ++i) {
            if (notes[i].pitch < lo) lo = notes[i].pitch;
            if (notes[i].pitch > hi) hi = notes[i].pitch;
        }
        while (hi - lo < 11u) {
            if (lo > 0) --lo;
            if (hi - lo < 11u && hi < 127u) ++hi;
        }
        if (hi - lo > 61u) {                              // more than fits: the highest notes, as long as the cursor stays in sight
            if (part->sel + 61u < hi) hi = part->sel + 61u;
            lo = hi - 61u;
        }
        rows = hi - lo + 1u;
        rh = (int)sk_udiv(GH, rows);
        if (rh > 10) rh = 10;
        top = GY + ((GH - (int)rows * rh) >> 1);
        cy = top + (int)(hi - part->sel) * rh;
    }
    int ch = rh > 3 ? rh - 1 : 2;

    int cx = 0, cw = 0;                                   // the cursor's column, when its step is in the bar shown
    if (a->cur >= from && a->cur < to) {
        cx = PX(a->cur);
        cw = PX(a->cur + g) - cx;
        if (cx + cw > GX + GW) cw = GX + GW - cx;
        port_box(c, cx, GY, cw, GH, C_COLUMN);
        port_box(c, cx, GY - 5, cw, 3, C_BLUE);
        port_box(c, cx, GY + GH + 2, cw, 3, C_BLUE);
    }
    if (!bare) {
        port_box(c, GX, cy, GW, ch, C_COLUMN);
        port_box(c, GX - 6, cy, 3, ch, C_OCHRE);
        port_box(c, GX + GW + 3, cy, 3, ch, C_OCHRE);
        if (cw) port_box(c, cx, cy, cw, ch, C_CELL);
    }
    for (u32 p = from, beat = 0; p < to; p += g) {
        port_box(c, PX(p), GY, 1, GH, p == from ? C_MID : beat == 0 ? C_DARK : C_DIM);
        beat += g;
        while (beat >= unit) beat -= unit;
    }
    port_box(c, GX + GW, GY, 1, GH, C_MID);

    int set = a->sheet ? sheet_lane(a) : (int)ED_ANY;     // with the step sheet up: the notes of the cursor's step it sets
    if (bare) {
        // nothing yet: the bare grid, and home_hints says what to do
    } else if (drum) {
        for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) {
            if (!((used >> lane) & 1u)) continue;
            int y = top + ((int)rows - 1 - (int)row_of[lane]) * rh;
            u32 silent = lane_silent(part, lane), chosen = lane == en_lane(part->sel);
            char text[4];
            SkText t;
            tx_start(&t, text, sizeof text);
            tx_u(&t, lane + 1u);
            int scale = rh >= 18 ? 2 : 1;
            put_right(c, GX - 10, y + ((rh - 7 * scale) >> 1), text, silent ? C_DARK : chosen ? C_WHITE : C_MID, scale);
            port_box(c, GX, y + rh - 1, GW, 1, C_DIM);
            u32 own = pat->track[index].lane_len[lane];
            if (own && own > from && own < to) port_box(c, PX(own) - 1, y, 2, rh - 1, C_OCHRE);   // where this drum's own loop ends
        }
        for (u32 i = st_lower(&a->st, track, from); i < count && notes[i].start < to; ++i) {
            const Note* nt = &notes[i];
            u32 lane = en_lane(nt->pitch);
            int y = top + ((int)rows - 1 - (int)row_of[lane]) * rh + 1, h = rh > 4 ? rh - 3 : 2;
            int x = PX(nt->start) + 1, w = PX(nt->start + g) - x - 1, by = note_shift(nt, keep, xs);
            if (w < 2) w = 2;
            if (by) x = sk_clamp(x + by, GX + 1, GX + GW - w);   // off its step: where it sounds, inside the bar
            u32 colour = note_colour(nt, lane_silent(part, lane), kept), repeats = (u32)(nt->flags & NF_RATCHET) + 1u;
            if (repeats > 1u && w >= (int)repeats * 2) {
                int each = (int)sk_udiv((u32)w, repeats);
                for (u32 k = 0; k < repeats; ++k) port_box(c, x + (int)k * each, y, each - 1, h, colour);
            } else {
                port_box(c, x, y, w, h, colour);
            }
            if ((nt->chance < 100 || nt->cond) && w >= 5 && h >= 5) port_box(c, x + 2, y + 2, w - 4, h - 4, 0);   // may stay silent: hollow
            if (nt->flags & NF_LOCKS) port_box(c, x, y, w, 1, C_RED);
            if (a->sheet && nt->start >= a->cur && nt->start < a->cur + g && in_lane(nt, set)) outline(c, x - 1, y - 1, w + 2, h + 2, C_BLUE);
        }
    } else {
        for (u32 pitch = lo, pc = sk_umod(lo, 12); pitch <= hi; ++pitch) {
            int y = top + (int)(hi - pitch) * rh;
            if (pc == 0) {                                // every C: a line and its name
                char text[8];
                SkText t;
                tx_start(&t, text, sizeof text);
                tx_note(&t, pitch);
                port_box(c, GX, y + rh - 1, GW, 1, C_DIM);
                put_right(c, GX - 10, y + rh - 8, text, C_MID, 1);
            }
            if (++pc >= 12u) pc = 0;
        }
        for (u32 i = st_lower(&a->st, track, from); i < count && notes[i].start < to; ++i) {
            const Note* nt = &notes[i];
            if (nt->pitch < lo || nt->pitch > hi) continue;
            u32 end = nt->start + nt->len < to ? nt->start + nt->len : to;
            int y = top + (int)(hi - nt->pitch) * rh, h = rh > 2 ? rh - 1 : 2;
            int x = PX(nt->start) + 1, w = PX(end) - x, by = note_shift(nt, keep, xs);
            if (by) {                                     // off its step: where it sounds, and cut at the bar's end
                x = sk_clamp(x + by, GX + 1, GX + GW - 2);
                if (x + w > GX + GW) w = GX + GW - x;
            }
            if (w < 2) w = 2;
            port_box(c, x, y, w, h, note_colour(nt, 0, kept));
            if (nt->flags & NF_SLIDE) port_box(c, x, y, 2, h, kept ? C_WHITE : C_OCHRE);
            if (nt->flags & NF_LOCKS) port_box(c, x, y, w, 1, C_RED);
            if (a->sheet && nt->start >= a->cur && nt->start < a->cur + g && in_lane(nt, set)) outline(c, x - 1, y - 1, w + 2, h + 2, C_BLUE);
        }
    }
    // the cell a blue click writes; with the sheet up, the cell it sets when it is on one note or drum
    if (!bare && cw && rh >= 6 && (!a->sheet || set != (int)ED_ANY)) outline(c, cx, drum ? cy : cy - 1, cw + 1, drum ? ch : ch + 2, C_BLUE);
    if (a->en.running && !a->en.done && a->en.pattern == a->pj.pattern) {
        u32 pos = a->en.grp[0].pos;
        if (pos >= from && pos < to) port_box(c, PX(pos), GY - 2, 2, GH + 4, a_recording(a) ? C_RED : C_WHITE);   // red: what is played is written
    }
#undef PX
}

// The part shown belongs to the other instrument than the one the unit is on: it is silent here and takes no notes.
// Said with both ways on: the T key of a part this instrument can use, or the other instrument's key.
static void home_other(App* a, void* c) {
    Part* part = a_part(a);
    u32 inst = a_inst(a), drum = inst == 1u;
    int to = a_part_for(a, inst);
    char first[40], second[40];
    SkText t;
    tx_start(&t, first, sizeof first);
    tx_s(&t, "part ");
    tx_u(&t, (u32)(a->pj.part & (SK_PARTS - 1)) + 1u);
    tx_s(&t, part->kind == (u8)KIND_DRUM ? " is a drum part" : " is a synth part");
    tx_start(&t, second, sizeof second);
    if (to >= 0) {
        if (to >= 4) tx_s(&t, "shift + ");
        tx_c(&t, 'T');
        tx_u(&t, ((u32)to & 3u) + 1u);
        if (a->pj.part_of[to].kind != (u8)KIND_NONE) tx_s(&t, drum ? ": a drum part" : ": a synth part");
        else tx_s(&t, drum ? ": a free part for the drum" : ": a free part for the synth");
    } else {
        tx_s(&t, drum ? "no part is free for the drum" : "no part is free for the synth");
    }
    const char* third = drum ? "or the synth key, to play this one" : "or the drum key, to play this one";
    int w = sk_max(sk_max(width(first, 2), width(second, 2)), width(third, 2)) + 24;
    port_box(c, 240 - (w >> 1), 76, w, 72, 0);
    outline(c, 240 - (w >> 1), 76, w, 72, C_MID);
    put_mid(c, 240, 84, first, C_WHITE, 2);
    put_mid(c, 240, 105, second, to >= 0 ? C_WHITE : C_GREY, 2);
    put_mid(c, 240, 126, third, C_GREY, 2);
}

// What to do with an empty pattern, said where the notes will be. The lines give way to the cursor while it is moved,
// and to a count-in.
static void home_hints(App* a, void* c) {
    Part* part = a_part(a);
    u32 pattern = a->pj.pattern, inst = a_inst(a);
    if (part->kind != (u8)KIND_NONE && part->kind != inst + 1u && (a->shown & SHOWN_UP)) {
        home_other(a, c);
        return;
    }
    if (!a_hinting(a) || a->en.count_left) return;
    char text[40];
    SkText t;
    const char* fill = 0;
    if (st_pattern_notes(&a->st, pattern) == 0 && pattern > 0 && st_pattern_notes(&a->st, pattern - 1u) != 0) {
        tx_start(&t, text, sizeof text);
        tx_s(&t, "click ochre: copy pattern ");
        tx_u(&t, pattern);
        fill = text;
    } else if (a_kind_shown(a) == (u32)KIND_DRUM) {
        fill = "click ochre: a starter groove";
    }
    // how to record with the tape running: what PLAY does now, or what to press first
    const char* rec = 0;
    if (!a_can_record(a) || a_recording(a)) {
        // nothing to record here, or it is being recorded
    } else if (a->en.running) {
        if (a_keys_known(a)) rec = "REC: record what you play";
    } else if (a_asked(a)) {
        rec = ready_text(a);
    } else {
        rec = a_keys_known(a) ? "REC, then PLAY: record with the tape" : "PLAY: record with the tape";
    }
    u32 lines = 4u + (rec ? 1u : 0u) + (fill ? 1u : 0u);
    int gap = lines > 5u ? 20 : 22, y = lines > 5u ? 53 : lines > 4u ? 56 : 67;
    put_mid(c, 240, y, "play the keys: they loop", C_WHITE, 2);
    if (rec) put_mid(c, 240, y += gap, rec, C_RED, 2);
    put_mid(c, 240, y += gap, "shift + keys: write at the step", C_GREY, 2);
    put_mid(c, 240, y += gap, "click blue: a note at the cursor", C_BLUE, 2);
    if (fill) put_mid(c, 240, y += gap, fill, C_OCHRE, 2);
    put_mid(c, 240, y + gap, "shift + grey: more bars", C_MID, 2);
}

// A count-in under way: its beat, large, in the middle of the grid, and a mark for each beat of the bar.
static void home_count(App* a, void* c) {
    u32 left = a->en.count_left, len = a->en.count_len, unit = a->en.count_unit;
    if (!a->en.running || left == 0 || unit == 0 || len < unit) return;
    if (left > len) left = len;                           // read while the tick writes them: never past the bar
    u32 beats = sk_udiv(len, unit), beat = sk_udiv(len - left, unit);
    if (beat >= beats) beat = beats - 1u;
    char text[8];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_u(&t, beat + 1u);
    enum { W = 176, H = 92, X = 240 - (W >> 1), Y = GY + ((GH - H) >> 1) };
    port_box(c, X, Y, W, H, 0);
    outline(c, X, Y, W, H, C_RED);
    put_mid(c, 240, Y + 9, text, C_WHITE, 8);
    int bw = (int)sk_udiv((u32)(W - 24) + 4u, beats) - 4;  // the marks, 4 apart, as wide as fit
    if (bw > 16) bw = 16;
    if (bw < 2) bw = 2;
    int x = 240 - (((int)beats * (bw + 4) - 4) >> 1);
    for (u32 i = 0; i < beats; ++i) port_box(c, x + (int)i * (bw + 4), Y + H - 17, bw, 6, i <= beat ? C_RED : C_DARK);
}

static void home_strip(App* a, void* c) {
    if (a->msg[0] && a->ms - a->msg_ms < 2200u) {
        put_mid(c, 240, STRIP_Y - 1, a->msg, C_WHITE, 2);
        return;
    }
    if ((a->shown & SHOWN_UP) && (a->shown & SHOWN_OFF)) {                   // nothing plays until it is switched on
        put_mid(c, 240, STRIP_Y - 1, "off: press the sequencer key", C_RED, 2);
        return;
    }
    if (a->en.running && a->en.count_left) {              // what the count is for
        put_mid(c, 240, STRIP_Y - 1, (a->en.rec || a->en.rec_always) && a_can_record(a) ? "after the count, the keys are recorded" : "after the count, the loop plays", C_GREY, 2);
        return;
    }
    if (!a->en.running && a_asked(a) && !a_hinting(a)) {  // what the tape's next start is asked to be (an empty pattern's hints say it themselves)
        put_mid(c, 240, STRIP_Y - 1, ready_text(a), C_RED, 2);
        return;
    }
    if (a->sheet) {                                       // what else is done to the step while its sheet is up
        put_mid(c, 240, STRIP_Y - 1, a_kind_shown(a) == (u32)KIND_DRUM ? "lift: cut  drop: paste  key: a drum" : "lift: cut  drop: paste  keys: notes", C_MID, 2);
        return;
    }
    Part* part = a_part(a);
    u32 kind = part->kind, now = kind ? a->en.sound[kind - 1u] : 0;
    if (kind && part->sound && now && now != part->sound && kind == a_inst(a) + 1u) {   // made with another sound than the one now on
        char text[40];
        SkText t;
        tx_start(&t, text, sizeof text);
        tx_s(&t, "this part was made with sound ");
        tx_u(&t, part->sound);
        put_mid(c, 240, STRIP_Y - 1, text, C_OCHRE_DIM, 2);
        return;
    }
    u32 bars = a_pattern(a)->bars;
    if (bars < 2) return;
    int bw = (int)sk_udiv(GW, bars);
    if (bw > 54) bw = 54;
    u32 playing = a->en.running && !a->en.done && a->en.pattern == a->pj.pattern;
    u32 at = playing ? sk_udiv(a->en.grp[0].pos, sk_bar_pulses(a_pattern(a)->sig)) : bars;
    for (u32 i = 0; i < bars; ++i) {
        int x = GX + (int)i * bw;
        port_box(c, x, STRIP_Y + 4, bw > 3 ? bw - 2 : 2, 5, i == a->view_bar ? C_BLUE : C_DARK);
        if (i == at) port_box(c, x, STRIP_Y + 4, bw > 3 ? bw - 2 : 2, 2, C_WHITE);
    }
}

static void home_foot(App* a, void* c) {
    if (a->sheet) {
        char text[16];
        SkText t;
        // the step, the pages on T1 to T3, what T4 has it set, and how it goes away
        tx_start(&t, text, sizeof text);
        step_text(a, &t);
        put(c, 8, FOOT_Y + 6, text, C_WHITE, 2);
        for (u32 p = 0; p < a_sheet_pages(); ++p) {
            int x = 76 + (int)p * 30;
            tx_start(&t, text, sizeof text);
            tx_c(&t, 'T');
            tx_u(&t, p + 1u);
            if (p == a->sheet_page) port_box(c, x - 4, FOOT_Y + 2, 31, 22, C_DARK);
            put(c, x, FOOT_Y + 6, text, p == a->sheet_page ? C_WHITE : C_MID, 2);
        }
        Part* part = a_part(a);
        int lane = sheet_lane(a);
        tx_start(&t, text, sizeof text);
        if (lane == (int)ED_ANY) {
            tx_s(&t, "all");
        } else if (lane >= (int)ED_PITCH) {
            tx_note(&t, part->sel);
        } else {
            tx_s(&t, "drum ");
            tx_u(&t, (u32)lane + 1u);
        }
        put(c, 166, FOOT_Y + 6, "T4", C_MID, 2);
        put(c, 194, FOOT_Y + 6, text, C_WHITE, 2);
        put_right(c, 472, FOOT_Y + 6, a->sheet_latched ? "click blue: done" : "let go: done", C_BLUE_DIM, 2);
        return;
    }
    u32 n = a->pj.parts > 4 ? 8u : 4u;
    int tw = n > 4u ? 60 : 120;
    for (u32 i = 0; i < n; ++i) {
        char text[16];
        SkText t;
        int x = (int)i * tw;
        u32 chosen = i == a->pj.part;
        tx_start(&t, text, sizeof text);
        part_text(a, i, &t, n > 4u);
        if (chosen) port_box(c, x + 2, FOOT_Y, tw - 4, 26, C_DARK);
        put_mid(c, x + (tw >> 1), FOOT_Y + 6, text, chosen ? C_WHITE : C_MID, 2);
        if ((a_pattern(a)->printed >> i) & 1u) port_box(c, x + tw - 11, FOOT_Y + 3, 5, 5, C_OCHRE);   // this pattern's part is on the tape, and kept as it is
    }
}

static void draw_home(App* a, void* c) {
    if (a->sheet) sheet_top(a, c);
    else home_top(a, c);
    home_grid(a, c);
    home_hints(a, c);
    home_count(a, c);
    home_strip(a, c);
    home_foot(a, c);
}

// ---------------------------------------------------------------- the menu, the song, the files

static void title(void* c, const char* left, const char* right) {
    put(c, 12, 7, left, C_WHITE, 2);
    put_right(c, 468, 7, right, C_MID, 2);
    port_box(c, 12, 25, 456, 1, C_DARK);
}

static void hint(App* a, void* c, const char* text) {
    if (a->msg[0] && a->ms - a->msg_ms < 2200u) put_mid(c, 240, HINT_Y, a->msg, C_WHITE, 2);
    else put_mid(c, 240, HINT_Y, text, C_MID, 2);
}

static void draw_menu(App* a, void* c) {
    title(c, "menu", a->name);
    u32 rows = menu_rows(), has_value = 0;
    for (u32 r = 0; r < 8u; ++r) {
        u32 i = a->menu_top + r;
        if (i >= rows) break;
        const MenuRow* row = menu_row(i);
        int y = LIST_Y + (int)r * 21;
        if (row->id == (u8)MI_HEAD) {
            put(c, 12, y + 4, row->label, C_OCHRE_DIM, 2);
            port_box(c, 24 + width(row->label, 2), y + 11, 444 - width(row->label, 2), 1, C_DIM);
            continue;
        }
        char text[32];
        SkText t;
        tx_start(&t, text, sizeof text);
        menu_value(a, row->id, &t);
        u32 chosen = i == a->menu_sel;
        if (chosen) {
            port_box(c, 12, y, 456, 20, C_DIM);
            port_box(c, 12, y, 4, 20, C_BLUE);
            has_value = text[0] != 0;
        }
        put(c, 28, y + 3, row->label, chosen ? C_WHITE : C_GREY, 2);
        put_right(c, 460, y + 3, text, chosen ? C_RED : C_MID, 2);
    }
    hint(a, c, has_value ? "blue: move  orange: set  grey: back" : "blue: move  click: go  grey: back");
}

static void draw_song(App* a, void* c) {
    title(c, "song", a->pj.song_len ? "as written" : "the patterns in order");
    u32 rows = en_song_count(&a->en), parts = a->pj.parts > 4 ? 8u : 4u;
    for (u32 r = 0; r < 7u; ++r) {
        u32 i = a->song_top + r;
        if (i >= rows) break;
        Section s;
        en_song_at(&a->en, i, &s);
        int y = LIST_Y + (int)r * 24;
        u32 chosen = i == a->song_row;
        char text[16];
        SkText t;
        if (chosen) port_box(c, 12, y, 456, 22, C_DIM);
        if (a->en.running && a->en.song && a->en.sec == i) port_box(c, 4, y + 7, 5, 8, C_WHITE);
        tx_start(&t, text, sizeof text);
        tx_u(&t, i + 1u);
        put(c, 20, y + 4, text, chosen ? C_BLUE : C_BLUE_DIM, 2);
        tx_start(&t, text, sizeof text);
        tx_s(&t, "pattern ");
        tx_u(&t, s.pattern + 1u);
        put(c, 64, y + 4, text, chosen ? C_OCHRE : C_OCHRE_DIM, 2);
        tx_start(&t, text, sizeof text);
        tx_c(&t, 'x');
        tx_u(&t, s.repeats);
        put(c, 208, y + 4, text, chosen ? C_GREY : C_MID, 2);
        tx_start(&t, text, sizeof text);
        if (s.transpose > 0) tx_c(&t, '+');
        tx_i(&t, s.transpose);
        put(c, 276, y + 4, text, chosen ? C_RED : C_RED_DIM, 2);
        for (u32 p = 0; p < parts; ++p) {                 // the parts that play in this section
            tx_start(&t, text, sizeof text);
            tx_u(&t, p + 1u);
            put(c, 348 + (int)p * 14, y + 4, text, (s.mutes >> p) & 1u ? C_DARK : C_GREY, 2);
        }
    }
    hint(a, c, "click blue: add  lift: remove  T: mute");
}

static void draw_files(App* a, void* c) {
    u32 midi = a->files_kind == (u8)FILES_MIDI, rows = files_rows(a);
    title(c, midi ? "import a .mid file" : "projects", a->name);
    if (a->job == (u8)JOB_LIST) {
        put_mid(c, 240, 100, "reading the folder", C_MID, 2);
        return;
    }
    if (rows == 0) {
        put_mid(c, 240, 86, "no .mid files yet", C_GREY, 2);
        put_mid(c, 240, 110, "put them in the sekwenz folder", C_MID, 2);
        put_mid(c, 240, 130, "of the unit's disk, over usb", C_MID, 2);
    }
    for (u32 r = 0; r < 8u; ++r) {
        u32 i = a->files_top + r;
        if (i >= rows) break;
        const char* file = files_row(a, i);
        int y = LIST_Y + (int)r * 21;
        u32 chosen = i == a->files_sel;
        char text[40];
        SkText t;
        tx_start(&t, text, sizeof text);
        tx_s(&t, file ? file : "+ new project");
        u32 n = sk_len(text);
        if (file && n > 4u) text[n - 4u] = 0;             // without its ending
        if (chosen) {
            port_box(c, 12, y, 456, 20, C_DIM);
            port_box(c, 12, y, 4, 20, C_BLUE);
        }
        u32 open = file && !midi && sk_same(text, a->name);
        put(c, 28, y + 3, text, chosen ? C_WHITE : C_GREY, 2);
        if (open) put_right(c, 460, y + 3, "open", C_OCHRE, 2);
    }
    hint(a, c, midi ? "click: into this pattern  grey: back" : "click: open  ochre: copy  lift: delete");
}

// ---------------------------------------------------------------- the unit check and the print guide

static void line(void* c, u32 row, const char* text, u32 colour) {
    put(c, 12, 30 + (int)row * 21, text, colour, 2);
}

static void draw_check(App* a, void* c) {
    char text[48];
    SkText t;
    title(c, "unit check", "sekwenz 1");
    tx_start(&t, text, sizeof text);
    tx_s(&t, "keys");
    for (u32 i = 0; i < 6u; ++i) {                        // the last six, the newest last
        if (a->lines < 6u - i) continue;
        const KeyLine* l = &a->line[(a->lines - (6u - i)) & (APP_LINES - 1)];
        tx_c(&t, ' ');
        tx_u(&t, l->key);
        tx_c(&t, l->what == (u8)IN_UP ? 'u' : l->what == (u8)IN_DOWN_SHIFT ? 's' : 'd');
    }
    line(c, 0, text, C_WHITE);
    tx_start(&t, text, sizeof text);
    if (a->lines) {
        const KeyLine* l = &a->line[(a->lines - 1u) & (APP_LINES - 1)];
        tx_s(&t, "last: mode ");
        tx_u(&t, l->mode);
        tx_s(&t, l->flags & 1u ? " on page" : " off page");
        tx_s(&t, l->flags & 2u ? " key thread" : " audio thread");
    } else {
        tx_s(&t, "press any key");
    }
    line(c, 1, text, C_GREY);
    tx_start(&t, text, sizeof text);
    tx_s(&t, "ticks ");
    tx_u(&t, a->en.ticks);
    tx_s(&t, a->en.clock == (u32)EN_CLOCK_TAPE ? "  clock tape" : a->en.clock == (u32)EN_CLOCK_MIDI ? "  clock midi" : "  clock own");
    tx_s(&t, "  jumps ");
    tx_u(&t, a->en.jumps);
    line(c, 2, text, C_GREY);
    tx_start(&t, text, sizeof text);
    tx_s(&t, "missed ");
    tx_u(&t, a->en.skipped);
    tx_s(&t, "  off page: ticks ");
    tx_u(&t, a->ticks_off);
    tx_s(&t, " keys ");
    tx_u(&t, a->keys_off);
    line(c, 3, text, C_GREY);
    // the three keys as sekwenz knows them; all three known: they are its own on this page
    static const char* const KEY_NAMES[3] = { "play key ", "  stop key ", "  rec key " };
    const u8 keys[3] = { a->play_key, a->stop_key, a->rec_key };
    tx_start(&t, text, sizeof text);
    for (u32 i = 0; i < 3u; ++i) {
        tx_s(&t, KEY_NAMES[i]);
        if (keys[i] != 255) tx_u(&t, keys[i]);
        else tx_c(&t, '?');
    }
    line(c, 4, text, a_keys_known(a) ? C_WHITE : C_OCHRE);
    tx_start(&t, text, sizeof text);
    tx_s(&t, "tape's project: ");
    tx_s(&t, a->name[0] ? a->name : "-");
    tx_s(&t, a->keeps ? "" : " (not kept)");
    line(c, 5, text, C_GREY);
    tx_start(&t, text, sizeof text);
    tx_s(&t, "notes ");
    tx_u(&t, a->st.first[SK_TRACKS]);
    tx_s(&t, "  saves ");
    tx_u(&t, a->saves);
    tx_s(&t, "  tempo ");
    tx_u(&t, sk_udiv(a->en.tempo, 100));
    line(c, 6, text, C_GREY);
    line(c, 7, a->badge_test ? "badge test on: look at the tape screen" : "badge test off", a->badge_test ? C_RED : C_GREY);
    hint(a, c, a->rec_key == 255 && a->play_key == 255 && a->stop_key == 255 ? "blue: set keys  orange: badge test" : "blue: forget keys  orange: badge test");
}

// The keys' setup: sekwenz is shown, one after the other, which keys of the unit are PLAY, STOP and REC.
static void draw_keys(App* a, void* c) {
    static const char* const NAMES[LEARN_KEYS] = { "PLAY", "STOP", "REC" };
    u32 at = a->learn < (u8)LEARN_KEYS ? a->learn : (u32)LEARN_KEYS - 1u;
    char text[24];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_u(&t, at + 1u);
    tx_s(&t, " of 3");
    title(c, "play, stop and record", text);
    line(c, 0, "sekwenz plays, stops and records with", C_GREY);
    line(c, 1, "the unit's own three keys. show it", C_GREY);
    line(c, 2, "once which they are:", C_GREY);
    tx_start(&t, text, sizeof text);
    tx_s(&t, "press ");
    tx_s(&t, NAMES[at]);
    put_mid(c, 240, 102, text, at == (u32)LEARN_REC ? C_RED : C_WHITE, 4);
    for (u32 i = 0; i < (u32)LEARN_KEYS; ++i) {           // the answers so far
        tx_start(&t, text, sizeof text);
        tx_s(&t, NAMES[i]);
        tx_c(&t, ' ');
        if (i < at) tx_u(&t, a->learn_key[i]);            // the key's number, as the unit counts its keys
        else tx_c(&t, i == at ? '?' : '-');
        put_mid(c, 96 + (int)i * 144, 156, text, i < at ? C_GREY : i == at ? C_WHITE : C_DARK, 2);
    }
    hint(a, c, a_keys_known(a) ? "grey: keep them  orange: start over" : "grey: later  orange: start over");
}

static void draw_guide(App* a, void* c) {
    title(c, "print to tape", "grey: back");
    // on sekwenz's own page REC is the loop's and the tape records nothing: the tape is recorded from its own screen
    // the track's T key is pressed even where the tape stands on it already: it is how sekwenz knows the track a
    // print goes to, and so which Lift frees the part again
    line(c, 0, "1  on the tape screen, press T1 to T4", C_GREY);
    line(c, 1, "2  there, hold REC and press PLAY", C_WHITE);
    line(c, 2, a->pj.lanes ? "3  one drum plays once through" : "3  the part plays once through", C_GREY);
    line(c, 3, "4  press STOP, then the next track", C_GREY);
    u32 parts = a->pj.parts > 4 ? 8u : 4u;
    for (u32 i = 0; i < parts; ++i) {
        const Part* p = &a->pj.part_of[i];
        char text[24];
        SkText t;
        tx_start(&t, text, sizeof text);
        part_text(a, i, &t, 0);
        int x = parts > 4u && i >= 4u ? 246 : 12, y = 122 + (int)(i & 3u) * 20;
        u32 printed = (a->pj.printed >> i) & 1u;
        put(c, x, y, text, i == a->pj.part ? C_WHITE : C_GREY, 2);
        put(c, x + 110, y, p->kind == (u8)KIND_NONE ? "empty" : printed ? "on tape" : "to print", p->kind == (u8)KIND_NONE ? C_DARK : printed ? C_OCHRE : C_RED, 2);
    }
    hint(a, c, a->en.arm_print ? "armed: the next tape start prints" : "once on tape, the part is kept as it is");
}

// ---------------------------------------------------------------- Help held down: every control of the screen, named

// Three rows a knob: what a turn does, what a click does, and one thing more (MORE names how).
static void help_knobs(void* c, const char* const* turn, const char* const* click, const char* const* hold) {
    static const char* const MORE[4] = { "hold", "shift + turn", "shift + turn", "shift + click" };
    for (u32 k = 0; k < 4u; ++k) {
        int mid = 60 + 120 * (int)k;
        if (turn[k][0]) {
            put_mid(c, mid, 4, "turn", KNOB_DIM[k], 1);
            put_mid(c, mid, 14, turn[k], KNOB[k], 2);
        }
        if (click[k][0]) {
            put_mid(c, mid, 36, "click", KNOB_DIM[k], 1);
            put_mid(c, mid, 46, click[k], KNOB[k], 2);
        }
        if (hold[k][0]) {
            put_mid(c, mid, 68, MORE[k], KNOB_DIM[k], 1);
            put_mid(c, mid, 78, hold[k], KNOB[k], 2);
        }
    }
    port_box(c, 12, 100, 456, 1, C_DARK);
}

enum { HELP_LINES = 7 };

static void help_lines(void* c, const char* const* lines) {
    for (u32 i = 0; i < (u32)HELP_LINES; ++i) put(c, 8, 105 + (int)i * 17, lines[i], i == 0 ? C_WHITE : C_GREY, 2);
}

static void draw_help(App* a, void* c) {
    static const char* const NONE[4] = { "", "", "", "" };
    static const char* const HOME_TURN[4] = { "step", "note", "grid", "pattern" };
    static const char* const HOME_CLICK[4] = { "put/take", "fill", "menu", "count menu" };
    static const char* const HOME_HOLD[4] = { "step sheet", "swing", "bars", "count in" };
    static const char* const HOME_LINES[HELP_LINES] = { "PLAY: tape and loop  REC: record keys", "keys: they loop   shift + keys: a step",
                                                        "shift + blue: nudge the note under it", "lift: undo  drop: redo  key+lift: erase",
                                                        "shift + lift: clear the part's notes", "hold blue + lift: cut step  drop: paste",
                                                        "T1-T4: parts   tape: REC + PLAY prints" };
    static const char* const HOME_NO_KEYS = "PLAY, STOP, REC: set them in the menu";   // the first line until the keys' setup is done
    static const char* const SHEET_CLICK[4] = { "done", "", "done", "" };
    static const char* const SHEET_LINES[HELP_LINES] = { "T1 T2 T3: pages   T4: one note / all", "1: velocity length chance repeats",
                                                         "2: nudge, when it plays, slide, chord", "3: the sound's four effect knobs",
                                                         "pick 'sekwenz lock' as the sound's lfo", "lift: cut  drop: paste  keys: its notes", "" };
    static const char* const SHEET_PLAIN[HELP_LINES] = { "T1 T2: pages   T4: one note / all", "1: velocity length chance repeats",
                                                         "2: nudge, when it plays, slide, chord", "lift: cut the step   drop: paste it",
                                                         "keys: the step takes their notes", "let go of blue, and it is home again", "" };
    static const char* const SHEET_TURN[SHEET_PAGES][4] = { { "velocity", "length", "chance", "repeats" }, { "nudge", "plays", "slide", "chord" },
                                                            { "fx blue", "fx ochre", "fx grey", "fx orange" } };
    static const char* const MENU_TURN[4] = { "move", "", "", "change" };
    static const char* const MENU_CLICK[4] = { "do it", "", "back", "do it" };
    static const char* const MENU_LINES[HELP_LINES] = { "part: what the keys do", "feel: grid, swing, quantize, groove",
                                                        "quantize off: timing stays as played", "snap notes to grid: moves them for good",
                                                        "pattern: length, fills, copies, clear", "song, print, project",
                                                        "nothing here is needed to play" };
    static const char* const SONG_TURN[4] = { "row", "pattern", "times", "up / down" };
    static const char* const SONG_CLICK[4] = { "add a row", "", "back", "play song" };
    static const char* const SONG_LINES[HELP_LINES] = { "lift: take the row out", "T1-T4: a part stays silent in this row",
                                                        "untouched, the song is the patterns", "in order, each once",
                                                        "PLAY: the song, with the tape", "click orange: the song, tape standing", "" };
    static const char* const KEYS_CLICK[4] = { "", "", "later", "start over" };
    static const char* const KEYS_LINES[HELP_LINES] = { "press the key the screen names", "then, while sekwenz's page is up:",
                                                        "PLAY starts the tape and the loop", "REC records your keys into the loop",
                                                        "anywhere else they stay the tape's", "menu > project: set them again",
                                                        "unit check, blue click: forget them" };
    static const char* const FILES_TURN[4] = { "move", "", "", "" };
    static const char* const FILES_CLICK[4] = { "open", "copy", "back", "open" };
    static const char* const FILES_LINES[HELP_LINES] = { "lift, twice: delete the file", "every tape keeps its own project",
                                                         "the files are in the sekwenz folder", "of the unit's disk, over usb", "", "", "" };
    static const char* const BACK_CLICK[4] = { "", "", "back", "" };
    static const char* const BACK_LINES[HELP_LINES] = { "grey click: back to the menu", "", "", "", "", "", "" };
    switch (a->screen) {
    case SCR_HOME:
        if (a->sheet) {
            help_knobs(c, SHEET_TURN[a->sheet_page < (u8)SHEET_PAGES ? a->sheet_page : 0], SHEET_CLICK, NONE);
            help_lines(c, port_layer() ? SHEET_LINES : SHEET_PLAIN);
        } else {
            // shift + the orange click, named for what it does now; the keys, once sekwenz knows them
            const char* const hold[4] = { HOME_HOLD[0], HOME_HOLD[1], HOME_HOLD[2],
                                          a->en.running && a->en.clock != (u32)EN_CLOCK_TAPE ? "stop"
                                          : !a->en.running && (a_asked(a) & ASK_COUNT) ? "no count" : HOME_HOLD[3] };
            const char* lines[HELP_LINES];
            for (u32 i = 0; i < (u32)HELP_LINES; ++i) lines[i] = HOME_LINES[i];
            if (!a_keys_known(a)) lines[0] = HOME_NO_KEYS;
            help_knobs(c, HOME_TURN, HOME_CLICK, hold);
            help_lines(c, lines);
        }
        break;
    case SCR_MENU:
        help_knobs(c, MENU_TURN, MENU_CLICK, NONE);
        help_lines(c, MENU_LINES);
        break;
    case SCR_SONG:
        help_knobs(c, SONG_TURN, SONG_CLICK, NONE);
        help_lines(c, SONG_LINES);
        break;
    case SCR_FILES:
        help_knobs(c, FILES_TURN, FILES_CLICK, NONE);
        help_lines(c, FILES_LINES);
        break;
    case SCR_KEYS:
        help_knobs(c, NONE, KEYS_CLICK, NONE);
        help_lines(c, KEYS_LINES);
        break;
    default:
        help_knobs(c, NONE, BACK_CLICK, NONE);
        help_lines(c, BACK_LINES);
        break;
    }
}

void draw_page(App* a, void* c) {
    port_box(c, 0, 0, PORT_WIDE, PORT_TALL, 0);
    if (a->help) {
        draw_help(a, c);
        return;
    }
    switch (a->screen) {
    case SCR_MENU: draw_menu(a, c); break;
    case SCR_SONG: draw_song(a, c); break;
    case SCR_FILES: draw_files(a, c); break;
    case SCR_CHECK: draw_check(a, c); break;
    case SCR_GUIDE: draw_guide(a, c); break;
    case SCR_KEYS: draw_keys(a, c); break;
    default: draw_home(a, c); break;
    }
}

// ---------------------------------------------------------------- the badge on the tape screen

// The badge over the tape screen, in its top right corner: wide enough for "next 2 synth 8" in the larger letters.
enum { BADGE_X = 298, BADGE_Y = 4, BADGE_W = 178, BADGE_H = 40 };

void draw_asleep(void* c) {
    enum { X = BADGE_X, Y = BADGE_Y, W = BADGE_W, H = BADGE_H };
    port_box(c, X, Y, W, H, 0);
    outline(c, X, Y, W, H, C_RED);
    put(c, X + 6, Y + 5, "sekwenz off", C_RED, 2);
    put(c, X + 6, Y + 26, "switch its sequencer on", C_WHITE, 1);
}

void draw_badge(App* a, void* c) {
    enum { X = BADGE_X, Y = BADGE_Y, W = BADGE_W, H = BADGE_H };
    char text[24];
    SkText t;
    port_box(c, X, Y, W, H, 0);
    outline(c, X, Y, W, H, C_MID);
    tx_start(&t, text, sizeof text);
    if (a->badge == (u8)BADGE_PRINTING) {
        u32 len = a->en.c_len ? a->en.c_len : 1u, bar = sk_bar_pulses(a->pj.pat[a->en.pattern < (u32)SK_PATTERNS ? a->en.pattern : 0].sig);
        u32 pos = a->en.grp[0].pos, done, total;
        if (a->en.song) {
            total = en_song_count(&a->en);
            done = a->en.sec;
        } else {
            u32 passes = a->pj.passes ? a->pj.passes : 1u;
            total = passes * len;
            done = a->en.pass * len + pos;
        }
        if (a->en.done) done = total;
        tx_s(&t, "part ");
        tx_u(&t, a->badge_part + 1u);
        tx_c(&t, ' ');
        tx_u(&t, sk_udiv(pos, bar) + 1u);
        tx_c(&t, '/');
        tx_u(&t, sk_udiv(len, bar));
        put(c, X + 6, Y + 5, text, C_WHITE, 2);
        port_box(c, X + 6, Y + 26, W - 12, 7, C_DARK);
        port_box(c, X + 6, Y + 26, (int)sk_udiv((u32)(W - 12) * (done < total ? done : total), total ? total : 1u), 7, C_RED);
        return;
    }
    if (a->badge == (u8)BADGE_DONE) {
        tx_s(&t, "part ");
        tx_u(&t, a->badge_part + 1u);
        tx_s(&t, " done");
        put(c, X + 6, Y + 5, text, C_WHITE, 2);
        tx_start(&t, text, sizeof text);
        if (a->badge_more) {
            tx_s(&t, "next drum");
        } else {
            u32 next = SK_PARTS;
            for (u32 k = 1; k <= a->pj.parts && next == (u32)SK_PARTS; ++k) {   // the next part that waits for its print
                u32 i = a->badge_part + k;
                while (i >= a->pj.parts) i -= a->pj.parts;
                if (a->pj.part_of[i].kind != (u8)KIND_NONE && !((a->pj.printed >> i) & 1u)) next = i;
            }
            if (next == (u32)SK_PARTS) {
                tx_s(&t, "all on tape");
            } else {
                tx_s(&t, "next ");                         // the part, its instrument and the sound it was made with
                part_text(a, next, &t, 0);
            }
        }
        put(c, X + 6, Y + 22, text, C_OCHRE, 2);
        return;
    }
    if (a->badge == (u8)BADGE_FREED) {                    // the tape's track was lifted: sekwenz takes changes to its part again
        if (a->badge_more) {                              // every track, or a track that held more than one part
            tx_s(&t, a->badge_more == 1 ? "all lifted" : "track lifted");
        } else {
            tx_s(&t, "part ");
            tx_u(&t, a->badge_part + 1u);
            tx_s(&t, " lifted");
        }
        put(c, X + 6, Y + 5, text, C_WHITE, 2);
        put(c, X + 6, Y + 22, "free to edit", C_OCHRE, 2);
        return;
    }
    if (a->badge == (u8)BADGE_KEPT) {                     // a Lift, and whether it was this part's track is not known
        tx_s(&t, "part ");
        tx_u(&t, a->badge_part + 1u);
        tx_s(&t, " kept");
        put(c, X + 6, Y + 5, text, C_WHITE, 2);
        // its track is known and the tape's is not: that track's T key says so, then Lift; else only the menu's row frees it
        tx_start(&t, text, sizeof text);
        if (a->badge_more) {
            tx_c(&t, 'T');
            tx_u(&t, a->badge_more);
            tx_s(&t, ", then lift");
        } else {
            tx_s(&t, "menu frees it");
        }
        put(c, X + 6, Y + 22, text, C_OCHRE, 2);
        return;
    }
    put(c, X + 6, Y + 5, "sekwenz", C_WHITE, 2);
    put(c, X + 6, Y + 22, "badge test", C_OCHRE, 2);
}
