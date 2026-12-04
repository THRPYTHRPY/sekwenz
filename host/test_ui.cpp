// The screens, driven as the unit drives them: keys and knobs through app_input, frames through app_frame, the
// clock through the engine's tick. Each screen is also written as a picture into build/host/screens.
#include "test.h"

#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#include "../src/ui/app.h"

static App* app;
static unsigned tick_count;
static unsigned inst = 1;               // the instrument the unit is on: the drum
static int canvas_token;
static unsigned page_mode = MODE_SEQ, page_mine = 1;

// The three keys of the unit these tests stand for. sekwenz is not told their numbers: it learns them in the keys'
// setup (test_keys). The other tests start as a unit whose owner has been through it.
enum { K_REC = 33, K_PLAY = 34, K_STOP = 35 };

// The unit's tape, as far as a pack can tell of it. The unit starts it when its PLAY key comes through to it and
// stops it at its STOP key: a key sekwenz takes for itself never gets there. While the tape runs the clock is the
// tape's, and the first tick after its start says that the clock jumped. `NO_KEY` for the two: a test that hands
// the engine the tape's clock by hand.
enum { NO_KEY = 255, CLOCK_UNIT = 255 };
static unsigned unit_play = K_PLAY, unit_stop = K_STOP;
static bool tape_on, tape_fresh;

static void ui_start(bool keep_files = false, bool keys_set = true) {
    auto files0 = host.files[0];
    auto files1 = host.files[1];
    std::string tape = host.tape;
    host_reset();
    if (keep_files) {
        host.files[0] = files0;
        host.files[1] = files1;
        host.tape = tape;
    }
    static AppMem mem;
    if (!app) {
        app = (App*)calloc(1, sizeof(App));
        mem.pool = (Note*)calloc(SK_NOTE_CAP, sizeof(Note));
        mem.pool_cap = SK_NOTE_CAP;
        mem.undo = (u32*)calloc(262144, 4);
        mem.undo_words = 262144;
        mem.bench = (Note*)calloc(SK_TRACK_MOST, sizeof(Note));
        mem.bench_room = SK_TRACK_MOST;
        mem.file = (u8*)calloc(1, 1 << 20);
        mem.file_room = 1 << 20;
    }
    app_start(app, &mem);
    if (keys_set) {
        app->rec_key = K_REC;
        app->play_key = K_PLAY;
        app->stop_key = K_STOP;
    }
    tick_count = 0;
    inst = 1;
    page_mode = MODE_SEQ;
    page_mine = 1;
    unit_play = K_PLAY;
    unit_stop = K_STOP;
    tape_on = tape_fresh = false;
    app_shown(app, inst, SHOWN_UP);
}

static void frames(unsigned n = 1, unsigned ms_each = 16) {
    for (unsigned i = 0; i < n; ++i) {
        host.ms += ms_each;
        app_frame(app, &canvas_token, page_mode, page_mine, 0);
    }
}

// Pulses of the unit's clock: the tape's while the stand-in tape runs, else the unit's own. A test may name the
// clock itself.
static void ticks(unsigned n = 1, unsigned clock = CLOCK_UNIT, unsigned jumped = 0) {
    for (unsigned i = 0; i < n; ++i) {
        unsigned now = clock != (unsigned)CLOCK_UNIT ? clock : tape_on ? (unsigned)EN_CLOCK_TAPE : (unsigned)EN_CLOCK_OWN;
        unsigned jump = i == 0 ? jumped : 0;
        if (clock == (unsigned)CLOCK_UNIT && tape_fresh) {
            tape_fresh = false;
            jump = 1;
        }
        host.clock = tick_count;
        en_tick(&app->en, inst, tick_count++, now, jump, 12000, 5208);
    }
}

// Time passing with the clock running: a frame every 16 ms, a tick every 5.
static void run_ms(unsigned ms) {
    for (unsigned t = 0; t < ms; ++t) {
        ++host.ms;
        if (t % 5 == 0) ticks(1);
        if (t % 16 == 0) app_frame(app, &canvas_token, page_mode, page_mine, 0);
    }
}

// A key as the unit hands it over, and what sekwenz answers: IN_TAKEN (its own: the unit never sees the key) or
// IN_SEEN (the unit has it too, and its tape does what the key is for).
static unsigned offer(unsigned k, bool down, unsigned shift = 0) {
    unsigned answer = app_input(app, down ? (shift ? IN_DOWN_SHIFT : IN_DOWN) : IN_UP, k, 0, page_mode, shift, page_mine, k < 13 || k > 53);
    if (down && answer != (unsigned)IN_TAKEN) {
        if (k == unit_play && !tape_on) tape_on = tape_fresh = true;
        if (k == unit_stop) tape_on = tape_fresh = false;
    }
    return answer;
}

static void key(unsigned k, bool down, unsigned shift = 0) {
    offer(k, down, shift);
}

static void tap(unsigned k, unsigned shift = 0) {
    key(k, true, shift);
    key(k, false, shift);
    frames(1);
}

static void click(unsigned knob, unsigned shift = 0) {
    tap(K_CLICK + knob, shift);
}

static void turn(unsigned knob, int steps) {
    app_input(app, IN_TURN, knob, steps * 1024, page_mode, 0, page_mine, 1);
    frames(1);
}

static void shift_turn(unsigned knob, int steps) {
    key(K_SHIFT, true);
    turn(knob, steps);
    key(K_SHIFT, false);
    frames(1);
}

// The colours the screens paint with, and how many pixels of a box have one of them.
static const unsigned WHITE = PORT_RGB(0xe6, 0xe8, 0xdc), BLUE = PORT_RGB(0x7f, 0xb1, 0xe3), OCHRE = PORT_RGB(0xc9, 0x9c, 0x5a);

static unsigned painted(int x0, int y0, int x1, int y1, unsigned colour) {
    unsigned n = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) n += host_pixel(x, y) == colour;
    }
    return n;
}

// The pitches of the cursor's step, lowest first, as "60 64 67".
static std::string step_now() {
    u8 have[SK_CHORD_MOST];
    unsigned n = ed_step_pitches(&app->st, a_track(app), app->cur, a_grid(app), have);
    std::string out;
    for (unsigned i = 0; i < n; ++i) out += (i ? " " : "") + std::to_string(have[i]);
    return out;
}

static void play(int k, unsigned note, bool down, unsigned shift = 0) {
    en_key(&app->en, inst, k, note, down ? 100 : 0, down, shift, 0);
}

// The menu's cursor to a row, a step of the blue knob at a time; a row that is not there fails, it does not hang.
static void menu_to(unsigned id, int step = 1) {
    for (unsigned i = 0; i < menu_rows() && menu_row(app->menu_sel)->id != id; ++i) turn(0, step);
    CHECK_EQ(menu_row(app->menu_sel)->id, id);
}

static void shot(const char* name) {
    frames(1);
    std::string path = std::string("build/host/screens/") + name + ".png";
    host_png(path.c_str());
}

static unsigned notes_now() {
    return st_count(&app->st, a_track(app));
}

static void test_boot() {
    printf("ui: start, the tape's project, saving\n");
    ui_start();
    frames(4);
    CHECK(!strcmp(app->name, "song-1"));
    CHECK(host.tape == "{\"file\":\"song-1\",\"v\":1}");
    CHECK_EQ(host.files[0].count("song-1.skz"), 0);          // nothing made yet: no file
    shot("01-home-empty");

    // the first key starts the loop and makes the part a drum part
    play(0, 53, true);
    ticks(1);
    play(0, 53, false);
    run_ms(480);
    play(2, 55, true);
    ticks(1);
    play(2, 55, false);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);
    CHECK_EQ(notes_now(), 2);
    run_ms(2500);
    CHECK_EQ(host.files[0].count("song-1.skz"), 1);          // saved by itself
    shot("02-home-playing");

    // Lift takes the pass out, Drop puts it back
    tap(K_LIFT);
    CHECK_EQ(notes_now(), 0);
    tap(K_DROP);
    CHECK_EQ(notes_now(), 2);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // the unit starts again: the tape's value brings the project back
    run_ms(2500);
    ui_start(true);
    frames(4);
    CHECK(!strcmp(app->name, "song-1"));
    CHECK_EQ(notes_now(), 2);
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);

    // another tape: another project; back again: the first one
    turn(0, 2);
    click(0);
    CHECK_EQ(notes_now(), 3);
    host.tape = "";
    app_tape(app, TAPE_LOADED);
    frames(4);
    CHECK(!strcmp(app->name, "song-2"));
    CHECK_EQ(notes_now(), 0);
    CHECK(host.tape == "{\"file\":\"song-2\",\"v\":1}");
    host.tape = "{ \"file\": \"song-1\", \"v\": 1 }";      // as the base may hand it back
    app_tape(app, TAPE_LOADED);
    frames(4);
    CHECK(!strcmp(app->name, "song-1"));
    CHECK_EQ(notes_now(), 3);

    // a copy of the tape: a copy of its project, under its own name
    app_tape(app, TAPE_MADE);
    frames(4);
    CHECK(!strcmp(app->name, "song-3"));
    CHECK_EQ(notes_now(), 3);
    run_ms(2000);
    CHECK_EQ(host.files[0].count("song-3.skz"), 1);
    CHECK(host.tape == "{\"file\":\"song-3\",\"v\":1}");

    // the disk busy: nothing is lost, it is tried again
    host.tape_ready = 0;
    app_tape(app, TAPE_LOADED);
    frames(5);
    CHECK(!strcmp(app->name, "song-3"));
    host.tape_ready = 1;
    host.tape = "{\"file\":\"song-1\",\"v\":1}";
    frames(3);
    CHECK(!strcmp(app->name, "song-1"));
}

static void test_home() {
    printf("ui: the home screen\n");
    ui_start();
    frames(3);
    // blue: the cursor, and a click puts the drum last played (none yet: the part takes the instrument's kind)
    turn(0, 4);
    CHECK_EQ(app->cur, 96);
    click(0);
    CHECK_EQ(notes_now(), 1);
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);
    ticks(1);
    CHECK(rig_begun() == "0:60");                            // heard when put, the sequencer stopped
    click(0);
    CHECK_EQ(notes_now(), 0);
    turn(0, -5);                                             // the pattern's first step: no further
    CHECK_EQ(app->cur, 0);
    turn(0, -1);
    CHECK_EQ(app->cur, 0);
    turn(0, 14);
    CHECK_EQ(app->cur, 14 * 24);
    turn(0, 3);                                              // its last step: no further, and not round to the first
    CHECK_EQ(app->cur, 384 - 24);
    turn(0, 1);
    CHECK_EQ(app->cur, 384 - 24);
    turn(0, 100);
    CHECK_EQ(app->cur, 384 - 24);
    key(K_SHIFT, true);                                      // shift + the arrows stop there too
    tap(K_RIGHT, 1);
    CHECK_EQ(app->cur, 384 - 24);
    tap(K_LEFT, 1);
    CHECK_EQ(app->cur, 384 - 48);
    key(K_SHIFT, false);
    frames(1);
    turn(0, -100);
    CHECK_EQ(app->cur, 0);
    key(K_SHIFT, true);
    tap(K_LEFT, 1);
    CHECK_EQ(app->cur, 0);
    key(K_SHIFT, false);
    frames(1);

    // ochre: the cursor's row, one of the drum's 24 keys. Heard as it moves while nothing plays. The hints of the
    // empty pattern give way to the cursor while it is moved.
    CHECK_EQ(app->aim, 1);
    CHECK_EQ(a_part(app)->sel, 60);
    std::string heard = std::to_string(tick_count) + ":62";
    size_t notes_before = host.notes.size();
    turn(1, 2);
    CHECK_EQ(a_part(app)->sel, 62);
    ticks(1);
    CHECK(rig_begun(notes_before) == heard);
    turn(1, -100);
    CHECK_EQ(a_part(app)->sel, 53);                          // the lowest drum: no further
    turn(1, 100);
    CHECK_EQ(a_part(app)->sel, 76);                          // the highest
    turn(1, -20);
    CHECK_EQ(a_part(app)->sel, 56);
    shot("01b-home-aim");
    CHECK_EQ(painted(40, 50, 472, 174, WHITE), 0);           // no hint's letters over the grid now
    CHECK(painted(40, 45, 67, 48, BLUE) > 20);               // the cursor's column, marked in blue above the grid
    CHECK(painted(34, 102, 37, 121, OCHRE) > 20);            // and its row, in ochre at the grid's two sides
    CHECK(painted(475, 102, 478, 121, OCHRE) > 20);
    CHECK(painted(40, 102, 68, 121, BLUE) > 40);             // the cell where they cross, framed
    // a blue click writes the cursor's cell: two drums on one step, and only the cursor's one is taken away again
    click(0);
    CHECK(st_find(&app->st, a_track(app), 0, 56) >= 0);
    turn(1, 1);
    click(0);
    CHECK_EQ(notes_now(), 2);
    turn(1, -1);
    click(0);
    CHECK_EQ(notes_now(), 1);
    CHECK(st_find(&app->st, a_track(app), 0, 57) >= 0);
    shot("01c-home-cell");
    turn(1, 1);
    click(0);
    CHECK_EQ(notes_now(), 0);
    frames(400);                                             // left alone for six seconds, it says again what to do
    CHECK_EQ(app->aim, 0);
    shot("01d-home-hints-back");
    CHECK(painted(40, 50, 472, 174, WHITE) > 100);
    // while it plays, the row moves in silence
    tap(K_PLAY);
    ticks(3);
    notes_before = host.notes.size();
    turn(1, -2);
    ticks(2);
    CHECK_EQ(a_part(app)->sel, 55);
    CHECK(rig_begun(notes_before) == "");
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // ochre click on an empty drum pattern: a starter groove; again: the next one
    click(1);
    unsigned first = notes_now();
    CHECK(first > 4);
    CHECK(!strcmp(app->msg, STARTER_TABLE[0].name));
    click(1);
    CHECK(!strcmp(app->msg, STARTER_TABLE[1].name));
    shot("03-home-starter");
    tap(K_LIFT);                                             // one Lift: empty again
    CHECK_EQ(notes_now(), 0);
    tap(K_DROP);

    // shift + blue: the note under the cursor. Quantize on: one grid cell; quantize off: a 64th (6 pulses)
    {
        unsigned track = a_track(app), g = a_grid(app);
        const Note* n0 = st_notes_c(&app->st, track);
        CHECK(st_count(&app->st, track) > 0);
        unsigned pitch = n0[0].pitch, start0 = n0[0].start;
        app->cur = start0;
        a_snap(app);
        a_part(app)->sel = (u8)pitch;
        CHECK(a_feel(app)->tight != 0);
        shift_turn(0, 1);
        CHECK_EQ(app->cur, start0 + g);
        CHECK(st_find(&app->st, track, start0, pitch) < 0);
        int moved = st_find(&app->st, track, start0 + g, pitch);
        CHECK(moved >= 0);
        CHECK_EQ(st_notes_c(&app->st, track)[moved].nudge, 0);
        CHECK_EQ(st_notes_c(&app->st, track)[moved].micro, 0);
        shift_turn(0, -1);
        CHECK_EQ(app->cur, start0);
        CHECK(st_find(&app->st, track, start0, pitch) >= 0);
        a_feel(app)->tight = 0;
        a_changed(app);
        shift_turn(0, 1);
        CHECK_EQ(app->cur, start0);                          // a fine nudge leaves the cursor
        int at = st_find(&app->st, track, start0, pitch);
        CHECK(at >= 0);
        CHECK_EQ(st_notes_c(&app->st, track)[at].nudge, 6);
        shift_turn(0, 2);
        CHECK_EQ(st_notes_c(&app->st, track)[st_find(&app->st, track, start0, pitch)].nudge, 18);
        a_feel(app)->tight = 100;
        a_changed(app);
        app->msg[0] = 0;
        app->cur = a_len(app) - g;
        a_part(app)->sel = 76;
        CHECK(ed_step_first(&app->st, track, app->cur, g, (int)en_lane(76)) < 0);
        shift_turn(0, 1);
        CHECK(!strcmp(app->msg, "nothing here to nudge"));
        app->cur = start0;
        a_part(app)->sel = (u8)pitch;
        st_notes(&app->st, track)[st_find(&app->st, track, start0, pitch)].nudge = 0;
    }

    // shift + ochre: swing
    shift_turn(1, 6);
    CHECK_EQ(a_feel(app)->swing, 56 + (STARTER_TABLE[1].swing - 50));
    // shift + grey: the length, the notes copied
    unsigned one = notes_now();
    shift_turn(2, 1);
    CHECK_EQ(a_pattern(app)->bars, 2);
    CHECK_EQ(notes_now(), 2 * one);
    shift_turn(2, 2);
    CHECK_EQ(a_pattern(app)->bars, 4);
    CHECK_EQ(notes_now(), 4 * one);
    shift_turn(2, -3);
    CHECK_EQ(a_pattern(app)->bars, 1);
    CHECK_EQ(notes_now(), 4 * one);                          // kept, not played
    CHECK_EQ(a_len(app), 384);
    shift_turn(2, 1);
    shot("04-home-two-bars");
    key(K_SHIFT, true);                                      // shift held: the top says what ochre and grey turn then
    shot("04b-home-shift");
    key(K_SHIFT, false);
    frames(1);

    // grey: the grid, from the longest step to the shortest. The cursor steps by it, a note put is one step long,
    // the notes that are there stay, and neither the swing nor the length moved with the knob.
    unsigned swing = a_feel(app)->swing, all = notes_now();
    CHECK_EQ(a_grid(app), 24);
    turn(2, -1);
    CHECK_EQ(a_grid(app), 32);                               // 1/8 triplets
    turn(2, -1);
    CHECK_EQ(a_grid(app), 48);
    turn(2, -5);
    CHECK_EQ(a_grid(app), 96);                               // 1/4: no further
    app->cur = 0;
    turn(0, 1);
    CHECK_EQ(app->cur, 96);
    turn(2, 100);
    CHECK_EQ(a_grid(app), 8);                                // 1/32 triplets: no further
    CHECK_EQ(app->cur, 96);
    turn(0, 1);
    CHECK_EQ(app->cur, 104);
    turn(2, -2);
    CHECK_EQ(a_grid(app), 16);                               // 1/16 triplets
    CHECK_EQ(app->cur, 96);                                  // the cursor back onto the grid
    turn(0, 2);
    CHECK_EQ(app->cur, 128);
    turn(1, 100);                                            // a drum the groove does not use
    CHECK_EQ(st_find(&app->st, a_track(app), 128, 76), -1);
    click(0);
    int put = st_find(&app->st, a_track(app), 128, 76);
    CHECK(put >= 0);
    CHECK_EQ(st_notes_c(&app->st, a_track(app))[put >= 0 ? put : 0].len, 16);
    turn(0, 1);
    click(0);
    turn(0, 1);
    click(0);
    shot("04c-home-triplets");
    CHECK_EQ(notes_now(), all + 3);
    CHECK_EQ(a_feel(app)->swing, swing);
    CHECK_EQ(a_pattern(app)->bars, 2);
    // Lift takes the notes back one by one and leaves the grid where the knob put it
    tap(K_LIFT);
    CHECK_EQ(notes_now(), all);
    CHECK_EQ(a_grid(app), 16);
    tap(K_LIFT);                                             // the bars: back too, the grid still not
    CHECK_EQ(a_pattern(app)->bars, 1);
    CHECK_EQ(a_grid(app), 16);
    tap(K_DROP);
    tap(K_DROP);
    CHECK_EQ(notes_now(), all + 3);
    CHECK_EQ(a_pattern(app)->bars, 2);
    turn(2, -1);
    CHECK_EQ(a_grid(app), 24);
    for (unsigned i = 0; i < 3; ++i) {                       // the triplets taken away again, on their own grid
        turn(2, 1);
        app->cur = 128 + i * 16;
        click(0);
        turn(2, -1);
    }
    CHECK_EQ(notes_now(), all);
    app->cur = 0;
    turn(1, -100);

    // PLAY: the loop plays; STOP, further down, stops it
    tap(K_PLAY);
    ticks(3);
    CHECK_EQ(app->en.running, 1);
    run_ms(900);
    shot("05-home-playing-bar");
    // orange turn: the pattern, when the knob comes to rest; while playing it lands at the loop's end
    turn(3, 1);
    CHECK_EQ(app->pj.pattern, 0);
    run_ms(400);
    CHECK_EQ(app->en.next, 1);
    run_ms(4000);
    CHECK_EQ(app->pj.pattern, 1);
    CHECK_EQ(a_pattern(app)->bars, 2);                       // a new pattern: as long as the one before
    CHECK_EQ(notes_now(), 0);
    shot("06-home-copy-offer");
    click(1);                                                // the pattern before, copied: all of it, the bars not played too
    CHECK_EQ(notes_now(), 4 * one);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // the parts: T2, and a synth part
    tap(K_T1 + 1);
    CHECK_EQ(app->pj.part, 1);
    inst = 0;
    app_shown(app, 0, SHOWN_UP);
    frames(1);
    // shift + keys write at the step, key after key
    turn(0, -100);
    app->cur = 0;
    play(7, 60, true, 1);
    play(11, 64, true, 1);
    play(7, 60, false);
    play(11, 64, false);
    frames(1);
    CHECK_EQ(notes_now(), 2);
    CHECK_EQ(app->cur, 24);
    CHECK_EQ(a_part(app)->kind, KIND_SYNTH);
    play(14, 67, true, 1);
    play(14, 67, false);
    frames(1);
    CHECK_EQ(notes_now(), 3);
    CHECK_EQ(app->cur, 48);
    // shift + a key whose note is on the step: taken away, and the cursor stays; again: put, and it moves on
    app->cur = 0;
    CHECK(step_now() == "60 64");
    play(11, 64, true, 1);
    play(11, 64, false);
    frames(1);
    CHECK(step_now() == "60");
    CHECK_EQ(app->cur, 0);
    play(11, 64, true, 1);
    play(11, 64, false);
    frames(1);
    CHECK_EQ(app->cur, 24);
    // a line written to the pattern's last step goes on at its first; the knob stops at both ends, two bars apart
    CHECK_EQ(a_len(app), 768);
    turn(0, 100);
    CHECK_EQ(app->cur, 768 - 24);
    frames(1);
    CHECK_EQ(app->view_bar, 1);
    play(11, 64, true, 1);
    play(11, 64, false);
    frames(1);
    int last_put = st_find(&app->st, a_track(app), 768 - 24, 64);
    CHECK(last_put >= 0);
    CHECK_EQ(app->cur, 0);
    if (last_put >= 0) st_remove(&app->st, a_track(app), (u32)last_put);   // the part as it was, for what follows
    turn(0, -1);
    CHECK_EQ(app->cur, 0);
    CHECK(step_now() == "60 64");
    // a grid the pattern's length is no multiple of (a bar of 7/8, in quarters): the last step is the one the
    // pattern ends in, and a turn on from it does not send the cursor back
    a_pattern(app)->bars = 1;
    a_pattern(app)->sig = 8;
    a_feel(app)->grid = 5;
    CHECK_EQ(a_len(app), 336);
    CHECK_EQ(a_grid(app), 96);
    turn(0, 100);
    CHECK_EQ(app->cur, 288);
    turn(0, 1);
    CHECK_EQ(app->cur, 288);
    turn(0, -1);
    CHECK_EQ(app->cur, 192);
    turn(0, -100);
    CHECK_EQ(app->cur, 0);
    a_pattern(app)->bars = 2;
    a_pattern(app)->sig = 0;
    a_feel(app)->grid = 1;
    frames(1);
    // ochre in a synth part: the cursor's row moves by semitones; a blue click puts and takes one note of a chord
    CHECK_EQ(a_part(app)->sel, 64);
    turn(1, 3);
    CHECK_EQ(a_part(app)->sel, 67);
    click(0);
    CHECK(step_now() == "60 64 67");
    turn(1, -3);
    click(0);
    CHECK(step_now() == "60 67");
    click(0);
    CHECK(step_now() == "60 64 67");
    // with a scale locked, it moves through the scale's notes, and stops at the ends
    a_part(app)->scale = 1;
    turn(1, 1);
    CHECK_EQ(a_part(app)->sel, 65);
    turn(1, 3);
    CHECK_EQ(a_part(app)->sel, 71);
    turn(1, -6);
    CHECK_EQ(a_part(app)->sel, 60);
    turn(1, -200);
    CHECK_EQ(a_part(app)->sel, 0);
    turn(1, 200);
    CHECK_EQ(a_part(app)->sel, 127);
    a_part(app)->scale = 0;
    turn(1, -60);
    CHECK_EQ(a_part(app)->sel, 67);
    click(0);
    CHECK(step_now() == "60 64");
    app->cur = 48;
    // shift + arrows: a step
    key(K_SHIFT, true);
    tap(K_RIGHT, 1);
    CHECK_EQ(app->cur, 72);
    tap(K_LEFT, 1);
    tap(K_LEFT, 1);
    CHECK_EQ(app->cur, 24);
    key(K_SHIFT, false);
    // more notes for the picture
    for (unsigned i = 0; i < 8; ++i) {
        Note n;
        memset(&n, 0, sizeof n);
        n.start = 96 + i * 36;
        n.len = (u16)(i & 1 ? 60 : 24);
        n.pitch = (u8)(57 + (i * 5) % 14);
        n.vel = (u8)(60 + i * 8);
        n.chance = 100;
        if (i == 3) n.flags = NF_SLIDE;
        st_insert(&app->st, a_track(app), &n);
    }
    shot("07-home-synth");
    // on the other instrument the part says which key to press
    inst = 1;
    app_shown(app, 1, SHOWN_UP);
    shot("08-home-other-instrument");
    inst = 0;
    app_shown(app, 0, SHOWN_UP);

    // a key held + Lift: that note's notes go
    play(7, 60, true);
    tap(K_LIFT);
    play(7, 60, false);
    CHECK_EQ(st_find(&app->st, a_track(app), 0, 60), -1);
    CHECK(st_find(&app->st, a_track(app), 0, 64) >= 0);
    // shift + Lift: the part's pattern cleared, and Lift brings it back
    tap(K_LIFT, 1);
    CHECK_EQ(notes_now(), 0);
    CHECK(!strcmp(app->msg, "part cleared: lift brings it back"));
    tap(K_LIFT);
    CHECK(notes_now() > 5);

    // T held + a drum key: mute; the T key does not change the part then
    tap(K_T1);
    inst = 1;
    app_shown(app, 1, SHOWN_UP);
    frames(1);
    CHECK_EQ(app->pj.part, 0);
    key(K_T1 + 2, true);
    play(0, 53, true);
    play(0, 53, false);
    frames(1);
    key(K_T1 + 2, false);
    frames(1);
    CHECK_EQ(app->pj.part, 0);
    CHECK_EQ(a_part(app)->mute, 1u << en_lane(53));
    shot("09-home-muted");
    key(K_T1 + 2, true);
    play(0, 53, true);
    play(0, 53, false);
    frames(1);
    key(K_T1 + 2, false);
    frames(1);
    CHECK_EQ(a_part(app)->mute, 0);

    // Help held: the controls named
    key(K_HELP, true);
    shot("10-help-home");
    key(K_HELP, false);
    frames(1);
    CHECK_EQ(app->help, 0);
}

static void test_sheet() {
    printf("ui: the step sheet\n");
    ui_start();
    frames(3);
    click(1);                                                // a starter groove to work on
    app->cur = 0;
    a_part(app)->sel = 53;
    unsigned track = a_track(app);
    int lane = (int)en_lane(53);
    int vel = ed_step_get(&app->st, track, 0, 24, lane, SF_VEL);
    CHECK(vel > 0);

    // blue held: the sheet; a knob turned; let go: home again
    key(K_PRESS, true);
    frames(1);
    CHECK_EQ(app->sheet, 0);
    frames(25);                                              // 400 ms
    CHECK_EQ(app->sheet, 1);
    shot("11-sheet-page-1");
    turn(0, -3);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_VEL), vel - 12);
    turn(3, 2);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_REPEATS), 3);
    turn(2, -4);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_CHANCE), 80);
    key(K_PRESS, false);
    key(K_CLICK, true);                                      // the firmware's click of a knob let go without being turned itself
    key(K_CLICK, false);
    frames(2);
    CHECK_EQ(app->sheet, 0);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_VEL), vel - 12);   // and that click put or took nothing
    tap(K_LIFT);                                             // one Lift for the velocity, one for the rest
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_REPEATS), 3);

    // blue held and a knob turned at once: no wait
    key(K_PRESS, true);
    frames(1);
    turn(0, 1);
    CHECK_EQ(app->sheet, 1);
    key(K_PRESS, false);
    frames(1);
    CHECK_EQ(app->sheet, 0);

    // held and let go without a turn: it stays; T2 and T3 are its pages; a blue click closes it
    key(K_PRESS, true);
    frames(25);
    key(K_PRESS, false);
    key(K_CLICK, true);
    key(K_CLICK, false);
    frames(2);
    CHECK_EQ(app->sheet, 1);
    CHECK_EQ(app->sheet_latched, 1);
    tap(K_T1 + 1);
    CHECK_EQ(app->sheet_page, 1);
    CHECK_EQ(app->pj.part, 0);
    turn(0, 3);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_NUDGE), 3);
    turn(1, 2);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_COND), 2);
    shot("12-sheet-page-2");
    tap(K_T1 + 2);
    turn(1, 1);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_LOCK1), 64);
    turn(1, 3);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_LOCK1), 76);
    shot("13-sheet-page-3");
    turn(1, -30);
    CHECK_EQ(ed_step_get(&app->st, track, 0, 24, lane, SF_LOCK1), -2);
    key(K_HELP, true);
    shot("14-help-sheet");
    key(K_HELP, false);
    // the pack built without the lock layer has two pages: T3 moves nothing there, and Help names two
    tap(K_T1 + 1);
    host.plain = 1;
    tap(K_T1 + 2);
    CHECK_EQ(app->sheet_page, 1);
    key(K_HELP, true);
    shot("14b-help-sheet-plain");
    key(K_HELP, false);
    host.plain = 0;
    tap(K_T1 + 2);
    CHECK_EQ(app->sheet_page, 2);
    key(K_PRESS, true);
    key(K_PRESS, false);
    click(0);
    CHECK_EQ(app->sheet, 0);
    // shift + a blue click opens it too
    click(0, 1);
    CHECK_EQ(app->sheet, 1);
    // a knob turned on an empty step puts the drum there first
    tap(K_T1);
    app->cur = 24 * 15;
    unsigned before = notes_now();
    if (ed_step_first(&app->st, track, app->cur, 24, lane) >= 0) app->cur = 24 * 13;
    CHECK(ed_step_first(&app->st, track, app->cur, 24, lane) < 0);
    turn(0, 1);
    CHECK_EQ(notes_now(), before + 1);
    click(0);

    // where the firmware makes no click of its own, a short press is one: orange, the count-in's row of the menu
    ui_start();
    frames(3);
    key(K_PRESS + 3, true);
    frames(2);
    key(K_PRESS + 3, false);
    frames(12);
    ticks(2);
    CHECK_EQ(app->screen, SCR_MENU);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_COUNT);
    CHECK_EQ(app->en.running, 0);
    key(K_PRESS + 3, true);                                  // and there, the row's next setting
    frames(2);
    key(K_PRESS + 3, false);
    frames(12);
    CHECK_EQ(app->count_in, COUNT_ALWAYS);
    key(K_PRESS + 2, true);                                  // grey: back
    frames(2);
    key(K_PRESS + 2, false);
    frames(12);
    CHECK_EQ(app->screen, SCR_HOME);
    key(K_SHIFT, true);                                      // with shift held it is shift + click: a count-in asked of the next PLAY
    key(K_PRESS + 3, true, 1);
    frames(2);
    key(K_PRESS + 3, false, 1);
    frames(12);
    ticks(2);
    key(K_SHIFT, false);
    frames(1);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), ASK_REC | ASK_COUNT);
}

// Blue held until its sheet is up, and let go (with the click the firmware makes of a knob that was not turned).
static void sheet_hold() {
    key(K_PRESS, true);
    frames(25);
}

static void sheet_let_go() {
    key(K_PRESS, false);
    key(K_CLICK, true);
    key(K_CLICK, false);
    frames(2);
}

static void sheet_key(int k, unsigned note) {
    play(k, note, true);
    frames(1);
    play(k, note, false);
    frames(1);
}

static void test_step() {
    printf("ui: a step's notes lifted, dropped, picked one by one, played in\n");
    ui_start();
    frames(3);
    inst = 0;
    app_shown(app, 0, SHOWN_UP);
    frames(1);
    play(7, 60, true, 1);                                    // a chord, written with shift + keys
    play(11, 64, true, 1);
    play(14, 67, true, 1);
    play(7, 60, false);
    play(11, 64, false);
    play(14, 67, false);
    frames(1);
    CHECK_EQ(app->cur, 24);
    turn(0, -1);
    CHECK(step_now() == "60 64 67");
    unsigned track = a_track(app);

    // blue held + Lift: the whole chord out of the step. Let go, the sheet is gone and nothing else was written.
    sheet_hold();
    CHECK_EQ(app->sheet, 1);
    CHECK_EQ(app->en.step_keys, 1);
    shot("28-sheet-chord");
    tap(K_LIFT);
    CHECK_EQ(notes_now(), 0);
    CHECK(!strcmp(app->msg, "lifted 3 notes"));
    tap(K_LIFT);
    CHECK(!strcmp(app->msg, "nothing here to lift"));
    sheet_let_go();
    CHECK_EQ(app->sheet, 0);
    CHECK_EQ(app->en.step_keys, 0);
    CHECK_EQ(notes_now(), 0);
    tap(K_LIFT);                                             // Lift alone is still the step back
    CHECK(step_now() == "60 64 67");
    tap(K_DROP);
    CHECK_EQ(notes_now(), 0);
    // blue + Drop without waiting for the sheet: the chord on another step
    turn(0, 4);
    key(K_PRESS, true);
    frames(1);
    tap(K_DROP);
    CHECK_EQ(app->sheet, 1);
    CHECK_EQ(app->cur, 96);
    CHECK(step_now() == "60 64 67");
    CHECK(!strcmp(app->msg, "dropped 3 notes"));
    sheet_let_go();
    CHECK_EQ(app->sheet, 0);
    CHECK_EQ(notes_now(), 3);
    // dropped again: a copy, in place of what the step held
    turn(0, 2);
    turn(1, 5);
    click(0);
    CHECK(step_now() == "72");
    sheet_hold();
    tap(K_DROP);
    sheet_let_go();
    CHECK(step_now() == "60 64 67");
    CHECK_EQ(notes_now(), 6);
    CHECK_EQ(app->cur, 144);

    // T4: the sheet, Lift and the keys on one note of the chord, from the lowest up; past the highest, all again
    sheet_hold();
    CHECK_EQ(sheet_lane(app), ED_ANY);
    tap(K_T1 + 3);
    CHECK_EQ(a_part(app)->sel, 60);
    CHECK_EQ(sheet_lane(app), 60 + ED_PITCH);
    tap(K_T1 + 3);
    CHECK_EQ(a_part(app)->sel, 64);
    CHECK_EQ(app->sheet_page, 0);                            // T4 is no page
    shot("29-sheet-one-note");
    turn(0, -5);
    CHECK_EQ(ed_step_get(&app->st, track, 144, 24, 64 + ED_PITCH, SF_VEL), 80);
    CHECK_EQ(ed_step_get(&app->st, track, 144, 24, 60 + ED_PITCH, SF_VEL), 100);
    CHECK_EQ(ed_step_get(&app->st, track, 144, 24, 67 + ED_PITCH, SF_VEL), 100);
    sheet_key(12, 65);                                       // a key: that one note moves there, with its values
    CHECK(step_now() == "60 65 67");
    CHECK_EQ(ed_step_get(&app->st, track, 144, 24, 65 + ED_PITCH, SF_VEL), 80);
    CHECK_EQ(a_part(app)->sel, 65);
    tap(K_LIFT);                                             // Lift: that one note
    CHECK(step_now() == "60 67");
    CHECK(!strcmp(app->msg, "lifted 1 note"));
    tap(K_T1 + 3);
    CHECK_EQ(a_part(app)->sel, 67);
    tap(K_T1 + 3);
    CHECK_EQ(sheet_lane(app), ED_ANY);
    // all of them: the step becomes what is played, the first key in place of its notes, more keys beside it
    ed_step_add(&app->st, track, 144, 24, ED_ANY, SF_LEN, 12, 384);
    play(5, 58, true);
    play(9, 62, true);
    frames(1);
    play(5, 58, false);
    play(9, 62, false);
    frames(1);
    CHECK(step_now() == "58 62");
    CHECK_EQ(ed_step_get(&app->st, track, 144, 24, 62 + ED_PITCH, SF_LEN), 36);   // with the length the step's notes had
    CHECK_EQ(app->cur, 144);                                 // and the cursor stays: this is not shift + keys
    sheet_key(7, 60);
    CHECK(step_now() == "60");
    sheet_let_go();
    CHECK_EQ(app->sheet, 0);
    // the lifted note dropped on a chord: only a note of its pitch gives way
    app->cur = 96;
    sheet_hold();
    tap(K_DROP);
    sheet_let_go();
    CHECK(step_now() == "60 64 65 67");
    CHECK_EQ(ed_step_get(&app->st, track, 96, 24, 65 + ED_PITCH, SF_VEL), 80);
    // the sheet left open (held, let go without a change): Lift and the keys work the same until blue is clicked
    sheet_hold();
    sheet_let_go();
    CHECK_EQ(app->sheet_latched, 1);
    sheet_key(0, 53);
    CHECK(step_now() == "53");
    tap(K_LIFT);
    CHECK_EQ(ed_step_count(&app->st, track, 96, 24, ED_ANY), 0);
    key(K_HELP, true);
    shot("31-help-sheet-step");
    key(K_HELP, false);
    click(0);
    CHECK_EQ(app->sheet, 0);

    // a drum part: the sheet is on the cursor's drum, and so is Lift; T4: every drum of the step
    ui_start();
    frames(3);
    track = a_track(app);
    static const unsigned DRUMS[3] = { 60, 55, 53 };         // three drums on the first step, each a blue click
    for (unsigned i = 0; i < 3; ++i) {
        a_part(app)->sel = (u8)DRUMS[i];
        click(0);
    }
    turn(0, 2);
    a_part(app)->sel = 64;                                   // and one on the third
    click(0);
    turn(0, -2);
    a_part(app)->sel = 53;
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);
    unsigned column = ed_step_count(&app->st, track, 0, 24, ED_ANY);
    CHECK_EQ(column, 3);
    CHECK_EQ(ed_step_count(&app->st, track, 0, 24, (int)en_lane(53)), 1);
    sheet_hold();
    CHECK_EQ(sheet_lane(app), (int)en_lane(53));
    tap(K_LIFT);
    CHECK_EQ(ed_step_count(&app->st, track, 0, 24, ED_ANY), column - 1);
    tap(K_DROP);
    CHECK_EQ(ed_step_count(&app->st, track, 0, 24, ED_ANY), column);
    tap(K_T1 + 3);
    CHECK_EQ(sheet_lane(app), ED_ANY);
    shot("30-sheet-all-drums");
    tap(K_LIFT);
    CHECK_EQ(ed_step_count(&app->st, track, 0, 24, ED_ANY), 0);
    // a drum key: that drum on the step, and the sheet is on it; pressed again it stays
    tap(K_T1 + 3);
    sheet_key(4, 57);
    CHECK_EQ(ed_step_count(&app->st, track, 0, 24, ED_ANY), 1);
    CHECK_EQ(sheet_lane(app), (int)en_lane(57));
    sheet_key(4, 57);
    CHECK_EQ(ed_step_count(&app->st, track, 0, 24, (int)en_lane(57)), 1);
    sheet_let_go();
    // the column dropped on another step, in place of that step's drums
    turn(0, 2);
    CHECK_EQ(app->cur, 48);
    CHECK_EQ(ed_step_count(&app->st, track, 48, 24, ED_ANY), 1);
    CHECK(st_find(&app->st, track, 48, 64) >= 0);
    sheet_hold();
    tap(K_DROP);
    sheet_let_go();
    CHECK_EQ(ed_step_count(&app->st, track, 48, 24, ED_ANY), column);
    CHECK(st_find(&app->st, track, 48, 64) < 0);
    CHECK(st_find(&app->st, track, 48, 53) >= 0 && st_find(&app->st, track, 48, 55) >= 0 && st_find(&app->st, track, 48, 60) >= 0);
    // what was lifted from a drum part is not dropped on a synth part
    tap(K_T1 + 1);
    inst = 0;
    app_shown(app, 0, SHOWN_UP);
    frames(1);
    sheet_hold();
    tap(K_DROP);
    CHECK(!strcmp(app->msg, "that was lifted from a drum part"));
    CHECK_EQ(notes_now(), 0);
    CHECK_EQ(a_part(app)->kind, KIND_NONE);                  // and the part is still nobody's
    sheet_let_go();
}

static void test_menu() {
    printf("ui: the menu, the song, the files\n");
    ui_start();
    frames(3);
    click(2);
    CHECK_EQ(app->screen, SCR_MENU);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_STARTER);       // an empty pattern: the fills
    shot("15-menu-pattern");
    turn(3, 2);                                              // a starter groove picked from the list
    CHECK(notes_now() > 4);
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);
    turn(0, 1);                                              // the length is the next row: where it is first wanted
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_BARS);
    turn(0, 1);                                              // euclid: 4 hits over 16 steps of the drum last played
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_EU_HITS);
    a_part(app)->sel = 60;
    turn(3, 1);
    unsigned hits = 0;
    for (unsigned i = 0; i < notes_now(); ++i) hits += st_notes_c(&app->st, a_track(app))[i].pitch == 60;
    CHECK_EQ(hits, 5);
    CHECK_EQ(app->eu_hits, 5);
    turn(0, 3);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_RANDOM);
    click(0);
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    click(2);                                                // a pattern with notes: where it was left
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_RANDOM);

    // the part group
    turn(0, -100);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_KEYS);
    turn(3, 1);
    CHECK_EQ(a_part(app)->keys, KEYS_LEVELS);
    shot("16-menu-part");
    turn(3, -1);
    // the feel group: the grid in the home screen's order, and the swing that is on shift + ochre there
    menu_to(MI_GRID, 1);
    CHECK_EQ(a_grid(app), 24);
    turn(3, 1);
    CHECK_EQ(a_grid(app), 16);
    turn(3, -2);
    CHECK_EQ(a_grid(app), 32);
    turn(3, 1);
    CHECK_EQ(a_grid(app), 24);
    turn(0, 1);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_SWING);
    unsigned swing_was = a_feel(app)->swing;
    turn(3, 4);
    CHECK_EQ(a_feel(app)->swing, swing_was + 4);
    shot("17-menu-feel");
    turn(3, -4);
    // and the length, which is on shift + grey there
    menu_to(MI_BARS, 1);
    unsigned one_bar = notes_now();
    turn(3, 1);
    CHECK_EQ(a_pattern(app)->bars, 2);
    CHECK_EQ(notes_now(), 2 * one_bar);
    turn(3, -1);
    CHECK_EQ(a_pattern(app)->bars, 1);
    turn(0, 100);
    shot("18-menu-project");

    // the song
    click(2);
    app->pick = 2;
    app->pick_ms = host.ms - 1000;
    frames(1);
    CHECK_EQ(app->pj.pattern, 2);
    click(1);
    CHECK(notes_now() > 0);
    click(2);
    turn(0, -100);
    menu_to(MI_SONG_EDIT, 1);
    click(0);
    CHECK_EQ(app->screen, SCR_SONG);
    CHECK_EQ(app->pj.song_len, 0);
    CHECK_EQ(en_song_count(&app->en), 2);
    turn(2, 2);                                              // the first change writes the song out
    CHECK_EQ(app->pj.song_len, 2);
    CHECK_EQ(app->pj.song[0].repeats, 3);
    click(0);                                                // the row again, under itself
    CHECK_EQ(app->pj.song_len, 3);
    CHECK_EQ(app->song_row, 1);
    turn(3, -5);
    CHECK_EQ(app->pj.song[1].transpose, -5);
    tap(K_T1 + 1);
    CHECK_EQ(app->pj.song[1].mutes, 2);
    turn(1, 4);
    CHECK_EQ(app->pj.song[1].pattern, 4);
    shot("19-song");
    tap(K_LIFT);
    CHECK_EQ(app->pj.song_len, 2);
    key(K_HELP, true);
    shot("20-help-song");
    key(K_HELP, false);
    click(2);
    CHECK_EQ(app->screen, SCR_MENU);

    // the print guide and the unit check
    menu_to(MI_GUIDE, 1);
    click(0);
    CHECK_EQ(app->screen, SCR_GUIDE);
    shot("21-print-guide");
    click(2);
    menu_to(MI_CHECK, 1);
    click(0);
    CHECK_EQ(app->screen, SCR_CHECK);
    ticks(3);
    shot("22-unit-check");
    click(2);

    // the files: export, the list, a new project, back to the first, a copy, a delete
    run_ms(2000);
    menu_to(MI_EXPORT, -1);
    click(0);
    frames(2);
    CHECK_EQ(host.files[0].count("song-1-p03.mid"), 1);
    turn(0, -2);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_FILES);
    click(0);
    frames(2);
    CHECK_EQ(app->screen, SCR_FILES);
    CHECK_EQ(files_rows(app), 2);
    shot("23-projects");
    unsigned had = app->st.first[SK_TRACKS];
    click(0);                                                // "+ new project"
    frames(2);
    CHECK(!strcmp(app->name, "song-2"));
    CHECK_EQ(app->st.first[SK_TRACKS], 0);
    CHECK_EQ(app->screen, SCR_HOME);
    click(1);
    run_ms(2000);
    click(2);
    menu_to(MI_FILES, 1);
    click(0);
    frames(2);
    CHECK_EQ(files_rows(app), 3);
    turn(0, 1);
    click(0);                                                // song-1 again
    frames(2);
    CHECK(!strcmp(app->name, "song-1"));
    CHECK_EQ(app->st.first[SK_TRACKS], had);
    click(2);
    click(0);
    frames(2);
    click(1);                                                // a copy of it
    frames(2);
    CHECK(!strcmp(app->name, "song-3"));
    CHECK_EQ(app->st.first[SK_TRACKS], had);
    run_ms(2000);
    CHECK_EQ(host.files[0].count("song-3.skz"), 1);
    click(2);
    click(0);
    frames(2);
    turn(0, 2);
    CHECK(!strcmp(files_row(app, app->files_sel), "song-2.skz"));
    tap(K_LIFT);
    CHECK_EQ(host.files[0].count("song-2.skz"), 1);          // asked first
    tap(K_LIFT);
    frames(2);
    CHECK_EQ(host.files[0].count("song-2.skz"), 0);
    click(2);

    // a .mid file read into the pattern
    menu_to(MI_IMPORT, 1);
    click(0);
    frames(2);
    CHECK_EQ(files_rows(app), 1);
    shot("24-import");
    app->pj.pattern = 9;
    click(0);
    frames(2);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK(st_pattern_notes(&app->st, 9) > 0);
    tap(K_LIFT);
    CHECK_EQ(st_pattern_notes(&app->st, 9), 0);
}

static void test_rows() {
    printf("ui: every row of the menu\n");
    ui_start();
    frames(3);
    click(1);
    click(2);
    // every row can be reached, shown and turned both ways without harm
    turn(0, -100);
    for (unsigned i = 0; i < menu_rows(); ++i) {
        const MenuRow* row = menu_row(app->menu_sel);
        char text[32];
        SkText t;
        tx_start(&t, text, sizeof text);
        menu_value(app, row->id, &t);
        CHECK(strlen(text) < 20);
        CHECK(strlen(row->label) <= 24);
        if (row->id != MI_PARTS) {
            turn(3, 1);
            turn(3, -1);
            turn(3, -1);
            turn(3, 1);
        }
        turn(0, 1);
    }
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_CHECK);
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);

}

// A menu row's value as the menu shows it.
static std::string value_of(unsigned id) {
    char text[32];
    SkText t;
    tx_start(&t, text, sizeof text);
    menu_value(app, id, &t);
    return text;
}

// The leftmost white pixel of a line of the picture between two columns, or -1.
static int first_white(int y, int x0, int x1) {
    for (int x = x0; x < x1; ++x) {
        if (host_pixel(x, y) == WHITE) return x;
    }
    return -1;
}

static void test_quantize() {
    printf("ui: played off the grid, quantize, snap notes to grid\n");
    ui_start();
    frames(3);
    // three drum hits: on the beat, late for the second beat, early for the third
    play(0, 53, true);
    ticks(1);
    play(0, 53, false);
    ticks(104);
    play(2, 55, true);
    ticks(1);
    play(2, 55, false);
    ticks(80);
    play(0, 53, true);
    ticks(1);
    play(0, 53, false);
    ticks(2);
    frames(1);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // each is on its step, and how far from it it was played is kept
    const Note* n = st_notes_c(&app->st, a_track(app));
    CHECK_EQ(notes_now(), 3);
    CHECK_EQ(n[1].start, 96);
    CHECK_EQ(n[1].micro, 9);
    CHECK_EQ(n[2].start, 192);
    CHECK_EQ(n[2].micro, -6);
    // quantize is full to begin with: they are drawn, as they sound, on their steps
    CHECK_EQ(a_feel(app)->tight, 100);
    frames(1);
    int late_y = 100, early_y = 120;                         // the two drums' rows
    CHECK_EQ(first_white(late_y, 120, 220), 149);
    CHECK_EQ(first_white(early_y, 200, 300), 257);
    shot("32-home-quantized");

    // quantize off, in the menu's feel: as played, and drawn so
    click(2);
    menu_to(MI_TIGHT, 1);
    CHECK(value_of(MI_TIGHT) == "100%");
    turn(3, -10);
    CHECK(value_of(MI_TIGHT) == "50%");
    turn(3, -10);
    CHECK_EQ(a_feel(app)->tight, 0);
    CHECK(value_of(MI_TIGHT) == "off: as played");
    shot("33-menu-quantize-off");
    click(2);
    frames(1);
    CHECK_EQ(first_white(late_y, 120, 220), 149 + 10);       // 9 pulses late: 10 pixels
    CHECK_EQ(first_white(early_y, 200, 300), 257 - 6);       // 6 early
    CHECK_EQ(first_white(early_y, 41, 120), 41);             // the one on the beat stays
    shot("34-home-as-played");

    // snap notes to grid: on their steps for good, whatever quantize says
    click(2);
    menu_to(MI_SNAP, 1);
    CHECK(value_of(MI_SNAP) == "to 1/16");
    click(3);
    CHECK(!strcmp(app->msg, "snapped 2 notes to 1/16"));
    shot("35-menu-snapped");
    key(K_HELP, true);                                       // Help says what the two rows are
    shot("36-help-menu");
    key(K_HELP, false);
    frames(1);
    CHECK_EQ(app->help, 0);
    n = st_notes_c(&app->st, a_track(app));
    CHECK_EQ(notes_now(), 3);
    CHECK_EQ(n[1].start, 96);
    CHECK_EQ(n[1].micro, 0);
    CHECK_EQ(n[2].micro, 0);
    CHECK_EQ(a_feel(app)->tight, 0);
    click(0);                                                // and again, with the other knob: nothing left to do
    CHECK(!strcmp(app->msg, "every note is on the grid"));
    click(2);
    frames(1);
    CHECK_EQ(first_white(late_y, 120, 220), 149);
    CHECK_EQ(first_white(early_y, 200, 300), 257);
    // Lift: as played again, the one step back the snap took; Drop: snapped
    tap(K_LIFT);
    n = st_notes_c(&app->st, a_track(app));
    CHECK_EQ(n[1].micro, 9);
    CHECK_EQ(n[2].micro, -6);
    CHECK_EQ(first_white(late_y, 120, 220), 149 + 10);
    tap(K_DROP);
    CHECK_EQ(st_notes_c(&app->st, a_track(app))[1].micro, 0);

    // the row's knob picks the grid it snaps to: a hit between two steps of a wider grid goes to the later one,
    // and where that drum already has a hit, the louder of the two stays
    Note between;
    memset(&between, 0, sizeof between);
    between.start = 72;
    between.len = 24;
    between.pitch = 55;
    between.vel = 60;
    between.chance = 100;
    st_insert(&app->st, a_track(app), &between);
    click(2);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_SNAP);          // the menu opens where it was left
    turn(3, -2);
    CHECK(value_of(MI_SNAP) == "to 1/8");
    CHECK(value_of(MI_GRID) == "1/8");
    click(3);
    CHECK(!strcmp(app->msg, "snapped 1 note to 1/8"));
    n = st_notes_c(&app->st, a_track(app));
    CHECK_EQ(notes_now(), 3);
    CHECK_EQ(n[1].start, 96);
    CHECK_EQ(n[1].vel, 100);
    // a part with no notes says so
    click(2);
    tap(K_LIFT, 1);
    CHECK_EQ(notes_now(), 0);
    click(2);                                                // an empty part: the menu opens at the fills, further down
    menu_to(MI_SNAP, -1);
    click(3);
    CHECK(!strcmp(app->msg, "no notes here to snap"));
    click(2);
}

static void test_count_in() {
    printf("ui: REC, PLAY and the count-in, on a drum part and on a synth part; a part of the other instrument\n");
    const unsigned RED = PORT_RGB(0xe5, 0x48, 0x27), MID = PORT_RGB(0x6a, 0x6e, 0x72);
    ui_start();
    frames(3);
    // an empty part: the hints name REC and PLAY. REC by itself starts nothing: it asks that the next start records,
    // and the screen says what PLAY will do
    CHECK_EQ(app->count_in, COUNT_EMPTY);
    CHECK(a_counts_in(app));
    shot("37-home-count-hint");
    unsigned hint = painted(40, 50, 472, 174, RED);
    CHECK(hint > 100);                                       // REC's line among the hints
    tap(K_REC);
    CHECK_EQ(a_asked(app), ASK_REC);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(host.notes.size(), 0);
    shot("37b-home-rec-ready");
    CHECK(painted(40, 50, 472, 174, RED) > 100);             // the line says what PLAY does now
    CHECK(painted(40, 50, 472, 174, RED) != hint);
    // PLAY: the unit starts its tape, and with it a bar is counted in before the loop
    tap(K_PLAY);
    CHECK(tape_on);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(a_asked(app), 0);
    CHECK_EQ(app->en.count_left, 383);
    CHECK(rig_begun(0, true) == "0:60:120");                 // the bar's first beat, on the drum the part stands on
    shot("38-home-count-1");
    CHECK_EQ(painted(152, 66, 328, 67, RED), 176);           // the count's box, in the middle of the grid
    CHECK(painted(160, 70, 320, 135, WHITE) > 200);          // its beat, large
    CHECK_EQ(painted(202, 141, 218, 147, RED), 96);          // a mark for each beat: the first is lit,
    CHECK_EQ(painted(222, 141, 278, 147, RED), 0);           // the other three not yet
    CHECK_EQ(painted(44, 50, 150, 174, WHITE), 0);           // and the hints have made way
    ticks(200);
    shot("39-home-count-3");
    CHECK_EQ(painted(202, 141, 258, 147, RED), 3 * 96);
    CHECK_EQ(painted(262, 141, 278, 147, RED), 0);
    // a key tried while it counts is heard, not written
    play(0, 53, true);
    ticks(1);
    play(0, 53, false);
    ticks(1);
    CHECK_EQ(notes_now(), 0);
    CHECK_EQ(a_part(app)->kind, KIND_NONE);
    ticks(384 - 203);
    frames(1);
    CHECK_EQ(app->en.count_left, 0);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.grp[0].pos, 0);
    CHECK_EQ(painted(152, 66, 328, 67, RED), 0);             // the count is through: its box is gone
    CHECK(rig_begun(0) == "0:60 96:60 192:60 200:53 288:60");
    // the loop runs and records: what is played now is written, on a drum part. The screen says so: the orange
    // knob's label, and the line that runs across the grid is red
    ticks(96);
    play(2, 55, true);
    ticks(1);
    play(2, 55, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), 1);
    CHECK_EQ(st_notes_c(&app->st, a_track(app))[0].start, 96);
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);
    CHECK(a_recording(app));
    shot("38b-home-recording");
    int head = 40 + (int)((app->en.grp[0].pos * ((432u << 16) / 384u)) >> 16);
    CHECK_EQ(painted(head, 48, head + 2, 176, RED), 256);
    tap(K_STOP);                                             // STOP is the unit's while the tape runs: the tape stops, and the loop with it
    CHECK(!tape_on);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK(!a_recording(app));

    // a part that holds notes: REC, then PLAY, records with no count. REC again while it plays: recording off, and
    // the loop and the tape play on
    CHECK(!a_counts_in(app));
    tap(K_REC);
    shot("38a-home-rec-ready-notes");
    CHECK(painted(40, 179, 440, 195, RED) > 100);            // under the grid, since the notes have its room: what PLAY does now
    tap(K_PLAY);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.count_left, 0);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(painted(40, 179, 440, 195, RED), 0);
    ticks(20);
    tap(K_REC);
    ticks(1);
    frames(1);
    CHECK(tape_on);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->en.grp[0].pos, 22);
    CHECK(!a_recording(app));
    shot("38c-home-playing-not-recording");
    head = 40 + (int)((app->en.grp[0].pos * ((432u << 16) / 384u)) >> 16);
    CHECK_EQ(painted(head, 48, head + 2, 176, RED), 0);      // the line is white again
    CHECK_EQ(painted(head, 48, head + 2, 176, WHITE), 256);
    play(2, 55, true);                                       // played along now: heard, not written
    ticks(1);
    play(2, 55, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), 1);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // the orange click: the count-in's row of the menu, with how to ask for a count by hand said under it. Always:
    // a start that records then counts in before a part with notes too
    click(3);
    ticks(2);
    CHECK_EQ(app->screen, SCR_MENU);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_COUNT);
    CHECK_EQ(app->en.running, 0);
    CHECK(!strcmp(app->msg, "shift + click orange: count in at PLAY"));
    CHECK(!strcmp(menu_row(app->menu_sel)->label, "rec counts in"));
    CHECK(value_of(MI_COUNT) == "on an empty part");
    shot("40a-menu-count-in-opened");
    turn(3, 1);
    CHECK(value_of(MI_COUNT) == "always");
    turn(3, 1);
    CHECK_EQ(app->count_in, COUNT_ALWAYS);
    frames(150);                                             // the row's own hint again
    shot("40-menu-count-in");
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK(a_counts_in(app));
    unsigned at = tick_count;
    size_t from = host.notes.size();
    tap(K_REC);
    tap(K_PLAY);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.count_left, 383);
    CHECK(rig_begun(from, true) == std::to_string(at) + ":55:120");   // on the drum last hit
    shot("41-home-count-over-notes");
    CHECK_EQ(painted(152, 66, 328, 67, RED), 176);
    key(K_HELP, true);
    shot("42-help-home-counting");
    key(K_HELP, false);
    frames(1);
    tap(K_PLAY);                                             // PLAY and REC change nothing while it counts
    tap(K_REC);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.count_left, 382);
    tap(K_STOP);                                             // STOP: the tape stops, and the count is called off
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(app->en.count_left, 0);
    CHECK_EQ(notes_now(), 1);
    // it is the unit's setting, kept with its others: there again after the unit was off
    CHECK_EQ(host.files[1].count("sekwenz.cfg"), 1);
    CHECK_EQ((unsigned char)host.files[1]["sekwenz.cfg"][33], COUNT_ALWAYS + 1);
    run_ms(2500);
    ui_start(true);
    frames(4);
    CHECK_EQ(app->count_in, COUNT_ALWAYS);
    CHECK_EQ(notes_now(), 1);
    // a settings file from before there was a count-in: on an empty part
    host.files[1]["sekwenz.cfg"][33] = 0;
    ui_start(true);
    frames(4);
    CHECK_EQ(app->count_in, COUNT_EMPTY);

    // off: on an empty part too the loop records from the tape's first pulse, as on a part with notes. A click on
    // the row goes through the three.
    click(3);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_COUNT);
    click(3);
    CHECK(value_of(MI_COUNT) == "always");
    click(3);
    CHECK(value_of(MI_COUNT) == "off");
    click(2);
    tap(K_T1 + 1);
    CHECK_EQ(app->pj.part, 1);
    CHECK_EQ(notes_now(), 0);
    CHECK(!a_counts_in(app));
    frames(150);
    shot("43-home-count-off");                               // the hints name REC and PLAY, and no count
    tap(K_REC);
    tap(K_PLAY);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.count_left, 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // shift + the orange click asks for a count whatever the setting says: the next PLAY counts a bar in, and the
    // loop records after it. Nothing starts before PLAY; the same click again takes it back
    click(3, 1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), ASK_REC | ASK_COUNT);
    shot("43a-home-count-asked");
    key(K_SHIFT, true);                                      // Help, with shift + the click named for what it does now
    key(K_HELP, true);
    shot("42b-help-home-count-asked");
    key(K_HELP, false);
    key(K_SHIFT, false);
    frames(1);
    click(3, 1);
    CHECK_EQ(a_asked(app), 0);
    tap(K_PLAY);                                             // taken back: PLAY plays, and nothing is counted or recorded
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->en.count_left, 0);
    click(3, 1);                                             // while the tape runs there is no bar to count in before it
    CHECK(!strcmp(app->msg, "the tape runs: STOP, then count in"));
    CHECK_EQ(a_asked(app), 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    click(3, 1);
    tap(K_PLAY);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.count_left, 383);
    CHECK_EQ(a_asked(app), 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(app->en.count_left, 0);
    CHECK_EQ(notes_now(), 0);
    click(2);                                                // an empty part: the menu opens further down, at the fills
    menu_to(MI_COUNT, -1);
    click(0);                                                // blue's click sets it too
    CHECK(value_of(MI_COUNT) == "on an empty part");
    click(2);

    // the same on the synth: the count on the note the part stands on, its first beat an octave up
    inst = 0;
    app_shown(app, 0, SHOWN_UP);
    frames(1);
    CHECK(a_counts_in(app));
    at = tick_count;
    from = host.notes.size();
    tap(K_REC);
    tap(K_PLAY);
    ticks(384);
    frames(1);
    CHECK_EQ(app->en.count_left, 0);
    CHECK(rig_begun(from, true) == std::to_string(at) + ":72:120 " + std::to_string(at + 96) + ":60:80 " + std::to_string(at + 192) + ":60:80 " +
                                       std::to_string(at + 288) + ":60:80");
    play(7, 60, true);
    ticks(30);
    play(7, 60, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), 1);
    CHECK_EQ(st_notes_c(&app->st, a_track(app))[0].start, 0);
    CHECK_EQ(st_notes_c(&app->st, a_track(app))[0].len, 30);
    CHECK_EQ(a_part(app)->kind, KIND_SYNTH);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // no count where the keys would not be recorded: the step sheet up, the part's recording off
    tap(K_T1 + 2);
    CHECK_EQ(notes_now(), 0);
    CHECK(a_counts_in(app));
    click(0, 1);                                             // shift + blue click: the sheet, and it stays
    CHECK_EQ(app->sheet, 1);
    CHECK(!a_counts_in(app));
    tap(K_REC);
    tap(K_PLAY);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.count_left, 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    click(3);                                                // with the sheet up the orange click does nothing, with shift or without
    click(3, 1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->sheet, 1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), 0);
    click(0);
    CHECK_EQ(app->sheet, 0);
    CHECK(a_counts_in(app));
    a_part(app)->record = 0;
    CHECK(!a_counts_in(app));
    tap(K_REC);                                              // REC on a part that takes no notes: it says why, and nothing is asked
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), 0);
    CHECK(!strcmp(app->msg, "this part's recording is off (menu)"));
    app->msg[0] = 0;
    click(3, 1);                                             // shift + the orange click there: the same, for a count is for recording
    CHECK_EQ(a_asked(app), 0);
    CHECK(!strcmp(app->msg, "this part's recording is off (menu)"));
    tap(K_PLAY);                                             // PLAY there: the loop plays with the tape, and that is all
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->en.count_left, 0);
    tap(K_REC);                                              // REC while it plays: said again, and it goes on playing only
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.rec, 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    a_part(app)->record = 1;

    // a part of the other instrument: no count, and the screen names both ways on. Part 1 is the drum's, part 2
    // the synth's, parts 3 and 4 are free.
    tap(K_T1);
    frames(1);
    CHECK_EQ(a_part(app)->kind, KIND_DRUM);
    CHECK(!a_counts_in(app));
    tap(K_REC);                                              // REC says whose part it is
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), 0);
    CHECK(!strcmp(app->msg, "a drum part: it records on the drum"));
    frames(150);
    CHECK_EQ(a_part_for(app, 0), 1);                         // for the synth: its own part
    CHECK_EQ(a_part_for(app, 1), 0);
    shot("44-home-drum-part-on-synth");
    CHECK_EQ(painted(20, 76, 460, 77, MID) > 300, 1);        // the box that says so
    app->pj.part_of[1].kind = KIND_NONE;                     // no synth part yet: the first free one
    CHECK_EQ(a_part_for(app, 0), 1);
    app->pj.part_of[1].kind = KIND_DRUM;
    CHECK_EQ(a_part_for(app, 0), 2);
    app->pj.part_of[2].kind = app->pj.part_of[3].kind = KIND_DRUM;   // every part the drum's: none for the synth
    CHECK_EQ(a_part_for(app, 0), -1);
    shot("45-home-no-part-free");
    app->pj.parts = 8;                                       // eight parts: the fifth is free
    CHECK_EQ(a_part_for(app, 0), 4);
    shot("46-home-part-behind-shift");
    app->pj.parts = 4;
    app->pj.part_of[1].kind = KIND_SYNTH;
    app->pj.part_of[2].kind = app->pj.part_of[3].kind = KIND_NONE;
    inst = 1;
    app_shown(app, 1, SHOWN_UP);
    frames(1);
    CHECK(!a_counts_in(app));                                // on the drum again: its part holds a note, so it plays at once
    tap(K_T1 + 1);                                           // the synth's part, on the drum
    CHECK(!a_counts_in(app));
    CHECK_EQ(a_part_for(app, 1), 0);
    shot("47-home-synth-part-on-drum");
    tap(K_T1);
}

// The part shown (the first, a drum part with notes) is on the tape: no change to it is taken, each said why, and
// the screen shows it. Then it is freed by hand, from the menu's row.
static void print_kept() {
    const unsigned OCHRE_DIM = PORT_RGB(0x8a, 0x65, 0x3c);
    const char* why = "on tape: lift the tape, or menu > print";
    unsigned had = notes_now();
    CHECK(had > 4);
    CHECK(a_on_tape(app));
    CHECK(!a_can_record(app));
    frames(150);
    shot("26e-home-on-tape");
    CHECK(painted(41, 50, 471, 174, OCHRE) + painted(41, 50, 471, 174, OCHRE_DIM) > 40);   // its notes, in the tape's colour
    CHECK_EQ(painted(41, 50, 471, 174, WHITE), 0);
    CHECK_EQ(painted(109, 200, 114, 205, OCHRE), 25);        // and a mark on its tab
    // a note at the cursor, a starter groove, the part cleared, a key written at the step
    turn(0, 2);
    click(0);
    CHECK_EQ(notes_now(), had);
    CHECK(!strcmp(app->msg, why));
    CHECK_EQ(app->kept, 1);
    app->msg[0] = 0;
    click(1);
    CHECK_EQ(notes_now(), had);
    CHECK(!strcmp(app->msg, why));
    app->msg[0] = 0;
    key(K_SHIFT, true);
    tap(K_LIFT, 1);
    key(K_SHIFT, false);
    frames(1);
    CHECK_EQ(notes_now(), had);
    CHECK(!strcmp(app->msg, why));
    app->msg[0] = 0;
    play(5, 58, true, 1);
    ticks(1);
    play(5, 58, false, 1);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), had);
    CHECK(!strcmp(app->msg, why));
    // played without shift: heard, and no loop of its own starts to record it
    size_t from = host.notes.size();
    play(5, 58, true);
    ticks(1);
    play(5, 58, false);
    ticks(1);
    frames(1);
    CHECK(host.notes.size() > from);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(notes_now(), had);
    // its feel and its steps: the swing, a step's velocity
    unsigned swing = a_feel(app)->swing;
    app->msg[0] = 0;
    shift_turn(1, 3);
    CHECK_EQ(a_feel(app)->swing, swing);
    CHECK(!strcmp(app->msg, why));
    const Note* notes = st_notes_c(&app->st, a_track(app));
    app->cur = notes[0].start;
    a_part(app)->sel = notes[0].pitch;
    unsigned vel = notes[0].vel;
    click(0, 1);                                             // the step's sheet: it opens and shows, and its knobs change nothing
    CHECK_EQ(app->sheet, 1);
    app->msg[0] = 0;
    turn(0, -3);
    CHECK_EQ(st_notes_c(&app->st, a_track(app))[0].vel, vel);
    CHECK(!strcmp(app->msg, why));
    click(0);
    CHECK_EQ(app->sheet, 0);
    // the pattern's own: its bars, and every part of it at once. Those say whose part keeps it
    unsigned bars = a_pattern(app)->bars;
    app->msg[0] = 0;
    shift_turn(2, 1);
    CHECK_EQ(a_pattern(app)->bars, bars);
    CHECK(!strcmp(app->msg, "part 1 is on tape: the pattern stays"));
    tap(K_T1 + 1);                                           // another part of the pattern is free as ever
    CHECK(!a_on_tape(app));
    CHECK(a_can_record(app));
    turn(0, 1);
    click(0);
    CHECK_EQ(notes_now(), 1);
    click(0);
    CHECK_EQ(notes_now(), 0);
    click(2);                                                // the menu, where it was left: no change was refused on this part
    CHECK(menu_row(app->menu_sel)->id != MI_UNLOCK);
    menu_to(MI_CLEAR, 1);
    click(0);
    CHECK(!strcmp(app->msg, "part 1 is on tape: the pattern stays"));
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    tap(K_T1);
    CHECK_EQ(notes_now(), had);
    // nothing of it was changed, so it is still what the tape holds
    CHECK_EQ(app->pj.printed, 1);
    CHECK_EQ(a_pattern(app)->printed, 1);
    // the grey click after a change was refused: the menu, on the row that frees the part
    app->msg[0] = 0;
    click(0);
    CHECK(!strcmp(app->msg, why));
    click(2);
    CHECK_EQ(app->screen, SCR_MENU);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_UNLOCK);
    CHECK(value_of(MI_UNLOCK) == "yes: click frees");
    frames(150);
    shot("26f-menu-on-tape");
    click(0);
    CHECK(!strcmp(app->msg, "free to change: the tape stays as is"));
    CHECK(value_of(MI_UNLOCK) == "no");
    CHECK_EQ(a_pattern(app)->printed, 0);
    CHECK_EQ(app->pj.printed, 0);                            // and it is to print again
    app->msg[0] = 0;
    click(0);                                                // again: nothing to free
    CHECK(!strcmp(app->msg, "this part is not on the tape here"));
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK(!a_on_tape(app));
    frames(150);
    frames(1);
    CHECK_EQ(painted(41, 50, 471, 174, OCHRE) + painted(41, 50, 471, 174, OCHRE_DIM), 0);
    CHECK_EQ(painted(109, 200, 114, 205, OCHRE), 0);
    app->pj.printed = 1;                                     // as the print guide had it, for what follows
    app->cur = 0;
}

static void test_print() {
    printf("ui: printing, the record key, the badge; a printed part is kept as it is until the tape is lifted\n");
    const unsigned RED = PORT_RGB(0xe5, 0x48, 0x27);
    // a unit whose owner put the keys' setup off: REC, PLAY and STOP are the tape's on every screen, and sekwenz
    // works the record key out for itself when a print starts. The tape's clock is handed over by hand here.
    ui_start(false, false);
    unit_play = unit_stop = NO_KEY;
    frames(3);
    CHECK_EQ(app->screen, SCR_KEYS);
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->keys_later, 1);
    click(1);
    CHECK_EQ(app->rec_key, 255);
    // on the tape screen: REC held, then PLAY; the tape starts
    page_mode = MODE_TAPE;
    page_mine = 0;
    key(58, true);
    CHECK_EQ(app->en.rec_held, 0);
    key(59, true);
    CHECK_EQ(app->en.rec_held, 1);
    ticks(1, EN_CLOCK_TAPE, 1);
    key(59, false);
    frames(1);
    CHECK_EQ(app->en.printing, 1);
    CHECK_EQ(app->rec_key, 58);
    CHECK_EQ(app->play_key, 59);
    CHECK_EQ(app->badge, BADGE_PRINTING);
    ticks(200, EN_CLOCK_TAPE);
    frames(1);
    host_clear_screen();
    shot("25-badge-printing");
    CHECK(host_pixel(330, 10) != 0 || host_pixel(322, 4) != 0);
    CHECK_EQ(host_pixel(10, 100), 0);                        // only the badge is painted over the tape screen
    key(58, false);
    ticks(300, EN_CLOCK_TAPE);
    frames(1);
    CHECK_EQ(app->en.done, 1);
    CHECK_EQ(app->badge, BADGE_DONE);
    CHECK_EQ(app->pj.printed, 1);
    CHECK_EQ(a_pattern(app)->printed, 1);                    // the part of this pattern is on the tape: kept as it is from now on
    CHECK_EQ(app->pj.pat[1].printed, 0);                     // the print did not go through the others
    host_clear_screen();
    shot("26-badge-done");
    {   // its widest line, the next part with its instrument and sound, stays inside the badge
        Part was = app->pj.part_of[1];
        app->pj.part_of[1].kind = KIND_SYNTH;
        app->pj.part_of[1].sound = 8;
        host_clear_screen();
        shot("26c-badge-next");
        CHECK(host_pixel(475, 6) != 0);
        for (int y = 6; y < 42; ++y) {
            CHECK_EQ(host_pixel(475, y), host_pixel(475, 6));   // the frame's right edge, whole
            CHECK_EQ(host_pixel(473, y), 0);                    // and clear of the letters
            CHECK_EQ(host_pixel(477, y), 0);
        }
        app->pj.part_of[1] = was;
    }
    ticks(2, EN_CLOCK_OWN);
    frames(1);
    // the tape's track keys bring the part up
    tap(K_T1 + 1);
    CHECK_EQ(app->pj.part, 1);
    tap(K_T1);
    // the record key is remembered: alone it is enough from now on, and across a start
    run_ms(100);
    key(58, true);
    CHECK_EQ(app->en.rec_held, 1);
    key(58, false);
    CHECK_EQ(app->en.rec_held, 0);
    // held on the tape screen while no tick comes (the sequencer is off for that instrument): the screen says so
    {
        unsigned was_mode = page_mode, was_mine = page_mine;
        page_mode = MODE_TAPE;
        page_mine = 0;
        run_ms(50);
        key(58, true);
        run_ms(600);
        CHECK_EQ(app->asleep, 0);                            // ticks come: nothing to say
        frames(20);
        CHECK_EQ(app->asleep, 0);                            // 320 ms without one: not yet
        frames(10);
        CHECK_EQ(app->asleep, 1);
        host_clear_screen();
        frames(1);
        shot("26b-badge-asleep");
        CHECK(host_pixel(322, 4) != 0);
        CHECK_EQ(host_pixel(10, 100), 0);
        run_ms(50);
        CHECK_EQ(app->asleep, 0);                            // a tick again: gone
        key(58, false);
        frames(40);
        CHECK_EQ(app->asleep, 0);                            // and not without the key
        page_mode = was_mode;
        page_mine = was_mine;
    }
    run_ms(2500);
    ui_start(true, false);
    unit_play = unit_stop = NO_KEY;
    frames(4);
    CHECK_EQ(app->rec_key, 58);
    CHECK_EQ(app->play_key, 59);
    CHECK_EQ(app->stop_key, 255);                            // never shown: the three are not sekwenz's
    CHECK_EQ(app->screen, SCR_HOME);                         // and the setup, put off, stays away
    CHECK_EQ(app->pj.printed, 1);
    CHECK_EQ(a_pattern(app)->printed, 1);                    // what is on the tape is kept in the project's file
    print_kept();
    // the part is free again: a change to it is taken, and it is no longer what is on the tape
    turn(0, 2);
    click(0);
    CHECK_EQ(app->pj.printed, 0);
    // the keys forgotten (the unit check's blue click): learned again, whatever their numbers are
    click(2);
    for (unsigned i = 0; i < menu_rows() && menu_row(app->menu_sel)->id != MI_CHECK; ++i) turn(0, 1);
    click(0);
    CHECK_EQ(app->screen, SCR_CHECK);
    click(0);
    CHECK_EQ(app->rec_key, 255);
    click(2);
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    // a key that plays a note held, and then another key: neither is taken for the record key
    key(24, true);
    play(3, 56, true);
    key(33, true);
    CHECK_EQ(app->cand_rec, 255);
    CHECK_EQ(app->en.rec_held, 0);
    key(33, false);
    play(3, 56, false);
    key(24, false);
    ticks(2, EN_CLOCK_OWN);
    frames(1);
    // two keys, long before the tape starts: not learned from; right before it: learned
    key(33, true);
    key(34, true);
    CHECK_EQ(app->cand_rec, 33);
    key(34, false);
    run_ms(2600);
    ticks(1, EN_CLOCK_TAPE, 1);
    frames(1);
    CHECK_EQ(app->en.printing, 1);                           // held at the start, it still prints
    CHECK_EQ(app->rec_key, 255);                             // but it is not kept as the record key
    key(33, false);
    ticks(2, EN_CLOCK_OWN);
    frames(1);
    key(33, true);
    key(34, true);
    ticks(1, EN_CLOCK_TAPE, 1);
    frames(1);
    CHECK_EQ(app->rec_key, 33);
    CHECK_EQ(app->play_key, 34);
    key(34, false);
    key(33, false);
    ticks(2, EN_CLOCK_OWN);
    frames(1);
    turn(0, 1);
    click(0);
    // without the record key the menu's switch prints the next tape start
    click(2);
    turn(0, -200);                                           // the menu opens where it was left: from its top
    for (unsigned i = 0; i < menu_rows() && menu_row(app->menu_sel)->id != MI_ARM; ++i) turn(0, 1);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_ARM);
    click(0);
    CHECK_EQ(app->en.arm_print, 1);
    shot("27-menu-print");
    ticks(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(app->en.printing, 1);
    ticks(2, EN_CLOCK_OWN);
    frames(1);
    CHECK_EQ(a_pattern(app)->printed, 0);                    // a print stopped before its end: nothing of it is kept
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);

    // Lift on the tape's screen: the unit takes what the tape's track holds, so what was printed to that track is
    // free again. Which track the tape stands on is not a pack's to read: sekwenz goes by the T keys it has seen
    // pick one on the tape's screen. None was seen yet: the tape stands on the track it started on, whichever that
    // is, and the print is on that one
    unsigned had = notes_now();
    auto own_page = [&]() {
        page_mode = MODE_SEQ;
        page_mine = 1;
        frames(1);
    };
    auto tape_screen = [&]() {
        page_mode = MODE_TAPE;
        page_mine = 0;
        frames(1);
    };
    auto print_starts = [&]() {                              // armed by the menu's switch on sekwenz's page; the tape started with its screen up
        own_page();
        click(2);
        turn(0, -200);
        menu_to(MI_ARM, 1);
        click(0);
        CHECK_EQ(app->en.arm_print, 1);
        click(2);
        CHECK_EQ(app->screen, SCR_HOME);
        tape_screen();
        ticks(1, EN_CLOCK_TAPE, 1);
        frames(1);
        CHECK_EQ(app->en.printing, 1);
    };
    auto print_ends = [&]() {                                // the pass through, and the tape stopped
        ticks(500, EN_CLOCK_TAPE);
        frames(1);
        CHECK_EQ(app->en.done, 1);
        ticks(2, EN_CLOCK_OWN);
        frames(1);
    };
    auto untold = [&]() {                                    // no badge says that a part was freed, or kept
        return app->badge != (u8)BADGE_FREED && app->badge != (u8)BADGE_KEPT;
    };
    CHECK_EQ(app->en.tape_track, TRACK_START);
    CHECK_EQ(app->pj.on_track[0], TRACK_NONE);
    print_starts();
    print_ends();
    CHECK_EQ(a_pattern(app)->printed, 1);
    CHECK_EQ(app->pj.printed, 1);
    CHECK_EQ(app->pj.on_track[0], TRACK_START);
    print_starts();                                          // a part on the tape prints again as it is. Lift while it prints
    tap(K_LIFT);                                             // is the tape's business alone: the part stays kept
    CHECK_EQ(a_pattern(app)->printed, 1);
    CHECK(untold());
    ticks(2, EN_CLOCK_OWN);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_pattern(app)->printed, 1);
    own_page();
    tap(K_LIFT);                                             // on sekwenz's page Lift is its own (a step back), and frees nothing
    CHECK_EQ(a_pattern(app)->printed, 1);
    CHECK_EQ(notes_now(), had);                              // and there is no step back to before a print
    turn(0, 1);
    click(0);
    CHECK_EQ(notes_now(), had);
    CHECK(!strcmp(app->msg, "on tape: lift the tape, or menu > print"));
    tape_screen();
    tap(K_LIFT);                                             // the track the tape has stood on all along: the print is gone from it
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->pj.printed, 0);
    CHECK_EQ(app->pj.on_track[0], TRACK_NONE);
    CHECK_EQ(app->badge, BADGE_FREED);
    CHECK_EQ(app->badge_part, 0);
    CHECK_EQ(app->badge_more, 0);
    host_clear_screen();
    shot("27b-badge-freed");
    CHECK(host_pixel(330, 10) != 0 || host_pixel(322, 4) != 0);
    CHECK_EQ(host_pixel(10, 100), 0);                        // only the badge is painted over the tape screen
    CHECK_EQ(painted(300, 0, 480, 48, RED), 0);
    frames(320);                                             // it goes by itself
    CHECK_EQ(app->badge, BADGE_NONE);
    own_page();
    turn(0, 1);
    click(0);                                                // free: the change is taken
    CHECK(notes_now() != had);
    click(0);
    CHECK_EQ(notes_now(), had);

    // The tape's track picked by its T key, and the part printed to it. On sekwenz's page the T keys pick a part
    // and leave the tape where it stands, so the part shown and the tape's track are two things: the first part
    // goes to the tape's second track
    tape_screen();
    tap(K_T1 + 1);
    CHECK_EQ(app->en.tape_track, 2);
    CHECK_EQ(app->pj.part, 1);                               // there the part follows the track
    own_page();
    tap(K_T1);
    CHECK_EQ(app->pj.part, 0);
    CHECK_EQ(app->en.tape_track, 2);
    print_starts();
    print_ends();
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK_EQ(app->pj.on_track[0], 2);
    CHECK_EQ(app->badge, BADGE_DONE);
    tap(K_T1 + 2);                                           // the tape's third track lifted: nothing of sekwenz's is on it
    CHECK_EQ(app->en.tape_track, 3);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK(untold());
    tap(K_T1 + 1);                                           // its second track again, and on sekwenz's page another part shown:
    own_page();                                              // the Lift is the second track's, and frees what is on that one
    tap(K_T1 + 2);
    CHECK_EQ(app->pj.part, 2);
    CHECK_EQ(app->en.tape_track, 2);
    tape_screen();
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->pj.on_track[0], TRACK_NONE);
    CHECK_EQ(app->badge, BADGE_FREED);
    CHECK_EQ(app->badge_part, 0);                            // the part that was freed, not the one shown
    CHECK_EQ(app->badge_more, 0);
    // and the other way round: the printed part is the one shown, and the tape stands on a track that holds
    // nothing of it. That Lift frees nothing
    own_page();
    tap(K_T1);
    print_starts();
    print_ends();
    CHECK_EQ(app->pj.on_track[0], 2);
    tap(K_T1);
    CHECK_EQ(app->en.tape_track, 1);
    CHECK_EQ(app->pj.part, 0);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK(a_on_tape(app));
    CHECK(untold());
    CHECK(value_of(MI_UNLOCK) == "on T2: click frees");      // the menu's row says where it is
    // which track the tape stands on is not known (a T key with shift there: whether the unit follows it is not
    // known): the part stays kept, and the badge says what frees it
    key(K_SHIFT, true);
    tap(K_T1 + 1, 1);
    key(K_SHIFT, false);
    frames(1);
    CHECK_EQ(app->en.tape_track, TRACK_LOST);
    CHECK_EQ(app->pj.part, 0);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK_EQ(app->badge, BADGE_KEPT);
    CHECK_EQ(app->badge_part, 0);
    CHECK_EQ(app->badge_more, 2);                            // its track is known: that track's T key, then Lift
    host_clear_screen();
    shot("27d-badge-kept");
    CHECK(host_pixel(330, 10) != 0 || host_pixel(322, 4) != 0);
    CHECK_EQ(host_pixel(10, 100), 0);
    frames(320);
    CHECK_EQ(app->badge, BADGE_NONE);
    tap(K_T1 + 1);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->badge, BADGE_FREED);
    // a T key while a print records: the unit may not follow it, so the track is not known from there on, and
    // neither is the one this print is on. No Lift is known to be that part's: the menu's row frees it
    own_page();
    tap(K_T1);
    print_starts();
    tap(K_T1 + 2);
    CHECK_EQ(app->en.tape_track, TRACK_LOST);
    CHECK_EQ(app->pj.part, 0);                               // and the part printed stays the part shown
    print_ends();
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK_EQ(app->pj.on_track[0], TRACK_LOST);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK_EQ(app->badge, BADGE_KEPT);
    CHECK_EQ(app->badge_more, 0);                            // no track's T key would do
    host_clear_screen();
    shot("27e-badge-kept-menu");
    tap(K_T1);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 1);
    CHECK_EQ(app->badge, BADGE_KEPT);
    CHECK_EQ(app->badge_more, 0);
    own_page();
    CHECK(value_of(MI_UNLOCK) == "yes: click frees");
    turn(0, 1);
    click(0);
    CHECK_EQ(notes_now(), had);
    click(2);
    CHECK_EQ(menu_row(app->menu_sel)->id, MI_UNLOCK);
    click(0);
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->pj.on_track[0], TRACK_NONE);
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    // the menu's row frees the pattern shown alone: the part is still on its track while another pattern has it
    sk_pattern_open(&app->pj, 3);
    app->pj.pat[0].printed = app->pj.pat[3].printed = 0x01;
    app->pj.on_track[0] = 2;
    a_unlock(app, 1, 0);
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->pj.pat[3].printed, 1);
    CHECK_EQ(app->pj.on_track[0], 2);
    // two parts printed to one track: its Lift frees both, in every pattern
    app->pj.pat[0].printed = 0x03;
    app->pj.on_track[1] = 2;
    app->pj.on_track[2] = 4;
    app->pj.pat[3].printed = 0x05;
    tape_screen();
    tap(K_T1 + 1);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->pj.pat[3].printed, 0x04);                  // the part on the fourth track stays
    CHECK_EQ(app->pj.on_track[0], TRACK_NONE);
    CHECK_EQ(app->pj.on_track[1], TRACK_NONE);
    CHECK_EQ(app->pj.on_track[2], 4);
    CHECK_EQ(app->badge, BADGE_FREED);
    CHECK_EQ(app->badge_more, 2);
    host_clear_screen();
    shot("27f-badge-freed-track");
    // shift + Lift there: every part, in every pattern, whatever track it is on
    app->pj.pat[0].printed = 0x05;
    app->pj.pat[3].printed = 0x06;
    app->pj.on_track[0] = 1;
    app->pj.on_track[1] = TRACK_LOST;
    app->pj.on_track[2] = TRACK_START;
    app->pj.printed = 0x07;
    key(K_SHIFT, true);
    tap(K_LIFT, 1);
    key(K_SHIFT, false);
    frames(1);
    CHECK_EQ(app->pj.pat[0].printed, 0);
    CHECK_EQ(app->pj.pat[3].printed, 0);
    CHECK_EQ(app->pj.printed, 0);
    for (unsigned i = 0; i < SK_PARTS; ++i) CHECK_EQ(app->pj.on_track[i], TRACK_NONE);
    CHECK_EQ(app->badge, BADGE_FREED);
    CHECK_EQ(app->badge_more, 1);
    host_clear_screen();
    shot("27c-badge-freed-all");
    // another tape: which of its tracks it stands on is not known until a T key is seen there, and what the project
    // had on the track its tape started on is on a track no longer known
    app->pj.pat[0].printed = 0x03;
    app->pj.on_track[0] = TRACK_START;
    app->pj.on_track[1] = 3;
    app->en.tape_track = 3;
    a_changed(app);
    std::string name = app->name;
    app_tape(app, TAPE_LOADED);
    frames(4);
    CHECK(name == app->name);
    CHECK_EQ(app->en.tape_track, TRACK_START);
    CHECK_EQ(app->pj.pat[0].printed, 0x03);
    CHECK_EQ(app->pj.on_track[0], TRACK_LOST);
    CHECK_EQ(app->pj.on_track[1], 3);
    tap(K_LIFT);                                             // the second part's track is known, the tape's is not: both stay
    CHECK_EQ(app->pj.pat[0].printed, 0x03);
    CHECK_EQ(app->badge, BADGE_KEPT);
    tap(K_T1 + 2);
    tap(K_LIFT);
    CHECK_EQ(app->pj.pat[0].printed, 0x01);
    CHECK_EQ(app->badge, BADGE_FREED);
    CHECK_EQ(app->badge_part, 1);
    own_page();
}

static void test_transport() {
    printf("ui: PLAY, STOP and REC, on sekwenz's page and off it: the tape and the loop together\n");
    ui_start();
    frames(3);
    click(1);                                                // a starter groove: something to play
    unsigned had = notes_now();
    CHECK(had > 4);
    // PLAY stays the unit's: it starts the tape, and the loop starts with it, on the tape's clock. What is played
    // along is not recorded
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    CHECK(tape_on);
    frames(1);
    ticks(10);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.printing, 0);
    CHECK_EQ(app->en.song, 0);
    CHECK_EQ(app->en.grp[0].pos, 10);
    CHECK_EQ(host.restarts, 0);                              // the beat is the tape's: its clock is left alone
    play(23, 76, true);
    ticks(1);
    play(23, 76, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), had);
    shot("48-home-playing");
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);                  // PLAY again: the unit's still, and the loop plays on
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    frames(1);
    ticks(10);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.grp[0].pos, 22);
    CHECK_EQ(offer(24, true), IN_SEEN);                      // a key that is none of the three goes on to the unit, as before
    CHECK_EQ(offer(24, false), IN_SEEN);
    // REC is sekwenz's: the unit never sees it, so the tape records nothing of what is played on this page. While
    // the loop plays it switches the recording on and off. Held here it is no print
    CHECK_EQ(offer(K_REC, true), IN_TAKEN);
    CHECK_EQ(app->en.rec_held, 0);
    CHECK_EQ(offer(K_REC, false), IN_TAKEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK(tape_on);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.printing, 0);
    CHECK_EQ(a_asked(app), 0);
    CHECK(a_recording(app));
    play(23, 76, true);
    ticks(1);
    play(23, 76, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), had + 1);
    // STOP is the unit's while the tape runs: the tape stops, and the loop with it
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    CHECK(!tape_on);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(app->en.rec, 0);
    for (unsigned i = 0; i < 128; ++i) CHECK_EQ(host.sounding[i], 0);
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);                  // and again: nothing of sekwenz's to stop, so it is the unit's
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    frames(1);
    ticks(2);
    CHECK_EQ(app->en.running, 0);

    // REC while nothing runs starts nothing: a pack cannot start the tape. It asks that the next start records;
    // STOP then is sekwenz's (the tape stays where it is) and takes that back, and so does REC again
    CHECK_EQ(offer(K_REC, true), IN_TAKEN);
    CHECK_EQ(offer(K_REC, false), IN_TAKEN);
    frames(1);
    ticks(5);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), ASK_REC);
    CHECK_EQ(offer(K_STOP, true), IN_TAKEN);
    CHECK_EQ(offer(K_STOP, false), IN_TAKEN);
    frames(1);
    CHECK_EQ(a_asked(app), 0);
    CHECK(!tape_on);
    tap(K_REC);
    CHECK_EQ(a_asked(app), ASK_REC);
    tap(K_REC);
    CHECK_EQ(a_asked(app), 0);
    tap(K_PLAY);                                             // taken back: PLAY plays, and records nothing
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // asked for, and then another screen of the unit's, or the sequencer switched off: nothing is kept of it
    tap(K_REC);
    CHECK_EQ(a_asked(app), ASK_REC);
    page_mode = MODE_TAPE;
    page_mine = 0;
    frames(1);
    CHECK_EQ(app->en.ask, 0);
    page_mode = MODE_SEQ;
    page_mine = 1;
    frames(1);
    tap(K_REC);
    CHECK_EQ(a_asked(app), ASK_REC);
    app_shown(app, inst, SHOWN_UP | SHOWN_OFF);
    frames(1);
    CHECK_EQ(app->en.ask, 0);
    app_shown(app, inst, SHOWN_UP);
    frames(1);
    // REC held and PLAY pressed, the tape's way to record: REC is sekwenz's here, so the unit sees PLAY alone. Its
    // tape plays and records nothing, and the loop records into the grid
    CHECK_EQ(offer(K_REC, true), IN_TAKEN);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    frames(1);
    ticks(2);
    key(K_PLAY, false);
    key(K_REC, false);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.printing, 0);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.rec_held, 0);
    CHECK_EQ(a_asked(app), 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    tap(K_REC);                                              // asked first, and then held with PLAY all the same: it records
    key(K_REC, true);
    key(K_PLAY, true);
    frames(1);
    ticks(2);
    key(K_PLAY, false);
    key(K_REC, false);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // on sekwenz's other screens PLAY is the loop with the tape too: the menu. On the song's screen it is the song
    click(2);
    CHECK_EQ(app->screen, SCR_MENU);
    tap(K_PLAY);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.song, 0);
    CHECK_EQ(app->screen, SCR_MENU);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    menu_to(MI_SONG_EDIT, 1);
    click(0);
    CHECK_EQ(app->screen, SCR_SONG);
    tap(K_PLAY);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.song, 1);
    key(K_HELP, true);
    shot("48b-help-song");
    key(K_HELP, false);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // the song's own orange click: the song by itself, the tape standing. STOP then is sekwenz's, and the unit
    // does not see it
    click(3);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.song, 1);
    CHECK_EQ(app->en.tape, 0);
    CHECK(!tape_on);
    CHECK_EQ(host.restarts, 1);                              // on the unit's own clock, from the start of its beat
    CHECK_EQ(offer(K_STOP, true), IN_TAKEN);
    CHECK_EQ(offer(K_STOP, false), IN_TAKEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    click(2);
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    tap(K_PLAY);                                             // PLAY on the pattern's screen again: the loop, not the song heard last
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.song, 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // off sekwenz's page the three are the tape's. PLAY on the tape's screen starts the tape, and the loop with it:
    // it plays and does not record. Back on sekwenz's page REC switches the recording on; STOP is the unit's while
    // the tape runs, and stops the tape and the loop with it
    page_mode = MODE_TAPE;
    page_mine = 0;
    frames(1);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    ticks(10);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.printing, 0);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->en.song, 0);
    page_mode = MODE_SEQ;
    page_mine = 1;
    frames(1);
    CHECK(!a_recording(app));
    CHECK_EQ(offer(K_REC, true), IN_TAKEN);
    CHECK_EQ(offer(K_REC, false), IN_TAKEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.grp[0].pos, 12);                        // and the loop went on with the tape
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    frames(1);
    ticks(2);                                                // the tape has stopped: the clock is the unit's own again
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(app->en.rec, 0);

    // a loop of sekwenz's own, the tape standing: the first key into an empty part starts one, and it records.
    // STOP on sekwenz's page ends it, and the unit does not see the key
    tap(K_T1 + 1);
    CHECK_EQ(notes_now(), 0);
    unsigned restarts = host.restarts;
    play(3, 56, true);
    ticks(1);
    play(3, 56, false);
    ticks(4);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.tape, 0);
    CHECK_EQ(host.restarts, restarts + 1);
    CHECK_EQ(notes_now(), 1);
    CHECK_EQ(offer(K_STOP, true), IN_TAKEN);
    CHECK_EQ(offer(K_STOP, false), IN_TAKEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // such a loop, and then PLAY: the tape starts, and the loop starts again with it, from its top, still recording
    tap(K_T1 + 2);
    CHECK_EQ(notes_now(), 0);
    play(3, 56, true);
    ticks(1);
    play(3, 56, false);
    ticks(40);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 0);
    CHECK_EQ(app->en.grp[0].pos, 41);
    tap(K_PLAY);
    CHECK(tape_on);
    ticks(3);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.rec, 1);
    CHECK_EQ(app->en.grp[0].pos, 3);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // a start is asked for: the keys are tried, and no loop of sekwenz's own runs off before the tape
    tap(K_T1 + 3);
    CHECK_EQ(notes_now(), 0);
    tap(K_REC);
    CHECK_EQ(a_asked(app), ASK_REC);
    play(3, 56, true);
    ticks(1);
    play(3, 56, false);
    ticks(4);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(notes_now(), 0);
    tap(K_REC);
    CHECK_EQ(a_asked(app), 0);
    // one more of sekwenz's own, and the owner on another screen: REC there is the tape's and changes nothing of
    // the loop; STOP there stops the loop too
    play(3, 56, true);
    ticks(1);
    play(3, 56, false);
    ticks(4);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 0);
    page_mode = MODE_DRUM;
    page_mine = 0;
    frames(1);
    CHECK_EQ(offer(K_REC, true), IN_SEEN);
    CHECK_EQ(app->en.rec_held, 1);
    CHECK_EQ(offer(K_REC, false), IN_SEEN);
    CHECK_EQ(app->en.rec_held, 0);
    frames(1);
    ticks(5);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // on the tape's screen, REC held and PLAY pressed is a print, as it always was. Stopped before its end, nothing
    // of it is kept
    page_mode = MODE_TAPE;
    frames(1);
    key(K_REC, true);
    CHECK_EQ(app->en.rec_held, 1);
    key(K_PLAY, true);
    ticks(1);
    key(K_PLAY, false);
    frames(1);
    CHECK_EQ(app->en.printing, 1);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->badge, BADGE_PRINTING);
    key(K_REC, false);
    key(K_STOP, true);
    key(K_STOP, false);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_pattern(app)->printed, 0);
    page_mode = MODE_SEQ;
    page_mine = 1;
    frames(1);

    // the sequencer switched off, on its own screen: the three are the tape's there, and nothing is asked of
    // sekwenz (no pulse comes to it while it is off)
    app_shown(app, inst, SHOWN_UP | SHOWN_OFF);
    frames(1);
    CHECK_EQ(offer(K_REC, true), IN_SEEN);
    CHECK_EQ(offer(K_REC, false), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    CHECK_EQ(app->en.ask, 0);
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    app_shown(app, inst, SHOWN_UP);
    frames(1);
    CHECK_EQ(offer(K_REC, true), IN_TAKEN);                  // switched on again: REC is sekwenz's
    CHECK_EQ(offer(K_REC, false), IN_TAKEN);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 1);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
}

static void test_keys() {
    printf("ui: the keys' setup: which keys are PLAY, STOP and REC\n");
    const unsigned RED = PORT_RGB(0xe5, 0x48, 0x27);
    // a unit sekwenz has not been on: the first time its page is up, it asks
    ui_start(false, false);
    frames(4);
    CHECK_EQ(app->screen, SCR_KEYS);
    CHECK_EQ(app->learn, LEARN_PLAY);
    CHECK(!a_keys_known(app));
    shot("49-keys-setup-play");
    // the keys the papers name stay what they are; any other is the answer, and the unit does not get it
    CHECK_EQ(offer(2, true), IN_SEEN);                       // the synth key
    CHECK_EQ(offer(2, false), IN_SEEN);
    frames(1);
    CHECK_EQ(app->learn, LEARN_PLAY);
    CHECK_EQ(offer(K_PLAY, true), IN_TAKEN);
    CHECK_EQ(offer(K_PLAY, false), IN_TAKEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->learn, LEARN_STOP);
    CHECK_EQ(app->en.running, 0);                            // an answer, not yet a key of the loop's
    CHECK_EQ(app->play_key, 255);                            // and nothing is kept until all three are there
    tap(K_PLAY);                                             // one key cannot be two of them
    CHECK_EQ(app->learn, LEARN_STOP);
    CHECK(!strcmp(app->msg, "that key is taken: press another"));
    tap(K_STOP);
    CHECK_EQ(app->learn, LEARN_REC);
    frames(150);
    shot("50-keys-setup-rec");
    click(3);                                                // orange: from the first question again
    CHECK_EQ(app->learn, LEARN_PLAY);
    key(K_HELP, true);
    shot("51-help-keys-setup");
    key(K_HELP, false);
    frames(1);
    tap(K_PLAY);
    tap(K_STOP);
    CHECK_EQ(app->screen, SCR_KEYS);
    tap(K_REC);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK(a_keys_known(app));
    CHECK_EQ(app->play_key, K_PLAY);
    CHECK_EQ(app->stop_key, K_STOP);
    CHECK_EQ(app->rec_key, K_REC);
    CHECK_EQ(app->keys_later, 0);
    CHECK(!strcmp(app->msg, "PLAY, STOP and REC are set"));
    shot("52-home-keys-set");
    ticks(2);
    CHECK_EQ(app->en.running, 0);
    tap(K_PLAY);                                             // and they are the loop's at once
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // kept with the unit's settings: there again after the unit was off, and the setup does not come back
    run_ms(2500);
    CHECK_EQ(host.files[1].count("sekwenz.cfg"), 1);
    {
        std::string& cfg = host.files[1]["sekwenz.cfg"];
        CHECK_EQ(cfg.size(), 36);
        CHECK_EQ((unsigned char)cfg[4], K_REC);
        CHECK_EQ((unsigned char)cfg[5], K_PLAY);
        CHECK_EQ((unsigned char)cfg[34], K_STOP + 1);
        CHECK_EQ((unsigned char)cfg[35], 0);
    }
    ui_start(true, false);
    frames(4);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK(a_keys_known(app));
    CHECK_EQ(app->stop_key, K_STOP);

    // menu > project > play, stop, rec keys: the setup again. Grey there keeps the keys as they are
    click(2);
    menu_to(MI_TRANSPORT, 1);
    CHECK(value_of(MI_TRANSPORT) == "set");
    shot("53-menu-keys-row");
    click(0);
    CHECK_EQ(app->screen, SCR_KEYS);
    tap(K_REC);                                              // an answer given, then grey
    CHECK_EQ(app->learn, LEARN_STOP);
    shot("53b-keys-setup-again");
    click(2);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->play_key, K_PLAY);
    CHECK_EQ(app->rec_key, K_REC);
    CHECK_EQ(app->keys_later, 0);

    // the unit check's blue click forgets them: the three are the tape's again, and the setup stays away
    click(2);
    menu_to(MI_CHECK, 1);
    click(0);
    CHECK_EQ(app->screen, SCR_CHECK);
    click(0);
    CHECK(!a_keys_known(app));
    CHECK_EQ(app->rec_key, 255);
    CHECK_EQ(app->play_key, 255);
    CHECK_EQ(app->stop_key, 255);
    CHECK_EQ(app->keys_later, 1);
    shot("54-unit-check-no-keys");
    click(2);
    CHECK(value_of(MI_TRANSPORT) == "not set");
    click(2);
    frames(5);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // without them the hints name PLAY alone: it is the unit's, and what is played while the tape runs is recorded.
    // Shift + the orange click asks for a count: the unit's PLAY then starts the tape and the count with it
    frames(150);
    shot("55-home-no-keys");
    CHECK(painted(40, 50, 472, 174, RED) > 100);
    key(K_HELP, true);
    shot("55b-help-home-no-keys");
    key(K_HELP, false);
    frames(1);
    click(3, 1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), ASK_REC | ASK_COUNT);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    ticks(1);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.count_left, 383);
    ticks(384 + 10);
    play(0, 53, true);
    ticks(1);
    play(0, 53, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), 1);
    click(3, 1);                                             // the tape runs: no bar is left to count in before it
    CHECK(!strcmp(app->msg, "the tape runs: STOP, then count in"));
    CHECK_EQ(offer(K_STOP, true), IN_SEEN);
    CHECK_EQ(offer(K_STOP, false), IN_SEEN);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // the unit's PLAY starts the tape, and the loop with it. With no REC of sekwenz's to say when, what is played
    // into the running loop is recorded, as it was before there was a setup
    tap(K_PLAY);
    ticks(50);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.rec, 0);
    CHECK_EQ(app->en.rec_always, 1);
    CHECK_EQ(app->en.count_left, 0);
    CHECK(a_recording(app));
    play(23, 76, true);
    ticks(1);
    play(23, 76, false);
    ticks(1);
    frames(1);
    CHECK_EQ(notes_now(), 2);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    // a loop of sekwenz's own (the first key into an empty part starts one) is not the unit's STOP to end: the
    // tape stands, and sekwenz does not know the key. Shift + the orange click stops it
    tap(K_T1 + 1);
    CHECK_EQ(notes_now(), 0);
    play(3, 56, true);
    ticks(1);
    play(3, 56, false);
    ticks(4);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 0);
    tap(K_STOP);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    click(3, 1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), 0);
    tap(K_T1);

    // forgotten and put off are kept too
    run_ms(2500);
    CHECK_EQ((unsigned char)host.files[1]["sekwenz.cfg"][34], 0);
    CHECK_EQ((unsigned char)host.files[1]["sekwenz.cfg"][35], 1);
    ui_start(true, false);
    frames(4);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->keys_later, 1);
    CHECK_EQ(notes_now(), 2);
    // the unit check's blue click with no key known: the setup. Whatever numbers the unit's keys have
    unit_play = 40;
    unit_stop = 41;
    click(2);
    menu_to(MI_CHECK, 1);
    click(0);
    click(0);
    CHECK_EQ(app->screen, SCR_KEYS);
    tap(40);
    tap(41);
    tap(42);
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->play_key, 40);
    CHECK_EQ(app->stop_key, 41);
    CHECK_EQ(app->rec_key, 42);
    CHECK_EQ(app->keys_later, 0);
    CHECK_EQ(app->en.rec_always, 0);
    CHECK_EQ(offer(K_REC, true), IN_SEEN);                   // 33 and 34 are some other keys on this unit
    CHECK_EQ(offer(K_REC, false), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, true), IN_SEEN);
    CHECK_EQ(offer(K_PLAY, false), IN_SEEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);
    CHECK_EQ(a_asked(app), 0);
    CHECK_EQ(offer(42, true), IN_TAKEN);                     // its REC is sekwenz's: the next start records
    CHECK_EQ(offer(42, false), IN_TAKEN);
    CHECK_EQ(offer(40, true), IN_SEEN);                      // its PLAY is the unit's: the tape starts, and the loop with it
    CHECK_EQ(offer(40, false), IN_SEEN);
    frames(1);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 1);
    CHECK_EQ(app->en.tape, 1);
    CHECK_EQ(app->en.rec, 1);
    tap(41);
    ticks(2);
    frames(1);
    CHECK_EQ(app->en.running, 0);

    // a settings file from before there was a setup, with the record and play keys found at a print and no stop
    // key: the setup asks
    run_ms(2500);
    {
        std::string& cfg = host.files[1]["sekwenz.cfg"];
        cfg[4] = 58;
        cfg[5] = 59;
        cfg[34] = 0;
        cfg[35] = 0;
    }
    ui_start(true, false);
    frames(4);
    CHECK_EQ(app->rec_key, 58);
    CHECK_EQ(app->play_key, 59);
    CHECK_EQ(app->stop_key, 255);
    CHECK_EQ(app->screen, SCR_KEYS);
    click(2);                                                // later
    CHECK_EQ(app->screen, SCR_HOME);
    CHECK_EQ(app->keys_later, 1);
    frames(5);
    CHECK_EQ(app->screen, SCR_HOME);
    // numbers no key has: not known
    run_ms(2500);
    {
        std::string& cfg = host.files[1]["sekwenz.cfg"];
        CHECK_EQ((unsigned char)cfg[35], 1);
        cfg[4] = (char)200;
        cfg[5] = (char)130;
        cfg[34] = (char)250;
    }
    ui_start(true, false);
    frames(4);
    CHECK_EQ(app->rec_key, 255);
    CHECK_EQ(app->play_key, 255);
    CHECK_EQ(app->stop_key, 255);
    CHECK_EQ(app->screen, SCR_HOME);

    // the setup waits while the sequencer is switched off, and comes when it is on
    host.files[1].erase("sekwenz.cfg");
    ui_start(true, false);
    app_shown(app, inst, SHOWN_UP | SHOWN_OFF);
    frames(4);
    CHECK_EQ(app->screen, SCR_HOME);
    app_shown(app, inst, SHOWN_UP);
    frames(1);
    CHECK_EQ(app->screen, SCR_KEYS);
}

void test_ui() {
    mkdir("build/host/screens", 0755);
    test_boot();
    test_home();
    test_sheet();
    test_step();
    test_menu();
    test_rows();
    test_quantize();
    test_count_in();
    test_transport();
    test_keys();
    test_print();
}
