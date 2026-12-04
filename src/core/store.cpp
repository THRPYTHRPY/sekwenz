#include "store.h"

enum { NOTE_WORDS = sizeof(Note) / 4, PATTERN_WORDS = (sizeof(Pattern) + 3) / 4, ENTRY_HEAD = 2 + PATTERN_WORDS + SK_PARTS };

void st_start(Store* s, Note* pool, u32 cap) {
    s->pool = pool;
    s->cap = cap;
    for (u32 i = 0; i <= (u32)SK_TRACKS; ++i) s->first[i] = 0;
}

u32 st_count(const Store* s, u32 track) {
    return track < (u32)SK_TRACKS ? s->first[track + 1] - s->first[track] : 0;
}

Note* st_notes(Store* s, u32 track) {
    return s->pool + s->first[track < (u32)SK_TRACKS ? track : 0];
}

const Note* st_notes_c(const Store* s, u32 track) {
    return s->pool + s->first[track < (u32)SK_TRACKS ? track : 0];
}

u32 st_lower(const Store* s, u32 track, u32 start) {
    const Note* n = st_notes_c(s, track);
    u32 lo = 0, hi = st_count(s, track);
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (n[mid].start < start) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

int st_find(const Store* s, u32 track, u32 start, u32 pitch) {
    const Note* n = st_notes_c(s, track);
    u32 count = st_count(s, track);
    for (u32 i = st_lower(s, track, start); i < count && n[i].start == start; ++i) {
        if (n[i].pitch == pitch) return (int)i;
    }
    return -1;
}

static void shift_tracks(Store* s, u32 track, int by) {
    for (u32 k = track + 1; k <= (u32)SK_TRACKS; ++k) s->first[k] = (u32)((int)s->first[k] + by);
}

int st_insert(Store* s, u32 track, const Note* n) {
    if (track >= (u32)SK_TRACKS) return -1;
    u32 total = s->first[SK_TRACKS], count = st_count(s, track);
    if (total >= s->cap || count >= (u32)SK_TRACK_MOST) return -1;
    const Note* have = st_notes_c(s, track);
    u32 at = st_lower(s, track, n->start);
    while (at < count && have[at].start == n->start && have[at].pitch < n->pitch) ++at;
    u32 place = s->first[track] + at;
    sk_copy(s->pool + place + 1, s->pool + place, (total - place) * sizeof(Note));
    s->pool[place] = *n;
    shift_tracks(s, track, 1);
    return (int)at;
}

void st_remove(Store* s, u32 track, u32 index) {
    if (track >= (u32)SK_TRACKS || index >= st_count(s, track)) return;
    u32 total = s->first[SK_TRACKS], place = s->first[track] + index;
    sk_copy(s->pool + place, s->pool + place + 1, (total - place - 1) * sizeof(Note));
    shift_tracks(s, track, -1);
}

int st_replace(Store* s, u32 track, const Note* notes, u32 count) {
    if (track >= (u32)SK_TRACKS || count > (u32)SK_TRACK_MOST) return 0;
    u32 total = s->first[SK_TRACKS], had = st_count(s, track);
    if (total - had + count > s->cap) return 0;
    u32 end = s->first[track + 1];
    if (count != had) {
        sk_copy(s->pool + s->first[track] + count, s->pool + end, (total - end) * sizeof(Note));
        shift_tracks(s, track, (int)count - (int)had);
    }
    if (count) sk_copy(s->pool + s->first[track], notes, count * sizeof(Note));
    return 1;
}

static int before(const Note* a, const Note* b) {
    return a->start < b->start || (a->start == b->start && a->pitch < b->pitch);
}

void st_sort(Note* notes, u32 count) {
    u32 gap = 1;
    while (gap < count) gap = gap * 3 + 1;
    while (gap > 1) {
        gap = sk_udiv(gap - 1, 3);
        for (u32 i = gap; i < count; ++i) {
            Note held = notes[i];
            u32 j = i;
            while (j >= gap && before(&held, &notes[j - gap])) {
                notes[j] = notes[j - gap];
                j -= gap;
            }
            notes[j] = held;
        }
    }
}

u32 st_pattern_notes(const Store* s, u32 pattern) {
    if (pattern >= (u32)SK_PATTERNS) return 0;
    return s->first[sk_track(pattern, SK_PARTS - 1) + 1] - s->first[sk_track(pattern, 0)];
}

// ---------------------------------------------------------------- the undo

void un_start(Undo* u, u32* arena, u32 words) {
    u->arena = arena;
    u->words = words;
    un_forget(u);
}

void un_forget(Undo* u) {
    u->low_top = 0;
    u->high_bottom = u->words;
    u->back_n = 0;
    u->forth_n = 0;
}

static u32 entry_words(const Store* s, u32 pattern) {
    return (u32)ENTRY_HEAD + st_pattern_notes(s, pattern) * (u32)NOTE_WORDS;
}

static void entry_write(u32* to, const Project* p, const Store* s, u32 pattern) {
    to[0] = entry_words(s, pattern);
    to[1] = pattern;
    to[1 + PATTERN_WORDS] = 0;
    sk_copy(to + 2, &p->pat[pattern], sizeof(Pattern));
    u32* counts = to + 2 + PATTERN_WORDS;
    u32* notes = to + ENTRY_HEAD;
    for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
        u32 track = sk_track(pattern, part), n = st_count(s, track);
        counts[part] = n;
        sk_copy(notes, st_notes_c(s, track), n * sizeof(Note));
        notes += n * (u32)NOTE_WORDS;
    }
}

static u32 entry_apply(const u32* from, Project* p, Store* s) {
    u32 pattern = from[1];
    if (pattern >= (u32)SK_PATTERNS) return 0;
    u8 printed = p->pat[pattern].printed;                 // what is on the tape is no step's to say
    sk_copy(&p->pat[pattern], from + 2, sizeof(Pattern));
    p->pat[pattern].printed = printed;
    const u32* counts = from + 2 + PATTERN_WORDS;
    const u32* notes = from + ENTRY_HEAD;
    for (u32 part = 0; part < (u32)SK_PARTS; ++part) {
        st_replace(s, sk_track(pattern, part), (const Note*)notes, counts[part]);
        notes += counts[part] * (u32)NOTE_WORDS;
    }
    return pattern;
}

static void drop_oldest(Undo* u) {
    u32 size = u->arena[0];
    sk_copy(u->arena, u->arena + size, (u->low_top - size) * 4);
    u->low_top -= size;
    for (u32 i = 1; i < u->back_n; ++i) u->back_at[i - 1] = u->back_at[i] - size;
    --u->back_n;
}

// The pattern as it is now onto the stack of steps back; 0 when even an empty stack has no room for it.
static int push_back(Undo* u, const Project* p, const Store* s, u32 pattern) {
    u32 size = entry_words(s, pattern);
    while (u->back_n == (u32)SK_UNDO_MOST || u->low_top + size > u->high_bottom) {
        if (u->back_n == 0) return 0;
        drop_oldest(u);
    }
    entry_write(u->arena + u->low_top, p, s, pattern);
    u->back_at[u->back_n++] = u->low_top;
    u->low_top += size;
    return 1;
}

int un_push(Undo* u, const Project* p, const Store* s, u32 pattern) {
    if (u->arena == 0 || pattern >= (u32)SK_PATTERNS) return 0;
    u->high_bottom = u->words;
    u->forth_n = 0;
    return push_back(u, p, s, pattern);
}

int un_next(const Undo* u, u32 forth) {
    if (u->arena == 0 || (forth ? u->forth_n : u->back_n) == 0) return -1;
    return (int)u->arena[(forth ? u->forth_at[u->forth_n - 1] : u->back_at[u->back_n - 1]) + 1];
}

int un_back(Undo* u, Project* p, Store* s) {
    if (u->arena == 0 || u->back_n == 0) return -1;
    u32 pattern = u->arena[u->back_at[u->back_n - 1] + 1];
    u32 size = entry_words(s, pattern);
    while (u->high_bottom - u->low_top < size && u->back_n > 1) drop_oldest(u);
    if (u->high_bottom - u->low_top >= size && u->forth_n < (u32)SK_UNDO_MOST) {
        u->high_bottom -= size;
        entry_write(u->arena + u->high_bottom, p, s, pattern);
        u->forth_at[u->forth_n++] = u->high_bottom;
    } else {
        u->high_bottom = u->words;                        // no room to keep the way forward
        u->forth_n = 0;
    }
    u32 top = u->back_at[u->back_n - 1];
    entry_apply(u->arena + top, p, s);
    --u->back_n;
    u->low_top = top;
    return (int)pattern;
}

int un_forth(Undo* u, Project* p, Store* s) {
    if (u->arena == 0 || u->forth_n == 0) return -1;
    u32 at = u->forth_at[u->forth_n - 1];
    u32 pattern = u->arena[at + 1];
    if (!push_back(u, p, s, pattern)) return -1;
    entry_apply(u->arena + at, p, s);
    --u->forth_n;
    u->high_bottom = at + u->arena[at];
    return (int)pattern;
}
