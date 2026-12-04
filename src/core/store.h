// sekwenz: where the notes lie, and the undo.
//
// All the notes of a project stand in one array, track after track (a track is one part of one pattern), each
// track sorted by start and then pitch. `first` says where each track begins. Putting a note in moves everything
// behind it up by one: a project of a few thousand notes costs a few microseconds.
#ifndef SK_STORE_H
#define SK_STORE_H

#include "model.h"

struct Store {
    Note* pool;
    u32 cap;
    u32 first[SK_TRACKS + 1];       // first[SK_TRACKS] is how many notes there are
};

static inline u32 sk_track(u32 pattern, u32 part) { return pattern * (u32)SK_PARTS + part; }

void st_start(Store* s, Note* pool, u32 cap);
u32 st_count(const Store* s, u32 track);
Note* st_notes(Store* s, u32 track);
const Note* st_notes_c(const Store* s, u32 track);
u32 st_lower(const Store* s, u32 track, u32 start);               // the first note of the track at `start` or later
int st_find(const Store* s, u32 track, u32 start, u32 pitch);     // its place in the track, or -1
int st_insert(Store* s, u32 track, const Note* n);                // its place, or -1 when there is no room
void st_remove(Store* s, u32 track, u32 index);
int st_replace(Store* s, u32 track, const Note* notes, u32 count);   // sorted notes in place of the track's; 1 done
void st_sort(Note* notes, u32 count);
u32 st_pattern_notes(const Store* s, u32 pattern);

// The undo: whole patterns as they were, the steps back in a stack from the arena's bottom and the steps forward
// again in one from its top.
struct Undo {
    u32* arena;
    u32 words;
    u32 low_top, high_bottom;
    u32 back_at[SK_UNDO_MOST], back_n;
    u32 forth_at[SK_UNDO_MOST], forth_n;
};

void un_start(Undo* u, u32* arena, u32 words);
void un_forget(Undo* u);
int un_push(Undo* u, const Project* p, const Store* s, u32 pattern);    // before a change; 1 when kept
int un_back(Undo* u, Project* p, Store* s);                             // the pattern it changed, or -1
int un_forth(Undo* u, Project* p, Store* s);
int un_next(const Undo* u, u32 forth);                                  // the pattern the next step back (or forth) would change, or -1

#endif
