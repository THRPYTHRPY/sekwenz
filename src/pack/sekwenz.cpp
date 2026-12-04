// sekwenz on the unit: the functions the base calls, and what the core and the screens ask of it (src/core/port.h)
// answered with the base's helpers. The only source that knows the base.
//
// The threads. `tick`, `key` and `run` come on the audio thread, `input` on the key thread or the audio thread,
// `frame`, `shown` and `changed` on the display thread, `wave` on the audio thread. Files, values and painting
// are the frame's alone; notes are never begun or ended from the frame. Nothing here waits.
#include "build_r6e_card.h"

#include "../ui/app.h"

// The card, written by the pack tool from recipe.json.
extern "C" const Op1fCard op1f_card_sekwenz OP1F_NAMED("op1f_card_sekwenz");

// The asks, in recipe.json's order.
enum { ASK_SEQUENCER = 0, ASK_MEMORY = 1, ASK_KEEPS = 2, ASK_LOCK = 3 };
// The folders, in recipe.json's order: PORT_SHOWN and PORT_HIDDEN.

// The working memory: the app, the notes, the undo, a bench to sort on, and room for one file.
enum {
    APP_ROOM = 32768,
    POOL_NOTES = 100000,
    UNDO_WORDS = 262144,
    BENCH_NOTES = 16384,
    FILE_ROOM = 1048576,
    MEMORY_BYTES = 4718592
};
static_assert(sizeof(App) <= APP_ROOM, "the app has outgrown its room");
static_assert(sizeof(Note) == 20, "a note is twenty bytes");
static_assert(APP_ROOM + POOL_NOTES * 20 + UNDO_WORDS * 4 + BENCH_NOTES * 20 + FILE_ROOM <= MEMORY_BYTES, "the memory asked for is too small");

static const char TAPE_KEY[] = "sekwenz_project";
static const char LOG_FILE[] = "op1f/sekwenz.cpp";

static App* volatile app;                   // 0 until the memory is there and the app has started
static volatile unsigned tape_pending;      // what `changed` said before the app had started
static volatile unsigned shown_where, shown_how;
static unsigned stood, waited, said;

// ---------------------------------------------------------------- what the core asks

int port_note_on(u32 note, u32 velocity, u32 flags) {
    return op1f_note_on(&op1f_card_sekwenz, note, velocity, flags & (u32)PORT_NO_MIDI ? (unsigned)OP1F_NOTE_NO_MIDI : 0u);
}

int port_note_off(u32 note, u32 flags) {
    return op1f_note_off(&op1f_card_sekwenz, note, flags & (u32)PORT_NO_MIDI ? (unsigned)OP1F_NOTE_NO_MIDI : 0u);
}

int port_note_bend(u32 note, s32 cents) {
    return op1f_note_bend(&op1f_card_sekwenz, note, cents);
}

void port_restart() {
    op1f_seq_restart(&op1f_card_sekwenz);
}

u32 port_mask() {
    return op1f_mask();
}

void port_unmask(u32 was) {
    op1f_unmask(was);
}

u32 port_ms() {
    return op1f_ms();
}

void port_box(void* canvas, int x, int y, int w, int h, u32 colour) {
    op1f_paint_box(canvas, x, y, w, h, colour);
}

void port_line(void* canvas, int x0, int y0, int x1, int y1, int width, u32 colour) {
    op1f_paint_line(canvas, x0, y0, x1, y1, width, colour);
}

int port_text(void* canvas, int x, int y, const char* text, u32 colour, int scale) {
    return op1f_paint_text(canvas, x, y, text, colour, scale);
}

int port_read(u32 folder, const char* name, void* buffer, u32 room) {
    return op1f_read(&op1f_card_sekwenz, folder, name, buffer, room);
}

int port_write(u32 folder, const char* name, const void* data, u32 bytes) {
    return op1f_write(&op1f_card_sekwenz, folder, name, data, bytes);
}

int port_list(u32 folder, char* names, u32 room) {
    return op1f_list(&op1f_card_sekwenz, folder, names, room);
}

int port_remove(u32 folder, const char* name) {
    return op1f_remove(&op1f_card_sekwenz, folder, name);
}

int port_tape_get(char* out, u32 room) {
    return op1f_value_get(&op1f_card_sekwenz, OP1F_KEEP_TAPE, 0, TAPE_KEY, out, room);
}

int port_tape_set(const char* text) {
    return op1f_value_set(&op1f_card_sekwenz, OP1F_KEEP_TAPE, 0, TAPE_KEY, text);
}

void port_log(const char* text) {
    op1f_log(3, LOG_FILE, 1, "%s", text);
}

// ---------------------------------------------------------------- the sequencer's calls

extern "C" void sekwenz_tick(const Op1fTick* now) OP1F_NAMED("sekwenz_tick");
extern "C" void sekwenz_tick(const Op1fTick* now) {
    App* a = app;
    if (!a || now->bytes < 32u) return;
    en_tick(&a->en, now->host, now->count, now->clock, now->jumped, now->tempo, now->us);
}

extern "C" int sekwenz_key(const Op1fKey* event) OP1F_NAMED("sekwenz_key");
extern "C" int sekwenz_key(const Op1fKey* event) {
    App* a = app;
    if (!a || event->bytes < 32u) return 0;
    if (event->what != (unsigned)OP1F_DOWN && event->what != (unsigned)OP1F_UP) return 0;
    return en_key(&a->en, event->host, event->key, event->note, event->velocity, event->what == (unsigned)OP1F_DOWN, event->shift,
                  event->from == (unsigned)OP1F_FROM_MIDI);
}

extern "C" void sekwenz_run(unsigned host, unsigned how) OP1F_NAMED("sekwenz_run");
extern "C" void sekwenz_run(unsigned host, unsigned how) {
    App* a = app;
    if (a) en_run(&a->en, host, how == (unsigned)OP1F_RUN_ON);
}

extern "C" int sekwenz_playing(unsigned host) OP1F_NAMED("sekwenz_playing");
extern "C" int sekwenz_playing(unsigned host) {
    App* a = app;
    return a && a->en.running && !a->en.done && a->en.host == host;
}

extern "C" void sekwenz_shown(unsigned where, unsigned how) OP1F_NAMED("sekwenz_shown");
extern "C" void sekwenz_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
    App* a = app;
    if (a) app_shown(a, where, how);
}

// ---------------------------------------------------------------- the tape's value

extern "C" void sekwenz_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("sekwenz_changed");
extern "C" void sekwenz_changed(unsigned where, unsigned which, unsigned how) {
    if (where != (unsigned)OP1F_KEEP_TAPE) return;
    App* a = app;
    if (a) app_tape(a, how);
    else if (how == (unsigned)OP1F_KEPT_LOADED || how == (unsigned)OP1F_KEPT_MADE) tape_pending = how;
}

// ---------------------------------------------------------------- the keys and the knobs

extern "C" int sekwenz_input(const Op1fInput* e) OP1F_NAMED("sekwenz_input");
extern "C" int sekwenz_input(const Op1fInput* e) {
    App* a = app;
    if (!a || e->bytes < 36u) return 0;
    u32 thread = e->bytes >= 40u ? e->thread : 1u;
    return (int)app_input(a, e->what, e->key, e->turn, e->mode, e->shift, e->mine, thread);
}

// ---------------------------------------------------------------- the locks: the sound's effect knobs, a step long

// Called a block for the sound that rides "sekwenz lock" and plays now. The engine says which knobs a step has
// locked and where; everything else stays as the owner set it.
extern "C" void sekwenz_wave(Op1fWaveBlock* now) OP1F_NAMED("sekwenz_wave");
extern "C" void sekwenz_wave(Op1fWaveBlock* now) {
    App* a = app;
    if (!a || now->bytes < 84u) return;
    u32 word = a->en.wave;
    if (!(word & 15u)) return;
    u32 drum = now->place >= (unsigned)OP1F_PLACE_DRUM ? 1u : 0u;
    if (now->place >= 16u || drum != (a->en.host & 1u)) return;
    u32 count = now->effect_count > 4u ? 4u : now->effect_count;
    for (u32 k = 0; k < count; ++k) {
        if (!(word & (1u << k))) continue;
        u32 v = (word >> (4u + 7u * k)) & 127u;
        int low = now->effect_low[k], high = now->effect_high[k];
        if (high <= low) continue;
        u32 range = (u32)(high - low), up;
        if (range <= 100000u) up = (range * v * 129u + 8192u) >> 14;       // range * v / 127, nothing divided
        else up = (range >> 7) * v;
        if (up > range) up = range;
        now->effect_values[k] = low + (int)up;
    }
}

// ---------------------------------------------------------------- the frame

static App* start() {
    u8* block = (u8*)op1f_memory(&op1f_card_sekwenz, ASK_MEMORY);
    if (!block) return 0;
    App* a = (App*)block;
    AppMem m;
    u8* at = block + APP_ROOM;
    m.pool = (Note*)at;
    m.pool_cap = POOL_NOTES;
    at += (u32)POOL_NOTES * 20u;
    m.undo = (u32*)at;
    m.undo_words = UNDO_WORDS;
    at += (u32)UNDO_WORDS * 4u;
    m.bench = (Note*)at;
    m.bench_room = BENCH_NOTES;
    at += (u32)BENCH_NOTES * 20u;
    m.file = at;
    m.file_room = FILE_ROOM;
    app_start(a, &m);
    app_shown(a, shown_where, shown_how);
    u32 pending = tape_pending;
    if (pending) app_tape(a, pending);
    app = a;                                               // from here on the other calls find it
    return a;
}

extern "C" void sekwenz_frame(const Op1fFrame* now) OP1F_NAMED("sekwenz_frame");
extern "C" void sekwenz_frame(const Op1fFrame* now) {
    if (now->bytes < 40u) return;
    if (!stood && op1f_page_stand_in(&op1f_card_sekwenz, ASK_SEQUENCER, 0)) stood = 1;
    u32 mine = now->page == &op1f_card_sekwenz ? 1u : 0u;
    App* a = app;
    if (!a) a = start();
    if (!a) {
        // the memory is cleared over the first frames; refused, it never comes
        if (waited < 100000u) ++waited;
        if (waited == 600u && !said) {
            said = 1;
            op1f_log(1, LOG_FILE, 2, "sekwenz: no working memory was given (%d bytes asked for): it cannot run", (int)MEMORY_BYTES);
        }
        if (mine && now->canvas) {
            op1f_paint_box(now->canvas, 0, 0, PORT_WIDE, PORT_TALL, 0);
            op1f_paint_text(now->canvas, 24, 60, "sekwenz", PORT_RGB(0xcd, 0xd0, 0xc2), 4);
            op1f_paint_text(now->canvas, 24, 110, waited < 600u ? "one moment" : "no memory was given:", PORT_RGB(0xa2, 0xa4, 0xa6), 2);
            if (waited >= 600u) op1f_paint_text(now->canvas, 24, 134, "take another pack off the unit", PORT_RGB(0xa2, 0xa4, 0xa6), 2);
        }
        return;
    }
    app_frame(a, now->canvas, now->mode, mine, now->disk);
}
