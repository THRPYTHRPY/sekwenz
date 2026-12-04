// sekwenz: one level down. The menu (a plain list, group after group), the song's screen and the files' screen.
#include "app.h"

enum { MG_PART, MG_FEEL, MG_PATTERN, MG_SONG, MG_PRINT, MG_PROJECT };
enum { MENU_SHOWN = 8, SONG_SHOWN = 7, FILES_SHOWN = 8 };

static const MenuRow ROWS[] = {
    { MI_HEAD, MG_PART, "part" },
    { MI_KEYS, MG_PART, "keys play" },
    { MI_CHORD, MG_PART, "chord" },
    { MI_REPEAT, MG_PART, "note repeat" },
    { MI_ARP, MG_PART, "arpeggiator" },
    { MI_ARP_RATE, MG_PART, "arp rate" },
    { MI_ARP_OCT, MG_PART, "arp octaves" },
    { MI_ARP_GATE, MG_PART, "arp note length" },
    { MI_SCALE, MG_PART, "scale lock" },
    { MI_ROOT, MG_PART, "scale root" },
    { MI_RECORD, MG_PART, "record what i play" },
    { MI_COUNT, MG_PART, "rec counts in" },
    { MI_MIDI_OUT, MG_PART, "notes to midi out" },
    { MI_KIND, MG_PART, "this part is" },
    { MI_UNMUTE, MG_PART, "unmute all drums" },
    { MI_HEAD, MG_FEEL, "feel" },
    { MI_GRID, MG_FEEL, "grid" },
    { MI_SWING, MG_FEEL, "swing" },
    { MI_TIGHT, MG_FEEL, "quantize" },
    { MI_SNAP, MG_FEEL, "snap notes to grid" },
    { MI_GROOVE, MG_FEEL, "groove" },
    { MI_GROOVE_AMT, MG_FEEL, "groove amount" },
    { MI_HUMAN, MG_FEEL, "humanize" },
    { MI_SPEED, MG_FEEL, "part speed" },
    { MI_LANE_LEN, MG_FEEL, "this drum's length" },
    { MI_SIG, MG_FEEL, "time signature" },
    { MI_HEAD, MG_PATTERN, "pattern" },
    { MI_STARTER, MG_PATTERN, "starter groove" },
    { MI_BARS, MG_PATTERN, "length in bars" },
    { MI_EU_HITS, MG_PATTERN, "euclid hits" },
    { MI_EU_STEPS, MG_PATTERN, "euclid steps" },
    { MI_EU_TURN, MG_PATTERN, "euclid turn" },
    { MI_RANDOM, MG_PATTERN, "random fill" },
    { MI_COPY, MG_PATTERN, "copy from pattern" },
    { MI_SHIFT_NOTES, MG_PATTERN, "move notes up/down" },
    { MI_TIMES, MG_PATTERN, "times in the song" },
    { MI_CLEAR, MG_PATTERN, "clear pattern" },
    { MI_HEAD, MG_SONG, "song" },
    { MI_SONG_PLAY, MG_SONG, "play the song" },
    { MI_SONG_EDIT, MG_SONG, "edit the song" },
    { MI_SONG_AUTO, MG_SONG, "order" },
    { MI_HEAD, MG_PRINT, "print" },
    { MI_GUIDE, MG_PRINT, "print guide" },
    { MI_PASSES, MG_PRINT, "times through" },
    { MI_LANES, MG_PRINT, "one drum a pass" },
    { MI_TAIL, MG_PRINT, "at the end" },
    { MI_ARM, MG_PRINT, "print at next tape start" },
    { MI_UNLOCK, MG_PRINT, "this part on tape" },
    { MI_HEAD, MG_PROJECT, "project" },
    { MI_FILES, MG_PROJECT, "projects" },
    { MI_PARTS, MG_PROJECT, "parts" },
    { MI_EXPORT, MG_PROJECT, "export pattern as .mid" },
    { MI_IMPORT, MG_PROJECT, "import .mid" },
    { MI_TRANSPORT, MG_PROJECT, "play, stop, rec keys" },
    { MI_CHECK, MG_PROJECT, "unit check" },
};
enum { ROW_COUNT = sizeof ROWS / sizeof ROWS[0] };

u32 menu_rows() {
    return ROW_COUNT;
}

const MenuRow* menu_row(u32 i) {
    return &ROWS[i < (u32)ROW_COUNT ? i : 0];
}

static void menu_show(App* a) {
    if (a->menu_sel < a->menu_top + 1u) a->menu_top = a->menu_sel ? (u8)(a->menu_sel - 1u) : 0;   // its group's name stays in sight
    if (a->menu_sel >= a->menu_top + (u32)MENU_SHOWN) a->menu_top = (u8)(a->menu_sel - (u32)MENU_SHOWN + 1u);
}

static void menu_group(App* a, u32 group) {
    for (u32 i = 0; i < (u32)ROW_COUNT; ++i) {
        if (ROWS[i].group == group && ROWS[i].id != (u8)MI_HEAD) {
            a->menu_sel = (u8)i;
            a->menu_top = (u8)(i - 1u);
            return;
        }
    }
}

// The menu opens where it is most likely wanted: the row that frees the part right after a change was refused
// because it is on the tape, the fills for an empty pattern, the print's settings after a print, and otherwise
// where it was left.
void menu_open(App* a) {
    if (a->kept && a_on_tape(a)) {
        a->kept = 0;
        menu_open_at(a, MI_UNLOCK);
        return;
    }
    a->screen = SCR_MENU;
    if (a->menu_sel == 0) a->menu_sel = 1;
    if (st_count(&a->st, a_track(a)) == 0) menu_group(a, MG_PATTERN);
    else if (a->badge == (u8)BADGE_DONE) menu_group(a, MG_PRINT);
    menu_show(a);
}

// The menu on one row, the row before it in sight above it: the orange click's way to the count-in.
void menu_open_at(App* a, u32 id) {
    a->screen = SCR_MENU;
    for (u32 i = 1; i < (u32)ROW_COUNT; ++i) {
        if (ROWS[i].id != id) continue;
        a->menu_sel = (u8)i;
        a->menu_top = (u8)(i - 1u);
        break;
    }
    menu_show(a);
}

static void on_off(SkText* t, u32 on) {
    tx_s(t, on ? "on" : "off");
}

static void percent(SkText* t, u32 n) {
    tx_u(t, n);
    tx_c(t, '%');
}

static Section* times_section(App* a) {
    for (u32 i = 0; i < a->pj.song_len; ++i) {
        if (a->pj.song[i].pattern == a->pj.pattern) return &a->pj.song[i];
    }
    return 0;
}

void menu_value(App* a, u32 id, SkText* t) {
    Part* part = a_part(a);
    Feel* f = a_feel(a);
    Pattern* pat = a_pattern(a);
    switch (id) {
    case MI_KEYS: tx_s(t, KEYS_NAMES[part->keys < (u8)KEYS_MODES ? part->keys : 0]); break;
    case MI_CHORD: tx_s(t, CHORD_NAMES[part->chord < (u8)CHORDS ? part->chord : 0]); break;
    case MI_REPEAT: tx_s(t, RATE_NAMES[part->repeat < (u8)RATES ? part->repeat : 0]); break;
    case MI_ARP: tx_s(t, ARP_NAMES[part->arp < (u8)ARP_MODES ? part->arp : 0]); break;
    case MI_ARP_RATE: tx_s(t, RATE_NAMES[part->arp_rate < (u8)RATES ? part->arp_rate : 4]); break;
    case MI_ARP_OCT: tx_u(t, part->arp_octaves); break;
    case MI_ARP_GATE: percent(t, part->arp_gate); break;
    case MI_SCALE: tx_s(t, SCALE_NAMES[part->scale < (u8)SCALES ? part->scale : 0]); break;
    case MI_ROOT: tx_s(t, NOTE_NAMES[part->root < 12 ? part->root : 0]); break;
    case MI_RECORD: on_off(t, part->record); break;
    case MI_COUNT: tx_s(t, a->count_in == (u8)COUNT_OFF ? "off" : a->count_in == (u8)COUNT_ALWAYS ? "always" : "on an empty part"); break;
    case MI_MIDI_OUT: on_off(t, part->midi_out); break;
    case MI_KIND: tx_s(t, part->kind == (u8)KIND_DRUM ? "drum" : part->kind == (u8)KIND_SYNTH ? "synth" : "not set"); break;
    case MI_GRID: tx_s(t, GRID_NAMES[f->grid < (u8)GRIDS ? f->grid : 1]); break;
    case MI_SWING: percent(t, f->swing); break;
    case MI_BARS: tx_u(t, pat->bars ? pat->bars : 1u); break;
    case MI_TIGHT:                                        // how far what was played is pulled onto the grid: the feel's `tight`
        if (f->tight == 0) tx_s(t, "off: as played");
        else percent(t, f->tight);
        break;
    case MI_SNAP:
        tx_s(t, "to ");
        tx_s(t, GRID_NAMES[f->grid < (u8)GRIDS ? f->grid : 1]);
        break;
    case MI_GROOVE: tx_s(t, f->groove && f->groove <= (u8)GROOVES ? GROOVE_TABLE[f->groove - 1].name : "off"); break;
    case MI_GROOVE_AMT: percent(t, f->groove_amount); break;
    case MI_HUMAN: percent(t, f->human); break;
    case MI_SPEED: tx_s(t, SPEED_NAMES[f->speed < (u8)SPEEDS ? f->speed : 3]); break;
    case MI_LANE_LEN: {
        u32 own = part->kind == (u8)KIND_DRUM ? pat->track[a->pj.part & (SK_PARTS - 1)].lane_len[en_lane(part->sel)] : 0;
        if (own) {
            tx_u(t, sk_udiv(own, a_grid(a)));
            tx_s(t, " steps");
        } else {
            tx_s(t, part->kind == (u8)KIND_DRUM ? "the pattern's" : "-");
        }
        break;
    }
    case MI_SIG: tx_s(t, SIG_NAMES[pat->sig < (u8)SIGS ? pat->sig : 0]); break;
    case MI_STARTER: tx_s(t, STARTER_TABLE[a->starter_pick < (u8)STARTERS ? a->starter_pick : 0].name); break;
    case MI_EU_HITS: tx_u(t, a->eu_hits); break;
    case MI_EU_STEPS: tx_u(t, a->eu_steps); break;
    case MI_EU_TURN: tx_u(t, a->eu_turn); break;
    case MI_RANDOM: percent(t, a->rnd_density); break;
    case MI_COPY: tx_u(t, a->copy_from + 1u); break;
    case MI_SHIFT_NOTES: tx_s(t, part->kind == (u8)KIND_DRUM ? "-" : "turn"); break;
    case MI_TIMES: {
        Section* s = times_section(a);
        if (a->pj.song_len == 0) tx_s(t, st_pattern_notes(&a->st, a->pj.pattern) ? "1" : "0");
        else tx_u(t, s ? s->repeats : 0u);
        break;
    }
    case MI_SONG_EDIT: {
        tx_u(t, en_song_count(&a->en));
        tx_s(t, " sections");
        break;
    }
    case MI_SONG_AUTO: tx_s(t, a->pj.song_len ? "as written" : "patterns in order"); break;
    case MI_PASSES: tx_u(t, a->pj.passes ? a->pj.passes : 1u); break;
    case MI_LANES: on_off(t, a->pj.lanes); break;
    case MI_TAIL: tx_s(t, a->pj.tail ? "ring out" : "cut"); break;
    case MI_ARM: tx_s(t, a->en.arm_print ? "armed" : "off"); break;
    case MI_UNLOCK: {                                     // with the tape's track it is on, where that is known
        u32 track = a->pj.on_track[a->pj.part & (SK_PARTS - 1)];
        if (a_on_tape(a) && track >= 1u && track <= 4u) {
            tx_s(t, "on T");
            tx_u(t, track);
            tx_s(t, ": click frees");
        } else {
            tx_s(t, a_on_tape(a) ? "yes: click frees" : "no");
        }
        break;
    }
    case MI_FILES: tx_s(t, a->name); break;
    case MI_PARTS: tx_u(t, a->pj.parts); break;
    case MI_TRANSPORT: tx_s(t, a_keys_known(a) ? "set" : "not set"); break;
    default: break;
    }
}

static u8 moved(u32 now, int by, int lo, int hi) {
    return (u8)sk_clamp((s32)now + by, lo, hi);
}

static void euclid(App* a) {
    Part* part = a_part(a);
    if (!a_free(a)) return;
    u32 drum = a_kind(a) == (u32)KIND_DRUM;
    a_gesture(a, G_MENU + MI_EU_HITS);
    if (!ed_euclid(&a->st, &a->bench, a_track(a), part->sel, part->sel_vel ? part->sel_vel : 100u, drum, a->eu_hits, a->eu_steps, a->eu_turn, a_grid(a), a_len(a)))
        a_say(a, "no room for more notes");
    a_notes(a);
}

static void random_fill(App* a) {
    Part* part = a_part(a);
    if (!a_free(a)) return;
    u32 drum = a_kind(a) == (u32)KIND_DRUM;
    a_gesture(a, G_MENU + MI_RANDOM);
    if (!ed_random(&a->st, &a->bench, a_track(a), part, drum, a->rnd_density, a_grid(a), a_len(a), a->rnd_seed)) a_say(a, "no room for more notes");
    a_notes(a);
}

static void starter(App* a) {
    Part* part = a_part(a);
    if (part->kind == (u8)KIND_SYNTH || (part->kind == (u8)KIND_NONE && a_inst(a) == 0)) {
        a_say(a, "starter grooves are for drum parts");
        return;
    }
    if (!a_free(a)) return;
    a_kind(a);
    a_gesture(a, G_MENU + MI_STARTER);
    ed_starter(&a->pj, &a->st, &a->bench, a->pj.pattern, a->pj.part & (SK_PARTS - 1), a->starter_pick);
    a_notes(a);
    a_snap(a);
}

// The part's notes of this pattern onto the grid shown, each from where it was played. Unlike `quantize`, which
// only pulls them there while they play, this moves them for good: on another grid than they were made on, too.
static void snap_notes(App* a) {
    Pattern* pat = a_pattern(a);
    u32 track = a_track(a), g = a_grid(a);
    if (ed_loose(&a->st, track, g) == 0) {                // nothing to do: no step of the undo is spent on it
        a_say(a, st_count(&a->st, track) ? "every note is on the grid" : "no notes here to snap");
        return;
    }
    if (!a_free(a)) return;
    const u16* own = a_part(a)->kind == (u8)KIND_DRUM ? pat->track[a->pj.part & (SK_PARTS - 1)].lane_len : 0;
    u32 kept = pat->filled > pat->bars ? pat->filled : pat->bars;
    a_undo(a);
    int moved = ed_snap(&a->st, &a->bench, track, g, a_len(a), (kept ? kept : 1u) * sk_bar_pulses(pat->sig), own);
    if (moved < 0) {
        a_say(a, "too many notes to snap");
        return;
    }
    a_notes(a);
    char text[APP_MSG];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_s(&t, "snapped ");
    tx_u(&t, (u32)moved);
    tx_s(&t, moved == 1 ? " note to " : " notes to ");
    tx_s(&t, GRID_NAMES[a_feel(a)->grid < (u8)GRIDS ? a_feel(a)->grid : 1]);
    a_say(a, text);
}

static void change(App* a, u32 id, int by, u32 shift) {
    Part* part = a_part(a);
    Feel* f = a_feel(a);
    Pattern* pat = a_pattern(a);
    int fine = shift ? by : by * 5;
    switch (id) {                                         // what is on the tape is kept as it is: its feel, and the pattern's time
    case MI_TIGHT:
    case MI_GROOVE:
    case MI_GROOVE_AMT:
    case MI_HUMAN:
    case MI_SPEED:
    case MI_LANE_LEN:
    case MI_SHIFT_NOTES:
        if (!a_free(a)) return;
        break;
    case MI_SIG:
        if (!a_free_pattern(a)) return;
        break;
    default: break;
    }
    switch (id) {
    case MI_KEYS: part->keys = moved(part->keys, by, 0, KEYS_MODES - 1); break;
    case MI_CHORD: part->chord = moved(part->chord, by, 0, CHORDS - 1); break;
    case MI_REPEAT: part->repeat = moved(part->repeat, by, 0, RATES - 1); break;
    case MI_ARP: part->arp = moved(part->arp, by, 0, ARP_MODES - 1); break;
    case MI_ARP_RATE: part->arp_rate = moved(part->arp_rate, by, 1, RATES - 1); break;
    case MI_ARP_OCT: part->arp_octaves = moved(part->arp_octaves, by, 1, 4); break;
    case MI_ARP_GATE: part->arp_gate = moved(part->arp_gate, fine, 5, 100); break;
    case MI_SCALE: part->scale = moved(part->scale, by, 0, SCALES - 1); break;
    case MI_ROOT: part->root = moved(part->root, by, 0, 11); break;
    case MI_RECORD: part->record = by > 0; break;
    case MI_COUNT:                                        // when REC counts in. The unit's, not the project's: every part of every project counts in the same way
        a->count_in = moved(a->count_in, by, COUNT_OFF, COUNT_MODES - 1);
        a->settings_dirty = 1;
        return;
    case MI_MIDI_OUT: part->midi_out = by > 0; break;
    case MI_KIND: part->kind = moved(part->kind, by, KIND_NONE, KIND_DRUM); break;
    case MI_SNAP:                                         // the grid it snaps to is the part's: a turn picks it, a click snaps
    case MI_GRID: a_grid_move(a, by); return;             // these three are on the home screen's knobs too
    case MI_SWING: a_swing(a, by); return;
    case MI_BARS: a_bars(a, by); return;
    case MI_TIGHT:
        a_gesture(a, G_MENU + id);
        f->tight = moved(f->tight, fine, 0, 100);
        break;
    case MI_GROOVE:
        a_gesture(a, G_MENU + id);
        f->groove = moved(f->groove, by, 0, GROOVES);
        break;
    case MI_GROOVE_AMT:
        a_gesture(a, G_MENU + id);
        f->groove_amount = moved(f->groove_amount, fine, 0, 100);
        break;
    case MI_HUMAN:
        a_gesture(a, G_MENU + id);
        f->human = moved(f->human, fine, 0, 100);
        break;
    case MI_SPEED:
        a_gesture(a, G_MENU + id);
        f->speed = moved(f->speed, by, 0, SPEEDS - 1);
        break;
    case MI_LANE_LEN: {
        if (part->kind != (u8)KIND_DRUM) break;
        u16* own = &pat->track[a->pj.part & (SK_PARTS - 1)].lane_len[en_lane(part->sel)];
        u32 g = a_grid(a), most = sk_udiv(a_len(a) - 1u, g);
        a_gesture(a, G_MENU + id);
        *own = (u16)((u32)sk_clamp((s32)sk_udiv(*own, g) + by, 0, (s32)(most < 64u ? most : 64u)) * g);
        break;
    }
    case MI_SIG:
        a_gesture(a, G_MENU + id);
        pat->sig = moved(pat->sig, by, 0, SIGS - 1);
        a_snap(a);
        break;
    case MI_STARTER:
        a->starter_pick = moved(a->starter_pick, by, 0, STARTERS - 1);
        starter(a);
        return;
    case MI_EU_HITS:
        a->eu_hits = moved(a->eu_hits, by, 0, a->eu_steps);
        euclid(a);
        return;
    case MI_EU_STEPS:
        a->eu_steps = moved(a->eu_steps, by, 1, 64);
        if (a->eu_hits > a->eu_steps) a->eu_hits = a->eu_steps;
        euclid(a);
        return;
    case MI_EU_TURN:
        a->eu_turn = moved(a->eu_turn, by, 0, a->eu_steps - 1);
        euclid(a);
        return;
    case MI_RANDOM:
        a->rnd_density = moved(a->rnd_density, fine, 0, 100);
        random_fill(a);
        return;
    case MI_COPY: a->copy_from = moved(a->copy_from, by, 0, SK_PATTERNS - 1); return;
    case MI_SHIFT_NOTES:
        if (part->kind == (u8)KIND_DRUM) return;
        a_gesture(a, G_MENU + id);
        ed_transpose(&a->st, a_track(a), by);
        a_notes(a);
        return;
    case MI_TIMES: {
        ed_song_write(&a->pj, &a->st);
        Section* s = times_section(a);
        if (!s && by > 0 && a->pj.song_len < (u8)SK_SECTIONS) {   // not in the song yet: at its end
            s = &a->pj.song[a->pj.song_len++];
            s->pattern = a->pj.pattern;
            s->repeats = 0;
            s->transpose = 0;
            s->mutes = 0;
        }
        if (s) s->repeats = moved(s->repeats, by, 1, SK_REPEATS_MOST);
        break;
    }
    case MI_PASSES: a->pj.passes = moved(a->pj.passes ? a->pj.passes : 1u, by, 1, SK_PASSES_MOST); break;
    case MI_LANES:
        a->pj.lanes = by > 0;
        a->en.lane_step = 0;
        break;
    case MI_TAIL: a->pj.tail = by > 0; break;
    case MI_ARM: a->en.arm_print = by > 0; return;
    case MI_PARTS:
        a->pj.parts = by > 0 ? 8 : 4;
        if (a->pj.part >= a->pj.parts) a->pj.part = 0;
        break;
    default: return;
    }
    a_changed(a);
}

void menu_turn(App* a, u32 knob, int steps, u32 shift) {
    if (knob == 3) {
        change(a, ROWS[a->menu_sel < (u8)ROW_COUNT ? a->menu_sel : 1].id, steps, shift);
        return;
    }
    if (knob != 0) return;
    int at = a->menu_sel, dir = steps > 0 ? 1 : -1;
    for (int left = steps > 0 ? steps : -steps; left > 0; --left) {
        int next = at + dir;
        while (next >= 0 && next < (int)ROW_COUNT && ROWS[next].id == (u8)MI_HEAD) next += dir;
        if (next < 0 || next >= (int)ROW_COUNT) break;
        at = next;
    }
    a->menu_sel = (u8)at;
    menu_show(a);
}

void menu_click(App* a, u32 knob) {
    if (knob != 0 && knob != 3) return;
    Part* part = a_part(a);
    u32 id = ROWS[a->menu_sel < (u8)ROW_COUNT ? a->menu_sel : 1].id;
    switch (id) {
    case MI_RECORD: change(a, id, part->record ? -1 : 1, 0); break;
    case MI_COUNT: change(a, id, a->count_in + 1u < (u32)COUNT_MODES ? 1 : -(COUNT_MODES - 1), 0); break;   // a click: the next of the three
    case MI_MIDI_OUT: change(a, id, part->midi_out ? -1 : 1, 0); break;
    case MI_LANES: change(a, id, a->pj.lanes ? -1 : 1, 0); break;
    case MI_TAIL: change(a, id, a->pj.tail ? -1 : 1, 0); break;
    case MI_ARM: a->en.arm_print = !a->en.arm_print; break;
    case MI_UNLOCK:                                       // by hand: the tape was moved to an empty stretch, or its track was lifted unseen
        if (!a_on_tape(a)) {
            a_say(a, "this part is not on the tape here");
            break;
        }
        a_unlock(a, 1u << (a->pj.part & (SK_PARTS - 1)), 0);
        a_say(a, "free to change: the tape stays as is");
        break;
    case MI_PARTS: change(a, id, a->pj.parts > 4 ? -1 : 1, 0); break;
    case MI_UNMUTE:
        part->mute = 0;
        part->solo = 0;
        a_changed(a);
        a_say(a, "every drum plays");
        break;
    case MI_STARTER: starter(a); break;
    case MI_SNAP: snap_notes(a); break;
    case MI_EU_HITS:
    case MI_EU_STEPS:
    case MI_EU_TURN: euclid(a); break;
    case MI_RANDOM:                                       // each click another throw of the dice
        a->rnd_seed = sk_hash(a->rnd_seed, a->ms, 77);
        random_fill(a);
        break;
    case MI_COPY:
        if (a->copy_from == a->pj.pattern) {
            a_say(a, "that is this pattern");
            break;
        }
        if (!a_free_pattern(a)) break;
        a_undo(a);
        ed_copy_pattern(&a->pj, &a->st, &a->bench, a->copy_from, a->pj.pattern);
        a_changed(a);
        a_snap(a);
        a_say(a, "copied");
        break;
    case MI_CLEAR:
        if (!a_free_pattern(a)) break;
        a_undo(a);
        for (u32 p = 0; p < (u32)SK_PARTS; ++p) st_replace(&a->st, sk_track(a->pj.pattern, p), a->bench.notes, 0);
        a_changed(a);
        a_say(a, "pattern cleared: lift brings it back");
        break;
    case MI_SONG_PLAY:
        en_command(&a->en, CMD_SONG);
        a->screen = SCR_HOME;
        break;
    case MI_SONG_EDIT:
        a->screen = SCR_SONG;
        if (a->song_row >= en_song_count(&a->en)) a->song_row = 0;
        break;
    case MI_SONG_AUTO:
        a->pj.song_len = 0;
        a->song_row = 0;
        a->song_top = 0;
        a_changed(a);
        a_say(a, "the song: the patterns in order");
        break;
    case MI_GUIDE: a->screen = SCR_GUIDE; break;
    case MI_FILES: files_open(a, FILES_PROJECTS); break;
    case MI_EXPORT: a_job(a, JOB_EXPORT, 0); break;
    case MI_IMPORT: files_open(a, FILES_MIDI); break;
    case MI_TRANSPORT: a_keys_open(a); break;
    case MI_CHECK: a->screen = SCR_CHECK; break;
    default: break;
    }
}

// ---------------------------------------------------------------- the song

static void song_show(App* a) {
    if (a->song_row < a->song_top) a->song_top = a->song_row;
    if (a->song_row >= a->song_top + (u32)SONG_SHOWN) a->song_top = (u8)(a->song_row - (u32)SONG_SHOWN + 1u);
}

// The row's section, the song written out first if it still was "the patterns in order".
static Section* song_at(App* a) {
    ed_song_write(&a->pj, &a->st);
    if (a->song_row >= a->pj.song_len) a->song_row = (u8)(a->pj.song_len - 1u);
    return &a->pj.song[a->song_row];
}

void song_turn(App* a, u32 knob, int steps) {
    if (knob == 0) {
        a->song_row = moved(a->song_row, steps, 0, (int)en_song_count(&a->en) - 1);
        song_show(a);
        return;
    }
    Section* s = song_at(a);
    if (knob == 1) s->pattern = moved(s->pattern, steps, 0, SK_PATTERNS - 1);
    else if (knob == 2) s->repeats = moved(s->repeats, steps, 1, SK_REPEATS_MOST);
    else s->transpose = (s8)sk_clamp((s32)s->transpose + steps, -24, 24);
    a_changed(a);
}

void song_click(App* a, u32 knob) {
    if (knob == 3) {
        en_command(&a->en, CMD_SONG);
        return;
    }
    if (knob != 0) return;
    Section* s = song_at(a);                              // the row again, under itself
    if (a->pj.song_len >= (u8)SK_SECTIONS) {
        a_say(a, "the song is full");
        return;
    }
    for (u32 i = a->pj.song_len; i > (u32)a->song_row + 1u; --i) a->pj.song[i] = a->pj.song[i - 1u];
    a->pj.song[a->song_row + 1u] = *s;
    ++a->pj.song_len;
    ++a->song_row;
    song_show(a);
    a_changed(a);
}

void song_key(App* a, u32 key, u32 shift) {
    (void)shift;
    if (key != (u32)K_LIFT) return;
    song_at(a);
    if (a->pj.song_len <= 1) {
        a_say(a, "the song keeps one section");
        return;
    }
    for (u32 i = a->song_row; i + 1u < a->pj.song_len; ++i) a->pj.song[i] = a->pj.song[i + 1u];
    --a->pj.song_len;
    if (a->song_row >= a->pj.song_len) a->song_row = (u8)(a->pj.song_len - 1u);
    song_show(a);
    a_changed(a);
}

void song_mute(App* a, u32 part) {
    if (part >= a->pj.parts) return;
    Section* s = song_at(a);
    s->mutes = (u8)(s->mutes ^ (1u << part));
    a_changed(a);
}

// ---------------------------------------------------------------- the files

static const char* files_tail(const App* a) {
    return a->files_kind == (u8)FILES_MIDI ? ".mid" : ".skz";
}

u32 files_rows(const App* a) {
    u32 n = a->files_kind == (u8)FILES_PROJECTS ? 1u : 0u;
    for (u32 i = 0; i < a->file_n; ++i) {
        if (sk_ends(files_name(a, i), files_tail(a))) ++n;
    }
    return n;
}

const char* files_row(const App* a, u32 row) {
    if (a->files_kind == (u8)FILES_PROJECTS) {
        if (row == 0) return 0;
        --row;
    }
    for (u32 i = 0; i < a->file_n; ++i) {
        const char* name = files_name(a, i);
        if (!sk_ends(name, files_tail(a))) continue;
        if (row == 0) return name;
        --row;
    }
    return 0;
}

void files_open(App* a, u32 kind) {
    a->files_kind = (u8)kind;
    a->files_sel = 0;
    a->files_top = 0;
    a->files_sure = 0;
    a->screen = SCR_FILES;
    a_job(a, JOB_LIST, 0);
}

void files_turn(App* a, u32 knob, int steps) {
    if (knob != 0) return;
    u32 rows = files_rows(a);
    a->files_sure = 0;
    a->files_sel = moved(a->files_sel, steps, 0, rows ? (int)rows - 1 : 0);
    if (a->files_sel < a->files_top) a->files_top = a->files_sel;
    if (a->files_sel >= a->files_top + (u32)FILES_SHOWN) a->files_top = (u8)(a->files_sel - (u32)FILES_SHOWN + 1u);
}

// A file's name without its ending.
static void bare(const char* file, char* out, u32 room) {
    u32 n = sk_len(file);
    if (n > 4u) n -= 4u;
    if (n + 1u > room) n = room - 1u;
    sk_copy(out, file, n);
    out[n] = 0;
}

void files_click(App* a, u32 knob) {
    const char* file = files_row(a, a->files_sel);
    char name[APP_NAME];
    a->files_sure = 0;
    if (a->files_kind == (u8)FILES_MIDI) {
        if (file && (knob == 0 || knob == 3) && a_free_pattern(a)) a_job(a, JOB_IMPORT, file);   // its tracks go into the pattern's parts
        return;
    }
    if (knob == 1) {
        a_job(a, JOB_COPY, 0);
    } else if (knob == 0 || knob == 3) {
        if (!file) {
            a_job(a, JOB_NEW, 0);
            return;
        }
        if (sk_len(file) >= (u32)APP_NAME + 4u) {
            a_say(a, "that name is too long: 23 letters");
            return;
        }
        bare(file, name, sizeof name);
        if (sk_same(name, a->name)) a->screen = SCR_HOME;
        else a_job(a, JOB_OPEN, name);
    }
}

void files_key(App* a, u32 key) {
    if (key != (u32)K_LIFT) return;
    const char* file = files_row(a, a->files_sel);
    char name[APP_NAME];
    if (!file) return;
    bare(file, name, sizeof name);
    if (a->files_kind == (u8)FILES_PROJECTS && sk_same(name, a->name)) {
        a_say(a, "that is the project that is open");
        return;
    }
    if (!a->files_sure) {
        a->files_sure = 1;
        a_say(a, "lift again to delete it");
        return;
    }
    a->files_sure = 0;
    a_job(a, JOB_DELETE, file);
}
