// The core, held to what it should do: the store and the undo, the loop as it plays, records and prints, the files.
#include "test.h"

#include <cstdlib>
#include <cstring>

// The three keys, as the screens pass them on: PLAY, STOP, and REC (with a bar counted in first, or without).
static void play() {
    en_command(&rig.en, CMD_PLAY);
}

static void stop() {
    en_command(&rig.en, CMD_STOP);
}

static void record(bool count = false) {
    en_command(&rig.en, CMD_REC | (count ? CMD_COUNT : 0));
}

static void test_small() {
    printf("small things\n");
    unsigned seed = 7;
    for (int i = 0; i < 20000; ++i) {
        unsigned n = sk_rand(&seed), d = (sk_rand(&seed) >> (i & 31)) | 1u;
        CHECK_EQ(sk_udiv(n, d), n / d);
        CHECK_EQ(sk_umod(n, d), n % d);
    }
    CHECK_EQ(sk_sdiv(-7, 2), -3);
    CHECK_EQ(sk_sdiv(7, -2), -3);
    char text[32];
    SkText t;
    tx_start(&t, text, sizeof text);
    tx_u(&t, 120);
    tx_c(&t, ' ');
    tx_i(&t, -45);
    tx_c(&t, ' ');
    tx_note(&t, 61);
    CHECK(!strcmp(text, "120 -45 C#4"));
    CHECK_EQ(sk_scale_fit(1, 0, 61), 60);       // C major: C# falls to C
    CHECK_EQ(sk_scale_fit(1, 0, 64), 64);
    CHECK_EQ(sk_scale_fit(2, 9, 61), 60);       // A minor
    u8 chord[SK_CHORD_MOST];
    Part part = rig.pj.part_of[0];
    CHECK_EQ(sk_chord(&part, 8, 60, chord), 4);  // min7
    CHECK_EQ(chord[1], 63);
    CHECK_EQ(chord[3], 70);
    part.scale = 1;
    CHECK_EQ(sk_chord(&part, CHORD_SCALE_3, 62, chord), 3);   // D in C major: D F A
    CHECK_EQ(chord[1], 65);
    CHECK_EQ(chord[2], 69);
    CHECK_EQ(en_lane(53), 0);
    CHECK_EQ(en_lane(76), 23);
    CHECK_EQ(en_lane(77), 0);
    CHECK_EQ(en_lane(41), 12);

    // the grids: a knob steps through them from the longest step to the shortest, and stops at both ends
    std::string names;
    unsigned grid = sk_grid_move(1, -100);
    for (unsigned i = 0; i < GRIDS; ++i) {
        names += std::string(GRID_NAMES[grid]) + " ";
        if (i) CHECK(GRID_PULSES[grid] < GRID_PULSES[sk_grid_move(grid, -1)]);
        grid = sk_grid_move(grid, 1);
    }
    CHECK(names == "1/4 1/8 1/8T 1/16 1/16T 1/32 1/32T ");
    CHECK_EQ(grid, sk_grid_move(1, 100));                    // it stayed on the last one
    CHECK_EQ(GRID_PULSES[1], 24);                            // the numbers the project files hold have not moved
    CHECK_EQ(GRID_PULSES[0], 48);
    CHECK_EQ(GRID_PULSES[2], 12);
    CHECK_EQ(GRID_PULSES[3], 32);
    CHECK_EQ(GRID_PULSES[4], 16);
    for (unsigned i = 0; i < GRIDS; ++i) CHECK_EQ(SK_PPQ * 4 % GRID_PULSES[i], 0);   // every one of them divides a 4/4 bar
}

static void test_store() {
    printf("store and undo\n");
    rig_start();
    rig_note(0, 48, 60);
    rig_note(0, 0, 62);
    rig_note(0, 48, 55);
    rig_note(1, 24, 70);
    const Note* n = st_notes_c(&rig.st, rig_track(0));
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 3);
    CHECK_EQ(n[0].start, 0);
    CHECK_EQ(n[1].pitch, 55);
    CHECK_EQ(n[2].pitch, 60);
    CHECK_EQ(st_count(&rig.st, rig_track(1)), 1);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(1))[0].pitch, 70);
    CHECK_EQ(st_find(&rig.st, rig_track(0), 48, 60), 2);
    CHECK_EQ(st_find(&rig.st, rig_track(0), 48, 61), -1);

    CHECK(un_push(&rig.un, &rig.pj, &rig.st, 0));
    st_remove(&rig.st, rig_track(0), 0);
    rig.pj.pat[0].bars = 4;
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(1))[0].pitch, 70);
    CHECK_EQ(un_back(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 3);
    CHECK_EQ(rig.pj.pat[0].bars, 1);
    CHECK_EQ(un_back(&rig.un, &rig.pj, &rig.st), -1);
    CHECK_EQ(un_forth(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK_EQ(rig.pj.pat[0].bars, 4);
    CHECK_EQ(un_forth(&rig.un, &rig.pj, &rig.st), -1);
    CHECK_EQ(un_back(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 3);

    // more steps than the undo keeps: the oldest go, the newest eight stay
    rig_start();
    for (unsigned i = 0; i < 12; ++i) {
        CHECK(un_push(&rig.un, &rig.pj, &rig.st, 0));
        rig_note(0, i * 24, 60);
    }
    unsigned back = 0;
    while (un_back(&rig.un, &rig.pj, &rig.st) >= 0) ++back;
    CHECK_EQ(back, SK_UNDO_MOST);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 4);
    unsigned forth = 0;
    while (un_forth(&rig.un, &rig.pj, &rig.st) >= 0) ++forth;
    CHECK_EQ(forth, SK_UNDO_MOST);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 12);

    // sorting
    Note some[50];
    unsigned seed = 3;
    memset(some, 0, sizeof some);
    for (unsigned i = 0; i < 50; ++i) {
        some[i].start = sk_rand(&seed) % 400;
        some[i].pitch = (u8)(sk_rand(&seed) % 100);
    }
    st_sort(some, 50);
    for (unsigned i = 1; i < 50; ++i) CHECK(some[i - 1].start < some[i].start || (some[i - 1].start == some[i].start && some[i - 1].pitch <= some[i].pitch));
}

static void test_play() {
    printf("playing\n");
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig_note(0, 96, 55);
    rig_note(0, 192, 53);
    rig_note(0, 288, 55);
    play();
    rig_tick(768);
    CHECK(rig_begun() == "0:53 96:55 192:53 288:55 384:53 480:55 576:53 672:55");
    CHECK_EQ(host.restarts, 1);
    CHECK_EQ(host.refused, 0);
    play();                                     // PLAY while it plays: it plays on, from where it is
    rig_tick(4);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.grp[0].pos, 4);
    CHECK_EQ(host.restarts, 1);
    stop();                                     // STOP stops it
    rig_tick(4);
    CHECK_EQ(rig.en.running, 0);
    for (unsigned i = 0; i < 128; ++i) CHECK_EQ(host.sounding[i], 0);
    stop();                                     // and again: nothing to stop
    rig_tick(4);
    CHECK_EQ(rig.en.running, 0);
    size_t again = host.notes.size();
    en_command(&rig.en, CMD_STOP | CMD_PLAY);   // both before one pulse: from the top
    rig_tick(100);
    CHECK_EQ(rig.en.running, 1);
    CHECK(rig_begun(again) == "780:53 876:55");
    CHECK_EQ(host.restarts, 2);

    // the other instrument: silent
    rig_start();
    rig.pj.part_of[0].kind = KIND_SYNTH;
    rig_note(0, 0, 60);
    play();
    rig_tick(400);
    CHECK(rig_begun() == "");

    // swing: the second sixteenth of each pair comes late
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.pat[0].track[0].feel.swing = 66;
    for (unsigned i = 0; i < 4; ++i) rig_note(0, i * 24, 53, 100, 6);
    play();
    rig_tick(96);
    CHECK(rig_begun() == "0:53 31:53 48:53 79:53");
    // the grid picked to write with does not change it: a triplet grid for a fill leaves the groove as it was
    for (unsigned grid = 1; grid < GRIDS; ++grid) {
        rig_start();
        rig.pj.part_of[0].kind = KIND_DRUM;
        rig.pj.pat[0].track[0].feel.swing = 66;
        rig.pj.pat[0].track[0].feel.grid = (u8)grid;
        for (unsigned i = 0; i < 4; ++i) rig_note(0, i * 24, 53, 100, 6);
        play();
        rig_tick(96);
        CHECK(rig_begun() == "0:53 31:53 48:53 79:53");
    }

    // a note's own nudge, early at the loop's start: played at once the first time, early from then on
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53, 100, 6);
    st_notes(&rig.st, rig_track(0))[0].nudge = -3;
    play();
    rig_tick(800);
    CHECK(rig_begun() == "0:53 381:53 765:53");

    // repeats on a step
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 24, 53);
    st_notes(&rig.st, rig_track(0))[0].flags = 3;
    play();
    rig_tick(96);
    CHECK(rig_begun() == "24:53 30:53 36:53 42:53");

    // a play condition: the first of every two times round
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig_note(0, 96, 55);
    st_notes(&rig.st, rig_track(0))[1].cond = 2;       // 2:2
    play();
    rig_tick(384 * 4);
    CHECK(rig_begun() == "0:53 384:53 480:55 768:53 1152:53 1248:55");

    // chance 1 in 100: nearly never, and never the same count as always
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    st_notes(&rig.st, rig_track(0))[0].chance = 50;
    play();
    rig_tick(384 * 64);
    unsigned played = 0;
    for (auto& n : host.notes) played += n.on == 1;
    CHECK(played > 16 && played < 48);

    // a drum with a length of its own: three steps against the bar
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.pat[0].track[0].lane_len[0] = 72;
    rig_note(0, 0, 53, 100, 6);
    rig_note(0, 0, 55, 100, 6);
    play();
    rig_tick(384);
    CHECK(rig_begun() == "0:55 0:53 72:53 144:53 216:53 288:53 360:53");

    // mute and solo
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig_note(0, 0, 55);
    rig.pj.part_of[0].mute = 1u << en_lane(53);
    play();
    rig_tick(10);
    CHECK(rig_begun() == "0:55");
    rig.pj.part_of[0].solo = 1u << en_lane(53);
    size_t from = host.notes.size();
    rig_tick(384);
    CHECK(rig_begun(from) == "384:53");

    // half speed
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.pat[0].track[0].feel.speed = 1;
    rig_note(0, 0, 53);
    rig_note(0, 96, 55);
    play();
    rig_tick(400);
    CHECK(rig_begun() == "1:53 193:55");

    // a slide: the first note glides to the second and no second note begins
    rig_start();
    rig.instrument = 0;
    rig.pj.part_of[0].kind = KIND_SYNTH;
    rig_note(0, 0, 60, 100, 40);
    rig_note(0, 24, 64, 100, 24);
    st_notes(&rig.st, rig_track(0))[1].flags = NF_SLIDE;
    play();
    rig_tick(96);
    CHECK(rig_begun() == "0:60");
    int last_bend = 0, ended = -1;
    for (auto& n : host.notes) {
        if (n.on == 2) last_bend = n.cents;
        if (n.on == 0) ended = (int)n.at;
    }
    CHECK_EQ(last_bend, 400);
    CHECK_EQ(ended, 48);

    // the song: the patterns that hold notes, in order
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig.pj.pattern = 2;
    sk_pattern_open(&rig.pj, 2);
    rig_note(0, 0, 60);
    rig.pj.pattern = 0;
    en_command(&rig.en, CMD_SONG);
    rig_tick(384 * 3 - 1);
    CHECK(rig_begun() == "0:53 384:60 768:53");                // round and round until stopped
    CHECK_EQ(rig.pj.pattern, 0);

    // a song written out: repeats and a section's transpose (on a synth)
    rig_start();
    rig.instrument = 0;
    rig.pj.part_of[0].kind = KIND_SYNTH;
    rig_note(0, 0, 60);
    rig.pj.song_len = 2;
    rig.pj.song[0] = { 0, 2, 0, 0 };
    rig.pj.song[1] = { 0, 1, 5, 0 };
    en_command(&rig.en, CMD_SONG);
    rig_tick(384 * 4);
    CHECK(rig_begun() == "0:60 384:60 768:65 1152:60");

    // a pattern picked while playing lands at the loop's end
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    sk_pattern_open(&rig.pj, 1);
    rig.pj.pattern = 1;
    rig_note(0, 0, 55);
    rig.pj.pattern = 0;
    play();
    rig_tick(100);
    CHECK(en_lock(&rig.en));
    en_goto(&rig.en, 1);
    en_unlock(&rig.en);
    CHECK_EQ(rig.pj.pattern, 0);
    rig_tick(400);
    CHECK_EQ(rig.pj.pattern, 1);
    CHECK(rig_begun() == "0:53 384:55");
}

static void test_record() {
    printf("recording\n");
    // the first note into an empty pattern starts the loop
    rig_start();
    rig.en.on_page = 1;
    rig_tick(5);
    CHECK_EQ(rig.en.running, 0);
    CHECK(en_key(&rig.en, 1, 0, 53, 90, 1, 0, 0));
    rig_tick(1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.pj.part_of[0].kind, KIND_DRUM);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[0].start, 0);
    rig_tick(30);
    CHECK(en_key(&rig.en, 1, 0, 53, 0, 0, 0, 0));
    rig_tick(1);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[0].len, 31);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[0].micro, 0);
    // a second key, a little after the second beat: snapped, its own timing kept
    rig_tick(96 + 3 - 32);                      // the loop stands at pulse 99
    CHECK_EQ(rig.en.grp[0].pos, 99);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(1);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1);
    const Note* n = st_notes_c(&rig.st, rig_track(0));
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK_EQ(n[1].start, 96);
    CHECK_EQ(n[1].micro, 2);
    CHECK_EQ(n[1].vel, 70);
    // the loop plays both the next time round, the key's own notes not twice this time
    size_t from = host.notes.size();
    rig_tick(384);
    CHECK(rig_begun(from) == "389:53 485:55");
    // tightness 0: as played
    rig.pj.pat[0].track[0].feel.tight = 0;
    rig.en.dirty = 1;
    from = host.notes.size();
    rig_tick(384);
    CHECK(rig_begun(from) == "773:53 871:55");
    // Lift: the pass goes; Drop: it is back
    CHECK(en_lock(&rig.en));
    CHECK_EQ(un_back(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 0);
    CHECK_EQ(un_forth(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    en_unlock(&rig.en);

    // stopped, a pattern with notes: the keys only sound
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    CHECK(rig_begun() == "2:55");
    CHECK_EQ(host.sounding[55], 0);

    // PLAY plays and does not record: a key played along is heard, and not written. REC while it plays: recording
    // on, and what is played from then on is written. REC again: off, the loop plays on, and a key still held is
    // as long as it was held until then.
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    play();
    rig_tick(50);
    CHECK_EQ(rig.en.rec, 0);
    size_t along = host.notes.size();
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK(rig_begun(along) == "49:55");
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    CHECK_EQ(un_next(&rig.un, 0), -1);                       // nothing of the undo spent on it
    record();
    rig_tick(40);                                            // the loop stands at pulse 96
    CHECK_EQ(rig.en.rec, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.grp[0].pos, 96);                         // punched in: the loop went on, it did not start again
    CHECK_EQ(host.restarts, 1);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[1].start, 96);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[1].pitch, 55);
    rig_tick(90);                                            // pulse 192
    en_key(&rig.en, 1, 4, 57, 70, 1, 0, 0);
    rig_tick(10);
    record();                                                // punched out with the key still down
    rig_tick(20);
    CHECK_EQ(rig.en.rec, 0);
    CHECK_EQ(rig.en.running, 1);
    en_key(&rig.en, 1, 4, 57, 0, 0, 0, 0);
    rig_tick(1);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 3);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[2].start, 192);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[2].len, 10);
    en_key(&rig.en, 1, 6, 59, 70, 1, 0, 0);                  // and from then on the keys only sound again
    rig_tick(3);
    en_key(&rig.en, 1, 6, 59, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 3);
    stop();
    rig_tick(2);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(rig.en.rec, 0);

    // REC with nothing playing: the loop starts, recording. A pattern that holds notes takes more.
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    record();
    rig_tick(50);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.rec, 1);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[1].start, 48);
    // the next start does not record by itself: a stop ends the recording
    stop();
    rig_tick(2);
    play();
    rig_tick(50);
    CHECK_EQ(rig.en.rec, 0);
    en_key(&rig.en, 1, 4, 57, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 4, 57, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);

    // a loop the tape started plays and does not record, until REC says so
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig_tick(49, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.rec, 0);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    record();
    rig_tick(40, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.rec, 1);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    rig_tick(2, EN_CLOCK_OWN);                               // the tape stopped: so has the loop, and its recording
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(rig.en.rec, 0);

    // a unit whose record key sekwenz has not been shown: what is played into a running loop is recorded, however
    // the loop was started
    rig_start();
    rig.en.on_page = 1;
    rig.en.rec_always = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig_tick(49, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    rig_tick(2, EN_CLOCK_OWN);

    // the page not up: nothing is written
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    record();
    rig_tick(50);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);

    // a key held while the loop plays the same note: it sounds on, begun again, and ends with the last of them
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 24, 53, 100, 12);
    play();
    rig_tick(10);
    en_key(&rig.en, 1, 0, 53, 80, 1, 0, 0);
    rig_tick(40);
    CHECK_EQ(host.sounding[53], 1);
    CHECK_EQ(host.refused, 0);
    en_key(&rig.en, 1, 0, 53, 0, 0, 0, 0);
    CHECK_EQ(host.sounding[53], 0);

    // sixteen levels: the keys play the drum last hit, each at its own level
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.part_of[0].sel = 55;
    rig.pj.part_of[0].keys = KEYS_LEVELS;
    en_key(&rig.en, 1, 15, 68, 100, 1, 0, 0);
    en_key(&rig.en, 1, 15, 68, 0, 0, 0, 0);
    en_key(&rig.en, 1, 3, 56, 100, 1, 0, 0);
    en_key(&rig.en, 1, 3, 56, 0, 0, 0, 0);
    CHECK(rig_begun(0, true) == "0:55:127 0:55:31");

    // chord memory and the scale lock on a synth
    rig_start();
    rig.instrument = 0;
    rig.pj.part_of[0].kind = KIND_SYNTH;
    rig.pj.part_of[0].keys = KEYS_CHORD;
    rig.pj.part_of[0].chord = 2;
    en_key(&rig.en, 0, 7, 60, 100, 1, 0, 0);
    CHECK(rig_begun() == "0:60 0:63 0:67");
    en_key(&rig.en, 0, 7, 60, 0, 0, 0, 0);
    CHECK_EQ(host.sounding[60] + host.sounding[63] + host.sounding[67], 0);
    rig.pj.part_of[0].keys = KEYS_NOTES;
    rig.pj.part_of[0].scale = 1;
    size_t from2 = host.notes.size();
    en_key(&rig.en, 0, 8, 61, 100, 1, 0, 0);
    en_key(&rig.en, 0, 8, 61, 0, 0, 0, 0);
    CHECK(rig_begun(from2) == "0:60");
    // the keys transpose the pattern
    rig.pj.part_of[0].keys = KEYS_TRANSPOSE;
    en_key(&rig.en, 0, 10, 63, 100, 1, 0, 0);
    en_key(&rig.en, 0, 10, 63, 0, 0, 0, 0);
    CHECK_EQ(rig.pj.part_of[0].transpose, 3);

    // shift + key: a line for the screens, nothing written by the engine
    rig_start();
    rig.en.on_page = 1;
    en_key(&rig.en, 1, 0, 53, 100, 1, 1, 0);
    en_key(&rig.en, 1, 0, 53, 0, 0, 1, 0);
    rig_tick(2);
    Event ev;
    CHECK(en_take(&rig.en, &ev));
    CHECK_EQ(ev.what, EV_WRITE);
    CHECK_EQ(ev.a, 53);
    CHECK(en_take(&rig.en, &ev));
    CHECK_EQ(ev.what, EV_WRITE_END);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 0);

    // a key with the step sheet up: heard, a line for the screens, and not played into the loop even while it runs
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 60);
    record();
    rig_tick(30);
    rig.en.step_keys = 1;
    size_t before_step = host.notes.size();
    en_key(&rig.en, 1, 2, 55, 90, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK(rig_begun(before_step) == "29:55");                // at once, with the key
    CHECK(en_take(&rig.en, &ev));
    CHECK_EQ(ev.what, EV_STARTED);
    CHECK(en_take(&rig.en, &ev));
    CHECK_EQ(ev.what, EV_STEP);
    CHECK_EQ(ev.a, 55);
    CHECK_EQ(ev.b, 90);
    CHECK(en_take(&rig.en, &ev));
    CHECK_EQ(ev.what, EV_WRITE_END);
    CHECK(!en_take(&rig.en, &ev));
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    CHECK_EQ(rig.pj.part_of[0].sel, 55);                     // and it is the cursor's note
    rig.en.step_keys = 0;                                    // the sheet gone: the keys play into the loop again
    en_key(&rig.en, 1, 2, 55, 90, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);

    // note repeat: a held key is played on every sixteenth and written
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.part_of[0].repeat = 4;
    rig_note(0, 0, 60);
    record();
    rig_tick(20);
    en_key(&rig.en, 1, 0, 53, 100, 1, 0, 0);
    rig_tick(60);
    en_key(&rig.en, 1, 0, 53, 0, 0, 0, 0);
    rig_tick(40);
    CHECK(rig_begun() == "0:60 24:53 48:53 72:53");
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 4);

    // the arpeggiator: up over two octaves
    rig_start();
    rig.instrument = 0;
    rig.pj.part_of[0].kind = KIND_SYNTH;
    rig.pj.part_of[0].arp = ARP_UP;
    rig.pj.part_of[0].arp_rate = 2;             // eighths
    rig.pj.part_of[0].arp_octaves = 2;
    en_key(&rig.en, 0, 7, 60, 100, 1, 0, 0);
    en_key(&rig.en, 0, 11, 64, 100, 1, 0, 0);
    rig_tick(48 * 5);
    CHECK(rig_begun() == "0:60 48:64 96:72 144:76 192:60");
    en_key(&rig.en, 0, 7, 60, 0, 0, 0, 0);
    en_key(&rig.en, 0, 11, 64, 0, 0, 0, 0);
    rig_tick(48);
    for (unsigned i = 0; i < 128; ++i) CHECK_EQ(host.sounding[i], 0);

    // a stop by the unit: every key and note is forgotten
    rig_start();
    en_key(&rig.en, 1, 0, 53, 100, 1, 0, 0);
    en_run(&rig.en, 1, 0);
    host.sounding[53] = 0;                      // the base ends them
    en_key(&rig.en, 1, 0, 53, 100, 1, 0, 0);
    CHECK_EQ(host.refused, 0);
    CHECK_EQ(host.sounding[53], 1);
}

// How many of the notes begun since `from` were kept off midi out.
static unsigned begun_local(size_t from = 0) {
    unsigned n = 0;
    for (size_t i = from; i < host.notes.size(); ++i) n += host.notes[i].on == 1 && (host.notes[i].flags & PORT_NO_MIDI);
    return n;
}

static void test_count() {
    printf("the count-in\n");
    // a bar is counted on the drum last hit, its first beat louder; then the loop begins, at its first pulse
    rig_start();
    rig.en.on_page = 1;
    rig_tick(5);
    record(true);
    rig_tick(1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.count_len, 384);
    CHECK_EQ(rig.en.count_unit, 96);
    CHECK_EQ(rig.en.count_left, 383);
    CHECK_EQ(rig.en.grp[0].pos, 0);
    rig_tick(382);
    CHECK_EQ(rig.en.count_left, 1);
    CHECK_EQ(rig.en.grp[0].pos, 0);
    rig_tick(1);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.grp[0].pos, 0);                          // the count's last pulse: the loop's first is the next
    rig_tick(1);
    CHECK_EQ(rig.en.grp[0].pos, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK(rig_begun(0, true) == "5:60:120 101:60:80 197:60:80 293:60:80");
    CHECK_EQ(begun_local(), 4);                              // the count is the unit's: not one beat of it to midi out
    CHECK_EQ(host.sounding[60], 0);
    CHECK_EQ(host.restarts, 1);
    CHECK_EQ(host.refused, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 0);            // and not one of them written
    CHECK_EQ(rig.pj.part_of[0].kind, KIND_NONE);

    // a key tried during the count is heard and not written: no kind for the part yet, no step of the undo spent, and
    // the count keeps the sound it began with
    rig_start();
    rig.en.on_page = 1;
    record(true);
    rig_tick(100);
    size_t from = host.notes.size();
    en_key(&rig.en, 1, 0, 53, 90, 1, 0, 0);
    rig_tick(10);
    en_key(&rig.en, 1, 0, 53, 0, 0, 0, 0);
    rig_tick(1);
    CHECK(rig_begun(from) == "99:53");
    CHECK_EQ(host.sounding[53], 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 0);
    CHECK_EQ(rig.pj.part_of[0].kind, KIND_NONE);
    CHECK_EQ(rig.pj.part_of[0].sel, 53);
    CHECK_EQ(un_next(&rig.un, 0), -1);
    // a key just ahead of the count's end is the loop's first step, played early: written there, with how early
    rig_tick(379 - 111);
    CHECK_EQ(rig.en.count_left, 5);
    from = host.notes.size();
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(1);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    CHECK_EQ(rig.pj.part_of[0].kind, KIND_DRUM);
    const Note* n = st_notes_c(&rig.st, rig_track(0));
    CHECK_EQ(n[0].start, 0);
    CHECK_EQ(n[0].pitch, 55);
    CHECK_EQ(n[0].vel, 70);
    CHECK_EQ(n[0].micro, -6);
    rig_tick(20);
    CHECK_EQ(rig.en.count_left, 0);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[0].len, 21);
    CHECK(rig_begun(from) == "378:55");                      // the key sounded it: the loop's first pulse does not sound it again
    CHECK(rig_begun(0) == "0:60 96:60 99:53 192:60 288:60 378:55");
    from = host.notes.size();
    rig_tick(368);
    CHECK(rig_begun(from) == "768:55");                      // the next time round the loop plays it, on its step
    rig.pj.pat[0].track[0].feel.tight = 0;                   // quantize off: as early as it was played
    rig.en.dirty = 1;
    from = host.notes.size();
    rig_tick(384);
    CHECK(rig_begun(from) == "1146:55");
    CHECK(en_lock(&rig.en));                                 // Lift takes it out
    CHECK_EQ(un_back(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 0);
    en_unlock(&rig.en);

    // STOP during a count calls it off; so does the unit's stop. PLAY and REC during a count change nothing: it
    // counts on, and the loop records after it as it was asked to
    rig_start();
    rig.en.on_page = 1;
    record(true);
    rig_tick(50);
    CHECK_EQ(rig.en.count_left, 334);
    stop();
    rig_tick(1);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.rec, 0);
    for (unsigned i = 0; i < 128; ++i) CHECK_EQ(host.sounding[i], 0);
    record(true);
    rig_tick(10);
    CHECK_EQ(rig.en.count_left, 374);
    record(true);
    rig_tick(1);
    play();
    rig_tick(1);
    record();
    rig_tick(1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.count_left, 371);
    CHECK_EQ(rig.en.rec, 1);
    stop();
    rig_tick(1);
    CHECK_EQ(rig.en.running, 0);
    record(true);
    rig_tick(10);
    en_run(&rig.en, 1, 0);
    host.sounding[60] = 0;                                   // the base ends them
    rig_tick(1);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(rig.en.count_left, 0);
    from = host.notes.size();
    rig_tick(200);
    CHECK(rig_begun(from) == "");

    // a synth part that holds notes: counted on the note last played, the first beat an octave up, and the part's
    // own notes begin after the bar. They go to midi out; the count does not.
    rig_start();
    rig.instrument = 0;
    rig.pj.part_of[0].kind = KIND_SYNTH;
    rig.pj.part_of[0].sel = 64;
    rig_note(0, 0, 60);
    rig_note(0, 96, 62);
    record(true);
    rig_tick(384 + 100);
    CHECK(rig_begun(0, true) == "0:76:120 96:64:80 192:64:80 288:64:80 384:60:100 480:62:100");
    CHECK_EQ(begun_local(), 4);
    CHECK_EQ(host.refused, 0);

    // a part of the other instrument has no sound here: counted in silence
    rig_start();
    rig.pj.part_of[0].kind = KIND_SYNTH;
    record(true);
    rig_tick(384);
    CHECK(rig_begun() == "");
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.running, 1);

    // a count before a loop that only plays (the part takes no notes): the keys tried in it and after it are heard,
    // and none is written, not even the one just ahead of the count's end
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    en_command(&rig.en, CMD_PLAY | CMD_COUNT);
    rig_tick(380);
    CHECK_EQ(rig.en.count_left, 4);
    CHECK_EQ(rig.en.rec, 0);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(30);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.grp[0].pos, 27);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);

    // a bar of 7/8: seven beats, an eighth apart
    rig_start();
    rig.pj.pat[0].sig = 8;
    record(true);
    rig_tick(336);
    CHECK_EQ(rig.en.count_unit, 48);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.grp[0].pos, 0);
    rig_tick(1);
    CHECK_EQ(rig.en.grp[0].pos, 1);
    CHECK(rig_begun(0, true) == "0:60:120 48:60:80 96:60:80 144:60:80 192:60:80 240:60:80 288:60:80");

    // a part at twice the speed: its bar, and so its count, takes half the time
    rig_start();
    rig.pj.pat[0].track[0].feel.speed = 5;
    record(true);
    rig_tick(192);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.grp[0].pos, 0);
    CHECK(rig_begun() == "0:60 48:60 96:60 144:60");

    // a start by command while the tape runs has no count: the loop begins with the tape
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    record(true);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.count_left, 0);
    rig_tick(3, EN_CLOCK_TAPE);
    CHECK(rig_begun() == "0:53");
    rig_tick(2, EN_CLOCK_OWN);

    // a count asked of the tape's next start: nothing starts until the tape does. Then the bar is counted while
    // the tape runs, the loop begins a bar after it, and what is played from there on is written
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    en_ask(&rig.en, ASK_REC | ASK_COUNT | ASK_LOOP, 0);
    rig_tick(20);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(rig.en.ask, ASK_REC | ASK_COUNT | ASK_LOOP);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.tape, 1);
    CHECK_EQ(rig.en.rec, 1);
    CHECK_EQ(rig.en.count_left, 383);
    CHECK_EQ(rig.en.ask, 0);                                 // taken: it was for that start alone
    CHECK_EQ(host.restarts, 0);                              // the beat is the tape's
    rig_tick(383, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.grp[0].pos, 0);
    rig_tick(10, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(5, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1, EN_CLOCK_TAPE);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK(rig_begun() == "20:60 116:60 212:60 308:60 404:53 413:55");
    // the tape back at its loop's start: the loop starts again with it, still recording, and with no count
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.rec, 1);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.grp[0].pos, 1);
    rig_tick(2, EN_CLOCK_OWN);                               // the tape stops, and the loop with it
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(rig.en.rec, 0);
    // the next start of the tape was asked nothing: the loop plays, and nothing is written
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.rec, 0);
    CHECK_EQ(rig.en.count_left, 0);
    rig_tick(2, EN_CLOCK_OWN);

    // asked to record: a bar is counted in only where the screens say the setting has it so (count_plan)
    rig_start();
    rig.en.on_page = 1;
    en_ask(&rig.en, ASK_REC, 0);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.rec, 1);
    CHECK_EQ(rig.en.count_left, 0);
    rig_tick(2, EN_CLOCK_OWN);
    rig.en.count_plan = 1;
    en_ask(&rig.en, ASK_REC, 0);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.rec, 1);
    CHECK_EQ(rig.en.count_left, 383);
    rig_tick(2, EN_CLOCK_OWN);
    CHECK_EQ(rig.en.count_left, 0);
    en_ask(&rig.en, ASK_LOOP, 0);                            // PLAY alone: the plan is for a start that records
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.rec, 0);
    CHECK_EQ(rig.en.count_left, 0);
    rig_tick(2, EN_CLOCK_OWN);
    en_ask(&rig.en, ASK_REC | ASK_COUNT, 0);                 // asked, and taken back before the tape came
    en_ask(&rig.en, 0, ASK_REC | ASK_COUNT);
    CHECK_EQ(rig.en.ask, 0);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.rec, 0);
    rig_tick(2, EN_CLOCK_OWN);

    // the song or the loop, as asked; with neither, whichever was listened to last
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    en_ask(&rig.en, ASK_SONG, 0);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.song, 1);
    rig_tick(2, EN_CLOCK_OWN);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.song, 1);
    rig_tick(2, EN_CLOCK_OWN);
    en_ask(&rig.en, ASK_LOOP, 0);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.song, 0);
    rig_tick(2, EN_CLOCK_OWN);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.song, 0);
    rig_tick(2, EN_CLOCK_OWN);

    // a print is a print: what was asked of the start is dropped, and nothing is counted or written
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    en_ask(&rig.en, ASK_REC | ASK_COUNT, 0);
    rig.en.rec_held = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig.en.rec_held = 0;
    CHECK_EQ(rig.en.printing, 1);
    CHECK_EQ(rig.en.rec, 0);
    CHECK_EQ(rig.en.count_left, 0);
    CHECK_EQ(rig.en.ask, 0);
    rig_tick(2, EN_CLOCK_OWN);

    // a start is asked for: the first key into an empty part is tried, and no loop of its own runs off before the tape
    rig_start();
    rig.en.on_page = 1;
    en_ask(&rig.en, ASK_REC, 0);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 0);
    en_ask(&rig.en, 0, ASK_REC);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);                  // not asked for: the key starts the loop, as it always did
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.tape, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);

    // note repeat held through the count: heard in time with it, written from the loop's first step on
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.part_of[0].repeat = 1;                            // quarters
    record(true);
    rig_tick(10);
    en_key(&rig.en, 1, 0, 53, 100, 1, 0, 0);
    rig_tick(374 + 100);
    en_key(&rig.en, 1, 0, 53, 0, 0, 0, 0);
    rig_tick(40);
    CHECK(rig_begun() == "0:60 96:60 96:53 192:60 192:53 288:60 288:53 384:53 480:53");
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[0].start, 0);
    CHECK_EQ(st_notes_c(&rig.st, rig_track(0))[1].start, 96);

    // another pattern picked during the count: nothing of the old one has played, so it is that one the count leads into
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    sk_pattern_open(&rig.pj, 1);
    rig.pj.pattern = 1;
    rig_note(0, 0, 55);
    rig.pj.pattern = 0;
    record(true);
    rig_tick(100);
    CHECK(en_lock(&rig.en));
    en_goto(&rig.en, 1);
    en_unlock(&rig.en);
    CHECK_EQ(rig.pj.pattern, 1);
    CHECK_EQ(rig.en.count_left, 284);
    rig_tick(300);
    CHECK(rig_begun() == "0:60 96:60 192:60 288:60 384:55");
}

static void test_print() {
    printf("printing\n");
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53, 100, 10);
    rig_note(0, 372, 55, 100, 40);              // rings past the end
    rig_tick(10);
    rig.en.rec_held = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);              // the tape starts
    rig.en.rec_held = 0;
    CHECK_EQ(rig.en.running, 1);
    CHECK_EQ(rig.en.printing, 1);
    rig_tick(600, EN_CLOCK_TAPE);
    CHECK(rig_begun() == "10:53 382:55");
    CHECK_EQ(rig.en.done, 1);
    CHECK_EQ(host.sounding[55], 0);
    int ended = 0;
    for (auto& n : host.notes) {
        if (n.on == 0 && n.note == 55) ended = (int)n.at;
    }
    CHECK_EQ(ended, 422);                       // it rang out
    CHECK_EQ(rig.pj.printed & 1, 1);
    // nothing played during a print is written
    en_key(&rig.en, 1, 4, 57, 100, 1, 0, 0);
    rig_tick(2, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 4, 57, 0, 0, 0, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2);
    rig_tick(2, EN_CLOCK_OWN);                  // the tape stops
    CHECK_EQ(rig.en.running, 0);

    // without the record key the tape's start plays the loop round and round
    size_t from = host.notes.size();
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig_tick(800, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.printing, 0);
    unsigned kicks = 0;
    for (size_t i = from; i < host.notes.size(); ++i) kicks += host.notes[i].on == 1 && host.notes[i].note == 53;
    CHECK_EQ(kicks, 3);
    rig_tick(2, EN_CLOCK_OWN);

    // the menu's switch stands in for the record key, once
    rig.en.arm_print = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.printing, 1);
    CHECK_EQ(rig.en.arm_print, 0);
    rig_tick(2, EN_CLOCK_OWN);

    // two passes, cut at the end
    rig.pj.passes = 2;
    rig.pj.tail = 0;
    rig.en.rec_held = 1;
    from = host.notes.size();
    unsigned at = rig.count;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig_tick(1000, EN_CLOCK_TAPE);
    kicks = 0;
    ended = 0;
    for (size_t i = from; i < host.notes.size(); ++i) {
        kicks += host.notes[i].on == 1 && host.notes[i].note == 53;
        if (host.notes[i].on == 0 && host.notes[i].note == 55) ended = (int)host.notes[i].at;
    }
    CHECK_EQ(kicks, 2);
    CHECK_EQ(ended, (int)at + 767);
    rig_tick(2, EN_CLOCK_OWN);

    // one drum a pass
    rig.pj.passes = 1;
    rig.pj.lanes = 1;
    from = host.notes.size();
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig_tick(500, EN_CLOCK_TAPE);
    Event ev;
    int more = -1;
    while (en_take(&rig.en, &ev)) {
        if (ev.what == EV_PRINTED) more = ev.b;
    }
    CHECK_EQ(more, 1);
    for (size_t i = from; i < host.notes.size(); ++i) CHECK(host.notes[i].note == 53);
    rig_tick(2, EN_CLOCK_OWN);
    from = host.notes.size();
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig_tick(500, EN_CLOCK_TAPE);
    while (en_take(&rig.en, &ev)) {
        if (ev.what == EV_PRINTED) more = ev.b;
    }
    CHECK_EQ(more, 0);
    for (size_t i = from; i < host.notes.size(); ++i) CHECK(host.notes[i].note == 55);
}

static void test_kept() {
    printf("a printed part is kept as it is\n");
    // a print that goes through to its end: the part is on the tape in the pattern it played, and there alone;
    // no step of the undo leads back to before it
    rig_start();
    rig.en.on_page = 1;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    sk_pattern_open(&rig.pj, 1);
    CHECK(en_lock(&rig.en));
    un_push(&rig.un, &rig.pj, &rig.st, 0);
    en_unlock(&rig.en);
    CHECK(un_next(&rig.un, 0) >= 0);
    rig.en.rec_held = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig.en.rec_held = 0;
    rig_tick(100, EN_CLOCK_TAPE);
    CHECK_EQ(rig.pj.pat[0].printed, 0);                      // not until it is through
    rig_tick(400, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.done, 1);
    CHECK_EQ(rig.pj.pat[0].printed, 1);
    CHECK_EQ(rig.pj.pat[1].printed, 0);
    CHECK_EQ(un_next(&rig.un, 0), -1);
    CHECK_EQ(rig.pj.on_track[0], TRACK_START);               // on the track the tape has stood on from the start: no T key was seen
    CHECK_EQ(rig.pj.on_track[1], TRACK_NONE);
    rig_tick(2, EN_CLOCK_OWN);
    // a print stopped before its end keeps nothing
    rig.pj.part = 1;
    rig.pj.part_of[1].kind = KIND_DRUM;
    rig_note(1, 0, 55);
    rig.en.dirty = 1;
    rig.en.tape_track = 2;
    rig.en.rec_held = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig.en.rec_held = 0;
    rig_tick(100, EN_CLOCK_TAPE);
    rig_tick(2, EN_CLOCK_OWN);
    CHECK_EQ(rig.pj.pat[0].printed, 1);
    CHECK_EQ(rig.pj.on_track[1], TRACK_NONE);
    rig.pj.part = 0;
    rig.en.dirty = 1;

    // the loop recording, with the tape and without: nothing played is written into the part, and no step of the
    // undo is spent on it. The other parts take notes as ever
    en_ask(&rig.en, ASK_REC, 0);
    rig_tick(1, EN_CLOCK_TAPE, 1);
    CHECK_EQ(rig.en.rec, 1);
    rig_tick(10, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(5, EN_CLOCK_TAPE);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1, EN_CLOCK_TAPE);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    CHECK_EQ(un_next(&rig.un, 0), -1);
    CHECK_EQ(rig.pj.printed & 1, 1);                         // still what the tape holds
    rig_tick(2, EN_CLOCK_OWN);
    record();
    rig_tick(10);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(5);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    stop();
    rig_tick(1);
    rig.pj.part = 1;
    rig.en.dirty = 1;
    record();
    rig_tick(10);
    en_key(&rig.en, 1, 4, 57, 70, 1, 0, 0);
    rig_tick(5);
    en_key(&rig.en, 1, 4, 57, 0, 0, 0, 0);
    rig_tick(1);
    CHECK_EQ(st_count(&rig.st, rig_track(1)), 2);
    stop();
    rig_tick(1);
    rig.pj.part = 0;
    rig.en.dirty = 1;
    // the part in another pattern is not on the tape: there it records
    rig.pj.pattern = 1;
    rig.en.dirty = 1;
    record();
    rig_tick(10);
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(5);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(1);
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 1);
    stop();
    rig_tick(1);
    rig.pj.pattern = 0;
    rig.en.dirty = 1;
    // no loop of its own for the first key into a kept part that happens to be empty
    rig.pj.pat[0].printed |= 4;
    rig.pj.part = 2;
    rig.en.dirty = 1;
    en_key(&rig.en, 1, 2, 55, 70, 1, 0, 0);
    rig_tick(3);
    en_key(&rig.en, 1, 2, 55, 0, 0, 0, 0);
    rig_tick(3);
    CHECK_EQ(rig.en.running, 0);
    CHECK_EQ(st_count(&rig.st, rig_track(2)), 0);
    rig.pj.part = 0;
    rig.en.dirty = 1;

    // the song printed: every pattern it went through holds the part
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    sk_pattern_open(&rig.pj, 1);
    rig.pj.pattern = 1;
    rig_note(0, 0, 55);
    rig.pj.pattern = 0;
    sk_pattern_open(&rig.pj, 2);                             // open, and empty: the song does not play it
    en_ask(&rig.en, ASK_SONG, 0);
    rig.en.tape_track = 2;                                   // a T key was seen to pick the tape's second track
    rig.en.rec_held = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig.en.rec_held = 0;
    CHECK_EQ(rig.en.printing, 1);
    CHECK_EQ(rig.en.song, 1);
    rig_tick(1200, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.done, 1);
    CHECK(rig_begun() == "0:53 384:55");
    CHECK_EQ(rig.pj.pat[0].printed, 1);
    CHECK_EQ(rig.pj.pat[1].printed, 1);
    CHECK_EQ(rig.pj.pat[2].printed, 0);
    CHECK_EQ(rig.pj.on_track[0], 2);                         // and the track it is on
    CHECK_EQ(rig.pj.on_track[1], TRACK_NONE);
    rig_tick(2, EN_CLOCK_OWN);
    // printed there once more: still that track. Printed with the tape on another: it is on two, and on none that
    // is known. A track that is not known is not one either
    for (u32 round = 0; round < 3u; ++round) {
        rig.en.tape_track = round == 0 ? 2u : round == 1 ? 3u : (u32)TRACK_LOST;
        rig.en.rec_held = 1;
        rig_tick(1, EN_CLOCK_TAPE, 1);
        rig.en.rec_held = 0;
        rig_tick(1200, EN_CLOCK_TAPE);
        CHECK_EQ(rig.en.done, 1);
        CHECK_EQ(rig.pj.on_track[0], round == 0 ? 2 : TRACK_LOST);
        rig_tick(2, EN_CLOCK_OWN);
    }
    rig.pj.on_track[0] = TRACK_NONE;
    rig.pj.pat[0].printed = rig.pj.pat[1].printed = 0;
    rig.en.tape_track = TRACK_LOST;
    rig.en.rec_held = 1;
    rig_tick(1, EN_CLOCK_TAPE, 1);
    rig.en.rec_held = 0;
    rig_tick(1200, EN_CLOCK_TAPE);
    CHECK_EQ(rig.en.done, 1);
    CHECK_EQ(rig.pj.on_track[0], TRACK_LOST);
    rig_tick(2, EN_CLOCK_OWN);

    // what is on the tape stays said through a step back and forth of another part's, and through a copy of
    // another pattern onto this one's place in the store
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig_note(0, 0, 53);
    sk_pattern_open(&rig.pj, 1);
    CHECK(en_lock(&rig.en));
    un_push(&rig.un, &rig.pj, &rig.st, 0);
    rig_note(1, 96, 55);
    rig.pj.pat[0].printed = 1;                               // printed after that step was taken
    CHECK_EQ(un_back(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(1)), 0);
    CHECK_EQ(rig.pj.pat[0].printed, 1);
    CHECK_EQ(un_forth(&rig.un, &rig.pj, &rig.st), 0);
    CHECK_EQ(st_count(&rig.st, rig_track(1)), 1);
    CHECK_EQ(rig.pj.pat[0].printed, 1);
    rig.pj.pat[1].printed = 2;
    CHECK(ed_copy_pattern(&rig.pj, &rig.st, &rig.bench, 0, 1));
    CHECK_EQ(rig.pj.pat[1].printed, 2);                      // the copy brings the notes, not what the tape holds
    CHECK_EQ(rig.pj.pat[0].printed, 1);
    en_unlock(&rig.en);

    // the project's file keeps it, pattern by pattern; a file that holds none of it is byte for byte what it was
    // before there was any, and a file cut short inside it still opens
    static u8 file[1 << 16], plain[1 << 16];
    rig.pj.pat[1].printed = 0;
    rig.pj.pat[0].printed = 0;
    u32 bare = cd_save(&rig.pj, &rig.st, plain, sizeof plain);
    CHECK(bare > 0);
    rig.pj.pat[0].printed = 5;
    rig.pj.pat[1].printed = 2;
    // and the tape's track each part is on: a track with a number as it is, any other as not known. A part that
    // is not on the tape is on no track, whatever was left standing there
    rig.pj.on_track[0] = 3;
    rig.pj.on_track[1] = TRACK_START;
    rig.pj.on_track[2] = TRACK_LOST;
    rig.pj.on_track[3] = 2;
    u32 size = cd_save(&rig.pj, &rig.st, file, sizeof file);
    const u32 pairs = bare + 3 + SK_PARTS;                   // "TP" and the count, a track a part, then the pairs
    CHECK_EQ(size, pairs + 4);
    CHECK(!memcmp(file, plain, bare));
    CHECK_EQ(file[bare + 3], 3);
    CHECK_EQ(file[bare + 4], 0);
    CHECK_EQ(file[bare + 5], 0);
    CHECK_EQ(file[bare + 6], 2);
    rig.pj.pat[0].printed = rig.pj.pat[1].printed = 0x80;
    CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, file, size));
    CHECK_EQ(rig.pj.pat[0].printed, 5);
    CHECK_EQ(rig.pj.pat[1].printed, 2);
    CHECK_EQ(rig.pj.on_track[0], 3);
    CHECK_EQ(rig.pj.on_track[1], TRACK_LOST);
    CHECK_EQ(rig.pj.on_track[2], TRACK_LOST);
    CHECK_EQ(rig.pj.on_track[3], TRACK_NONE);
    CHECK_EQ(st_count(&rig.st, sk_track(1, 0)), 1);
    CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, plain, bare));
    CHECK_EQ(rig.pj.pat[0].printed, 0);
    CHECK_EQ(rig.pj.pat[1].printed, 0);
    for (u32 i = 0; i < (u32)SK_PARTS; ++i) CHECK_EQ(rig.pj.on_track[i], TRACK_NONE);
    for (u32 cut = bare; cut < size; ++cut) {
        CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, file, cut));
        CHECK_EQ(rig.pj.pat[0].printed, cut >= pairs + 2 ? 5 : 0);
        CHECK_EQ(rig.pj.pat[1].printed, 0);
        CHECK_EQ(rig.pj.on_track[0], cut >= pairs + 2 ? 3 : TRACK_NONE);
        CHECK_EQ(rig.pj.on_track[2], cut >= pairs + 2 ? TRACK_LOST : TRACK_NONE);
        CHECK_EQ(rig.pj.on_track[1], TRACK_NONE);
        CHECK_EQ(st_count(&rig.st, sk_track(1, 0)), 1);
    }
    file[bare + 2] = 9;                                      // a count of more than the file holds: what is there is taken
    CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, file, size));
    CHECK_EQ(rig.pj.pat[0].printed, 5);
    CHECK_EQ(rig.pj.pat[1].printed, 2);
    CHECK_EQ(rig.pj.on_track[0], 3);
    file[bare + 2] = 2;
    file[bare + 3] = 77;                                     // a track there is none of: not known
    file[pairs] = 200;                                       // a pattern there is none of: passed over
    CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, file, size));
    CHECK_EQ(rig.pj.pat[0].printed, 0);
    CHECK_EQ(rig.pj.pat[1].printed, 2);
    CHECK_EQ(rig.pj.on_track[0], TRACK_NONE);
    CHECK_EQ(rig.pj.on_track[1], TRACK_LOST);
    file[pairs] = 0;
    CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, file, size));
    CHECK_EQ(rig.pj.pat[0].printed, 5);
    CHECK_EQ(rig.pj.on_track[0], TRACK_LOST);
}

// A note as a key played it: on a step, `micro` pulses from it.
static void played_note(unsigned start, unsigned pitch, int micro, unsigned vel = 100) {
    rig_note(0, start, pitch, vel);
    st_notes(&rig.st, rig_track(0))[st_find(&rig.st, rig_track(0), start, pitch)].micro = (s8)micro;
}

// The first part's notes as "start:pitch:velocity" joined by spaces, a '~' after one that carries how it was played.
static std::string laid() {
    std::string out;
    const Note* n = st_notes_c(&rig.st, rig_track(0));
    for (unsigned i = 0; i < st_count(&rig.st, rig_track(0)); ++i) {
        out += (i ? " " : "") + std::to_string(n[i].start) + ":" + std::to_string(n[i].pitch) + ":" + std::to_string(n[i].vel);
        if (n[i].micro) out += "~";
    }
    return out;
}

static void test_snap() {
    printf("snapping to the grid\n");
    // on the grid they were played on: each on its step, how it was played forgotten, the rest of it kept
    rig_start();
    unsigned track = rig_track(0);
    played_note(0, 53, 0);
    played_note(48, 55, -5, 80);
    played_note(96, 53, 2, 90);
    st_notes(&rig.st, track)[1].nudge = 7;
    st_notes(&rig.st, track)[1].len = 31;
    CHECK(laid() == "0:53:100 48:55:80~ 96:53:90~");
    CHECK_EQ(ed_loose(&rig.st, track, 24), 2);
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 24, 384, 384, 0), 2);
    CHECK(laid() == "0:53:100 48:55:80 96:53:90");
    CHECK_EQ(st_notes_c(&rig.st, track)[1].nudge, 7);
    CHECK_EQ(st_notes_c(&rig.st, track)[1].len, 31);
    // nothing left to do: nothing done
    CHECK_EQ(ed_loose(&rig.st, track, 24), 0);
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 24, 384, 384, 0), 0);
    CHECK(laid() == "0:53:100 48:55:80 96:53:90");

    // onto a wider grid, from where each was played: half way goes to the later step; two of one pitch on one
    // step: the louder stays
    rig_start();
    played_note(24, 53, 0, 60);                              // half way between 0 and 48
    played_note(36, 53, 0, 110);
    played_note(60, 53, 3, 90);                              // played at 63
    played_note(60, 55, 12, 70);                             // played at 72: half way again
    played_note(120, 57, -10, 70);                           // played at 110: nearer 96 than 144
    CHECK_EQ(ed_loose(&rig.st, track, 48), 5);
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 48, 384, 384, 0), 5);
    CHECK(laid() == "48:53:110 96:55:70 96:57:70");
    // onto a finer one: a note recorded early on a wide grid goes to the step it was nearest
    rig_start();
    played_note(96, 53, -20);                                // played at 76, on the 1/8 grid
    played_note(192, 53, 0);
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 12, 384, 384, 0), 1);
    CHECK(laid() == "72:53:100 192:53:100");

    // round the loop's end: played just ahead of the first step, that is its step; a first step's note that was
    // recorded far ahead of it goes back before the end
    rig_start();
    played_note(360, 53, 11);                                // played at 371
    played_note(0, 55, -20);                                 // played 20 before the loop came round
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 48, 384, 384, 0), 2);
    CHECK(laid() == "0:53:100 0:55:100");
    rig_start();
    played_note(0, 55, -20);
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 24, 384, 384, 0), 1);
    CHECK(laid() == "360:55:100");

    // a drum with a length of its own goes round that
    rig_start();
    u16 own[SK_LANES];
    memset(own, 0, sizeof own);
    own[en_lane(53)] = 96;
    played_note(84, 53, 5);                                  // played at 89: its loop's first step is nearest
    played_note(84, 55, 5);                                  // the pattern's length: on to 96
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 24, 384, 384, own), 2);
    CHECK(laid() == "0:53:100 96:55:100");
    own[en_lane(53)] = 4;                                    // shorter than how early it was played: its first step
    rig_start();
    played_note(0, 53, -20);
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 24, 384, 384, own), 1);
    CHECK(laid() == "0:53:100");

    // the bars a shortened pattern keeps: their notes stay in them
    rig_start();
    played_note(372, 53, 0);                                 // the last 1/32 of the bar played: round to the first step
    played_note(400, 55, 0);
    played_note(756, 57, 0);                                 // the last 1/32 of the bar kept: no further than its last step
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 48, 384, 768, 0), 3);
    CHECK(laid() == "0:53:100 384:55:100 720:57:100");

    // more notes than the bench holds: nothing is touched
    rig_start();
    played_note(0, 53, 3);
    played_note(24, 53, 3);
    Bench small = { rig.bench.notes, 1 };
    CHECK_EQ(ed_snap(&rig.st, &small, track, 24, 384, 384, 0), -1);
    CHECK(laid() == "0:53:100~ 24:53:100~");

    // quantize off plays them as played; snapped, they are on the grid for good
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.pat[0].track[0].feel.tight = 0;
    played_note(0, 53, 0);
    played_note(96, 55, 5);
    played_note(192, 53, -7);
    play();
    rig_tick(384);
    CHECK(rig_begun() == "0:53 101:55 185:53");
    CHECK(en_lock(&rig.en));
    CHECK_EQ(ed_snap(&rig.st, &rig.bench, track, 24, 384, 384, 0), 2);
    en_unlock(&rig.en);
    size_t from = host.notes.size();
    rig_tick(384);
    CHECK(rig_begun(from) == "384:53 480:55 576:53");
}

static void test_edit() {
    printf("editing\n");
    rig_start();
    unsigned track = rig_track(0);
    CHECK_EQ(ed_toggle(&rig.st, track, 48, 24, 53, 100, 1), 1);
    CHECK_EQ(ed_toggle(&rig.st, track, 48, 24, 55, 90, 1), 1);
    CHECK_EQ(st_count(&rig.st, track), 2);
    CHECK_EQ(ed_step_get(&rig.st, track, 48, 24, (int)en_lane(55), SF_VEL), 90);
    CHECK_EQ(ed_step_add(&rig.st, track, 48, 24, (int)en_lane(55), SF_VEL, 50, 384), 127);
    CHECK_EQ(ed_step_add(&rig.st, track, 48, 24, (int)en_lane(55), SF_REPEATS, 2, 384), 3);
    CHECK_EQ(ed_step_add(&rig.st, track, 48, 24, (int)en_lane(55), SF_CHANCE, -30, 384), 70);
    CHECK_EQ(ed_step_get(&rig.st, track, 48, 24, (int)en_lane(55), SF_LOCK1), -2);
    CHECK_EQ(ed_step_add(&rig.st, track, 48, 24, (int)en_lane(55), SF_LOCK1, 10, 384), 74);
    ed_step_unlock(&rig.st, track, 48, 24, (int)en_lane(55), 1);
    CHECK_EQ(ed_step_get(&rig.st, track, 48, 24, (int)en_lane(55), SF_LOCK1), -2);
    CHECK_EQ(ed_step_get(&rig.st, track, 48, 24, (int)en_lane(53), SF_REPEATS), 1);
    CHECK_EQ(ed_toggle(&rig.st, track, 48, 24, 53, 100, 1), 0);
    CHECK_EQ(st_count(&rig.st, track), 1);

    // the length: doubling copies the notes, shortening keeps them, a longer one fills only what is new
    rig_start();
    track = rig_track(0);
    rig_note(0, 0, 53);
    rig_note(0, 96, 55);
    rig_note(1, 48, 60);
    CHECK(ed_set_bars(&rig.pj, &rig.st, &rig.bench, 0, 2));
    CHECK_EQ(st_count(&rig.st, track), 4);
    CHECK_EQ(st_notes_c(&rig.st, track)[2].start, 384);
    CHECK_EQ(st_notes_c(&rig.st, track)[3].start, 480);
    CHECK_EQ(st_count(&rig.st, rig_track(1)), 2);
    ed_toggle(&rig.st, track, 480, 24, 55, 100, 1);       // change the second bar
    ed_set_bars(&rig.pj, &rig.st, &rig.bench, 0, 1);
    CHECK_EQ(st_count(&rig.st, track), 3);
    CHECK_EQ(en_pattern_len(&rig.pj, 0), 384);
    ed_set_bars(&rig.pj, &rig.st, &rig.bench, 0, 3);      // bar 2 as it was left, bar 3 a copy of bar 1
    CHECK_EQ(st_count(&rig.st, track), 5);
    CHECK_EQ(st_notes_c(&rig.st, track)[3].start, 768);
    CHECK_EQ(st_notes_c(&rig.st, track)[4].start, 864);

    // a euclidean fill of one drum leaves the others
    rig_start();
    track = rig_track(0);
    rig_note(0, 0, 55);
    CHECK(ed_euclid(&rig.st, &rig.bench, track, 53, 100, 1, 3, 8, 0, 24, 384));
    CHECK_EQ(st_count(&rig.st, track), 7);
    std::string at;
    for (unsigned i = 0; i < 7; ++i) {
        const Note* n = &st_notes_c(&rig.st, track)[i];
        if (n->pitch == 53) at += std::to_string(n->start / 24) + " ";
    }
    CHECK(at == "0 3 6 8 11 14 ");
    CHECK(ed_random(&rig.st, &rig.bench, track, &rig.pj.part_of[0], 1, 100, 24, 384, 5));
    CHECK_EQ(ed_clear_lane(&rig.st, &rig.bench, track, (int)en_lane(55)), 1);

    // a starter groove fills the pattern's length
    rig_start();
    ed_set_bars(&rig.pj, &rig.st, &rig.bench, 0, 2);
    CHECK(ed_starter(&rig.pj, &rig.st, &rig.bench, 0, 0, 0));
    CHECK_EQ(st_count(&rig.st, rig_track(0)), 2 * (4 + 4 + 2));
    for (unsigned i = 0; i < STARTERS; ++i) {
        for (unsigned row = 0; row < STARTER_ROWS && STARTER_TABLE[i].row[row].steps; ++row) CHECK_EQ(strlen(STARTER_TABLE[i].row[row].steps), 16);
    }

    // a chord on a step
    rig_start();
    track = rig_track(0);
    rig_note(0, 24, 60, 90, 20);
    CHECK_EQ(ed_step_chord_get(&rig.st, track, 24, 24), 0);
    CHECK_EQ(ed_step_chord(&rig.st, &rig.pj.part_of[0], track, 24, 24, 7), 4);
    CHECK_EQ(st_count(&rig.st, track), 4);
    CHECK_EQ(st_notes_c(&rig.st, track)[3].pitch, 71);
    CHECK_EQ(st_notes_c(&rig.st, track)[3].len, 20);
    CHECK_EQ(ed_step_chord_get(&rig.st, track, 24, 24), 7);
    CHECK_EQ(ed_step_chord(&rig.st, &rig.pj.part_of[0], track, 24, 24, 0), 1);
    CHECK_EQ(st_count(&rig.st, track), 1);

    // a step takes the notes played: the first in place of what it had, the next beside it, the values kept
    u8 have[SK_CHORD_MOST];
    CHECK_EQ(ed_step_chord(&rig.st, &rig.pj.part_of[0], track, 24, 24, 1), 3);   // C E G, each 20 long at 90
    rig_note(0, 48, 72);
    CHECK_EQ(ed_step_pitches(&rig.st, track, 24, 24, have), 3);
    CHECK_EQ(have[0], 60);
    CHECK_EQ(have[2], 67);
    CHECK_EQ(ed_step_pitch(&rig.st, track, 24, 24, 62, 127, 0), 1);
    CHECK_EQ(ed_step_pitches(&rig.st, track, 24, 24, have), 1);
    CHECK_EQ(have[0], 62);
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, ED_ANY, SF_VEL), 90);
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, ED_ANY, SF_LEN), 20);
    CHECK_EQ(ed_step_pitch(&rig.st, track, 24, 24, 65, 127, 1), 1);
    CHECK_EQ(ed_step_pitch(&rig.st, track, 24, 24, 69, 127, 1), 1);
    CHECK_EQ(ed_step_pitch(&rig.st, track, 24, 24, 69, 127, 1), 1);   // one of its notes already: nothing more
    CHECK_EQ(ed_step_pitches(&rig.st, track, 24, 24, have), 3);
    CHECK_EQ(have[1], 65);
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, 69 + ED_PITCH, SF_LEN), 20);
    CHECK_EQ(ed_step_pitch(&rig.st, track, 72, 24, 50, 77, 0), 1);   // an empty step: a note of its own
    CHECK_EQ(ed_step_get(&rig.st, track, 72, 24, ED_ANY, SF_VEL), 77);
    CHECK_EQ(st_count(&rig.st, track), 5);
    // one note of it moved, the others left
    ed_step_add(&rig.st, track, 24, 24, 65 + ED_PITCH, SF_VEL, -40, 384);
    CHECK_EQ(ed_step_move(&rig.st, track, 24, 24, 65, 64, 127), 1);
    CHECK_EQ(ed_step_pitches(&rig.st, track, 24, 24, have), 3);
    CHECK_EQ(have[1], 64);
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, 64 + ED_PITCH, SF_VEL), 50);
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, 62 + ED_PITCH, SF_VEL), 90);
    CHECK_EQ(ed_step_move(&rig.st, track, 24, 24, 64, 69, 127), 1);   // onto another of its notes: that one gives way
    CHECK_EQ(ed_step_pitches(&rig.st, track, 24, 24, have), 2);
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, 69 + ED_PITCH, SF_VEL), 50);
    CHECK_EQ(ed_step_move(&rig.st, track, 24, 24, 40, 41, 66), 1);    // no such note: a new one
    CHECK_EQ(ed_step_get(&rig.st, track, 24, 24, 41 + ED_PITCH, SF_VEL), 66);

    // a step lifted and dropped: the whole chord, with every value, in place of what stood there
    rig_start();
    track = rig_track(0);
    rig_note(0, 24, 60, 90, 20);
    rig_note(0, 24, 64, 80, 30);
    rig_note(0, 30, 67, 70, 40);                             // played a little late: still of that step
    rig_note(0, 48, 72);
    rig_note(0, 96, 50);
    rig_note(0, 96, 52);
    Note lifted[8];
    CHECK_EQ(ed_step_lift(&rig.st, track, 24, 24, ED_ANY, lifted, 8), 3);
    CHECK_EQ(st_count(&rig.st, track), 3);
    CHECK_EQ(ed_step_count(&rig.st, track, 24, 24, ED_ANY), 0);
    CHECK_EQ(ed_step_drop(&rig.st, track, 96, 24, lifted, 3, 24, 1, 0, 384), 3);
    CHECK_EQ(ed_step_pitches(&rig.st, track, 96, 24, have), 3);   // the two that were there are gone
    CHECK_EQ(have[0], 60);
    CHECK_EQ(st_find(&rig.st, track, 102, 67) >= 0, 1);      // as far into the step as it was
    CHECK_EQ(ed_step_get(&rig.st, track, 96, 24, 64 + ED_PITCH, SF_LEN), 30);
    CHECK_EQ(ed_step_drop(&rig.st, track, 24, 24, lifted, 3, 24, 1, 0, 384), 3);   // and again: a copy
    CHECK_EQ(st_count(&rig.st, track), 7);
    CHECK_EQ(ed_step_drop(&rig.st, track, 372, 24, lifted, 3, 24, 1, 0, 378), 2);  // the pattern ends inside the step: what fits
    // one note of a chord lifted: dropped, only a note of the same pitch gives way
    CHECK_EQ(ed_step_lift(&rig.st, track, 24, 24, 64 + ED_PITCH, lifted, 8), 1);
    CHECK_EQ(ed_step_count(&rig.st, track, 24, 24, ED_ANY), 2);
    ed_step_add(&rig.st, track, 96, 24, 64 + ED_PITCH, SF_LEN, 10, 384);
    CHECK_EQ(ed_step_drop(&rig.st, track, 96, 24, lifted, 1, 24, 0, 0, 384), 1);
    CHECK_EQ(ed_step_count(&rig.st, track, 96, 24, ED_ANY), 3);
    CHECK_EQ(ed_step_get(&rig.st, track, 96, 24, 64 + ED_PITCH, SF_LEN), 30);
    // more notes on a step than there is room to lift: the rest stay where they are
    CHECK_EQ(ed_step_lift(&rig.st, track, 96, 24, ED_ANY, lifted, 2), 2);
    CHECK_EQ(ed_step_count(&rig.st, track, 96, 24, ED_ANY), 1);
    // drums: a hit dropped takes the place of that drum's hit only; a whole column takes the column's
    rig_start();
    track = rig_track(0);
    rig_note(0, 0, 53, 100, 24);
    rig_note(0, 0, 55, 60, 24);
    rig_note(0, 48, 53, 30, 24);
    rig_note(0, 48, 60, 30, 24);
    CHECK_EQ(ed_step_lift(&rig.st, track, 0, 24, (int)en_lane(53), lifted, 8), 1);
    CHECK_EQ(ed_step_drop(&rig.st, track, 48, 24, lifted, 1, 0, 0, 1, 384), 1);
    CHECK_EQ(ed_step_count(&rig.st, track, 48, 24, ED_ANY), 2);
    CHECK_EQ(ed_step_get(&rig.st, track, 48, 24, (int)en_lane(53), SF_VEL), 100);
    CHECK_EQ(ed_step_lift(&rig.st, track, 0, 24, ED_ANY, lifted, 8), 1);
    CHECK_EQ(ed_step_drop(&rig.st, track, 48, 24, lifted, 1, 0, 1, 1, 384), 1);
    CHECK_EQ(ed_step_count(&rig.st, track, 48, 24, ED_ANY), 1);
    CHECK_EQ(st_notes_c(&rig.st, track)[0].pitch, 55);

    // a copy of a pattern is every part of it
    rig_start();
    rig_note(0, 0, 53);
    rig_note(3, 24, 60);
    rig.pj.pat[0].bars = 2;
    CHECK(ed_copy_pattern(&rig.pj, &rig.st, &rig.bench, 0, 4));
    CHECK_EQ(st_count(&rig.st, sk_track(4, 3)), 1);
    CHECK_EQ(rig.pj.pat[4].bars, 2);
}

static void test_files() {
    printf("files\n");
    rig_start();
    rig.pj.parts = 8;
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.part_of[1].kind = KIND_SYNTH;
    rig.pj.part_of[1].scale = 3;
    rig.pj.part_of[0].mute = 5;
    rig.pj.pat[0].track[0].feel.swing = 62;
    rig.pj.pat[0].track[0].lane_len[3] = 72;
    rig_note(0, 0, 53, 101, 24);
    rig_note(0, 96, 55, 77, 12);
    Note* n = st_notes(&rig.st, rig_track(0));
    n[1].micro = -5;
    n[1].nudge = 7;
    n[1].chance = 60;
    n[1].cond = 4;
    n[1].flags = 2 | NF_SLIDE | (NF_LOCK0 << 2);
    n[1].lock[2] = 99;
    rig_note(1, 48, 60, 90, 200);
    sk_pattern_open(&rig.pj, 7);
    rig.pj.pat[7].bars = 16;
    rig.pj.pat[7].filled = 16;
    rig.pj.pat[7].sig = 8;
    rig.pj.pattern = 7;
    rig_note(5, 5000, 99, 1, 3);
    rig.pj.song_len = 2;
    rig.pj.song[0] = { 7, 3, -2, 4 };
    rig.pj.song[1] = { 0, 1, 0, 0 };
    rig.pj.passes = SK_PASSES_MOST;                       // the print's settings, at the far end of what the menu sets
    rig.pj.lanes = 1;
    rig.pj.tail = 0;

    static u8 file[65536];
    static Project before;
    static Note notes_before[8];
    unsigned bytes = cd_save(&rig.pj, &rig.st, file, sizeof file);
    CHECK(bytes > 100);
    before = rig.pj;
    unsigned total = rig.st.first[SK_TRACKS];
    memcpy(notes_before, rig.st.pool, total * sizeof(Note));
    CHECK_EQ(cd_save(&rig.pj, &rig.st, file, 40), 0);     // no room: said so
    bytes = cd_save(&rig.pj, &rig.st, file, sizeof file);
    memset(&rig.pj, 0x55, sizeof rig.pj);
    CHECK(cd_load(&rig.pj, &rig.st, &rig.bench, file, bytes));
    CHECK_EQ(memcmp(&before, &rig.pj, sizeof before), 0);
    CHECK_EQ(rig.st.first[SK_TRACKS], total);
    CHECK_EQ(memcmp(notes_before, rig.st.pool, total * sizeof(Note)), 0);
    CHECK_EQ(st_count(&rig.st, sk_track(7, 5)), 1);
    // a file cut short, and a file of noise: a fresh project, no crash
    CHECK_EQ(cd_load(&rig.pj, &rig.st, &rig.bench, file, bytes - 7), 0);
    CHECK_EQ(rig.st.first[SK_TRACKS], 0);
    CHECK_EQ(rig.pj.pat[0].bars, 1);
    unsigned seed = 99;
    for (int round = 0; round < 200; ++round) {
        unsigned size = sk_rand(&seed) % 4000;
        for (unsigned i = 0; i < size; ++i) file[i] = (u8)sk_rand(&seed);
        if (round & 1) {
            file[0] = 'S';
            file[1] = 'K';
            file[2] = 'W';
            file[3] = 'Z';
            file[4] = 1;
            file[5] = 0;
        }
        cd_load(&rig.pj, &rig.st, &rig.bench, file, size);
        CHECK(rig.st.first[SK_TRACKS] <= SK_NOTE_CAP);
        cd_midi_read(&rig.pj, &rig.st, &rig.bench, file, size, 0, 0);
    }

    // MIDI out and in again
    rig_start();
    rig.pj.part_of[0].kind = KIND_DRUM;
    rig.pj.part_of[1].kind = KIND_SYNTH;
    rig.pj.pat[0].bars = 2;
    rig_note(0, 0, 53, 101, 24);
    rig_note(0, 96, 55, 77, 12);
    rig_note(0, 96, 53, 60, 12);
    rig_note(1, 408, 60, 90, 200);
    bytes = cd_midi_write(&rig.pj, &rig.st, &rig.bench, 0, 5208, file, sizeof file);
    CHECK(bytes > 60);
    CHECK(!memcmp(file, "MThd", 4));
    CHECK_EQ(file[11], 3);                      // the tempo's track and two parts
    host.files[0]["out.mid"] = std::string((const char*)file, bytes);
    CHECK_EQ(cd_midi_read(&rig.pj, &rig.st, &rig.bench, file, bytes, 3, 0), 4);
    CHECK_EQ(rig.pj.pat[3].bars, 2);
    CHECK_EQ(st_count(&rig.st, sk_track(3, 0)), 3);
    CHECK_EQ(st_count(&rig.st, sk_track(3, 1)), 1);
    const Note* back = st_notes_c(&rig.st, sk_track(3, 1));
    CHECK_EQ(back[0].start, 408);
    CHECK_EQ(back[0].len, 200);
    CHECK_EQ(back[0].vel, 90);
    CHECK_EQ(st_notes_c(&rig.st, sk_track(3, 0))[2].pitch, 55);
    CHECK_EQ(memcmp(st_notes_c(&rig.st, sk_track(0, 0)), st_notes_c(&rig.st, sk_track(3, 0)), 3 * sizeof(Note)), 0);
}

void test_core() {
    test_small();
    test_store();
    test_play();
    test_record();
    test_count();
    test_print();
    test_edit();
    test_snap();
    test_files();
    test_kept();
}
