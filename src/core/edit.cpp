#include "edit.h"
#include "engine.h"

static int fits(const Note* n, int lane) {
    if (lane < 0) return 1;
    if (lane >= (int)ED_PITCH) return n->pitch == (u32)(lane - (int)ED_PITCH);
    return en_lane(n->pitch) == (u32)lane;
}

static void note_new(Note* n, u32 start, u32 len, u32 pitch, u32 vel) {
    sk_zero(n, sizeof *n);
    n->start = start;
    n->len = (u16)sk_clamp((s32)len, 1, 0xffff);
    n->pitch = (u8)sk_clamp((s32)pitch, 0, 127);
    n->vel = (u8)sk_clamp((s32)vel, 1, 127);
    n->chance = 100;
}

int ed_step_first(const Store* s, u32 track, u32 start, u32 grid, int lane) {
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track);
    for (u32 i = st_lower(s, track, start); i < count && n[i].start < start + grid; ++i) {
        if (fits(&n[i], lane)) return (int)i;
    }
    return -1;
}

u32 ed_step_count(const Store* s, u32 track, u32 start, u32 grid, int lane) {
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track), found = 0;
    for (u32 i = st_lower(s, track, start); i < count && n[i].start < start + grid; ++i) {
        if (fits(&n[i], lane)) ++found;
    }
    return found;
}

int ed_put(Store* s, u32 track, u32 start, u32 grid, u32 pitch, u32 vel) {
    int at = ed_step_first(s, track, start, grid, (int)pitch + (int)ED_PITCH);
    if (at >= 0) {
        st_notes(s, track)[at].vel = (u8)sk_clamp((s32)vel, 1, 127);
        return 1;
    }
    Note n;
    note_new(&n, start, grid, pitch, vel);
    return st_insert(s, track, &n) < 0 ? -1 : 1;
}

int ed_toggle(Store* s, u32 track, u32 start, u32 grid, u32 pitch, u32 vel, u32 drum) {
    int lane = drum ? (int)en_lane(pitch) : (int)pitch + (int)ED_PITCH;
    int at = ed_step_first(s, track, start, grid, lane);
    if (at < 0) return ed_put(s, track, start, grid, pitch, vel);
    while (at >= 0) {
        st_remove(s, track, (u32)at);
        at = ed_step_first(s, track, start, grid, lane);
    }
    return 0;
}

u32 ed_clear_lane(Store* s, const Bench* b, u32 track, int lane) {
    u32 count = st_count(s, track), kept = 0;
    const Note* n = st_notes_c(s, track);
    if (lane >= 0) {
        for (u32 i = 0; i < count && kept < b->room; ++i) {
            if (!fits(&n[i], lane)) b->notes[kept++] = n[i];
        }
    }
    st_replace(s, track, b->notes, kept);
    return count - kept;
}

static int field_get(const Note* n, u32 field) {
    switch (field) {
    case SF_VEL: return n->vel;
    case SF_LEN: return n->len;
    case SF_CHANCE: return n->chance;
    case SF_REPEATS: return (n->flags & NF_RATCHET) + 1;
    case SF_NUDGE: return n->nudge;
    case SF_COND: return n->cond;
    case SF_SLIDE: return (n->flags & NF_SLIDE) ? 1 : 0;
    default: break;
    }
    u32 knob = (field - (u32)SF_LOCK0) & 3u;
    return (n->flags & (NF_LOCK0 << knob)) ? n->lock[knob] : -2;
}

static void field_set(Note* n, u32 field, int v, u32 len_most) {
    switch (field) {
    case SF_VEL: n->vel = (u8)sk_clamp(v, 1, 127); return;
    case SF_LEN: n->len = (u16)sk_clamp(v, 1, (s32)(len_most < 0xffffu ? len_most : 0xffffu)); return;
    case SF_CHANCE: n->chance = (u8)sk_clamp(v, 1, 100); return;
    case SF_REPEATS: n->flags = (u8)((n->flags & ~NF_RATCHET) | (u32)(sk_clamp(v, 1, 8) - 1)); return;
    case SF_NUDGE: n->nudge = (s8)sk_clamp(v, -47, 47); return;
    case SF_COND: n->cond = (u8)sk_clamp(v, 0, CONDS - 1); return;
    case SF_SLIDE: n->flags = (u8)(v > 0 ? n->flags | NF_SLIDE : n->flags & ~NF_SLIDE); return;
    default: break;
    }
    u32 knob = (field - (u32)SF_LOCK0) & 3u;
    n->lock[knob] = (u8)sk_clamp(v, 0, 127);
    n->flags = (u8)(n->flags | (NF_LOCK0 << knob));
}

int ed_step_get(const Store* s, u32 track, u32 start, u32 grid, int lane, u32 field) {
    int at = ed_step_first(s, track, start, grid, lane);
    return at < 0 ? -1 : field_get(st_notes_c(s, track) + at, field);
}

int ed_step_add(Store* s, u32 track, u32 start, u32 grid, int lane, u32 field, int by, u32 len_most) {
    Note* n = st_notes(s, track);
    u32 count = st_count(s, track);
    int answer = -1;
    for (u32 i = st_lower(s, track, start); i < count && n[i].start < start + grid; ++i) {
        if (!fits(&n[i], lane)) continue;
        int now = field_get(&n[i], field);
        if (now == -2) now = 64;                          // a knob not locked yet starts from its middle
        field_set(&n[i], field, now + by, len_most);
        if (answer < 0) answer = field_get(&n[i], field);
    }
    return answer;
}

int ed_note_nudge(Store* s, u32 track, u32 start, u32 grid, int lane, int by, u32 cells, u32 len) {
    if (by == 0 || grid == 0 || len == 0) return 0;
    if (!cells) {
        int answer = 0;
        Note* n = st_notes(s, track);
        u32 count = st_count(s, track);
        for (u32 i = st_lower(s, track, start); i < count && n[i].start < start + grid; ++i) {
            if (!fits(&n[i], lane)) continue;
            int was = n[i].nudge, next = sk_clamp(was + by, -47, 47);
            n[i].nudge = (s8)next;
            if (next != was) ++answer;
        }
        return answer;
    }
    // A cell move: copy, check every new start, then lift and drop. Nothing is removed until the move is known
    // to fit, so a refusal leaves the store as it was.
    Note was[SK_CHORD_MOST], to[SK_CHORD_MOST];
    u32 n_move = 0;
    const Note* notes = st_notes_c(s, track);
    u32 count = st_count(s, track);
    for (u32 i = st_lower(s, track, start); i < count && notes[i].start < start + grid && n_move < (u32)SK_CHORD_MOST; ++i) {
        if (!fits(&notes[i], lane)) continue;
        was[n_move] = notes[i];
        ++n_move;
    }
    if (n_move == 0) return 0;
    s32 delta = (s32)by * (s32)grid;
    for (u32 i = 0; i < n_move; ++i) {
        s32 at = (s32)was[i].start + delta;
        if (at < 0 || (u32)at >= len) return -1;
        to[i] = was[i];
        to[i].start = (u16)at;
        to[i].micro = 0;
        to[i].nudge = 0;
        for (u32 k = 0; k < i; ++k) {
            if (to[k].start == to[i].start && to[k].pitch == to[i].pitch) return -1;
        }
        // a note already there that is not one we are moving away
        int hit = st_find(s, track, to[i].start, to[i].pitch);
        if (hit >= 0) {
            u32 self = 0;
            for (u32 k = 0; k < n_move; ++k) {
                if (was[k].start == to[i].start && was[k].pitch == to[i].pitch) self = 1;
            }
            if (!self) return -1;
        }
    }
    for (u32 i = 0; i < n_move; ++i) {
        int at = st_find(s, track, was[i].start, was[i].pitch);
        if (at >= 0) st_remove(s, track, (u32)at);
    }
    for (u32 i = 0; i < n_move; ++i) {
        if (st_insert(s, track, &to[i]) < 0) {
            for (u32 k = 0; k < i; ++k) {
                int at = st_find(s, track, to[k].start, to[k].pitch);
                if (at >= 0) st_remove(s, track, (u32)at);
            }
            for (u32 k = 0; k < n_move; ++k) st_insert(s, track, &was[k]);
            return -1;
        }
    }
    return (int)n_move;
}

void ed_step_unlock(Store* s, u32 track, u32 start, u32 grid, int lane, u32 knob) {
    Note* n = st_notes(s, track);
    u32 count = st_count(s, track);
    for (u32 i = st_lower(s, track, start); i < count && n[i].start < start + grid; ++i) {
        if (fits(&n[i], lane)) n[i].flags = (u8)(n[i].flags & ~(NF_LOCK0 << (knob & 3u)));
    }
}

u32 ed_step_pitches(const Store* s, u32 track, u32 start, u32 grid, u8* out) {
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track), found = 0;
    for (u32 i = st_lower(s, track, start); i < count && n[i].start < start + grid && found < (u32)SK_CHORD_MOST; ++i) {
        u32 j = found++;
        while (j > 0 && out[j - 1] > n[i].pitch) {
            out[j] = out[j - 1];
            --j;
        }
        out[j] = n[i].pitch;
    }
    return found;
}

int ed_step_chord_get(const Store* s, u32 track, u32 start, u32 grid) {
    u8 have[SK_CHORD_MOST];
    u32 n = ed_step_pitches(s, track, start, grid, have);
    if (n == 0) return -1;
    if (n == 1) return 0;
    for (u32 chord = 1; chord < (u32)CHORD_SCALE_3; ++chord) {
        u32 k = 0;
        while (k < n - 1u && CHORD_NOTES[chord][k] != 0 && have[k + 1] - have[0] == CHORD_NOTES[chord][k]) ++k;
        if (k == n - 1u && (k >= (u32)SK_CHORD_MOST || CHORD_NOTES[chord][k] == 0)) return (int)chord;
    }
    return -1;
}

int ed_step_chord(Store* s, const Part* part, u32 track, u32 start, u32 grid, u32 chord) {
    int at = ed_step_first(s, track, start, grid, ED_ANY);
    if (at < 0) return -1;
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track);
    Note root = n[at];
    for (u32 i = (u32)at; i < count && n[i].start < start + grid; ++i) {
        if (n[i].pitch < root.pitch) root = n[i];
    }
    while (at >= 0) {
        st_remove(s, track, (u32)at);
        at = ed_step_first(s, track, start, grid, ED_ANY);
    }
    u8 notes[SK_CHORD_MOST];
    u32 made = sk_chord(part, chord, root.pitch, notes);
    for (u32 i = 0; i < made; ++i) {
        Note put = root;
        put.pitch = notes[i];
        st_insert(s, track, &put);
    }
    return (int)made;
}

static void step_empty(Store* s, u32 track, u32 start, u32 grid, int lane) {
    for (int at = ed_step_first(s, track, start, grid, lane); at >= 0; at = ed_step_first(s, track, start, grid, lane)) st_remove(s, track, (u32)at);
}

int ed_step_pitch(Store* s, u32 track, u32 start, u32 grid, u32 pitch, u32 vel, u32 add) {
    int at = ed_step_first(s, track, start, grid, ED_ANY);
    if (at < 0) return ed_put(s, track, start, grid, pitch, vel);
    if (add && ed_step_first(s, track, start, grid, (int)pitch + (int)ED_PITCH) >= 0) return 1;   // one of its notes already
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track);
    Note low = n[at];
    for (u32 i = (u32)at; i < count && n[i].start < start + grid; ++i) {
        if (n[i].pitch < low.pitch) low = n[i];
    }
    if (!add) step_empty(s, track, start, grid, ED_ANY);
    low.pitch = (u8)sk_clamp((s32)pitch, 0, 127);
    return st_insert(s, track, &low) < 0 ? -1 : 1;
}

int ed_step_move(Store* s, u32 track, u32 start, u32 grid, u32 from, u32 to, u32 vel) {
    int at = ed_step_first(s, track, start, grid, (int)from + (int)ED_PITCH);
    if (at < 0) return ed_put(s, track, start, grid, to, vel);
    if (from == to) return 1;
    Note n = st_notes_c(s, track)[at];
    st_remove(s, track, (u32)at);
    step_empty(s, track, start, grid, (int)to + (int)ED_PITCH);   // a note that was there gives way to it
    n.pitch = (u8)sk_clamp((s32)to, 0, 127);
    return st_insert(s, track, &n) < 0 ? -1 : 1;
}

u32 ed_step_lift(Store* s, u32 track, u32 start, u32 grid, int lane, Note* out, u32 room) {
    u32 n = 0;
    for (int at = ed_step_first(s, track, start, grid, lane); at >= 0 && n < room; at = ed_step_first(s, track, start, grid, lane)) {
        out[n++] = st_notes_c(s, track)[at];
        st_remove(s, track, (u32)at);
    }
    return n;
}

int ed_step_drop(Store* s, u32 track, u32 start, u32 grid, const Note* in, u32 n, u32 from, u32 all, u32 drum, u32 len) {
    if (all) step_empty(s, track, start, grid, ED_ANY);
    for (u32 i = 0; i < n && !all; ++i) step_empty(s, track, start, grid, drum ? (int)en_lane(in[i].pitch) : (int)in[i].pitch + (int)ED_PITCH);
    u32 put = 0;
    int whole = 1;
    for (u32 i = 0; i < n; ++i) {
        Note note = in[i];
        note.start = start + (in[i].start > from ? in[i].start - from : 0u);   // as far into the step as it was
        if (note.start >= len) continue;                  // past the pattern's end: left out
        int have = st_find(s, track, note.start, note.pitch);
        if (have >= 0) {                                  // lifted from a wider step, it lands on a note of a later one
            st_notes(s, track)[have] = note;
            ++put;
        } else if (st_insert(s, track, &note) < 0) {
            whole = 0;
        } else {
            ++put;
        }
    }
    return whole ? (int)put : -1;
}

u32 ed_loose(const Store* s, u32 track, u32 grid) {
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track), found = 0;
    for (u32 i = 0; i < count; ++i) {
        if (n[i].micro != 0 || sk_umod(n[i].start, grid) != 0) ++found;
    }
    return found;
}

int ed_snap(Store* s, const Bench* b, u32 track, u32 grid, u32 len, u32 end, const u16* own) {
    u32 count = st_count(s, track), moved = 0, kept = 0;
    if (grid == 0 || len == 0 || count > b->room) return -1;
    if (end < len) end = len;
    const Note* n = st_notes_c(s, track);
    for (u32 i = 0; i < count; ++i) {
        Note t = n[i];
        u32 mine = own ? own[en_lane(t.pitch)] : 0u, loop = mine && mine < len ? mine : len;
        u32 played = t.start < loop;                      // it is inside what goes round
        s32 at = (s32)t.start + t.micro;                  // where it was played
        if (at < 0) at = played && at + (s32)loop > 0 ? at + (s32)loop : 0;   // ahead of the loop's first step: near its end
        u32 q = sk_udiv((u32)at + (grid >> 1), grid) * grid;
        if (played && q >= loop) q = 0;                   // nearest to the first step of the next time round
        if (!played && q >= end) q = sk_udiv(end - 1u, grid) * grid;   // none leaves the bars the pattern keeps
        if (q != t.start || t.micro != 0) ++moved;
        t.start = q;
        t.micro = 0;
        b->notes[i] = t;
    }
    st_sort(b->notes, count);
    for (u32 i = 0; i < count; ++i) {
        Note* last = kept ? &b->notes[kept - 1] : 0;
        if (last && last->start == b->notes[i].start && last->pitch == b->notes[i].pitch) {
            if (b->notes[i].vel > last->vel) *last = b->notes[i];
            continue;
        }
        b->notes[kept++] = b->notes[i];
    }
    st_replace(s, track, b->notes, kept);
    return (int)moved;
}

void ed_refill(Project* p, const Store* s, u32 pattern) {
    Pattern* pat = &p->pat[pattern];
    u32 bar = sk_bar_pulses(pat->sig), last = 0;
    for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
        u32 track = sk_track(pattern, part), count = st_count(s, track);
        if (count && st_notes_c(s, track)[count - 1].start > last) last = st_notes_c(s, track)[count - 1].start;
    }
    u32 bars = sk_udiv(last, bar) + 1u;
    if (bars < pat->bars) bars = pat->bars;
    pat->filled = (u8)(bars > (u32)SK_BARS_MOST ? (u32)SK_BARS_MOST : bars);
}

int ed_set_bars(Project* p, Store* s, const Bench* b, u32 pattern, u32 bars) {
    Pattern* pat = &p->pat[pattern];
    bars = (u32)sk_clamp((s32)bars, 1, SK_BARS_MOST);
    u32 had = pat->bars ? pat->bars : 1u, bar = sk_bar_pulses(pat->sig);
    if (pat->filled < had) pat->filled = (u8)had;
    int whole = 1;
    if (bars > pat->filled) {                              // the new bars hold what the pattern held, round and round
        u32 loop = had * bar, from = (u32)pat->filled * bar, to = bars * bar;
        for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
            u32 track = sk_track(pattern, part), count = st_count(s, track), made = count;
            if (count == 0) continue;
            if (count > b->room) {
                whole = 0;
                continue;
            }
            sk_copy(b->notes, st_notes_c(s, track), count * sizeof(Note));
            for (u32 base = sk_udiv(from, loop) * loop; base < to; base += loop) {
                for (u32 i = 0; i < count && b->notes[i].start < loop; ++i) {
                    u32 at = b->notes[i].start + base;
                    if (at < from || at >= to) continue;
                    if (made >= b->room || made >= (u32)SK_TRACK_MOST) {
                        whole = 0;
                        break;
                    }
                    b->notes[made] = b->notes[i];
                    b->notes[made].start = at;
                    ++made;
                }
            }
            st_sort(b->notes, made);
            if (!st_replace(s, track, b->notes, made)) whole = 0;
        }
        pat->filled = (u8)bars;
    }
    pat->bars = (u8)bars;
    return whole;
}

int ed_copy_track(Store* s, const Bench* b, u32 from, u32 to) {
    u32 count = st_count(s, from);
    if (count > b->room) return 0;
    sk_copy(b->notes, st_notes_c(s, from), count * sizeof(Note));
    return st_replace(s, to, b->notes, count);
}

int ed_copy_pattern(Project* p, Store* s, const Bench* b, u32 from, u32 to) {
    if (from == to || from >= (u32)SK_PATTERNS || to >= (u32)SK_PATTERNS) return 0;
    int whole = 1;
    for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
        if (!ed_copy_track(s, b, sk_track(from, part), sk_track(to, part))) whole = 0;
    }
    u8 printed = p->pat[to].printed;                      // the copy is not on the tape because what it was made from is
    sk_copy(&p->pat[to], &p->pat[from], sizeof(Pattern));
    p->pat[to].printed = printed;
    return whole;
}

void ed_transpose(Store* s, u32 track, int semitones) {
    Note* n = st_notes(s, track);
    u32 count = st_count(s, track);
    for (u32 i = 0; i < count; ++i) n[i].pitch = (u8)sk_clamp((s32)n[i].pitch + semitones, 0, 127);
    st_sort(n, count);
}

// The track's notes but one lane's (or all of them for lane -1), copied to the bench; answers how many.
static u32 bench_without(const Store* s, const Bench* b, u32 track, int lane) {
    u32 count = st_count(s, track), kept = 0;
    const Note* n = st_notes_c(s, track);
    if (lane < 0) return 0;
    for (u32 i = 0; i < count && kept < b->room; ++i) {
        if (!fits(&n[i], lane)) b->notes[kept++] = n[i];
    }
    return kept;
}

int ed_euclid(Store* s, const Bench* b, u32 track, u32 pitch, u32 vel, u32 drum, u32 hits, u32 steps, u32 turn, u32 grid, u32 len) {
    if (steps == 0 || grid == 0) return 0;
    if (hits > steps) hits = steps;
    u32 made = bench_without(s, b, track, drum ? (int)en_lane(pitch) : (int)pitch + (int)ED_PITCH);
    u32 k = sk_umod(turn, steps);
    for (u32 at = 0; at + grid <= len; at += grid) {
        if (sk_umod(k * hits, steps) < hits && made < b->room && made < (u32)SK_TRACK_MOST) note_new(&b->notes[made++], at, grid, pitch, vel);
        if (++k >= steps) k = 0;
    }
    st_sort(b->notes, made);
    return st_replace(s, track, b->notes, made);
}

int ed_random(Store* s, const Bench* b, u32 track, const Part* part, u32 drum, u32 density, u32 grid, u32 len, u32 seed) {
    if (grid == 0) return 0;
    u32 made = bench_without(s, b, track, drum ? (int)en_lane(part->sel) : ED_ANY);
    u32 scale = part->scale ? part->scale : 11u, i = 0;
    for (u32 at = 0; at + grid <= len; at += grid, ++i) {
        u32 r = sk_hash(seed, i, 0x51ed270bu);
        if (sk_scale(r, 100) >= density || made >= b->room || made >= (u32)SK_TRACK_MOST) continue;
        if (drum) {
            note_new(&b->notes[made++], at, grid, part->sel, 70u + sk_scale(r >> 16, 50));
        } else {
            u32 pitch = sk_scale_fit(scale, part->root, (u32)sk_clamp((s32)part->sel - 12 + (s32)sk_scale(r >> 8, 25), 0, 127));
            note_new(&b->notes[made++], at, grid * (1u + ((r >> 30) & 1u)), pitch, 80u + sk_scale(r >> 16, 31));
        }
    }
    st_sort(b->notes, made);
    return st_replace(s, track, b->notes, made);
}

int ed_starter(Project* p, Store* s, const Bench* b, u32 pattern, u32 part, u32 starter) {
    if (starter >= (u32)STARTERS) return 0;
    const Starter* g = &STARTER_TABLE[starter];
    u32 len = en_pattern_len(p, pattern), made = 0;
    for (u32 base = 0; base < len; base += 384u) {
        for (u32 row = 0; row < (u32)STARTER_ROWS && g->row[row].steps != 0; ++row) {
            const char* steps = g->row[row].steps;
            for (u32 i = 0; i < 16u && steps[i]; ++i) {
                u32 at = base + i * 24u;
                if (steps[i] == '.' || at >= len || made >= b->room) continue;
                u32 vel = steps[i] == 'X' ? 120u : steps[i] == 'o' ? 56u : 96u;
                note_new(&b->notes[made++], at, 24, (u32)SK_KEY_FIRST + g->row[row].key, vel);
            }
        }
    }
    st_sort(b->notes, made);
    Feel* f = &p->pat[pattern].track[part & (SK_PARTS - 1)].feel;
    f->grid = 1;
    f->swing = g->swing;
    return st_replace(s, sk_track(pattern, part), b->notes, made);
}

void ed_song_write(Project* p, const Store* s) {
    if (p->song_len) return;
    u32 n = 0;
    for (u32 pattern = 0; pattern < (u32)SK_PATTERNS && n < (u32)SK_SECTIONS; ++pattern) {
        if (!st_pattern_notes(s, pattern)) continue;
        Section* at = &p->song[n++];
        at->pattern = (u8)pattern;
        at->repeats = 1;
        at->transpose = 0;
        at->mutes = 0;
    }
    if (n == 0) {
        p->song[0].pattern = p->pattern;
        p->song[0].repeats = 1;
        p->song[0].transpose = 0;
        p->song[0].mutes = 0;
        n = 1;
    }
    p->song_len = (u8)n;
}
