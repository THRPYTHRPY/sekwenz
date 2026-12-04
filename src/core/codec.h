// sekwenz: a project as a file, and standard MIDI files in and out. Nothing here trusts what it reads.
#ifndef SK_CODEC_H
#define SK_CODEC_H

#include "edit.h"

u32 cd_save(const Project* p, const Store* s, u8* out, u32 room);                 // the bytes written; 0 when they do not fit
int cd_load(Project* p, Store* s, const Bench* b, const u8* data, u32 bytes);     // 1 read; 0 not a project (a fresh one stands)

// The pattern's parts as a format 1 file, a track a part, 96 ticks a quarter. `us` is the microseconds a pulse.
u32 cd_midi_write(const Project* p, const Store* s, const Bench* b, u32 pattern, u32 us, u8* out, u32 room);
// A file's tracks into the pattern's parts from `part` on. Answers the notes taken, or -1 for no MIDI file.
int cd_midi_read(Project* p, Store* s, const Bench* b, const u8* data, u32 bytes, u32 pattern, u32 part);

#endif
