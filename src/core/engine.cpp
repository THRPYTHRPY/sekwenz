#include "engine.h"
#include "port.h"

void en_start(Engine* e, Project* p, Store* s, Undo* u) {
    sk_zero(e, sizeof *e);
    e->pj = p;
    e->st = s;
    e->un = u;
    e->next = -1;
    e->last_slot = -1;
    e->gl_slot = -1;
    e->seed = 0x1234567u;
    e->prev_ok = 1;
    e->print_lane = 255;
    e->tape_track = TRACK_START;
    e->dirty = 1;
}

int en_lock(Engine* e) {
    u32 was = port_mask();
    int got = e->lock == 0;
    if (got) e->lock = 1;
    port_unmask(was);
    return got;
}

void en_unlock(Engine* e) {
    e->lock = 0;
}

u32 en_pattern_len(const Project* p, u32 pattern) {
    const Pattern* at = &p->pat[pattern < (u32)SK_PATTERNS ? pattern : 0];
    u32 bars = at->bars ? at->bars : 1u;
    return bars * sk_bar_pulses(at->sig);
}

u32 en_lane(u32 pitch) {
    u32 v = (pitch & 127u) + 19u;                         // 53 is lane 0
    while (v >= (u32)SK_LANES) v -= (u32)SK_LANES;
    return v;
}

static Part* part_now(const Engine* e) {
    return &e->pj->part_of[e->pj->part & (SK_PARTS - 1)];
}

static u32 midi_flag(const Engine* e) {
    return part_now(e)->midi_out ? 0u : (u32)PORT_NO_MIDI;
}

// ---------------------------------------------------------------- inside port_mask sections

// After a stop the base has ended every note: nobody holds one any more.
static void ref_sync(Engine* e) {
    if (e->ref_run == e->run_count) return;
    e->ref_run = e->run_count;
    for (u32 i = 0; i < 128u; ++i) e->ref[i] = 0;
    for (u32 i = 0; i < (u32)EN_GEN; ++i) e->gen[i].on = 0;
    e->write_held = 0;
    e->down_count = 0;
}

// `local`: heard on the unit only, whatever the part sends to midi out.
static void snd_on(Engine* e, u32 note, u32 vel, u32 local) {
    if (note > 127u || vel == 0) return;
    if (vel > 127u) vel = 127u;
    u32 was = port_mask();
    ref_sync(e);
    u32 again = e->ref[note];
    if (e->ref[note] < 255u) ++e->ref[note];
    port_unmask(was);
    u32 flags = local ? (u32)PORT_NO_MIDI : midi_flag(e);
    if (again) port_note_off(note, flags);                // the base takes no second start of a note
    port_note_on(note, vel, flags);
}

static void snd_off(Engine* e, u32 note, u32 local) {
    if (note > 127u) return;
    u32 was = port_mask();
    ref_sync(e);
    u32 last = 0;
    if (e->ref[note] && --e->ref[note] == 0) last = 1;
    port_unmask(was);
    if (last) port_note_off(note, local ? (u32)PORT_NO_MIDI : midi_flag(e));
}

void en_post(Engine* e, u32 what, u32 a, u32 b) {
    u32 was = port_mask();
    if (e->event_tail - e->event_head < (u32)EN_EVENTS) {
        Event* v = &e->events[e->event_tail & (EN_EVENTS - 1)];
        v->what = (u8)what;
        v->a = (u8)a;
        v->b = (u8)b;
        v->c = 0;
        ++e->event_tail;
    }
    port_unmask(was);
}

int en_take(Engine* e, Event* out) {
    int got = 0;
    u32 was = port_mask();
    if (e->event_head != e->event_tail) {
        *out = e->events[e->event_head & (EN_EVENTS - 1)];
        ++e->event_head;
        got = 1;
    }
    port_unmask(was);
    return got;
}

void en_command(Engine* e, u32 cmd) {
    u32 was = port_mask();
    e->cmd |= cmd;
    port_unmask(was);
}

void en_ask(Engine* e, u32 set, u32 clear) {
    u32 was = port_mask();
    e->ask = (e->ask & ~clear) | set;
    port_unmask(was);
}

// Whether that part of that pattern is on the tape: printed, and so kept as it is.
static u32 on_tape(const Project* pj, u32 pattern, u32 part) {
    return (pj->pat[pattern < (u32)SK_PATTERNS ? pattern : 0].printed >> (part & (SK_PARTS - 1))) & 1u;
}

static void played_post(Engine* e, u32 down, u32 id, u32 vel, const u8* notes, u32 n) {
    u32 ms = port_ms();
    u32 was = port_mask();
    if (e->played_tail - e->played_head < (u32)EN_PLAYED) {
        Played* p = &e->played[e->played_tail & (EN_PLAYED - 1)];
        p->down = (u8)down;
        p->id = (u8)id;
        p->vel = (u8)vel;
        p->count = (u8)n;
        for (u32 i = 0; i < n && i < (u32)SK_CHORD_MOST; ++i) p->note[i] = notes[i];
        p->ms = ms;
        ++e->played_tail;
    }
    port_unmask(was);
}

static void gen_add(Engine* e, u32 id, u32 note, u32 vel) {
    u32 was = port_mask();
    for (u32 i = 0; i < (u32)EN_GEN; ++i) {
        if (e->gen[i].on) continue;
        e->gen[i].on = 1;
        e->gen[i].id = (u8)id;
        e->gen[i].note = (u8)note;
        e->gen[i].vel = (u8)vel;
        break;
    }
    port_unmask(was);
}

// The keys of the list keep the order they were pressed in: the ones behind move down.
static void gen_remove(Engine* e, u32 id) {
    u32 was = port_mask();
    u32 to = 0;
    for (u32 i = 0; i < (u32)EN_GEN; ++i) {
        if (!e->gen[i].on || e->gen[i].id == id) continue;
        if (to != i) e->gen[to] = e->gen[i];
        ++to;
    }
    for (; to < (u32)EN_GEN; ++to) e->gen[to].on = 0;
    port_unmask(was);
}

// ---------------------------------------------------------------- the keys

static void release(Engine* e, const HeldKey* h, u32 id) {
    if (h->flags & HK_GEN) {
        gen_remove(e, id);
    } else {
        for (u32 i = 0; i < h->count && i < (u32)SK_CHORD_MOST; ++i) snd_off(e, h->note[i], 0);
    }
    if (h->flags & HK_RECORD) played_post(e, 0, id, 0, 0, 0);
    if (h->flags & HK_WRITE) {
        u32 was = port_mask();
        u32 left = e->write_held ? --e->write_held : 0;
        port_unmask(was);
        if (left == 0) en_post(e, EV_WRITE_END, 0, 0);
    }
}

int en_key(Engine* e, u32 host, int key, u32 note, u32 velocity, u32 down, u32 shift, u32 midi) {
    int place = key + (int)SK_KEY_FIRST;
    if (place < 0 || place > 127 || note > 127u || host > 1u) return 0;
    if (down && (velocity == 0 || velocity > 127u)) return 0;
    Part* part = part_now(e);
    HeldKey* h = &e->held[midi ? 1 : 0][place];
    u8 stamp = (u8)e->run_count;
    u32 id = (u32)place | (midi ? 128u : 0u);
    u32 was = port_mask();
    ref_sync(e);
    HeldKey before = *h;
    h->count = 0;
    h->flags = 0;
    u32 was_down = before.stamp == stamp && (before.count || before.flags);
    if (was_down && e->down_count) --e->down_count;
    if (down) {
        ++e->down_count;
        e->down_note = note;
    }
    port_unmask(was);
    if (before.stamp == stamp && (before.count || before.flags)) release(e, &before, id);   // its up, or a down whose up never came
    if (!down) return 1;

    u32 mine = part->kind == (u8)KIND_NONE || part->kind == host + 1u;
    u32 drum = host == 1u;
    u8 notes[SK_CHORD_MOST];
    u32 n = 1, vel = velocity, flags = 0;
    notes[0] = (u8)note;
    if (mine && drum && e->t_held && e->on_page) {
        en_post(e, EV_MUTE, en_lane(note), shift ? 1u : 0u);
        flags = HK_SILENT;
    } else if (mine && !drum && part->keys == (u8)KEYS_TRANSPOSE) {
        part->transpose = (s8)sk_clamp((s32)note - 60, -24, 24);
        flags = HK_SILENT;
    }
    if (flags & HK_SILENT) {
        was = port_mask();
        h->flags = (u8)flags;
        h->stamp = stamp;
        port_unmask(was);
        return 1;
    }
    if (mine) {
        if (part->keys == (u8)KEYS_LEVELS && !midi && key >= 0 && key < 16) {
            notes[0] = part->sel;
            vel = (u32)(key + 1) * 8u - 1u;
        } else {
            if (!drum) {
                u32 fit = sk_scale_fit(part->scale, part->root, note);
                if (part->keys == (u8)KEYS_CHORD) n = sk_chord(part, part->chord, fit, notes);
                else notes[0] = (u8)fit;
            }
            part->sel = notes[0];
            part->sel_vel = (u8)vel;
        }
        e->down_note = notes[0];
    }
    if (mine && e->on_page && (shift || e->step_keys)) {   // written at the cursor, not played into the loop
        u32 what = e->step_keys ? (u32)EV_STEP : (u32)EV_WRITE;
        flags |= HK_WRITE;
        was = port_mask();
        ++e->write_held;
        port_unmask(was);
        for (u32 i = 0; i < n; ++i) en_post(e, what, notes[i], vel);
    } else if (mine && (part->arp != (u8)ARP_OFF || part->repeat != 0)) {
        flags |= HK_GEN;
        for (u32 i = 0; i < n; ++i) gen_add(e, id, notes[i], vel);
    } else if (mine) {
        flags |= HK_RECORD;
    }
    if (!(flags & HK_GEN)) {
        for (u32 i = 0; i < n; ++i) snd_on(e, notes[i], vel, 0);
    }
    was = port_mask();
    h->count = (u8)n;
    h->flags = (u8)flags;
    h->vel = (u8)vel;
    h->stamp = stamp;
    for (u32 i = 0; i < n; ++i) h->note[i] = notes[i];
    port_unmask(was);
    if (flags & HK_RECORD) played_post(e, 1, id, vel, notes, n);
    return 1;
}

void en_run(Engine* e, u32 host, u32 on) {
    (void)host;
    (void)on;
    ++e->run_count;                                       // the tick and the frame's work take it from there
}

// ---------------------------------------------------------------- the sequencer's own notes

static void seq_off_slot(Engine* e, u32 i) {
    Sounding* s = &e->snd[i];
    if (!s->on) return;
    s->on = 0;
    if (e->gl_slot == (int)i) e->gl_slot = -1;
    snd_off(e, s->note, s->local);
}

static void seq_on(Engine* e, u32 note, u32 vel, u32 len, u32 local = 0) {
    if (note > 127u) return;
    int slot = -1;
    for (u32 i = 0; i < (u32)EN_SOUNDS; ++i) {
        if (e->snd[i].on && e->snd[i].note == note) {
            seq_off_slot(e, i);
            slot = (int)i;
            break;
        }
    }
    for (u32 i = 0; i < (u32)EN_SOUNDS && slot < 0; ++i) {
        if (!e->snd[i].on) slot = (int)i;
    }
    if (slot < 0) {                                       // full: the one that ends first gives way
        slot = 0;
        for (u32 i = 1; i < (u32)EN_SOUNDS; ++i) {
            if ((s32)(e->snd[i].off_at - e->snd[slot].off_at) < 0) slot = (int)i;
        }
        seq_off_slot(e, (u32)slot);
    }
    Sounding* s = &e->snd[slot];
    s->on = 1;
    s->note = (u8)note;
    s->local = (u8)(local ? 1 : 0);
    s->cents = 0;
    s->off_at = e->now + (len ? len : 1u);
    if (!local) e->last_slot = slot;                      // a slide glides from a note of the part, never from the count
    else if (e->last_slot == slot) e->last_slot = -1;
    snd_on(e, note, vel, local);
}

static void quiet(Engine* e) {
    for (u32 i = 0; i < (u32)EN_SOUNDS; ++i) seq_off_slot(e, i);
    for (u32 i = 0; i < (u32)EN_HITS; ++i) e->hit[i].on = 0;
    e->gl_slot = -1;
    e->last_slot = -1;
    e->wave = 0;
}

// From the frame's work, which may not end a note itself: the tick stops and ends them.
void en_forget(Engine* e) {
    for (u32 i = 0; i < (u32)EN_OPEN; ++i) e->open[i].on = 0;
    for (u32 i = 0; i < (u32)EN_FRESH; ++i) e->fresh[i].on = 0;
    e->next = -1;
    e->pass_open = 0;
    e->lane_step = 0;
    e->dirty = 1;
    en_command(e, CMD_STOP);
}

// The screens may not sound a note themselves: the next tick does it for them.
void en_audition(Engine* e, u32 note, u32 velocity, u32 len) {
    e->audition = 0x80000000u | (note & 127u) | ((velocity & 127u) << 8) | ((len & 0x3ffu) << 16);
}

static void hit_later(Engine* e, u32 note, u32 vel, u32 len, u32 at) {
    for (u32 i = 0; i < (u32)EN_HITS; ++i) {
        Hit* h = &e->hit[i];
        if (h->on) continue;
        h->on = 1;
        h->note = (u8)note;
        h->vel = (u8)vel;
        h->len = (u16)len;
        h->at = at;
        return;
    }
}

// ---------------------------------------------------------------- the song

u32 en_song_count(const Engine* e) {
    if (e->pj->song_len) return e->pj->song_len;
    u32 n = 0;
    for (u32 p = 0; p < (u32)SK_PATTERNS; ++p) {
        if (st_pattern_notes(e->st, p)) ++n;
    }
    return n ? n : 1u;
}

void en_song_at(const Engine* e, u32 index, Section* out) {
    const Project* pj = e->pj;
    if (pj->song_len) {
        *out = pj->song[index < pj->song_len ? index : 0];
        if (out->pattern >= (u8)SK_PATTERNS) out->pattern = 0;
        if (out->repeats == 0) out->repeats = 1;
        return;
    }
    out->pattern = pj->pattern;
    out->repeats = 1;
    out->transpose = 0;
    out->mutes = 0;
    u32 n = 0;
    for (u32 p = 0; p < (u32)SK_PATTERNS; ++p) {
        if (!st_pattern_notes(e->st, p)) continue;
        if (n == index) {
            out->pattern = (u8)p;
            return;
        }
        ++n;
    }
}

u32 en_lanes_used(const Engine* e, u32 part, u32 all_patterns) {
    u32 mask = 0;
    u32 first = all_patterns ? 0 : e->pj->pattern, last = all_patterns ? (u32)SK_PATTERNS - 1u : e->pj->pattern;
    for (u32 p = first; p <= last; ++p) {
        u32 track = sk_track(p, part), count = st_count(e->st, track);
        const Note* n = st_notes_c(e->st, track);
        for (u32 i = 0; i < count; ++i) mask |= 1u << en_lane(n[i].pitch);
    }
    return mask;
}

// ---------------------------------------------------------------- the feel, worked out

static void refresh(Engine* e) {
    Project* pj = e->pj;
    e->dirty = 0;
    if (!e->running) e->pattern = pj->pattern;
    u32 pattern = e->pattern < (u32)SK_PATTERNS ? e->pattern : 0, part = pj->part & (SK_PARTS - 1);
    const Track* tr = &pj->pat[pattern].track[part];
    const Feel* f = &tr->feel;
    e->c_track = sk_track(pattern, part);
    e->c_kind = pj->part_of[part].kind;
    e->c_grid = GRID_PULSES[f->grid < (u8)GRIDS ? f->grid : 1];
    e->c_len = en_pattern_len(pj, pattern);
    e->c_unit = e->c_grid == 48u ? 48u : 24u;
    u32 swing = (u32)sk_clamp(f->swing, 50, 75);
    e->c_swing = sk_udiv(2u * e->c_unit * (swing - 50u), 100);   // whatever the grid: a triplet grid picked to write a fill leaves the groove as it was
    e->c_micro = sk_udiv((100u - (u32)sk_min(f->tight, 100)) * 256u, 100);
    e->c_groove = f->groove <= (u8)GROOVES ? f->groove : 0;
    if (e->c_groove) {
        const Groove* g = &GROOVE_TABLE[e->c_groove - 1];
        s32 amount = sk_min(f->groove_amount, 100);
        for (u32 i = 0; i < 16u; ++i) {
            e->c_goff[i] = (s8)sk_sdiv(g->time[i] * amount, 100);
            e->c_gvel[i] = (s8)sk_sdiv(g->vel[i] * amount, 100);
        }
    }
    u32 human = (u32)sk_min(f->human, 100);
    e->c_jit_t = sk_udiv(human * 6u, 100);
    e->c_jit_v = sk_udiv(human * 24u, 100);
    e->c_speed = SPEED_NUM[f->speed < (u8)SPEEDS ? f->speed : 3];
    e->groups = 1;
    e->grp[0].len = e->c_len;
    for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) {
        e->grp_of[lane] = 0;
        u32 own = tr->lane_len[lane];
        if (e->c_kind != (u32)KIND_DRUM || own == 0 || own >= e->c_len) continue;
        u32 g = 1;
        while (g < e->groups && e->grp[g].len != own) ++g;
        if (g == e->groups) {
            e->grp[g].len = own;
            ++e->groups;
        }
        e->grp_of[lane] = (u8)g;
    }
    for (u32 g = 0; g < e->groups; ++g) {
        Group* at = &e->grp[g];
        at->pos = sk_umod(e->ppos, at->len);
        at->cycle = sk_udiv(e->ppos, at->len);
        u32 reach = (at->len - 1u) >> 1;
        at->reach = reach < 47u ? reach : 47u;
    }
}

// ---------------------------------------------------------------- what is played, written into the loop

static void close_open(Engine* e) {
    for (u32 i = 0; i < (u32)EN_OPEN; ++i) {
        Open* o = &e->open[i];
        if (!o->on) continue;
        o->on = 0;
        int at = st_find(e->st, o->track, o->start, o->pitch);
        if (at < 0) continue;
        u32 held = e->now - o->since;
        st_notes(e->st, o->track)[at].len = (u16)sk_clamp((s32)held, 1, 0xffff);
        ++e->changed;
    }
}

static void enter_pattern(Engine* e, u32 pattern) {
    Project* pj = e->pj;
    if (pattern >= (u32)SK_PATTERNS) pattern = 0;
    sk_pattern_open(pj, pattern);
    e->pattern = pattern;
    if (e->printing) e->print_seen |= 1u << pattern;
    if (pj->pattern != pattern) {
        pj->pattern = (u8)pattern;
        en_post(e, EV_PATTERN, pattern, 0);
    }
    e->ppos = 0;
    e->prev_ok = 1;
    e->pass_open = 0;
    refresh(e);
}

static void enter_section(Engine* e, u32 index) {
    Section s;
    en_song_at(e, index, &s);
    e->sec = index;
    e->sec_rep = 0;
    e->sec_transpose = s.transpose;
    e->sec_mutes = s.mutes;
    enter_pattern(e, s.pattern);
}

static void pick_print_lane(Engine* e) {
    Project* pj = e->pj;
    e->print_lane = 255;
    if (!e->printing || !pj->lanes || part_now(e)->kind != (u8)KIND_DRUM) return;
    u32 used = en_lanes_used(e, pj->part & (SK_PARTS - 1), e->song), k = 0;
    for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) {
        if (!((used >> lane) & 1u)) continue;
        if (k == e->lane_step) {
            e->print_lane = (u8)lane;
            return;
        }
        ++k;
    }
    e->lane_step = 0;                                     // past the last: from the first again
    for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) {
        if ((used >> lane) & 1u) {
            e->print_lane = (u8)lane;
            return;
        }
    }
}

static void start(Engine* e, u32 song, u32 tape, u32 printing) {
    Project* pj = e->pj;
    quiet(e);
    close_open(e);
    if (e->next >= 0) {
        pj->pattern = (u8)e->next;
        e->next = -1;
    }
    e->count_left = 0;
    e->running = 1;
    e->rec = 0;                                           // whoever wants the keys written says so after the start
    e->song = (u8)song;
    e->tape = (u8)tape;
    e->printing = (u8)printing;
    e->print_seen = 0;
    e->done = 0;
    e->pass = 0;
    e->acc = 0;
    e->arp_i = 0;
    if (song) {
        enter_section(e, 0);
    } else {
        e->sec_transpose = 0;
        e->sec_mutes = 0;
        enter_pattern(e, pj->pattern);
    }
    pick_print_lane(e);
    if (!tape) {
        e->last_song = (u8)song;
        port_restart();
    }
    en_post(e, EV_STARTED, printing, 0);
}

// A count-in: one bar of the pattern's, in the part's own time, before its loop begins. The loop has been started
// and stands at its first pulse until the count is through (part_pulse). The count keeps the note it began with:
// the keys tried while it runs do not change its sound.
static void count_begin(Engine* e) {
    u32 sig = e->pj->pat[e->pattern < (u32)SK_PATTERNS ? e->pattern : 0].sig;
    if (sig >= (u32)SIGS) sig = 0;
    e->count_unit = SIG_UNIT[sig];
    e->count_len = sk_bar_pulses(sig);
    e->count_left = e->count_len;
    e->count_note = part_now(e)->sel & 127u;
}

static void stop(Engine* e) {
    if (!e->running) return;
    quiet(e);
    close_open(e);
    e->count_left = 0;
    e->running = 0;
    e->rec = 0;
    e->printing = 0;
    e->done = 0;
    e->tape = 0;
    e->print_lane = 255;
    if (e->next >= 0) {
        e->pj->pattern = (u8)e->next;
        e->next = -1;
        en_post(e, EV_PATTERN, e->pj->pattern, 0);
    }
    e->dirty = 1;
    en_post(e, EV_STOPPED, 0, 0);
}

void en_goto(Engine* e, u32 pattern) {
    Project* pj = e->pj;
    if (pattern >= (u32)SK_PATTERNS) return;
    sk_pattern_open(pj, pattern);
    if (!e->running || e->done) {
        pj->pattern = (u8)pattern;
        e->next = -1;
        e->dirty = 1;
        return;
    }
    if (e->count_left) {                                  // counting in: nothing of the old pattern has played, the count goes on for this one
        e->next = -1;
        if (pattern != e->pattern) enter_pattern(e, pattern);
        return;
    }
    e->song = 0;                                          // a pattern picked by hand leaves the song
    e->next = pattern == e->pattern ? -1 : (int)pattern;
}

static void print_done(Engine* e) {
    Project* pj = e->pj;
    u32 part = pj->part & (SK_PARTS - 1), more = 0;
    e->done = 1;
    for (u32 i = 0; i < (u32)EN_HITS; ++i) e->hit[i].on = 0;
    if (!pj->tail) quiet(e);
    if (e->print_lane != 255) {
        u32 used = en_lanes_used(e, part, e->song), count = 0;
        for (u32 lane = 0; lane < (u32)SK_LANES; ++lane) count += (used >> lane) & 1u;
        ++e->lane_step;
        if (e->lane_step < count) more = 1;
        else e->lane_step = 0;
    }
    if (!more) pj->printed = (u8)(pj->printed | (1u << part));
    // What was played is on the tape now. The part is kept as it is in every pattern the print went through, from
    // its first pass on, until the owner says the tape no longer holds it; and no step back leads to before it.
    for (u32 p = 0; p < (u32)SK_PATTERNS; ++p) {
        if ((e->print_seen >> p) & 1u) pj->pat[p].printed = (u8)(pj->pat[p].printed | (1u << part));
    }
    // And on which of the tape's tracks, so that a Lift there is known to be this part's. Printed to two of them,
    // it is on a track not known: no Lift takes all of it.
    if (e->print_seen) {
        u32 on = pj->on_track[part], now = e->tape_track;
        pj->on_track[part] = (u8)(on == (u32)TRACK_NONE || on == now ? now : (u32)TRACK_LOST);
    }
    un_forget(e->un);
    e->pass_open = 0;
    ++e->changed;
    en_post(e, EV_PRINTED, part, more);
}

// The part's kind when its first note comes; the undo taken once a pass. Answers the track to write, or -1: nothing
// is written unless the loop runs and records, and nothing into a part that is on the tape.
static int rec_ready(Engine* e) {
    Project* pj = e->pj;
    Part* part = part_now(e);
    u32 kind = e->host + 1u;
    if (!e->running || !(e->rec || e->rec_always) || e->done || e->printing || !e->on_page || !part->record) return -1;
    if (part->kind != (u8)KIND_NONE && part->kind != kind) return -1;
    if (on_tape(pj, e->pattern, pj->part)) return -1;
    if (part->kind == (u8)KIND_NONE) {
        part->kind = (u8)kind;
        part->sound = (u8)e->sound[e->host & 1u];
        en_post(e, EV_KIND, pj->part, kind);
        refresh(e);
    }
    u32 track = sk_track(e->pattern, pj->part & (SK_PARTS - 1));
    if (e->dirty || e->c_track != track) refresh(e);
    if (!e->pass_open) {
        un_push(e->un, pj, e->st, e->pattern);
        e->pass_open = 1;
    }
    pj->printed = (u8)(pj->printed & ~(1u << (pj->part & (SK_PARTS - 1))));
    return (int)track;
}

static void rec_down(Engine* e, const Played* ev) {
    Project* pj = e->pj;
    Part* part = part_now(e);
    u32 first = 0;
    if (!e->running) {                                    // the first note into an empty pattern starts the loop
        if (e->clock_tape || !e->on_page || !part->record) return;
        if (part->kind != (u8)KIND_NONE && part->kind != e->host + 1u) return;
        if (st_count(e->st, sk_track(pj->pattern, pj->part & (SK_PARTS - 1))) != 0) return;
        if (on_tape(pj, pj->pattern, pj->part)) return;
        u32 was = port_mask();
        u32 asked = e->ask & (u32)(ASK_REC | ASK_COUNT);
        port_unmask(was);
        if (asked) return;                                // a start with the tape is asked for: the keys are tried until it comes
        start(e, 0, 0, 0);
        e->rec = 1;                                       // a loop begun by playing records what is played
        first = 1;                                        // and it is the loop's first beat, exactly
    }
    u32 late = port_ms() - ev->ms;
    u32 back = !first && late < 100u && late * 2000u > e->us ? 1u : 0u;   // the key came nearer the pulse before
    u32 ahead = 0;
    if (e->count_left) {
        // Counting in: the keys are heard and nothing is written, so they can be tried against the count. Only a
        // key that would be pulled onto the loop's first step is kept: that step, played early.
        if (e->dirty) refresh(e);
        ahead = e->count_left + back;
        if (ahead * 2u > e->c_grid) return;
    }
    int track = rec_ready(e);
    if (track < 0) return;
    u32 g = e->c_grid;
    for (u32 i = 0; i < ev->count && i < (u32)SK_CHORD_MOST; ++i) {
        u32 pitch = ev->note[i];
        Group* gr = &e->grp[e->c_kind == (u32)KIND_DRUM ? e->grp_of[en_lane(pitch)] : 0];
        u32 at = gr->pos, len = gr->len;
        if (back) at = at == 0 ? len - 1u : at - 1u;
        u32 q = sk_udiv(at + (g >> 1), g) * g;
        s32 micro = (s32)at - (s32)q;
        if (q >= len) {                                   // the next time round's first step, played early
            q = 0;
            micro = (s32)at - (s32)len;
        }
        if (ahead) {                                      // the same, ahead of the first time round
            q = 0;
            micro = -(s32)ahead;
        }
        int have = st_find(e->st, (u32)track, q, pitch);
        if (have >= 0) {
            Note* n = st_notes(e->st, (u32)track) + have;
            n->vel = ev->vel;
            n->micro = (s8)sk_clamp(micro, -64, 63);
        } else {
            Note n;
            sk_zero(&n, sizeof n);
            n.start = q;
            n.len = (u16)g;
            n.pitch = (u8)pitch;
            n.vel = ev->vel;
            n.micro = (s8)sk_clamp(micro, -64, 63);
            n.chance = 100;
            if (st_insert(e->st, (u32)track, &n) < 0) {
                en_post(e, EV_FULL, 0, 0);
                continue;
            }
        }
        for (u32 k = 0; k < (u32)EN_FRESH; ++k) {         // the key sounds it this time round, not the loop
            Fresh* f = &e->fresh[k];
            if (f->on && (s32)(f->until - e->now) >= 0) continue;
            f->on = 1;
            f->track = (u32)track;
            f->start = q;
            f->pitch = (u8)pitch;
            f->until = e->now + (g + 2u < len ? g + 2u : len - 1u);
            break;
        }
        for (u32 k = 0; k < (u32)EN_OPEN; ++k) {          // its length comes with the key's up
            Open* o = &e->open[k];
            if (o->on) continue;
            o->on = 1;
            o->track = (u32)track;
            o->start = q;
            o->pitch = (u8)pitch;
            o->id = ev->id;
            o->since = e->now;
            break;
        }
    }
    ++e->changed;
}

static void rec_up(Engine* e, const Played* ev) {
    for (u32 i = 0; i < (u32)EN_OPEN; ++i) {
        Open* o = &e->open[i];
        if (!o->on || o->id != ev->id) continue;
        o->on = 0;
        int at = st_find(e->st, o->track, o->start, o->pitch);
        if (at < 0) continue;
        u32 held = e->now - o->since;
        st_notes(e->st, o->track)[at].len = (u16)sk_clamp((s32)held, 1, 0xffff);
        ++e->changed;
    }
}

static void take_played(Engine* e) {
    for (;;) {
        Played ev;
        u32 got = 0;
        u32 was = port_mask();
        if (e->played_head != e->played_tail) {
            ev = e->played[e->played_head & (EN_PLAYED - 1)];
            ++e->played_head;
            got = 1;
        }
        port_unmask(was);
        if (!got) return;
        if (ev.down) rec_down(e, &ev);
        else rec_up(e, &ev);
    }
}

// ---------------------------------------------------------------- the loop, played

static s32 offset(const Engine* e, const Note* n, u32 cycle, s32 reach) {
    s32 off = n->nudge;
    off += ((s32)n->micro * (s32)e->c_micro + 128) >> 8;
    if (e->c_swing) {
        u32 pair = e->c_unit * 2u, ph = sk_umod(n->start, pair);
        off += (s32)sk_udiv(e->c_swing * (ph < e->c_unit ? ph : pair - ph), e->c_unit);
    }
    if (e->c_groove) off += e->c_goff[sk_udiv(n->start + 12u, 24) & 15u];
    if (e->c_jit_t) off += (s32)sk_scale(sk_hash(n->start, n->pitch, cycle), 2u * e->c_jit_t + 1u) - (s32)e->c_jit_t;
    return sk_clamp(off, -reach, reach);
}

static int cond_ok(const Engine* e, u32 cond, u32 cycle) {
    if (cond == 0 || cond >= (u32)CONDS) return 1;
    if (cond == (u32)COND_FIRST) return cycle == 0;
    if (cond == (u32)COND_NOT_FIRST) return cycle != 0;
    if (cond == (u32)COND_PREV) return e->prev_ok;
    if (cond == (u32)COND_NOT_PREV) return !e->prev_ok;
    return sk_umod(cycle, COND_B[cond]) == (u32)COND_A[cond] - 1u;
}

// A slide: the note sounding glides to the new pitch and lasts as long as the new note would.
static int glide_to(Engine* e, u32 pitch, u32 len) {
    if (e->last_slot < 0 || !e->snd[e->last_slot].on) return 0;
    Sounding* s = &e->snd[e->last_slot];
    s32 to = ((s32)pitch - (s32)s->note) * 100;
    if (to < -4800 || to > 4800) return 0;
    e->gl_slot = e->last_slot;
    e->gl_from = s->cents;
    e->gl_to = to;
    e->gl_steps = e->c_grid < 24u ? e->c_grid : 24u;
    e->gl_step = sk_sdiv(to - s->cents, (s32)e->gl_steps);
    e->gl_k = 0;
    s->off_at = e->now + (len ? len : 1u);
    return 1;
}

static void trigger(Engine* e, const Note* n, u32 cycle) {
    const Part* part = part_now(e);
    u32 drum = e->c_kind == (u32)KIND_DRUM;
    if (drum) {
        u32 lane = en_lane(n->pitch);
        if (part->solo ? !((part->solo >> lane) & 1u) : (part->mute >> lane) & 1u) return;
        if (e->print_lane != 255 && lane != e->print_lane) return;
    }
    for (u32 k = 0; k < (u32)EN_FRESH; ++k) {
        const Fresh* f = &e->fresh[k];
        if (f->on && f->track == e->c_track && f->start == n->start && f->pitch == n->pitch && (s32)(f->until - e->now) >= 0) return;
    }
    int ok = cond_ok(e, n->cond, cycle);
    if (n->cond) e->prev_ok = (u8)ok;
    if (!ok) return;
    u32 r = sk_hash(n->start + 0x5bd1e995u, n->pitch, cycle);
    if (n->chance < 100 && sk_scale(r, 100) >= n->chance) return;
    s32 vel = n->vel;
    if (e->c_groove) vel += e->c_gvel[sk_udiv(n->start + 12u, 24) & 15u];
    if (e->c_jit_v) vel += (s32)sk_scale(r >> 16, 2u * e->c_jit_v + 1u) - (s32)e->c_jit_v;
    vel = sk_clamp(vel, 1, 127);
    s32 pitch = n->pitch;
    if (!drum) pitch = sk_clamp(pitch + e->sec_transpose + part->transpose, 0, 127);
    if (n->flags & NF_LOCKS) {
        e->wave = ((u32)n->flags >> 4) | ((u32)(n->lock[0] & 127u) << 4) | ((u32)(n->lock[1] & 127u) << 11) | ((u32)(n->lock[2] & 127u) << 18) |
                  ((u32)(n->lock[3] & 127u) << 25);
        e->lock_until = e->now + e->c_grid;
    }
    u32 repeats = (u32)(n->flags & NF_RATCHET) + 1u, len = n->len ? n->len : 1u;
    if (repeats > 1u) {
        u32 each = sk_udiv(e->c_grid, repeats);
        len = each > 1u ? each - 1u : 1u;
        for (u32 k = 1; k < repeats; ++k) hit_later(e, (u32)pitch, (u32)vel, len, e->now + sk_udiv(e->c_grid * k, repeats));
    } else if ((n->flags & NF_SLIDE) && !drum && glide_to(e, (u32)pitch, len)) {
        return;
    }
    seq_on(e, (u32)pitch, (u32)vel, len);
}

// The notes of one group of lanes whose start lies in [from, to] and whose time, moved by `turn` loops, is now.
static void span(Engine* e, u32 gi, u32 from, u32 to, int turn) {
    Group* g = &e->grp[gi];
    if (turn < 0 && g->cycle == 0) return;
    u32 cycle = (u32)((int)g->cycle + turn);
    u32 count = st_count(e->st, e->c_track);
    const Note* notes = st_notes_c(e->st, e->c_track);
    u32 drum = e->c_kind == (u32)KIND_DRUM;
    for (u32 i = st_lower(e->st, e->c_track, from); i < count && notes[i].start <= to; ++i) {
        const Note* n = &notes[i];
        if ((drum ? e->grp_of[en_lane(n->pitch)] : 0u) != gi) continue;
        s32 at = (s32)n->start + offset(e, n, cycle, (s32)g->reach) + turn * (s32)g->len;
        if (at == (s32)g->pos || (at < 0 && g->pos == 0 && cycle == 0 && turn == 0)) trigger(e, n, cycle);
    }
}

// Whether this time round is the last before another pattern, or a print's end: then the next round's first
// notes, played early, are not this pattern's to play.
static int leaving(const Engine* e) {
    if (e->song) {
        Section s;
        en_song_at(e, e->sec, &s);
        return e->sec_rep + 1u >= s.repeats;
    }
    if (e->next >= 0) return 1;
    return e->printing && e->pass + 1u >= (e->pj->passes ? e->pj->passes : 1u);
}

static void fire_pattern(Engine* e) {
    if (e->c_kind != e->host + 1u) return;                // the other instrument's part stays silent
    if ((e->sec_mutes >> (e->pj->part & (SK_PARTS - 1))) & 1u) return;
    for (u32 gi = 0; gi < e->groups; ++gi) {
        const Group* g = &e->grp[gi];
        s32 lo = (s32)g->pos - (s32)g->reach, hi = (s32)g->pos + (s32)g->reach, last = (s32)g->len - 1;
        span(e, gi, (u32)sk_max(lo, 0), (u32)sk_min(hi, last), 0);
        if (lo < 0) span(e, gi, (u32)((s32)g->len + lo), (u32)last, -1);
        if (hi > last && !leaving(e)) span(e, gi, 0, (u32)(hi - (s32)g->len), 1);
    }
}

static void pattern_wrapped(Engine* e) {
    Project* pj = e->pj;
    e->pass_open = 0;
    if (e->song) {
        Section s;
        en_song_at(e, e->sec, &s);
        if (++e->sec_rep < s.repeats) return;
        u32 next = e->sec + 1u;
        if (next >= en_song_count(e)) {
            if (e->printing) {
                print_done(e);
                return;
            }
            next = 0;
        }
        enter_section(e, next);
        return;
    }
    if (e->printing && ++e->pass >= (pj->passes ? pj->passes : 1u)) {
        print_done(e);
        return;
    }
    if (e->next >= 0) {
        u32 p = (u32)e->next;
        e->next = -1;
        enter_pattern(e, p);
    }
}

static void gen_note(Engine* e, u32 note, u32 vel, u32 len) {
    seq_on(e, note, vel, len);
    if (e->count_left) return;                            // heard in the count, written from the loop's first step on
    int track = rec_ready(e);
    if (track < 0) return;
    u32 at = e->grp[e->c_kind == (u32)KIND_DRUM ? e->grp_of[en_lane(note)] : 0].pos;
    if (st_find(e->st, (u32)track, at, note) >= 0) return;
    Note n;
    sk_zero(&n, sizeof n);
    n.start = at;
    n.len = (u16)len;
    n.pitch = (u8)note;
    n.vel = (u8)vel;
    n.chance = 100;
    if (st_insert(e->st, (u32)track, &n) < 0) en_post(e, EV_FULL, 0, 0);
    ++e->changed;
}

// Note repeat and the arpeggiator: the held keys played in time.
static void gen_pulse(Engine* e) {
    const Part* part = part_now(e);
    u32 arp = part->arp != (u8)ARP_OFF;
    u32 index = arp ? part->arp_rate : part->repeat;
    u32 rate = index < (u32)RATES ? RATE_PULSES[index] : 0;
    if (rate == 0) return;
    GenKey keys[EN_GEN];
    u32 n = 0;
    u32 was = port_mask();
    for (u32 i = 0; i < (u32)EN_GEN; ++i) {
        if (e->gen[i].on) keys[n++] = e->gen[i];
    }
    port_unmask(was);
    if (n == 0) {
        e->arp_i = 0;
        return;
    }
    u32 t = e->count_left ? e->count_len - e->count_left : e->running && !e->done ? e->grp[0].pos : e->now;   // in time with the count, too
    if (sk_umod(t, rate) != 0) return;
    if (!arp) {
        for (u32 i = 0; i < n; ++i) gen_note(e, keys[i].note, keys[i].vel, rate > 1u ? rate >> 1 : 1u);
        return;
    }
    if (part->arp != (u8)ARP_PLAYED) {
        for (u32 i = 1; i < n; ++i) {
            GenKey held = keys[i];
            u32 j = i;
            while (j > 0 && keys[j - 1].note > held.note) {
                keys[j] = keys[j - 1];
                --j;
            }
            keys[j] = held;
        }
    }
    u32 octaves = (u32)sk_clamp(part->arp_octaves, 1, 4), total = n * octaves, i = 0;
    if (part->arp == (u8)ARP_DOWN) {
        i = total - 1u - sk_umod(e->arp_i, total);
    } else if (part->arp == (u8)ARP_UPDOWN && total > 1u) {
        u32 period = 2u * total - 2u, k = sk_umod(e->arp_i, period);
        i = k < total ? k : period - k;
    } else if (part->arp == (u8)ARP_RANDOM) {
        i = sk_scale(sk_rand(&e->seed) >> 8, total);
    } else {
        i = sk_umod(e->arp_i, total);
    }
    ++e->arp_i;
    u32 octave = sk_udiv(i, n);
    u32 note = keys[i - octave * n].note + 12u * octave;
    while (note > 127u) note -= 12u;
    u32 len = sk_udiv(rate * (u32)sk_clamp(part->arp_gate, 5, 100), 100);
    gen_note(e, note, keys[i - octave * n].vel, len ? len : 1u);
}

// A pulse of the count-in: its beats, sounded on the instrument the unit is on with the note the part played last
// before the count (its drum, on a drum part). The bar's first beat is louder, and on the synth an octave up. They
// are the count's and not the part's: never written, never sent to midi out. A part of the other instrument has no
// sound here to count with, and is counted in silence.
static void count_pulse(Engine* e) {
    const Part* part = part_now(e);
    u32 at = e->count_len - e->count_left;
    if (e->count_unit == 0 || sk_umod(at, e->count_unit) != 0) return;
    if (part->kind != (u8)KIND_NONE && part->kind != e->host + 1u) return;
    u32 note = e->count_note & 127u;
    if (at == 0 && e->host == 0 && note + 12u <= 127u) note += 12u;
    seq_on(e, note, at == 0 ? 120u : 80u, e->count_unit >> 2, 1);
}

static void part_pulse(Engine* e) {
    for (u32 i = 0; i < (u32)EN_SOUNDS; ++i) {            // what ends now, before what begins
        if (e->snd[i].on && (s32)(e->now - e->snd[i].off_at) >= 0) seq_off_slot(e, i);
    }
    if (e->wave && (s32)(e->now - e->lock_until) >= 0) e->wave = 0;
    u32 counting = e->running && e->count_left != 0;
    u32 playing = e->running && !e->done && !counting;
    if (counting) count_pulse(e);
    if (playing) fire_pattern(e);
    for (u32 i = 0; i < (u32)EN_HITS; ++i) {
        Hit* h = &e->hit[i];
        if (!h->on || (s32)(e->now - h->at) < 0) continue;
        h->on = 0;
        seq_on(e, h->note, h->vel, h->len);
    }
    gen_pulse(e);
    if (e->gl_slot >= 0) {
        Sounding* s = &e->snd[e->gl_slot];
        ++e->gl_k;
        s->cents = e->gl_k >= e->gl_steps ? e->gl_to : e->gl_from + e->gl_step * (s32)e->gl_k;
        port_note_bend(s->note, s->cents);
        if (e->gl_k >= e->gl_steps) e->gl_slot = -1;
    }
    ++e->now;
    if (counting) --e->count_left;                        // at 0 the next pulse is the loop's first
    if (!playing) return;
    ++e->ppos;
    u32 wrapped = 0;
    for (u32 g = 0; g < e->groups; ++g) {
        Group* at = &e->grp[g];
        if (++at->pos >= at->len) {
            at->pos = 0;
            ++at->cycle;
            if (g == 0) wrapped = 1;
        }
    }
    if (wrapped) pattern_wrapped(e);
}

static void reset_run(Engine* e) {
    e->run_seen = e->run_count;
    e->have_count = 0;
    for (u32 i = 0; i < (u32)EN_SOUNDS; ++i) e->snd[i].on = 0;   // the base ended them
    for (u32 i = 0; i < (u32)EN_HITS; ++i) e->hit[i].on = 0;
    e->gl_slot = -1;
    e->last_slot = -1;
    e->wave = 0;
    e->count_left = 0;
    if (e->running) {
        close_open(e);
        e->running = 0;
        e->rec = 0;
        e->printing = 0;
        e->done = 0;
        e->tape = 0;
        e->print_lane = 255;
        en_post(e, EV_STOPPED, 0, 0);
    }
    e->clock_tape = 0;
}

void en_tick(Engine* e, u32 host, u32 count, u32 clock, u32 jumped, u32 tempo, u32 us) {
    e->host = host & 1u;
    e->clock = clock;
    e->tempo = tempo;
    e->us = us;
    ++e->ticks;
    if (jumped) ++e->jumps;
    if (!en_lock(e)) {
        ++e->skipped;                                     // its pulse is played with the next one
        return;
    }
    if (e->run_seen != e->run_count) reset_run(e);
    u32 elapsed = 1;
    if (e->have_count) {
        elapsed = count - e->last_count;
        if (elapsed == 0 || elapsed > 96u) elapsed = 1;
    }
    e->last_count = count;
    e->have_count = 1;

    u32 tape = clock == (u32)EN_CLOCK_TAPE;
    u32 was = port_mask();
    u32 cmd = e->cmd;
    e->cmd = 0;
    port_unmask(was);
    if (cmd & CMD_STOP) stop(e);                          // what the screens asked for first: it was asked before this pulse
    if (cmd & CMD_SONG) {
        start(e, 1, tape, 0);
        elapsed = 1;
    } else if (cmd & (CMD_PLAY | CMD_REC)) {
        if (!e->running) {
            start(e, 0, tape, 0);
            e->rec = cmd & CMD_REC ? 1 : 0;
            if ((cmd & CMD_COUNT) && !tape) count_begin(e);   // the tape waits for no count: with it, the loop begins at once
            elapsed = 1;
        } else if ((cmd & CMD_REC) && !e->count_left && !e->printing && !e->done) {
            e->rec = (u8)!e->rec;                         // while it plays: recording on, or off again
            if (!e->rec) close_open(e);                   // a key still held is as long as it was held until now
        }
    }
    if (tape && (!e->clock_tape || jumped)) {
        // The tape started, or went back to its loop's start: the loop starts with it, as what was asked for. A
        // loop that was recording goes on recording. A print is what was listened to last, and nothing else.
        was = port_mask();
        u32 ask = e->ask;
        e->ask = 0;
        port_unmask(was);
        u32 print = e->rec_held || e->arm_print;
        e->arm_print = 0;
        if (!(e->running && e->tape && e->done)) {        // a print that is through stays through
            u32 rec = !print && ((ask & ASK_REC) || (e->running && e->rec));
            u32 count = !print && ((ask & ASK_COUNT) || ((ask & ASK_REC) && e->count_plan));
            if (ask & (u32)(ASK_LOOP | ASK_SONG)) e->last_song = ask & ASK_SONG ? 1 : 0;
            start(e, e->last_song, 1, print);
            e->rec = (u8)rec;
            if (count) count_begin(e);                    // the tape runs through the count: the loop begins a bar after it
        }
        elapsed = 1;
    } else if (!tape && e->clock_tape) {
        stop(e);
    }
    e->clock_tape = (u8)tape;
    take_played(e);
    u32 heard = e->audition;
    if (heard) {
        e->audition = 0;
        if (part_now(e)->kind == e->host + 1u) seq_on(e, heard & 127u, (heard >> 8) & 127u, (heard >> 16) & 0x3ffu);
    }
    for (u32 i = 0; i < elapsed; ++i) {
        if (e->dirty) refresh(e);
        if (!e->running) {
            part_pulse(e);
            continue;
        }
        e->acc += e->c_speed;
        while (e->acc >= 4u) {
            e->acc -= 4u;
            part_pulse(e);
            if (e->dirty) refresh(e);
        }
    }
    en_unlock(e);
}
