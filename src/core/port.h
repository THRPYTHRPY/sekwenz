// sekwenz: what the core and the screens ask of whatever they run on. On the unit src/pack/sekwenz.cpp answers
// with the base's helpers; on the computer host/ answers with stand-ins.
#ifndef SK_PORT_H
#define SK_PORT_H

#include "sk.h"

// Notes, from the sequencer's own calls only (tick, key, run, input).
enum { PORT_NO_MIDI = 1 };
int port_note_on(u32 note, u32 velocity, u32 flags);
int port_note_off(u32 note, u32 flags);
int port_note_bend(u32 note, s32 cents);
void port_restart();                            // the unit's clock back to the start of its beat

// A short section nothing else runs through; no other port call inside one.
u32 port_mask();
void port_unmask(u32 was);
u32 port_ms();

// Painting, from the frame's work only. 480 by 224, colours as PORT_RGB makes them.
#define PORT_RGB(r, g, b) ((((u32)(r) & 0xf8u) << 8) | (((u32)(g) & 0xfcu) << 3) | (((u32)(b) & 0xffu) >> 3))
enum { PORT_WIDE = 480, PORT_TALL = 224 };
void port_box(void* canvas, int x, int y, int w, int h, u32 colour);
void port_line(void* canvas, int x0, int y0, int x1, int y1, int width, u32 colour);
int port_text(void* canvas, int x, int y, const char* text, u32 colour, int scale);

// Files of the pack's two folders, from the frame's work only. Answers as the base's: bytes, or less than 0.
enum { PORT_SHOWN = 0, PORT_HIDDEN = 1 };
enum { PORT_NO_FILE = -1, PORT_NOT_NOW = -3 };
int port_read(u32 folder, const char* name, void* buffer, u32 room);
int port_write(u32 folder, const char* name, const void* data, u32 bytes);
int port_list(u32 folder, char* names, u32 room);
int port_remove(u32 folder, const char* name);

// The value the tape's file keeps for the pack (a JSON text), from the frame's work only.
int port_tape_get(char* out, u32 room);
int port_tape_set(const char* text);

void port_log(const char* text);

// 1: this build carries the "sekwenz lock" layer, so a step can hold the sound's effect knobs. 0: it does not,
// and the screens say nothing of them.
int port_layer();

#endif
