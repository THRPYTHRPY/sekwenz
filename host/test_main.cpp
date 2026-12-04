#include "test.h"

#include <cstdlib>
#include <cstring>

int failures, checks;
Rig rig;

static Note* pool;
static u32* arena;
static Note* bench_notes;

void rig_start() {
    host_reset();
    if (!pool) {
        pool = (Note*)calloc(SK_NOTE_CAP, sizeof(Note));
        arena = (u32*)calloc(262144, 4);
        bench_notes = (Note*)calloc(SK_TRACK_MOST, sizeof(Note));
    }
    memset(&rig, 0, sizeof rig);
    sk_project_fresh(&rig.pj);
    st_start(&rig.st, pool, SK_NOTE_CAP);
    un_start(&rig.un, arena, 262144);
    en_start(&rig.en, &rig.pj, &rig.st, &rig.un);
    rig.bench.notes = bench_notes;
    rig.bench.room = SK_TRACK_MOST;
    rig.instrument = 1;                 // the drum, unless a test says otherwise
}

void rig_tick(unsigned ticks, unsigned clock, unsigned jumped) {
    for (unsigned i = 0; i < ticks; ++i) {
        host.clock = rig.count;
        host.ms += 5;
        en_tick(&rig.en, rig.instrument, rig.count, clock, i == 0 ? jumped : 0, 12000, 5208);
        ++rig.count;
    }
}

unsigned rig_track(unsigned part) {
    return sk_track(rig.pj.pattern, part);
}

void rig_note(unsigned part, unsigned start, unsigned pitch, unsigned vel, unsigned len) {
    Note n;
    memset(&n, 0, sizeof n);
    n.start = start;
    n.len = (u16)len;
    n.pitch = (u8)pitch;
    n.vel = (u8)vel;
    n.chance = 100;
    st_insert(&rig.st, rig_track(part), &n);
}

std::string rig_begun(size_t from, bool with_velocity) {
    std::string out;
    char text[48];
    for (size_t i = from; i < host.notes.size(); ++i) {
        const HostNote& n = host.notes[i];
        if (n.on != 1) continue;
        if (with_velocity) snprintf(text, sizeof text, "%u:%u:%u", n.at, n.note, n.velocity);
        else snprintf(text, sizeof text, "%u:%u", n.at, n.note);
        if (!out.empty()) out += " ";
        out += text;
    }
    return out;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    test_core();
    test_ui();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
