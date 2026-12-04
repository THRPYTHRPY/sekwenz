#include "app.h"

static const u8 SOUND_KEYS[8] = { 45, 46, 47, 16, 17, 18, 19, 20 };   // the sound keys 1 to 8, as the firmware counts its keys
enum { HOLD_MS = 300, CLICK_WAIT_MS = 120, PICK_MS = 350, GESTURE_MS = 1500, SAVE_MS = 1500, SAVE_MOST_MS = 20000, BADGE_MS = 20000, LEARN_MS = 2000,
       ASLEEP_MS = 400, AIM_MS = 6000, FREED_MS = 5000, KEPT_MS = 8000 };

void app_start(App* a, const AppMem* m) {
    sk_zero(a, sizeof *a);
    a->mem = *m;
    sk_project_fresh(&a->pj);
    st_start(&a->st, m->pool, m->pool_cap);
    un_start(&a->un, m->undo, m->undo_words);
    en_start(&a->en, &a->pj, &a->st, &a->un);
    a->bench.notes = m->bench;
    a->bench.room = m->bench_room;
    a->rec_key = a->play_key = a->stop_key = a->cand_rec = a->cand_play = 255;
    a->pick = -1;
    a->tape_note = TAPE_START;
    a->count_in = COUNT_EMPTY;
    a->eu_hits = 4;
    a->eu_steps = 16;
    a->rnd_density = 40;
    a->rnd_seed = 1;
}

// ---------------------------------------------------------------- shared small things

u32 a_inst(const App* a) {
    if (a->shown & SHOWN_UP) return a->where & 1u;        // the sequencer's screen says whose it is
    if (a->mode == (u32)MODE_SYNTH) return 0;
    if (a->mode == (u32)MODE_DRUM) return 1;
    return a->en.host & 1u;
}

u32 a_kind(App* a) {
    Part* part = a_part(a);
    if (part->kind == (u8)KIND_NONE) {
        u32 inst = a_inst(a);
        part->kind = (u8)(inst + 1u);
        part->sound = (u8)a->en.sound[inst];
        a->en.dirty = 1;
    }
    return part->kind;
}

int a_part_for(const App* a, u32 inst) {
    u32 parts = a->pj.parts > 4 ? (u32)SK_PARTS : 4u;
    for (u32 i = 0; i < parts; ++i) {
        if (a->pj.part_of[i].kind == inst + 1u) return (int)i;
    }
    for (u32 i = 0; i < parts; ++i) {
        if (a->pj.part_of[i].kind == (u8)KIND_NONE) return (int)i;
    }
    return -1;
}

void a_say(App* a, const char* text) {
    SkText t;
    tx_start(&t, a->msg, sizeof a->msg);
    tx_s(&t, text);
    a->msg_ms = a->ms;
}

void a_changed(App* a) {
    ++a->edits;
    a->en.dirty = 1;
}

void a_notes(App* a) {
    a->pj.printed = (u8)(a->pj.printed & ~(1u << (a->pj.part & (SK_PARTS - 1))));
    a_changed(a);
}

void a_gesture(App* a, u32 id) {
    if (id != a->gest_id || a->ms - a->gest_ms > (u32)GESTURE_MS || a->gest_serial != a->en.changed) un_push(&a->un, &a->pj, &a->st, a->pj.pattern);
    a->gest_id = id;
    a->gest_ms = a->ms;
    a->gest_serial = a->en.changed;
}

void a_undo(App* a) {
    un_push(&a->un, &a->pj, &a->st, a->pj.pattern);
    a->gest_id = 0;
}

void a_snap(App* a) {
    u32 g = a_grid(a), len = a_len(a);
    u32 at = sk_udiv(a->cur, g) * g;
    if (at >= len) at = len > g ? sk_udiv(len - 1u, g) * g : 0;
    a->cur = at;
}

void a_job(App* a, u32 job, const char* name) {
    SkText t;
    tx_start(&t, a->job_name, sizeof a->job_name);
    tx_s(&t, name ? name : "");
    a->job = (u8)job;
}

// ---------------------------------------------------------------- what is on the tape

u32 a_on_tape(App* a) {
    return (a_pattern(a)->printed >> (a->pj.part & (SK_PARTS - 1))) & 1u;
}

// A change was refused: said, and for a while the grey click opens the menu on the row that frees the part.
static void kept(App* a, const char* why) {
    a_say(a, why);
    a->kept = 1;
    a->kept_ms = a->ms;
}

u32 a_free(App* a) {
    if (!a_on_tape(a)) return 1;
    kept(a, "on tape: lift the tape, or menu > print");
    return 0;
}

u32 a_free_pattern(App* a) {
    u32 printed = a_pattern(a)->printed, part = 0;
    if (printed == 0) return 1;
    while (!((printed >> part) & 1u)) ++part;
    char text[APP_MSG];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_s(&t, "part ");
    tx_u(&t, part + 1u);
    tx_s(&t, " is on tape: the pattern stays");
    kept(a, text);
    return 0;
}

void a_unlock(App* a, u32 parts, u32 everywhere) {
    u32 first = everywhere ? 0 : a->pj.pattern, last = everywhere ? (u32)SK_PATTERNS - 1u : a->pj.pattern, any = 0;
    for (u32 p = first; p <= last; ++p) {
        Pattern* pat = &a->pj.pat[p];
        if (pat->printed & parts) any = 1;
        pat->printed = (u8)(pat->printed & ~parts);
    }
    if (!any) return;
    a->pj.printed = (u8)(a->pj.printed & ~parts);         // the tape no longer holds them: they are to print again
    u32 left = 0;
    for (u32 p = 0; p < (u32)SK_PATTERNS; ++p) left |= a->pj.pat[p].printed;
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {             // a part that no pattern has on the tape is on no track
        if (!((left >> i) & 1u)) a->pj.on_track[i] = TRACK_NONE;
    }
    a->kept = 0;
    a_changed(a);
}

// ---------------------------------------------------------------- recording

u32 a_can_record(App* a) {
    const Part* part = a_part(a);
    return part->record && (part->kind == (u8)KIND_NONE || part->kind == a_inst(a) + 1u) && !a_on_tape(a);
}

u32 a_recording(App* a) {
    const Engine* e = &a->en;
    return e->running && !e->done && !e->printing && !e->count_left && (e->rec || e->rec_always) && a_can_record(a);
}

// Whether a start asked to record would count a bar in before the loop: the count-in's setting says when. A count
// is for playing into the loop, so there is none where the keys would not be recorded: the part's recording off, a
// part of the other instrument, a part that is on the tape, the step sheet up (its keys go to the step).
u32 a_counts_in(App* a) {
    if (a->count_in == (u8)COUNT_OFF || a->sheet || !a_can_record(a)) return 0;
    return a->count_in == (u8)COUNT_ALWAYS || st_count(&a->st, a_track(a)) == 0;
}

u32 a_asked(const App* a) {
    return a->en.ask & (u32)(ASK_REC | ASK_COUNT);        // read without the mask: a frame late at worst
}

// Why the part shown takes no notes here, said; 0 when it does.
static u32 no_record(App* a) {
    const Part* part = a_part(a);
    if (!part->record) a_say(a, "this part's recording is off (menu)");
    else if (part->kind != (u8)KIND_NONE && part->kind != a_inst(a) + 1u)
        a_say(a, part->kind == (u8)KIND_DRUM ? "a drum part: it records on the drum" : "a synth part: it records on the synth");
    else if (a_free(a)) return 0;
    return 1;
}

// REC, which the input took. While the loop runs: recording on, or off again, and the loop goes on. While nothing
// runs the input has asked at once that the next start records (`asked`: pressed with PLAY, the tape is off before
// the frame comes), or taken that back; the home screen shows it. Here a part that takes no notes says why, and
// what was asked for it is taken back.
static void a_record(App* a, u32 asked) {
    if (asked & IE_UNASKED) return;
    if (no_record(a)) {
        if (asked) en_ask(&a->en, 0, ASK_REC | ASK_COUNT);
        return;
    }
    if (!asked && a->en.running) en_command(&a->en, CMD_REC);
}

// Shift + the orange click: the count-in asked for by hand, whatever its setting. The tape's next start counts a
// bar in, then the loop plays and what is played is recorded; clicked again, no longer. A loop of sekwenz's own
// (the tape stands) is stopped by it: the one way to stop it on a unit whose STOP key sekwenz has not been shown.
void a_count_start(App* a) {
    if (a->en.clock == (u32)EN_CLOCK_TAPE) {
        a_say(a, "the tape runs: STOP, then count in");
    } else if (a->en.running) {
        en_command(&a->en, CMD_STOP);
    } else if (a_asked(a) & ASK_COUNT) {
        en_ask(&a->en, 0, ASK_REC | ASK_COUNT);
    } else if (!no_record(a)) {
        en_ask(&a->en, ASK_REC | ASK_COUNT, 0);
    }
}

void a_keys_open(App* a) {
    a->learn = LEARN_PLAY;
    a->screen = SCR_KEYS;
}

// The cursor was moved: the picture follows it, and over an empty pattern the hints give way to it for a while.
static void aimed(App* a) {
    a->cur_ms = a->ms;
    a->aim_ms = a->ms;
    a->aim = 1;
}

// The blue knob: the cursor's step. It stops at the pattern's first step and at its last, the one its last pulse
// is in. Only a line written key after key (`round`) goes on from the last step to the first.
static void move_cursor(App* a, int steps, u32 round) {
    u32 g = a_grid(a), len = a_len(a), n = len ? sk_udiv(len - 1u, g) + 1u : 1u;
    s32 at = (s32)sk_udiv(a->cur, g) + sk_clamp(steps, -(s32)n, (s32)n);
    if (round) {
        if (at < 0) at += (s32)n;
        if (at >= (s32)n) at -= (s32)n;
    }
    a->cur = (u32)sk_clamp(at, 0, (s32)n - 1) * g;
    aimed(a);
}

// The ochre knob: the cursor's row, which is the note a blue click puts or takes (the one last played, until the
// knob is turned). A drum part's rows are its drums; a synth part's are the notes of its scale. Heard as it
// moves, while nothing plays.
static void move_row(App* a, int steps) {
    Part* part = a_part(a);
    s32 sel = part->sel;
    if (a_kind_shown(a) == (u32)KIND_DRUM) {
        s32 lane = (s32)en_lane(part->sel);
        sel += sk_clamp(lane + steps, 0, SK_LANES - 1) - lane;   // in the octave the drum's keys were last played in
        if (sel < 0) sel += SK_LANES;
        if (sel > 127) sel -= SK_LANES;
    } else {
        s32 dir = steps > 0 ? 1 : -1;
        for (s32 left = steps > 0 ? steps : -steps; left > 0; --left) {
            s32 p = sel + dir;
            for (u32 k = 0; k < 12u && p >= 0 && p <= 127; ++k, p += dir) {
                if (sk_scale_fit(part->scale, part->root, (u32)p) != (u32)p) continue;
                sel = p;
                break;
            }
        }
    }
    aimed(a);
    if (sel == (s32)part->sel) return;
    part->sel = (u8)sel;
    if (!part->sel_vel) part->sel_vel = 100;
    if (!a->en.running) en_audition(&a->en, (u32)sel, part->sel_vel, a_grid(a));
}

u32 sheet_field(u32 page, u32 knob) {
    static const u8 FIELDS[SHEET_PAGES][4] = {
        { SF_VEL, SF_LEN, SF_CHANCE, SF_REPEATS },
        { SF_NUDGE, SF_COND, SF_SLIDE, SHEET_CHORD },
        { SF_LOCK0, SF_LOCK1, SF_LOCK2, SF_LOCK3 },
    };
    return FIELDS[page < (u32)SHEET_PAGES ? page : 0][knob & 3u];
}

// What the step sheet sets, and what Lift takes with it up: on a drum part the cursor's drum at the step, on a synth
// part every note of the step (a chord is one thing). T4 picks the other of the two: every drum of the step, or the
// one note of the chord the cursor is on.
int sheet_lane(App* a) {
    Part* part = a_part(a);
    u32 drum = part->kind == (u8)KIND_DRUM, one = drum ? !a->sheet_flip : a->sheet_flip;
    if (!one) return (int)ED_ANY;
    return drum ? (int)en_lane(part->sel) : (int)part->sel + (int)ED_PITCH;
}

// ---------------------------------------------------------------- the input's call

// The keys the base's papers do not name: record, play and stop are among them, and so are the keys that play
// notes. A bit a key, for the first three words of `held`.
static const u32 OTHER_KEYS[3] = { 0xffe0e000u, 0x1c3f1f8fu, 0xfffffffeu };

static int other_key(u32 key) {
    return key < 96u ? (int)((OTHER_KEYS[key >> 5] >> (key & 31u)) & 1u) : 1;
}

u32 app_input(App* a, u32 what, u32 key, s32 turn, u32 mode, u32 shift, u32 mine, u32 thread) {
    if (what == (u32)IN_TURN) {
        if (!mine || key > 3u) return IN_PASS;
        u32 was = port_mask();
        a->turned[key] += turn;
        port_unmask(was);
        return IN_TAKEN;
    }
    if (key > 127u || (what != (u32)IN_DOWN && what != (u32)IN_DOWN_SHIFT && what != (u32)IN_UP)) return IN_PASS;
    u32 down = what != (u32)IN_UP, ms = port_ms();
    u32 answer = IN_SEEN, line = 0, asked = 0;
    if (mine) {
        if (key == (u32)K_HELP || (key >= (u32)K_T1 && key <= (u32)K_T4) || key == (u32)K_LIFT || key == (u32)K_DROP || (key >= (u32)K_CLICK && key < (u32)K_CLICK + 4u)) {
            answer = IN_TAKEN;
            line = 1;
        } else if (key >= (u32)K_PRESS && key < (u32)K_PRESS + 4u) {
            line = 1;
        }
    } else if (((key >= (u32)K_T1 && key <= (u32)K_T4) || key == (u32)K_LIFT) && mode == (u32)MODE_TAPE) {
        line = 1;                                         // the tape's track: the part follows it; lifted, what was printed to it is free again
    }
    if (mode == (u32)MODE_SYNTH || mode == (u32)MODE_DRUM || mode == (u32)MODE_SEQ) {
        for (u32 i = 0; i < 8u; ++i) {
            if (down && key == SOUND_KEYS[i]) a->en.sound[mode == (u32)MODE_SEQ ? (a->where & 1u) : mode] = i + 1u;
        }
    }
    u32 bit = 1u << (key & 31u), word = key >> 5;
    u32 was = port_mask();
    if (down) a->held[word] |= bit;
    else a->held[word] &= ~bit;
    if (key == (u32)K_LEFT || key == (u32)K_RIGHT) {      // shift and an arrow: a step; its up is ours then too
        u32 arrow = key == (u32)K_LEFT ? 1u : 2u;
        if (down && mine && shift) {
            a->took |= (u8)arrow;
            answer = IN_TAKEN;
            line = 1;
        } else if (!down && (a->took & arrow)) {
            a->took &= (u8)~arrow;
            answer = IN_TAKEN;
        }
    }
    if (other_key(key)) {
        // PLAY, STOP and REC, once the owner has shown which keys they are. While sekwenz's page is up and the
        // sequencer is on:
        //   PLAY stays the unit's. It starts the tape, and the tick, which sees the tape run, starts the loop with
        //   it. What that start is to be is asked here and now, for the tape is off before the frame comes: the
        //   song on the song's screen, the loop anywhere else; and recording, when REC is held with it.
        //   REC is sekwenz's. The unit never sees it, so the tape records nothing of what is played on this page.
        //   While nothing runs it asks that the next start records; pressed again, it takes that back. While the
        //   loop runs the frame switches the recording on and off.
        //   STOP is the unit's while the tape runs: it stops the tape, and the loop with it. A loop of sekwenz's
        //   own, or a start that was asked for, it ends without the unit seeing it: the tape stays where it is.
        // On any other screen all three are the tape's (REC and PLAY there print), and STOP there stops a loop of
        // sekwenz's own as well. The keys' setup takes whichever comes.
        u32 take = 0;
        if (!down) {
            take = (a->ours[word] & bit) != 0;            // the up of a key whose down was taken
            a->ours[word] &= ~bit;
        } else if (mine && a->screen == (u8)SCR_KEYS) {
            take = 1;
        } else if (mine && !(a->shown & SHOWN_OFF) && a_keys_known(a)) {
            u32 rolls = a->en.clock == (u32)EN_CLOCK_TAPE, rec = a->rec_key;
            if (key == a->play_key && !rolls) {
                a->en.ask = (a->en.ask & ~(u32)(ASK_LOOP | ASK_SONG)) | (a->screen == (u8)SCR_SONG ? (u32)ASK_SONG : (u32)ASK_LOOP);
                if ((a->held[rec >> 5] >> (rec & 31u)) & (a->ours[rec >> 5] >> (rec & 31u)) & 1u) a->en.ask |= ASK_REC;
            } else if (key == a->rec_key) {
                take = 1;
                if (!a->en.running) {
                    asked = a->en.ask & (u32)(ASK_REC | ASK_COUNT) ? IE_UNASKED : IE_ASKED;
                    if (asked == (u32)IE_ASKED) a->en.ask |= ASK_REC;
                    else a->en.ask &= ~(u32)(ASK_REC | ASK_COUNT);
                }
            } else if (key == a->stop_key) {
                take = !rolls && (a->en.running || (a->en.ask & (u32)(ASK_REC | ASK_COUNT)));
                line = 1;
            }
        } else if (!mine && key == a->stop_key) {
            line = 1;
        }
        if (take) {
            answer = IN_TAKEN;
            if (down) {
                a->ours[word] |= bit;
                line = 1;
            }
        }
        // Two such keys together while no key that plays a note is down: the one held first may be the record
        // key and the second the play key. The tape starting right then settles it (take_events).
        if (down && !take && a->rec_key == 255 && a->en.down_count == 0) {
            u32 h[4] = { a->held[0] & OTHER_KEYS[0], a->held[1] & OTHER_KEYS[1], a->held[2] & OTHER_KEYS[2], a->held[3] };
            h[word] &= ~bit;
            for (u32 w = 0; w < 4u; ++w) {
                if (!h[w]) continue;
                u32 b = 0;
                while (!((h[w] >> b) & 1u)) ++b;
                a->cand_rec = (u8)(w * 32u + b);
                a->cand_play = (u8)key;
                a->cand_ms = ms;
                break;
            }
        }
        if (!down && key == a->cand_rec) a->cand_rec = 255;
    }
    u32 rec = a->rec_key != 255 ? a->rec_key : a->cand_rec;
    a->en.rec_held = rec < 128u && ((a->held[rec >> 5] >> (rec & 31u)) & 1u) && !((a->ours[rec >> 5] >> (rec & 31u)) & 1u);   // held for the tape: a print
    a->en.t_held = (a->held[0] >> K_T1) & 15u;
    KeyLine* l = &a->line[a->lines++ & (APP_LINES - 1)];
    l->key = (u8)key;
    l->what = (u8)what;
    l->mode = (u8)mode;
    l->flags = (u8)((mine ? 1u : 0u) | (thread ? 2u : 0u) | (shift ? 4u : 0u));
    if (!mine) {
        ++a->keys_off;
        a->off_key = (u8)key;
    }
    if (line && a->q_tail - a->q_head < (u32)APP_QUEUE) {
        InEvent* ev = &a->q[a->q_tail++ & (APP_QUEUE - 1)];
        ev->what = (u8)what;
        ev->key = (u8)key;
        ev->shift = (u8)(shift ? 1 : 0);
        ev->flags = (u8)((mine ? (u32)IE_PAGE : 0u) | asked | ((mode & 15u) << 4));
        ev->ms = ms;
    }
    port_unmask(was);
    return answer;
}

void app_shown(App* a, u32 where, u32 how) {
    a->where = where;
    a->shown = how;
}

void app_tape(App* a, u32 how) {
    if (how == (u32)TAPE_LOADED || how == (u32)TAPE_START || how == (u32)TAPE_MADE) a->tape_note = how;
}

// ---------------------------------------------------------------- the home screen

static void set_part(App* a, u32 part) {
    if (part >= a->pj.parts || part == a->pj.part) return;
    a->pj.part = (u8)part;
    a->en.lane_step = 0;
    a->starter_on = 0;
    a->aim = 0;
    a_changed(a);
    a_snap(a);
}

static void sheet_close(App* a) {
    a->sheet = 0;
    a->sheet_latched = 0;
    a->sheet_used = 0;
}

static void sheet_open(App* a, u32 latched) {
    a->sheet = 1;
    a->sheet_latched = (u8)latched;
    a->sheet_used = 0;
    a->sheet_flip = 0;
    a->step_n = 0;
    a->sheet_sel = a_part(a)->sel;
}

// The sheet is up, or blue is down and brings it up now: for what is done with blue held before its wait is over.
static u32 sheet_now(App* a) {
    if (a->sheet) return 1;
    if (a->screen != (u8)SCR_HOME || !(a->press_on & 1u)) return 0;
    sheet_open(a, 0);
    a->press_long |= 1u;
    return 1;
}

// A step back or forth brings back a pattern's notes and feel. Not its grids: those are what the notes are written
// with, and only the grid's knob moves them.
static void undo(App* a, u32 forth) {
    int p = un_next(&a->un, forth);
    u8 grid[SK_PARTS];
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) grid[i] = a->pj.pat[p >= 0 && p < (int)SK_PATTERNS ? p : 0].track[i].feel.grid;
    if (p >= 0) p = forth ? un_forth(&a->un, &a->pj, &a->st) : un_back(&a->un, &a->pj, &a->st);
    if (p < 0 || p >= (int)SK_PATTERNS) {
        a_say(a, forth ? "nothing to redo" : "nothing to undo");
        return;
    }
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) a->pj.pat[p].track[i].feel.grid = grid[i];
    a->en.pass_open = 0;
    a->gest_id = 0;
    a->starter_on = 0;
    if ((u32)p != a->pj.pattern) en_goto(&a->en, (u32)p);
    a_changed(a);
    a_snap(a);
    a_say(a, forth ? "redo" : "undo");
}

static void toggle_here(App* a) {
    Part* part = a_part(a);
    if (!a_free(a)) return;
    u32 drum = a_kind(a) == (u32)KIND_DRUM, vel = part->sel_vel ? part->sel_vel : 100u, g = a_grid(a);
    a_gesture(a, G_TOGGLE);
    int r = ed_toggle(&a->st, a_track(a), a->cur, g, part->sel, vel, drum);
    if (r < 0) a_say(a, "no room for more notes");
    if (r == 1 && !a->en.running) en_audition(&a->en, part->sel, vel, g);
    a_notes(a);
}

// The ochre click on an empty pattern: the pattern before, or a starter groove; clicked again, the next groove.
static void quick_start(App* a) {
    u32 pattern = a->pj.pattern, part = a->pj.part & (SK_PARTS - 1), track = a_track(a);
    u32 again = a->starter_on && a->starter_track == track && a->starter_serial == a_serial(a);
    if (!a_free(a)) return;
    if (!again && st_pattern_notes(&a->st, pattern) == 0 && pattern > 0 && st_pattern_notes(&a->st, pattern - 1u) != 0) {
        if (!a_free_pattern(a)) return;
        a_undo(a);
        ed_copy_pattern(&a->pj, &a->st, &a->bench, pattern - 1u, pattern);
        a_changed(a);
        a_snap(a);
        a_say(a, "copied the pattern before");
        return;
    }
    Part* at = a_part(a);
    u32 drum = at->kind == (u8)KIND_DRUM || (at->kind == (u8)KIND_NONE && a_inst(a) == 1u);
    if (!drum || (!again && st_count(&a->st, track) != 0)) {
        a_say(a, drum ? "ochre fills an empty pattern" : "play the keys to fill it");
        return;
    }
    if (!again) a_undo(a);
    a_kind(a);
    u32 starter = a->starter_next < (u8)STARTERS ? a->starter_next : 0;
    ed_starter(&a->pj, &a->st, &a->bench, pattern, part, starter);
    a->starter_next = (u8)(starter + 1u < (u32)STARTERS ? starter + 1u : 0);
    a->settings_dirty = 1;
    a_notes(a);
    a_snap(a);
    a->starter_on = 1;
    a->starter_track = track;
    a->starter_serial = a_serial(a);
    a_say(a, STARTER_TABLE[starter].name);
}

void a_bars(App* a, int steps) {
    Pattern* pat = a_pattern(a);
    u32 bars = (u32)sk_clamp((s32)pat->bars + steps, 1, SK_BARS_MOST);
    if (bars == pat->bars || !a_free_pattern(a)) return;
    a_gesture(a, G_BARS);
    if (!ed_set_bars(&a->pj, &a->st, &a->bench, a->pj.pattern, bars)) a_say(a, "no room for more notes");
    a_changed(a);
    a_snap(a);
}

void a_swing(App* a, int steps) {
    Feel* f = a_feel(a);
    u32 swing = (u32)sk_clamp((s32)f->swing + steps, 50, 75);
    if (swing == f->swing || !a_free(a)) return;
    a_gesture(a, G_SWING);
    f->swing = (u8)swing;
    a_changed(a);
}

// Shift + blue on the home screen: the note under the cursor. With quantize on it moves by a grid cell; with
// quantize off (as played) it nudges in 1/64 notes (6 pulses). The cursor follows a cell move.
static void home_nudge(App* a, int steps) {
    Part* part = a_part(a);
    u32 g = a_grid(a), track = a_track(a), cells = a_feel(a)->tight != 0;
    int lane = a_kind_shown(a) == (u32)KIND_DRUM ? (int)en_lane(part->sel) : (int)part->sel + (int)ED_PITCH;
    if (ed_step_first(&a->st, track, a->cur, g, lane) < 0) {
        a_say(a, "nothing here to nudge");
        return;
    }
    if (!a_free(a)) return;
    a_gesture(a, G_NUDGE);
    int by = cells ? steps : steps * 6;                   // 96 pulses a quarter: 6 is a 64th
    int r = ed_note_nudge(&a->st, track, a->cur, g, lane, by, cells, a_len(a));
    if (r < 0) {
        a_say(a, "no room on that step");
        return;
    }
    if (r == 0) return;
    if (cells) {
        s32 at = (s32)a->cur + (s32)by * (s32)g;
        a->cur = (u32)sk_clamp(at, 0, (s32)a_len(a) - 1);
        a_snap(a);
        aimed(a);
    }
    a_notes(a);
}

// The grid: the cursor's step, what a new note is as long as, and what the keys played are pulled to. The notes
// that are there stay where they are, so there is nothing of it for Lift to bring back.
void a_grid_move(App* a, int steps) {
    Feel* f = a_feel(a);
    u32 grid = sk_grid_move(f->grid, steps);
    if (grid == f->grid) return;
    f->grid = (u8)grid;
    a_changed(a);
    a_snap(a);
}

static void say_notes(App* a, const char* what, u32 n) {
    char text[APP_MSG];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_s(&t, what);
    tx_u(&t, n);
    tx_s(&t, n == 1u ? " note" : " notes");
    a_say(a, text);
}

// Lift with the step sheet up: the notes it sets come out of the step, and are kept for Drop.
static void step_lift(App* a) {
    u32 track = a_track(a), g = a_grid(a);
    int lane = sheet_lane(a);
    if (ed_step_first(&a->st, track, a->cur, g, lane) < 0) {
        a_say(a, "nothing here to lift");
        return;
    }
    if (!a_free(a)) return;
    a_undo(a);
    a->clip_n = (u8)ed_step_lift(&a->st, track, a->cur, g, lane, a->clip, APP_CLIP);
    a->clip_all = (u8)(lane == (int)ED_ANY);
    a->clip_drum = (u8)(a_part(a)->kind == (u8)KIND_DRUM);
    a->clip_from = a->cur;
    a_notes(a);
    say_notes(a, "lifted ", a->clip_n);
}

// Drop with the step sheet up: what was lifted, on this step, in place of what it would stand on.
static void step_drop(App* a) {
    if (a->clip_n == 0) {
        a_say(a, "lift a step first");
        return;
    }
    if (a->clip_drum != (a_kind_shown(a) == (u32)KIND_DRUM)) {
        a_say(a, a->clip_drum ? "that was lifted from a drum part" : "that was lifted from a synth part");
        return;
    }
    if (!a_free(a)) return;
    a_undo(a);
    a_kind(a);
    int r = ed_step_drop(&a->st, a_track(a), a->cur, a_grid(a), a->clip, a->clip_n, a->clip_from, a->clip_all, a->clip_drum, a_len(a));
    a_notes(a);
    if (r < 0) a_say(a, "no room for more notes");
    else say_notes(a, "dropped ", (u32)r);
}

static void sheet_turn(App* a, u32 knob, int steps, u32 shift) {
    Part* part = a_part(a);
    u32 field = sheet_field(a->sheet_page, knob), track = a_track(a), g = a_grid(a);
    int lane = sheet_lane(a);
    if (!a_free(a)) return;
    a_gesture(a, G_SHEET + a->sheet_page * 4u + knob);
    if (ed_step_first(&a->st, track, a->cur, g, lane) < 0) {   // nothing on the step yet: the note last played goes there first
        a_kind(a);
        lane = sheet_lane(a);
        if (ed_put(&a->st, track, a->cur, g, part->sel, part->sel_vel ? part->sel_vel : 100u) < 0) return;
    }
    if (field == (u32)SHEET_CHORD) {
        if (part->kind != (u8)KIND_SYNTH) return;
        int chord = ed_step_chord_get(&a->st, track, a->cur, g);
        chord = sk_clamp((chord < 0 ? 0 : chord) + steps, 0, CHORDS - 1);
        ed_step_chord(&a->st, part, track, a->cur, g, (u32)chord);
    } else if (field >= (u32)SF_LOCK0) {
        int now = ed_step_get(&a->st, track, a->cur, g, lane, field);
        if (now >= 0 && now + steps * (shift ? 1 : 4) < 0) ed_step_unlock(&a->st, track, a->cur, g, lane, field - (u32)SF_LOCK0);
        else if (now >= 0 || steps > 0) ed_step_add(&a->st, track, a->cur, g, lane, field, now < 0 ? 0 : steps * (shift ? 1 : 4), 0xffff);
    } else {
        int by = steps;
        if (field == (u32)SF_VEL) by = steps * (shift ? 1 : 4);
        if (field == (u32)SF_CHANCE) by = steps * (shift ? 1 : 5);
        if (field == (u32)SF_LEN) by = steps * (shift ? 1 : (int)(g >> 2));
        ed_step_add(&a->st, track, a->cur, g, lane, field, by, a_len(a));
    }
    a_notes(a);
}

static void home_turn(App* a, u32 knob, int steps, u32 shift) {
    if (a->sheet) {
        a->sheet_used = 1;
        sheet_turn(a, knob, steps, shift);
        return;
    }
    if (knob == 0) {                                      // blue: the cursor; with shift, nudge the note under it
        if (shift) home_nudge(a, steps);
        else move_cursor(a, steps, 0);
    } else if (knob == 1) {
        if (shift) a_swing(a, steps);
        else move_row(a, steps);
    } else if (knob == 2) {
        if (shift) a_bars(a, steps);
        else a_grid_move(a, steps);
    } else {
        int from = a->pick >= 0 ? a->pick : a->en.next >= 0 ? a->en.next : (int)a->pj.pattern;
        a->pick = sk_clamp(from + steps, 0, SK_PATTERNS - 1);
        a->pick_ms = a->ms;
    }
}

static void home_click(App* a, u32 knob, u32 shift) {
    if (a->sheet) {                                       // an open step sheet: blue or grey closes it
        if (knob == 0 || knob == 2) sheet_close(a);
        return;
    }
    if (knob == 0) {
        if (shift) sheet_open(a, 1);
        else toggle_here(a);
    } else if (knob == 1) {
        quick_start(a);
    } else if (knob == 2) {
        menu_open(a);
    } else if (shift) {
        a_count_start(a);
    } else {                                              // orange: the count-in's row of the menu, and how to ask for a count by hand
        menu_open_at(a, MI_COUNT);
        a_say(a, "shift + click orange: count in at PLAY");
    }
}

static void home_key(App* a, u32 key, u32 shift) {
    if ((key == (u32)K_LIFT || key == (u32)K_DROP) && sheet_now(a)) {   // blue held, or its sheet up: the step is lifted and dropped
        a->sheet_used = 1;
        if (key == (u32)K_LIFT) step_lift(a);
        else step_drop(a);
        return;
    }
    if (key == (u32)K_LIFT) {
        Part* part = a_part(a);
        if ((a->en.down_count || shift) && !a_free(a)) return;
        if (a->en.down_count) {                           // a key held: that drum's hits, or that note, out of the pattern
            u32 note = a->en.down_note & 127u;
            a_gesture(a, G_CLEAR);
            u32 gone = ed_clear_lane(&a->st, &a->bench, a_track(a), part->kind == (u8)KIND_DRUM ? (int)en_lane(note) : (int)note + (int)ED_PITCH);
            a_notes(a);
            a_say(a, gone ? "removed" : "nothing to remove");
        } else if (shift) {
            a_undo(a);
            ed_clear_lane(&a->st, &a->bench, a_track(a), ED_ANY);
            a_notes(a);
            a_say(a, "part cleared: lift brings it back");
        } else {
            undo(a, 0);
        }
    } else if (key == (u32)K_DROP) {
        undo(a, 1);
    } else if (key == (u32)K_LEFT) {
        move_cursor(a, -1, 0);
    } else if (key == (u32)K_RIGHT) {
        move_cursor(a, 1, 0);
    }
}

// ---------------------------------------------------------------- keys, clicks and turns, from the frame

static void back_home(App* a) {
    a->screen = SCR_HOME;
    a->files_sure = 0;
}

static void click(App* a, u32 knob, u32 shift) {
    switch (a->screen) {
    case SCR_HOME: home_click(a, knob, shift); break;
    case SCR_MENU:
        if (knob == 2) back_home(a);
        else menu_click(a, knob);
        break;
    case SCR_SONG:
        if (knob == 2) a->screen = SCR_MENU;
        else song_click(a, knob);
        break;
    case SCR_FILES:
        if (knob == 2) a->screen = SCR_MENU;
        else files_click(a, knob);
        break;
    case SCR_CHECK:
        if (knob == 2) {
            a->screen = SCR_MENU;
        } else if (knob == 0 && a->rec_key == 255 && a->play_key == 255 && a->stop_key == 255) {
            a_keys_open(a);                               // none is known: the keys' setup
        } else if (knob == 0) {                           // forget the keys: they are the tape's again, and the setup stays away
            u32 was = port_mask();
            a->rec_key = a->play_key = a->stop_key = a->cand_rec = a->cand_play = 255;
            port_unmask(was);
            a->keys_later = 1;
            a->settings_dirty = 1;
        } else if (knob == 3) {
            a->badge_test = (u8)!a->badge_test;
        }
        break;
    case SCR_KEYS:
        if (knob == 2) {                                  // later: the keys stay as they were
            if (!a_keys_known(a) && !a->keys_later) {
                a->keys_later = 1;
                a->settings_dirty = 1;
            }
            back_home(a);
        } else if (knob == 3) {
            a->learn = LEARN_PLAY;                        // from the first question again
        }
        break;
    default:
        if (knob != 3) a->screen = SCR_MENU;
        break;
    }
}

// A key the base's papers do not name, pressed on sekwenz's page. The keys' setup: the answer to its question; a
// key cannot be two of the three. Otherwise it is STOP or REC (app_input lets no other through; PLAY is the unit's).
static void transport_key(App* a, u32 key, u32 asked) {
    if (a->screen == (u8)SCR_KEYS) {
        for (u32 i = 0; i < a->learn && i < (u32)LEARN_KEYS; ++i) {
            if (a->learn_key[i] != key) continue;
            a_say(a, "that key is taken: press another");
            return;
        }
        if (a->learn >= (u8)LEARN_KEYS) return;
        a->learn_key[a->learn++] = (u8)key;
        if (a->learn < (u8)LEARN_KEYS) return;
        u32 was = port_mask();
        a->play_key = a->learn_key[LEARN_PLAY];
        a->stop_key = a->learn_key[LEARN_STOP];
        a->rec_key = a->learn_key[LEARN_REC];
        a->cand_rec = a->cand_play = 255;
        port_unmask(was);
        a->keys_later = 0;
        a->settings_dirty = 1;
        back_home(a);
        a_say(a, "PLAY, STOP and REC are set");
        return;
    }
    if (key == a->stop_key) {                             // a loop of sekwenz's own ends, and what was asked of the next start is taken back
        en_command(&a->en, CMD_STOP);
        en_ask(&a->en, 0, ASK_REC | ASK_COUNT);
    } else if (key == a->rec_key) {
        a_record(a, asked);
    }
}

static u32 track_known(u32 track) {
    return track >= 1u && track <= 4u;
}

// Lift on the tape screen: the unit takes what the tape's track holds there, so the parts printed to that track
// are free again, in every pattern; with shift, every part. The part shown need not be one of them: on sekwenz's
// page the T keys pick a part and leave the tape's track where it was. So it goes by the track: the one a T key
// was last seen to pick on the tape's screen, or, as long as none was, the one the tape has stood on since sekwenz
// started. Where the part's track or the tape's is not known the part stays kept, and the badge says what frees
// it. Which stretch of the tape was lifted is not a pack's to see.
static void tape_lifted(App* a, u32 all) {
    u32 had = 0, freed = 0, kept = 0, now = a->en.tape_track, shown = a->pj.part & (SK_PARTS - 1), count = 0;
    for (u32 p = 0; p < (u32)SK_PATTERNS; ++p) had |= a->pj.pat[p].printed;
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
        u32 on = a->pj.on_track[i];
        if (!((had >> i) & 1u)) continue;
        if (all || (on == now && now != (u32)TRACK_LOST)) {
            freed |= 1u << i;
            ++count;
        } else if (!track_known(on) || !track_known(now)) {
            kept |= 1u << i;
        }
    }
    u32 told = freed ? freed : kept, part = shown;
    if (!told) return;                                    // another track's Lift: nothing of sekwenz's was on it
    if (!((told >> part) & 1u)) {
        part = 0;
        while (!((told >> part) & 1u)) ++part;
    }
    a->badge_part = (u8)part;
    a->badge_ms = a->ms;
    if (freed) {
        a->badge = BADGE_FREED;
        a->badge_more = (u8)(all ? 1u : count > 1u ? 2u : 0u);
        a_unlock(a, freed, 1);
    } else {                                              // kept: its track's T key and Lift again frees it where the track is known, else the menu
        a->badge = BADGE_KEPT;
        a->badge_more = (u8)(track_known(a->pj.on_track[part]) ? a->pj.on_track[part] : 0u);
    }
}

// A knob pressed down and let go (keys 61 to 64). The firmware makes a click of its own when the knob was not
// turned; where it does not (the press was ours alone), the click is made here a moment after the knob came up.
static void press(App* a, u32 knob, u32 down, u32 ms) {
    u8 bit = (u8)(1u << knob);
    if (down) {
        a->press_on |= bit;
        a->press_long &= (u8)~bit;
        a->press_turned &= (u8)~bit;
        a->press_clicked &= (u8)~bit;
        a->press_ms[knob] = ms;
        return;
    }
    if (!(a->press_on & bit)) return;
    a->press_on &= (u8)~bit;
    if (knob == 0 && a->sheet && !a->sheet_latched) {
        if (a->sheet_used) sheet_close(a);                // held and turned: it was for that one change
        else a->sheet_latched = 1;                        // held and let go: it stays until blue is clicked
        return;
    }
    if (!(a->press_long & bit) && !(a->press_turned & bit) && !(a->press_clicked & bit) && !a->real_clicks) {
        a->synth_on |= bit;
        a->synth_ms[knob] = ms;
    }
}

static void real_click(App* a, u32 knob, u32 shift) {
    u8 bit = (u8)(1u << knob);
    a->real_clicks = 1;
    a->synth_on = 0;
    if (a->press_on & bit) a->press_clicked |= bit;
    if (a->press_long & bit) {                            // the click of a knob held long: the hold was the gesture
        a->press_long &= (u8)~bit;
        return;
    }
    click(a, knob, shift);
}

// T4 with the step sheet up: what it sets. A drum part: the cursor's drum, or every drum of the step. A synth part:
// every note of the step, then its notes one by one from the lowest (the cursor goes to each, and it is heard).
static void sheet_target(App* a) {
    Part* part = a_part(a);
    if (part->kind != (u8)KIND_SYNTH) {
        a->sheet_flip = (u8)!a->sheet_flip;
        return;
    }
    u8 have[SK_CHORD_MOST];
    u32 n = ed_step_pitches(&a->st, a_track(a), a->cur, a_grid(a), have), next = 0;
    if (a->sheet_flip) {
        while (next < n && have[next] <= part->sel) ++next;
        if (next >= n) {                                  // past the highest: every note again
            a->sheet_flip = 0;
            return;
        }
    }
    a->sheet_flip = 1;
    if (n == 0) return;
    part->sel = have[next];
    a->sheet_sel = have[next];
    if (!a->en.running) en_audition(&a->en, part->sel, part->sel_vel ? part->sel_vel : 100u, a_grid(a));
}

static void t_key(App* a, u32 n, u32 down, u32 shift) {
    if (down) return;
    if (a->t_used) {                                      // it was held for a mute
        if (!((a->held[0] >> K_T1) & 15u)) a->t_used = 0;
        return;
    }
    if (a->screen == (u8)SCR_HOME && a->sheet) {
        if (n < a_sheet_pages()) a->sheet_page = (u8)n;
        else if (n == 3u) sheet_target(a);
    } else if (a->screen == (u8)SCR_HOME) {
        set_part(a, n + (shift && a->pj.parts > 4 ? 4u : 0u));
    } else if (a->screen == (u8)SCR_SONG) {
        song_mute(a, n + (shift ? 4u : 0u));
    }
}

static void on_key(App* a, const InEvent* ev) {
    u32 key = ev->key, down = ev->what != (u8)IN_UP, shift = ev->shift;
    if (!(ev->flags & IE_PAGE)) {                         // not on our page: the tape's track keys and its Lift, on the tape screen
        if (down && key >= (u32)K_T1 && key <= (u32)K_T4) {
            // The tape's track is the key's. With shift, or while a print records, whether the unit follows the key
            // is not known: then neither is the track, until the next T key.
            u32 sure = !shift && !a->en.printing;
            a->en.tape_track = sure ? key - (u32)K_T1 + 1u : (u32)TRACK_LOST;
            if (sure) set_part(a, key - (u32)K_T1);
        }
        if (down && key == (u32)K_LIFT && !a->en.printing) tape_lifted(a, shift);
        if (down && key == a->stop_key) en_command(&a->en, CMD_STOP);   // the unit's STOP ends a loop of sekwenz's own as well
        return;
    }
    if (key == (u32)K_HELP) {
        a->help = (u8)down;
        return;
    }
    if (key >= (u32)K_PRESS && key < (u32)K_PRESS + 4u) {
        press(a, key - (u32)K_PRESS, down, ev->ms);
        return;
    }
    if (key >= (u32)K_CLICK && key < (u32)K_CLICK + 4u) {
        if (down) real_click(a, key - (u32)K_CLICK, shift);
        return;
    }
    if (key >= (u32)K_T1 && key <= (u32)K_T4) {
        t_key(a, key - (u32)K_T1, down, shift);
        return;
    }
    if (!down) return;
    if (other_key(key)) {
        transport_key(a, key, ev->flags & (u32)(IE_ASKED | IE_UNASKED));
        return;
    }
    switch (a->screen) {
    case SCR_HOME: home_key(a, key, shift); break;
    case SCR_SONG: song_key(a, key, shift); break;
    case SCR_FILES: files_key(a, key); break;
    default: break;
    }
}

static void on_turn(App* a, u32 knob, int steps) {
    u32 shift = (a->held[1] >> (K_SHIFT - 32)) & 1u;
    a->press_turned |= (u8)(a->press_on & (1u << knob));
    if (a->screen == (u8)SCR_HOME && !a->sheet && (a->press_on & 1u)) {   // blue held and a knob turned: the step sheet, for as long as it is held
        sheet_open(a, 0);
        a->press_long |= 1u;
    }
    switch (a->screen) {
    case SCR_HOME: home_turn(a, knob, steps, shift); break;
    case SCR_MENU: menu_turn(a, knob, steps, shift); break;
    case SCR_SONG: song_turn(a, knob, steps); break;
    case SCR_FILES: files_turn(a, knob, steps); break;
    default: break;
    }
}

static void take_input(App* a) {
    for (;;) {
        InEvent ev;
        u32 got = 0;
        u32 was = port_mask();
        if (a->q_head != a->q_tail) {
            ev = a->q[a->q_head++ & (APP_QUEUE - 1)];
            got = 1;
        }
        port_unmask(was);
        if (!got) break;
        on_key(a, &ev);
    }
    for (u32 knob = 0; knob < 4u; ++knob) {
        u32 was = port_mask();
        s32 t = a->turned[knob];
        u32 size = (u32)(t < 0 ? -t : t) >> 10;           // 1024 a step of the knob
        s32 steps = t < 0 ? -(s32)size : (s32)size;
        a->turned[knob] = t - steps * 1024;
        port_unmask(was);
        if (steps) on_turn(a, knob, steps);
    }
}

static void take_events(App* a) {
    Event ev;
    while (en_take(&a->en, &ev)) {
        switch (ev.what) {
        case EV_WRITE: {                                  // shift + a key: its note at the cursor's step, put or taken away
            if (!a_free(a)) break;
            u32 drum = a_kind(a) == (u32)KIND_DRUM, g = a_grid(a);
            a_gesture(a, G_WRITE);
            int r = ed_toggle(&a->st, a_track(a), a->cur, g, ev.a, ev.b, drum);
            if (r < 0) a_say(a, "no room for more notes");
            if (r > 0) a->wrote = 1;
            aimed(a);
            a_notes(a);
            break;
        }
        case EV_STEP: {                                   // a key with the step sheet up: the step takes its note
            if (a->screen != (u8)SCR_HOME || !a->sheet || !a_free(a)) break;   // the sheet went while the key was on its way
            u32 drum = a_kind(a) == (u32)KIND_DRUM, track = a_track(a), g = a_grid(a);
            int r = 1;
            a_gesture(a, G_STEP);
            if (!drum && a->sheet_flip) {                 // the one note the sheet is on moves to the key
                r = ed_step_move(&a->st, track, a->cur, g, a->sheet_sel, ev.a, ev.b);
            } else if (!drum) {                           // the step becomes what is played: the first key in place of its notes, the next beside it
                r = ed_step_pitch(&a->st, track, a->cur, g, ev.a, ev.b, a->step_n != 0);
            } else if (ed_step_first(&a->st, track, a->cur, g, (int)en_lane(ev.a)) < 0 || a_part(a)->keys == (u8)KEYS_LEVELS) {
                r = ed_put(&a->st, track, a->cur, g, ev.a, ev.b);   // that drum on the step; one that is there is only picked
            }
            if (r < 0) a_say(a, "no room for more notes");
            if (a->step_n < 255) ++a->step_n;
            a->sheet_sel = ev.a;
            a->sheet_used = 1;
            a_notes(a);
            break;
        }
        case EV_WRITE_END:
            if (a->wrote && a_part(a)->kind == (u8)KIND_SYNTH) move_cursor(a, 1, 1);   // a line of notes is written key after key
            a->wrote = 0;
            a->step_n = 0;
            break;
        case EV_MUTE: {
            Part* part = a_part(a);
            u32 bit = 1u << (ev.a < (u8)SK_LANES ? ev.a : 0);
            if (ev.b) part->solo ^= bit;
            else part->mute ^= bit;
            a->t_used = 1;
            a_changed(a);
            break;
        }
        case EV_PATTERN: a_snap(a); break;
        case EV_STARTED:
            if (ev.a) {
                a->badge = BADGE_PRINTING;
                a->badge_part = a->pj.part;
                u32 was = port_mask();
                // the tape started with it held, right after the second key: it is the record key
                if (a->rec_key == 255 && a->cand_rec != 255 && a->ms - a->cand_ms < (u32)LEARN_MS) {
                    a->rec_key = a->cand_rec;
                    a->play_key = a->cand_play;
                    a->settings_dirty = 1;
                }
                port_unmask(was);
            }
            break;
        case EV_STOPPED:
            if (a->badge == (u8)BADGE_PRINTING) a->badge = BADGE_NONE;
            break;
        case EV_PRINTED:
            a->badge = BADGE_DONE;
            a->badge_part = ev.a;
            a->badge_more = ev.b;
            a->badge_ms = a->ms;
            a_changed(a);
            break;
        case EV_FULL: a_say(a, "no room for more notes"); break;
        default: break;
        }
    }
}

static void timers(App* a) {
    for (u32 knob = 0; knob < 4u; ++knob) {
        u8 bit = (u8)(1u << knob);
        if ((a->press_on & bit) && !(a->press_long & bit) && a->ms - a->press_ms[knob] > (u32)HOLD_MS) {
            a->press_long |= bit;
            if (knob == 0 && a->screen == (u8)SCR_HOME && !a->sheet) sheet_open(a, 0);
        }
        if ((a->synth_on & bit) && a->ms - a->synth_ms[knob] > (u32)CLICK_WAIT_MS) {
            a->synth_on &= (u8)~bit;
            click(a, knob, (a->held[1] >> (K_SHIFT - 32)) & 1u);
        }
    }
    if (a->pick >= 0 && a->ms - a->pick_ms > (u32)PICK_MS) {   // the knob came to rest: that pattern
        en_goto(&a->en, (u32)a->pick);
        a->pick = -1;
        a->starter_on = 0;
        a->aim = 0;
        a_changed(a);
        a_snap(a);
    }
    if (a->en.ticks != a->tick_last) {
        a->tick_last = a->en.ticks;
        a->tick_ms = a->ms;
        if (!a->mine) ++a->ticks_off;
    }
    if (a->badge == (u8)BADGE_DONE && a->ms - a->badge_ms > (u32)BADGE_MS) a->badge = BADGE_NONE;
    if ((a->badge == (u8)BADGE_FREED || a->badge == (u8)BADGE_KEPT) && a->ms - a->badge_ms > (u32)FREED_MS) a->badge = BADGE_NONE;
    if (a->kept && a->ms - a->kept_ms > (u32)KEPT_MS) a->kept = 0;
    if (a->aim && a->ms - a->aim_ms > (u32)AIM_MS) a->aim = 0;
    // the bar shown: the one played, or the cursor's for a while after it moved
    u32 bar = sk_bar_pulses(a_pattern(a)->sig), bars = a_pattern(a)->bars ? a_pattern(a)->bars : 1u;
    u32 follow = a->en.running && !a->en.done && a->en.pattern == a->pj.pattern && !a->sheet && a->ms - a->cur_ms > 3000u;
    a->view_bar = sk_udiv(follow ? a->en.grp[0].pos : a->cur, bar);
    if (a->view_bar >= bars) a->view_bar = bars - 1u;
}

// ---------------------------------------------------------------- the files

static void file_of(const char* name, const char* tail, char* out, u32 room) {
    SkText t;
    tx_start(&t, out, room);
    tx_s(&t, name);
    tx_s(&t, tail);
}

static int list_files(App* a) {
    int n = port_list(PORT_SHOWN, a->names, sizeof a->names);
    a->file_n = n > 0 ? (u32)n : 0;
    return n;
}

const char* files_name(const App* a, u32 index) {
    const char* at = a->names;
    for (u32 i = 0; i < a->file_n; ++i) {
        if (i == index) return at;
        at += sk_len(at) + 1u;
    }
    return 0;
}

static int name_taken(const App* a, const char* file) {
    for (u32 i = 0; i < a->file_n; ++i) {
        if (sk_same(files_name(a, i), file)) return 1;
    }
    return 0;
}

// The next "song-N": a number never handed out before (a project with no notes yet has no file) and no file has.
// The list of files must be fresh.
static void new_name(App* a, char* out) {
    char file[40];
    for (u32 n = a->name_n + 1u; n < 60000u; ++n) {
        SkText t;
        tx_start(&t, out, APP_NAME);
        tx_s(&t, "song-");
        tx_u(&t, n);
        file_of(out, ".skz", file, sizeof file);
        if (name_taken(a, file)) continue;
        a->name_n = n;
        a->settings_dirty = 1;
        return;
    }
}

static void set_name(App* a, const char* name) {
    SkText t;
    tx_start(&t, a->name, sizeof a->name);
    tx_s(&t, name);
    if (!sk_same(a->last, a->name)) {
        tx_start(&t, a->last, sizeof a->last);
        tx_s(&t, name);
        a->settings_dirty = 1;
    }
    a->link_set = 1;
}

// The file's name out of the tape's value, {"file":"song-1","v":1}, however the base spaces it.
static int value_name(const char* text, char* out) {
    static const char KEY[] = "\"file\"";
    for (u32 i = 0; text[i]; ++i) {
        u32 k = 0;
        while (KEY[k] && text[i + k] == KEY[k]) ++k;
        if (KEY[k]) continue;
        u32 at = i + k;
        while (text[at] == ' ' || text[at] == ':') ++at;
        if (text[at] != '"') return 0;
        ++at;
        u32 n = 0;
        while (text[at] && text[at] != '"' && n + 1u < (u32)APP_NAME) {
            char c = text[at++];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ')) return 0;
            out[n++] = c;
        }
        out[n] = 0;
        return n != 0 && text[at] == '"';
    }
    return 0;
}

static void after_load(App* a) {
    un_forget(&a->un);
    en_forget(&a->en);
    a->cur = 0;
    a->pick = -1;
    a->gest_id = 0;
    a->starter_on = 0;
    a->sheet = 0;
    a->song_row = 0;
    if (a->pj.part >= a->pj.parts) a->pj.part = 0;
    a->saved = a->seen = a_serial(a);
}

static int save(App* a) {
    if (!a->name[0]) return 0;
    if (!en_lock(&a->en)) return PORT_NOT_NOW;
    u32 serial = a_serial(a);
    u32 bytes = cd_save(&a->pj, &a->st, a->mem.file, a->mem.file_room);
    en_unlock(&a->en);
    char file[40];
    file_of(a->name, ".skz", file, sizeof file);
    int r = bytes ? port_write(PORT_SHOWN, file, a->mem.file, bytes) : -2;
    if (r == PORT_NOT_NOW) return r;
    if (r < 0) a_say(a, bytes ? "could not save" : "the project is too large to save");
    else ++a->saves;
    a->saved = serial;                                    // a file that cannot be written is not tried at every frame
    return r;
}

// A project's file into the notes. Answers what the read answered.
static int load(App* a, const char* name) {
    char file[40];
    file_of(name, ".skz", file, sizeof file);
    int r = port_read(PORT_SHOWN, file, a->mem.file, a->mem.file_room);
    if (r == PORT_NOT_NOW) return r;
    if (!en_lock(&a->en)) return PORT_NOT_NOW;
    if (r <= 0 || !cd_load(&a->pj, &a->st, &a->bench, a->mem.file, (u32)r)) {
        sk_project_fresh(&a->pj);
        st_start(&a->st, a->mem.pool, a->mem.pool_cap);
        if (r > 0) a_say(a, "that file is no sekwenz project");
    }
    after_load(a);
    en_unlock(&a->en);
    return r;
}

// A new project. It gets its file with its first change.
static int fresh(App* a) {
    if (!en_lock(&a->en)) return PORT_NOT_NOW;
    sk_project_fresh(&a->pj);
    st_start(&a->st, a->mem.pool, a->mem.pool_cap);
    after_load(a);
    en_unlock(&a->en);
    return 0;
}

static u32 unsaved(const App* a) {
    return a->name[0] && a->saved != a_serial(a);
}

// The tape's file was loaded, made or copied: its project comes with it.
static void tape_changed(App* a) {
    u32 note = a->tape_note;
    if (unsaved(a) && save(a) == PORT_NOT_NOW) return;
    if (list_files(a) == PORT_NOT_NOW) return;
    char text[160], name[APP_NAME];
    int r = port_tape_get(text, sizeof text);
    if (r == PORT_NOT_NOW && ++a->tape_tries < 600u) return;
    u32 have = r > 0 && value_name(text, name);
    a->keeps = r > 0 || r == PORT_NO_FILE;
    if (have) {
        if (load(a, name) == PORT_NOT_NOW) return;
        if (note == (u32)TAPE_MADE) {                     // a copy of a tape: a copy of its project, under a name of its own
            new_name(a, name);
            a->saved = a_serial(a) - 1u;
        }
        set_name(a, name);
    } else if (!a->keeps && a->name[0]) {
        // this base keeps nothing with the tape: the project stays
    } else if (!a->keeps && a->last[0]) {
        if (load(a, a->last) == PORT_NOT_NOW) return;
        set_name(a, a->last);
    } else {
        if (fresh(a) == PORT_NOT_NOW) return;
        new_name(a, name);
        set_name(a, name);
    }
    a->tape_tries = 0;
    if (a->tape_note == note) a->tape_note = 0;
    // Another tape: which of its tracks it stands on is not known until a T key is seen there. A project that
    // stayed (this base keeps nothing with the tape) has nothing on the track this tape started on.
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) {
        if (a->pj.on_track[i] == (u8)TRACK_START) a->pj.on_track[i] = TRACK_LOST;
    }
    a->en.tape_track = TRACK_START;
}

static void link_write(App* a) {
    char text[80];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_s(&t, "{\"file\":\"");
    tx_s(&t, a->name);
    tx_s(&t, "\",\"v\":1}");
    if (port_tape_set(text) != PORT_NOT_NOW) a->link_set = 0;
}

static void settings_read(App* a) {
    u8* d = a->mem.file;
    int r = port_read(PORT_HIDDEN, "sekwenz.cfg", d, 64);
    if (r == PORT_NOT_NOW) return;
    if (r >= 9 + APP_NAME && d[0] == 'S' && d[1] == 'K' && d[2] == 'C' && d[3] == '1') {
        // the three keys: a number that is no key's is "not known"; the stop key and the setup put off came later (0: a file from before)
        u32 more = r >= 12 + APP_NAME, stop = more && d[34] ? d[34] - 1u : 255u;
        u32 was = port_mask();
        a->rec_key = d[4] < 128 ? d[4] : 255;
        a->play_key = d[5] < 128 ? d[5] : 255;
        a->stop_key = stop < 128u ? (u8)stop : 255;
        port_unmask(was);
        a->keys_later = (u8)(more ? d[35] & 1u : 0u);
        a->starter_next = d[6];
        a->name_n = (u32)d[7] | ((u32)d[32] << 8);
        sk_copy(a->last, d + 8, APP_NAME);
        a->last[APP_NAME - 1] = 0;
        if (r >= 10 + APP_NAME && d[33] >= 1 && d[33] <= (u8)COUNT_MODES) a->count_in = (u8)(d[33] - 1u);   // 0: a file from before there was a count-in
    }
    a->booted = 1;
}

static void settings_write(App* a) {
    u8 d[12 + APP_NAME];
    sk_zero(d, sizeof d);
    d[0] = 'S';
    d[1] = 'K';
    d[2] = 'C';
    d[3] = '1';
    d[4] = a->rec_key;
    d[5] = a->play_key;
    d[6] = a->starter_next;
    d[7] = (u8)a->name_n;
    d[32] = (u8)(a->name_n >> 8);
    d[33] = (u8)(a->count_in + 1u);
    d[34] = a->stop_key < 128 ? (u8)(a->stop_key + 1u) : 0;
    d[35] = a->keys_later ? 1 : 0;
    sk_copy(d + 8, a->last, APP_NAME);
    if (port_write(PORT_HIDDEN, "sekwenz.cfg", d, sizeof d) != PORT_NOT_NOW) a->settings_dirty = 0;
}

static void say_number(App* a, const char* before, u32 n, const char* after) {
    char text[APP_MSG];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_s(&t, before);
    tx_u(&t, n);
    tx_s(&t, after);
    a_say(a, text);
}

// What a screen asked for that reads or writes a file. A job the disk cannot take now waits for the next frame.
static void job(App* a) {
    char file[40], name[APP_NAME];
    u32 what = a->job;
    if (what == (u32)JOB_LIST) {
        if (list_files(a) != PORT_NOT_NOW) a->job = JOB_NONE;
        return;
    }
    if (what == (u32)JOB_OPEN || what == (u32)JOB_NEW || what == (u32)JOB_COPY) {
        if (unsaved(a) && save(a) == PORT_NOT_NOW) return;
        if (list_files(a) == PORT_NOT_NOW) return;
        if (what == (u32)JOB_OPEN) {
            if (load(a, a->job_name) == PORT_NOT_NOW) return;
            set_name(a, a->job_name);
            a_say(a, a->job_name);
        } else {
            if (what == (u32)JOB_NEW && fresh(a) == PORT_NOT_NOW) return;
            new_name(a, name);
            set_name(a, name);
            if (what == (u32)JOB_COPY) a->saved = a_serial(a) - 1u;   // the copy gets its file at once
            a_say(a, name);
        }
        a->screen = SCR_HOME;
    } else if (what == (u32)JOB_DELETE) {
        int r = port_remove(PORT_SHOWN, a->job_name);
        if (r == PORT_NOT_NOW) return;
        if (list_files(a) == PORT_NOT_NOW) return;
        if (a->files_sel > a->file_n) a->files_sel = (u8)a->file_n;
        a_say(a, r < 0 ? "could not delete" : "deleted");
    } else if (what == (u32)JOB_EXPORT) {
        if (!en_lock(&a->en)) return;
        u32 bytes = cd_midi_write(&a->pj, &a->st, &a->bench, a->pj.pattern, a->en.us ? a->en.us : 5208u, a->mem.file, a->mem.file_room);
        en_unlock(&a->en);
        SkText t;
        tx_start(&t, file, sizeof file);
        tx_s(&t, a->name);
        tx_s(&t, "-p");
        tx_u2(&t, a->pj.pattern + 1u);
        tx_s(&t, ".mid");
        int r = bytes ? port_write(PORT_SHOWN, file, a->mem.file, bytes) : -2;
        if (r == PORT_NOT_NOW) return;
        a_say(a, r < 0 ? "could not write the file" : file);
    } else if (what == (u32)JOB_IMPORT) {
        int r = port_read(PORT_SHOWN, a->job_name, a->mem.file, a->mem.file_room);
        if (r == PORT_NOT_NOW) return;
        if (!en_lock(&a->en)) return;
        int notes = -1;
        if (r > 0) {
            un_push(&a->un, &a->pj, &a->st, a->pj.pattern);
            notes = cd_midi_read(&a->pj, &a->st, &a->bench, a->mem.file, (u32)r, a->pj.pattern, a->pj.part);
            a->gest_id = 0;
            a_changed(a);
            a_snap(a);
        }
        en_unlock(&a->en);
        if (notes < 0) a_say(a, "that is no midi file");
        else say_number(a, "", (u32)notes, " notes");
        a->screen = SCR_HOME;
    }
    a->job = JOB_NONE;
}

static void storage(App* a, u32 disk) {
    if (disk) return;                                     // the computer has the disk
    if (!a->booted) {
        settings_read(a);
        return;
    }
    if (a->tape_note) {
        tape_changed(a);
        return;
    }
    if (a->link_set && a->keeps && a->name[0]) link_write(a);
    if (a->job) {
        job(a);
        return;
    }
    u32 serial = a_serial(a);
    if (serial != a->seen) {
        if (a->seen == a->saved) a->unsaved_ms = a->ms;
        a->seen = serial;
        a->change_ms = a->ms;
    }
    if (unsaved(a) && (a->ms - a->change_ms > (u32)SAVE_MS || a->ms - a->unsaved_ms > (u32)SAVE_MOST_MS)) {
        save(a);
        return;
    }
    if (a->settings_dirty) settings_write(a);
}

// ---------------------------------------------------------------- the frame

void app_frame(App* a, void* canvas, u32 mode, u32 mine, u32 disk) {
    a->ms = port_ms();
    a->mode = mode;
    a->mine = (u8)(mine ? 1 : 0);
    ++a->frames;
    a->en.on_page = mine ? 1u : 0u;
    storage(a, disk);
    if (en_lock(&a->en)) {                                // a tick under way: the keys wait a frame
        take_input(a);
        take_events(a);
        timers(a);
        en_unlock(&a->en);
    }
    a->en.step_keys = mine && a->screen == (u8)SCR_HOME && a->sheet ? 1u : 0u;
    a->en.rec_always = a_keys_known(a) ? 0u : 1u;         // no REC of sekwenz's to say when: what is played into a running loop is recorded
    a->en.count_plan = a_counts_in(a);
    // What was asked of the tape's next start holds while sekwenz's page is up with the sequencer on, and a
    // recording only while the part shown takes notes.
    if (a->en.ask && (!mine || (a->shown & SHOWN_OFF))) en_ask(&a->en, 0, ASK_REC | ASK_COUNT | ASK_LOOP | ASK_SONG);
    else if (a_asked(a) && !a_can_record(a)) en_ask(&a->en, 0, ASK_REC | ASK_COUNT);
    // The first time the page is up with the sequencer on: which keys are PLAY, STOP and REC. Asked once; put off
    // or answered, it does not come back by itself.
    if (mine && a->booted && !a->keys_later && !a_keys_known(a) && a->screen == (u8)SCR_HOME && !a->sheet && !a->help && !a->en.running &&
        (a->shown & SHOWN_UP) && !(a->shown & SHOWN_OFF))
        a_keys_open(a);
    // The record key held on the tape screen, and no tick for a while: the instrument the unit is on has its
    // sequencer off, or another one chosen, so nothing would be printed. Said before the owner records silence.
    a->asleep = (u8)(!mine && mode == (u32)MODE_TAPE && a->en.rec_held && a->ms - a->tick_ms > (u32)ASLEEP_MS);
    if (!canvas) return;
    if (mine) draw_page(a, canvas);
    else if (a->asleep) draw_asleep(canvas);
    else if (mode == (u32)MODE_TAPE && (a->badge || a->badge_test)) draw_badge(a, canvas);
}
