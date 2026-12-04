#include "codec.h"
#include "engine.h"

struct Bytes {
    u8* at;
    u32 used, room, bad;
};

static void put8(Bytes* b, u32 v) {
    if (b->used < b->room) b->at[b->used] = (u8)v;
    else b->bad = 1;
    ++b->used;
}
static void put16(Bytes* b, u32 v) {
    put8(b, v);
    put8(b, v >> 8);
}
static void put32(Bytes* b, u32 v) {
    put16(b, v);
    put16(b, v >> 16);
}
static u32 get8(Bytes* b) {
    if (b->used < b->room) return b->at[b->used++];
    b->bad = 1;
    return 0;
}
static u32 get16(Bytes* b) {
    u32 lo = get8(b);
    return lo | (get8(b) << 8);
}
static u32 get32(Bytes* b) {
    u32 lo = get16(b);
    return lo | (get16(b) << 16);
}

// ---------------------------------------------------------------- the project's file
//
// "SKWZ", the version, the project's settings, the parts, the song, then each pattern that was opened: its length,
// its tracks' feel and lane lengths, and its notes, ten bytes a note and five more where knobs are locked. After
// the patterns, where something is on the tape: "TP", how many patterns have a printed part, for each part the
// tape's track it is on (1 to 4, or 0: not known), then a pattern and its parts (a bit a part) for each of those
// patterns. A file that ends with its patterns has nothing on the tape.

enum { NOTE_HAS_LOCK = 0x80, TAPE_TAG_0 = 'T', TAPE_TAG_1 = 'P' };

u32 cd_save(const Project* p, const Store* s, u8* out, u32 room) {
    Bytes b = { out, 0, room, 0 };
    put32(&b, SK_MAGIC);
    put16(&b, SK_VERSION);
    put16(&b, 0);
    put8(&b, p->parts);
    put8(&b, p->pattern);
    put8(&b, p->part);
    put8(&b, p->song_len);
    put8(&b, p->passes);
    put8(&b, p->lanes);
    put8(&b, p->tail);
    put8(&b, p->printed);
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
        const Part* q = &p->part_of[i];
        const u8 fields[16] = { q->kind, q->sound, q->sel, q->sel_vel, q->keys, q->chord, q->repeat, q->arp, q->arp_rate, q->arp_octaves,
                                q->arp_gate, q->scale, q->root, q->record, q->midi_out, (u8)q->transpose };
        for (u32 k = 0; k < 16u; ++k) put8(&b, fields[k]);
        put32(&b, q->mute);
        put32(&b, q->solo);
    }
    for (u32 i = 0; i < p->song_len && i < (u32)SK_SECTIONS; ++i) {
        put8(&b, p->song[i].pattern);
        put8(&b, p->song[i].repeats);
        put8(&b, (u8)p->song[i].transpose);
        put8(&b, p->song[i].mutes);
    }
    u32 opened = 0;
    for (u32 i = 0; i < (u32)SK_PATTERNS; ++i) opened += p->pat[i].bars != 0;
    put8(&b, opened);
    for (u32 i = 0; i < (u32)SK_PATTERNS; ++i) {
        const Pattern* pat = &p->pat[i];
        if (pat->bars == 0) continue;
        put8(&b, i);
        put8(&b, pat->bars);
        put8(&b, pat->filled);
        put8(&b, pat->sig);
        for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
            const Track* t = &pat->track[part];
            const Feel* f = &t->feel;
            put8(&b, f->grid);
            put8(&b, f->swing);
            put8(&b, f->tight);
            put8(&b, f->groove);
            put8(&b, f->groove_amount);
            put8(&b, f->human);
            put8(&b, f->speed);
            u32 own = 0;
            for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) own += t->lane_len[lane] != 0;
            put8(&b, own);
            for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) {
                if (t->lane_len[lane] == 0) continue;
                put8(&b, lane);
                put16(&b, t->lane_len[lane]);
            }
            u32 track = sk_track(i, part), count = st_count(s, track);
            const Note* n = st_notes_c(s, track);
            put16(&b, count);
            for (u32 k = 0; k < count; ++k) {
                u32 locked = (n[k].flags & NF_LOCKS) != 0;
                put16(&b, n[k].start);
                put16(&b, n[k].len);
                put8(&b, n[k].pitch);
                put8(&b, n[k].vel);
                put8(&b, (u8)n[k].micro);
                put8(&b, (u8)n[k].nudge);
                put8(&b, (n[k].chance & 127u) | (locked ? (u32)NOTE_HAS_LOCK : 0u));
                put8(&b, (n[k].cond & 15u) | ((n[k].flags & 15u) << 4));
                if (locked) {
                    put8(&b, n[k].flags >> 4);
                    for (u32 j = 0; j < (u32)SK_LOCKS; ++j) put8(&b, n[k].lock[j]);
                }
            }
        }
    }
    u32 printed = 0;
    for (u32 i = 0; i < (u32)SK_PATTERNS; ++i) printed += p->pat[i].bars != 0 && p->pat[i].printed != 0;
    if (printed) {
        put8(&b, TAPE_TAG_0);
        put8(&b, TAPE_TAG_1);
        put8(&b, printed);
        // the track the tape stood on when sekwenz started is no track a later run knows
        for (u32 i = 0; i < (u32)SK_PARTS; ++i) put8(&b, p->on_track[i] >= 1 && p->on_track[i] <= 4 ? p->on_track[i] : 0);
        for (u32 i = 0; i < (u32)SK_PATTERNS; ++i) {
            if (p->pat[i].bars == 0 || p->pat[i].printed == 0) continue;
            put8(&b, i);
            put8(&b, p->pat[i].printed);
        }
    }
    return b.bad ? 0 : b.used;
}

static u32 at_most(u32 v, u32 most) {
    return v > most ? most : v;
}

int cd_load(Project* p, Store* s, const Bench* b, const u8* data, u32 bytes) {
    Bytes in = { (u8*)data, 0, bytes, 0 };
    sk_project_fresh(p);
    st_start(s, s->pool, s->cap);
    if (get32(&in) != (u32)SK_MAGIC || get16(&in) != (u32)SK_VERSION) return 0;
    get16(&in);
    p->parts = get8(&in) == 8u ? 8 : 4;
    p->pattern = (u8)at_most(get8(&in), SK_PATTERNS - 1);
    p->part = (u8)at_most(get8(&in), p->parts - 1u);
    p->song_len = (u8)at_most(get8(&in), SK_SECTIONS);
    p->passes = (u8)sk_clamp((s32)get8(&in), 1, SK_PASSES_MOST);
    p->lanes = get8(&in) ? 1 : 0;
    p->tail = get8(&in) ? 1 : 0;
    p->printed = (u8)get8(&in);
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
        Part* q = &p->part_of[i];
        q->kind = (u8)at_most(get8(&in), KIND_DRUM);
        q->sound = (u8)at_most(get8(&in), 8);
        q->sel = (u8)at_most(get8(&in), 127);
        q->sel_vel = (u8)sk_clamp((s32)get8(&in), 1, 127);
        q->keys = (u8)at_most(get8(&in), KEYS_MODES - 1);
        q->chord = (u8)at_most(get8(&in), CHORDS - 1);
        q->repeat = (u8)at_most(get8(&in), RATES - 1);
        q->arp = (u8)at_most(get8(&in), ARP_MODES - 1);
        q->arp_rate = (u8)sk_clamp((s32)get8(&in), 1, RATES - 1);
        q->arp_octaves = (u8)sk_clamp((s32)get8(&in), 1, 4);
        q->arp_gate = (u8)sk_clamp((s32)get8(&in), 5, 100);
        q->scale = (u8)at_most(get8(&in), SCALES - 1);
        q->root = (u8)at_most(get8(&in), 11);
        q->record = get8(&in) ? 1 : 0;
        q->midi_out = get8(&in) ? 1 : 0;
        q->transpose = (s8)sk_clamp((s32)(s8)get8(&in), -24, 24);
        q->mute = get32(&in) & 0xffffffu;
        q->solo = get32(&in) & 0xffffffu;
    }
    for (u32 i = 0; i < p->song_len; ++i) {
        Section* at = &p->song[i];
        at->pattern = (u8)at_most(get8(&in), SK_PATTERNS - 1);
        at->repeats = (u8)sk_clamp((s32)get8(&in), 1, SK_REPEATS_MOST);
        at->transpose = (s8)sk_clamp((s32)(s8)get8(&in), -24, 24);
        at->mutes = (u8)get8(&in);
    }
    u32 opened = get8(&in), last = 0;
    p->pat[0].bars = 0;                                   // the file says which patterns were opened
    for (u32 k = 0; k < opened && !in.bad; ++k) {
        u32 i = get8(&in);
        if (i >= (u32)SK_PATTERNS || (k > 0 && i <= last)) {
            in.bad = 1;
            break;
        }
        last = i;
        Pattern* pat = &p->pat[i];
        pat->bars = (u8)sk_clamp((s32)get8(&in), 1, SK_BARS_MOST);
        pat->filled = (u8)sk_clamp((s32)get8(&in), pat->bars, SK_BARS_MOST);
        pat->sig = (u8)at_most(get8(&in), SIGS - 1);
        pat->printed = 0;
        for (u32 part = 0; part < (u32)SK_PARTS && !in.bad; ++part) {
            Track* t = &pat->track[part];
            Feel* f = &t->feel;
            f->grid = (u8)at_most(get8(&in), GRIDS - 1);
            f->swing = (u8)sk_clamp((s32)get8(&in), 50, 75);
            f->tight = (u8)at_most(get8(&in), 100);
            f->groove = (u8)at_most(get8(&in), GROOVES);
            f->groove_amount = (u8)at_most(get8(&in), 100);
            f->human = (u8)at_most(get8(&in), 100);
            f->speed = (u8)at_most(get8(&in), SPEEDS - 1);
            f->spare = 0;
            for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) t->lane_len[lane] = 0;
            u32 own = get8(&in);
            for (u32 j = 0; j < own && !in.bad; ++j) {
                u32 lane = get8(&in), len = get16(&in);
                if (lane < (u32)SK_LANES) t->lane_len[lane] = (u16)len;
            }
            u32 count = get16(&in), made = 0;
            if (count > (u32)SK_TRACK_MOST || count > b->room) {
                in.bad = 1;
                break;
            }
            for (u32 j = 0; j < count && !in.bad; ++j) {
                Note* n = &b->notes[made];
                sk_zero(n, sizeof *n);
                n->start = get16(&in);
                n->len = (u16)sk_clamp((s32)get16(&in), 1, 0xffff);
                n->pitch = (u8)at_most(get8(&in), 127);
                n->vel = (u8)sk_clamp((s32)get8(&in), 1, 127);
                n->micro = (s8)get8(&in);
                n->nudge = (s8)sk_clamp((s32)(s8)get8(&in), -47, 47);
                u32 chance = get8(&in), rest = get8(&in);
                n->chance = (u8)sk_clamp((s32)(chance & 127u), 1, 100);
                n->cond = (u8)(rest & 15u);
                n->flags = (u8)(rest >> 4);
                if (chance & (u32)NOTE_HAS_LOCK) {
                    n->flags = (u8)(n->flags | ((get8(&in) & 15u) << 4));
                    for (u32 q = 0; q < (u32)SK_LOCKS; ++q) n->lock[q] = (u8)at_most(get8(&in), 127);
                }
                ++made;
            }
            if (in.bad) break;
            st_sort(b->notes, made);
            if (!st_replace(s, sk_track(i, part), b->notes, made)) in.bad = 1;
        }
    }
    // What is on the tape. The notes before it are whole: a list cut short is taken as far as it goes.
    if (!in.bad && in.used + 3u <= in.room && data[in.used] == (u8)TAPE_TAG_0 && data[in.used + 1u] == (u8)TAPE_TAG_1) {
        u32 left = data[in.used + 2u];
        in.used += 3u;
        for (u32 i = 0; i < (u32)SK_PARTS && in.used < in.room; ++i) p->on_track[i] = (u8)get8(&in);
        for (; left > 0 && in.used + 2u <= in.room; --left) {
            u32 i = get8(&in), parts = get8(&in);
            if (i < (u32)SK_PATTERNS && p->pat[i].bars != 0) p->pat[i].printed = (u8)parts;
        }
    }
    if (!in.bad) {                                        // a part that is on the tape is on a track, known or not; no other is
        u32 on_tape = 0;
        for (u32 i = 0; i < (u32)SK_PATTERNS; ++i) on_tape |= p->pat[i].printed;
        for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
            u32 track = p->on_track[i];
            p->on_track[i] = (u8)(!((on_tape >> i) & 1u) ? (u32)TRACK_NONE : track >= 1u && track <= 4u ? track : (u32)TRACK_LOST);
        }
    }
    if (in.bad) {
        sk_project_fresh(p);
        st_start(s, s->pool, s->cap);
        return 0;
    }
    sk_pattern_open(p, p->pattern);
    return 1;
}

// ---------------------------------------------------------------- MIDI files

static void big16(Bytes* b, u32 v) {
    put8(b, v >> 8);
    put8(b, v);
}
static void big32(Bytes* b, u32 v) {
    big16(b, v >> 16);
    big16(b, v);
}
static void varlen(Bytes* b, u32 v) {
    u32 shift = 28;
    while (shift > 0 && (v >> shift) == 0) shift -= 7;
    for (; shift > 0; shift -= 7) put8(b, ((v >> shift) & 127u) | 128u);
    put8(b, v & 127u);
}

// Where a note sounds with the part's swing, tightness and nudge: what a file can carry of the feel.
static u32 felt(const Feel* f, const Note* n) {
    u32 grid = GRID_PULSES[f->grid < (u8)GRIDS ? f->grid : 1];
    s32 at = (s32)n->start + n->nudge;
    at += ((s32)n->micro * (s32)sk_udiv((100u - at_most(f->tight, 100)) * 256u, 100) + 128) >> 8;
    if (f->swing > 50) {
        u32 unit = grid == 48u ? 48u : 24u, pair = unit * 2u, ph = sk_umod(n->start, pair);
        u32 most = sk_udiv(pair * ((u32)sk_min(f->swing, 75) - 50u), 100);
        at += (s32)sk_udiv(most * (ph < unit ? ph : pair - ph), unit);
    }
    return at < 0 ? 0u : (u32)at;
}

static void track_end(Bytes* b, u32 length_at, u32 delta) {
    varlen(b, delta);
    put8(b, 0xff);
    put8(b, 0x2f);
    put8(b, 0);
    u32 bytes = b->used - (length_at + 4u);
    if (length_at + 4u <= b->room) {
        b->at[length_at] = (u8)(bytes >> 24);
        b->at[length_at + 1] = (u8)(bytes >> 16);
        b->at[length_at + 2] = (u8)(bytes >> 8);
        b->at[length_at + 3] = (u8)bytes;
    }
}

u32 cd_midi_write(const Project* p, const Store* s, const Bench* b, u32 pattern, u32 us, u8* out, u32 room) {
    Bytes f = { out, 0, room, 0 };
    const Pattern* pat = &p->pat[pattern < (u32)SK_PATTERNS ? pattern : 0];
    u32 len = en_pattern_len(p, pattern), tracks = 1;
    for (u32 part = 0; part < (u32)SK_PARTS; ++part) tracks += st_count(s, sk_track(pattern, part)) != 0;
    big32(&f, 0x4d546864u);                               // MThd
    big32(&f, 6);
    big16(&f, 1);
    big16(&f, tracks);
    big16(&f, SK_PPQ);
    big32(&f, 0x4d54726bu);                               // MTrk: the tempo and the time signature
    u32 length_at = f.used;
    big32(&f, 0);
    u32 quarter = (us ? us : 5208u) * (u32)SK_PPQ;
    put8(&f, 0);
    put8(&f, 0xff);
    put8(&f, 0x51);
    put8(&f, 3);
    put8(&f, quarter >> 16);
    put8(&f, quarter >> 8);
    put8(&f, quarter);
    put8(&f, 0);
    put8(&f, 0xff);
    put8(&f, 0x58);
    put8(&f, 4);
    put8(&f, SIG_NUM[pat->sig < (u8)SIGS ? pat->sig : 0]);
    put8(&f, SIG_UNIT[pat->sig < (u8)SIGS ? pat->sig : 0] == 96 ? 2 : 3);
    put8(&f, 24);
    put8(&f, 8);
    track_end(&f, length_at, len);                        // every track ends where the pattern does
    for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
        u32 track = sk_track(pattern, part), count = st_count(s, track), made = 0;
        if (count == 0) continue;
        const Note* n = st_notes_c(s, track);
        const Feel* feel = &pat->track[part].feel;
        u32 channel = p->part_of[part].kind == (u8)KIND_DRUM ? 9u : part;
        // each note as two lines on the bench, sorted by time with the ends first: start = 2 * time + (1 for a begin)
        for (u32 i = 0; i < count && made + 2u <= b->room; ++i) {
            if (n[i].start >= len) break;
            u32 at = felt(feel, &n[i]);
            Note* on = &b->notes[made++];
            Note* off = &b->notes[made++];
            sk_zero(on, sizeof *on);
            on->start = at * 2u + 1u;
            on->pitch = n[i].pitch;
            on->vel = n[i].vel;
            *off = *on;
            off->start = (at + n[i].len) * 2u;
            off->vel = 0;
        }
        st_sort(b->notes, made);
        big32(&f, 0x4d54726bu);
        length_at = f.used;
        big32(&f, 0);
        put8(&f, 0);
        put8(&f, 0xff);
        put8(&f, 0x03);
        put8(&f, 6);
        put8(&f, 'p');
        put8(&f, 'a');
        put8(&f, 'r');
        put8(&f, 't');
        put8(&f, ' ');
        put8(&f, '1' + part);
        u32 last = 0;
        for (u32 i = 0; i < made; ++i) {
            u32 at = b->notes[i].start >> 1;
            varlen(&f, at - last);
            last = at;
            put8(&f, (b->notes[i].vel ? 0x90u : 0x80u) | channel);
            put8(&f, b->notes[i].pitch);
            put8(&f, b->notes[i].vel ? b->notes[i].vel : 64u);
        }
        track_end(&f, length_at, len > last ? len - last : 0);
    }
    return f.bad ? 0 : f.used;
}

static u32 get_big(Bytes* b, u32 bytes) {
    u32 v = 0;
    for (u32 i = 0; i < bytes; ++i) v = (v << 8) | get8(b);
    return v;
}

static u32 get_varlen(Bytes* b) {
    u32 v = 0;
    for (u32 i = 0; i < 4u; ++i) {
        u32 c = get8(b);
        v = (v << 7) | (c & 127u);
        if (!(c & 128u)) break;
    }
    return v;
}

static u32 midi_since[128];                               // when each pitch of the track being read began, and how hard
static u8 midi_vel[128];

int cd_midi_read(Project* p, Store* s, const Bench* b, const u8* data, u32 bytes, u32 pattern, u32 part) {
    Bytes in = { (u8*)data, 0, bytes, 0 };
    if (pattern >= (u32)SK_PATTERNS) return -1;
    if (get_big(&in, 4) != 0x4d546864u) return -1;
    u32 head = get_big(&in, 4);
    if (head < 6u) return -1;
    get_big(&in, 2);
    u32 tracks = get_big(&in, 2), division = get_big(&in, 2);
    if (in.bad || division == 0 || (division & 0x8000u)) return -1;
    in.used += head - 6u;
    sk_pattern_open(p, pattern);
    Pattern* pat = &p->pat[pattern];
    u32 bar = sk_bar_pulses(pat->sig), most = bar * (u32)SK_BARS_MOST, end = 0, taken = 0;
    for (u32 t = 0; t < tracks && !in.bad && part < p->parts; ++t) {
        if (get_big(&in, 4) != 0x4d54726bu) break;
        u32 size = get_big(&in, 4), stop = in.used + size;
        if (in.bad || stop > bytes || stop < in.used) break;
        u32 grid = GRID_PULSES[pat->track[part].feel.grid < (u8)GRIDS ? pat->track[part].feel.grid : 1];
        u32 now = 0, status = 0, made = 0, drum = 0;
        u32* since = midi_since;
        u8* vel = midi_vel;
        for (u32 i = 0; i < 128u; ++i) vel[i] = 0;
        while (in.used < stop && !in.bad) {
            now += get_varlen(&in);
            u32 c = get8(&in);
            if (c == 0xffu) {                             // a meta event: its kind, its length, its bytes
                get8(&in);
                in.used += get_varlen(&in);
                continue;
            }
            if (c == 0xf0u || c == 0xf7u) {
                in.used += get_varlen(&in);
                continue;
            }
            u32 first;
            if (c & 128u) {
                status = c;
                first = get8(&in);
            } else {
                first = c;                                // running status
            }
            u32 kind = status & 0xf0u;
            u32 second = (kind == 0xc0u || kind == 0xd0u) ? 0 : get8(&in);
            if (kind != 0x90u && kind != 0x80u) continue;
            u32 pitch = first & 127u, at = now > 40000000u ? 0xffffffffu : sk_udiv(now * (u32)SK_PPQ, division);
            if (vel[pitch] && made < b->room && made < (u32)SK_TRACK_MOST && since[pitch] < most) {
                u32 q = sk_udiv(since[pitch] + (grid >> 1), grid) * grid;
                Note* n = &b->notes[made];
                sk_zero(n, sizeof *n);
                n->start = q < most ? q : most - grid;
                n->micro = (s8)sk_clamp((s32)since[pitch] - (s32)q, -63, 63);
                n->len = (u16)sk_clamp((s32)(at - since[pitch]), 1, 0xffff);
                n->pitch = (u8)pitch;
                n->vel = vel[pitch];
                n->chance = 100;
                ++made;
                if (since[pitch] + n->len > end) end = since[pitch] + n->len;
            }
            vel[pitch] = 0;
            if (kind == 0x90u && second != 0) {
                vel[pitch] = (u8)(second & 127u);
                since[pitch] = at;
                if ((status & 15u) == 9u) drum = 1;
            }
        }
        in.used = stop;
        if (made == 0) continue;
        st_sort(b->notes, made);
        // two notes that fell on one step and pitch: the first stays
        u32 kept = 0;
        for (u32 i = 0; i < made; ++i) {
            if (kept && b->notes[kept - 1].start == b->notes[i].start && b->notes[kept - 1].pitch == b->notes[i].pitch) continue;
            b->notes[kept++] = b->notes[i];
        }
        if (!st_replace(s, sk_track(pattern, part), b->notes, kept)) break;
        Part* q = &p->part_of[part];
        if (q->kind == (u8)KIND_NONE) {
            q->kind = drum ? (u8)KIND_DRUM : (u8)KIND_SYNTH;
            q->sel = b->notes[0].pitch;
        }
        taken += kept;
        ++part;
    }
    if (taken == 0) return in.bad ? -1 : 0;
    if (end > most) end = most;
    u32 bars = sk_udiv(end + bar - 1u, bar);
    pat->bars = (u8)sk_clamp((s32)bars, 1, SK_BARS_MOST);
    ed_refill(p, s, pattern);
    return (int)taken;
}
