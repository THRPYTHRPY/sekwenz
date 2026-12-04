// sekwenz: the small things everything else stands on. No standard library, no floating point, and no division
// the compiler would hand to a runtime: sk_udiv and its kin do it by shifting.
#ifndef SK_H
#define SK_H

typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;
typedef int s32;

u32 sk_udiv(u32 n, u32 d);                    // n / d; d == 0 answers 0
u32 sk_umod(u32 n, u32 d);                    // n % d; d == 0 answers 0
s32 sk_sdiv(s32 n, s32 d);                    // toward zero
void sk_copy(void* to, const void* from, u32 bytes);   // the two may overlap
void sk_zero(void* to, u32 bytes);
u32 sk_hash(u32 a, u32 b, u32 c);
u32 sk_rand(u32* state);
u32 sk_len(const char* s);
int sk_same(const char* a, const char* b);
int sk_ends(const char* s, const char* tail);

static inline s32 sk_min(s32 a, s32 b) { return a < b ? a : b; }
static inline s32 sk_max(s32 a, s32 b) { return a > b ? a : b; }
static inline s32 sk_clamp(s32 v, s32 lo, s32 hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline u32 sk_scale(u32 r, u32 n) { return ((r & 0xffffu) * n) >> 16; }   // 0..n-1 from 16 random bits

// A text being put together in a buffer of the caller's.
struct SkText {
    char* out;
    u32 at, room;
};
void tx_start(SkText* t, char* out, u32 room);
void tx_s(SkText* t, const char* s);
void tx_c(SkText* t, char c);
void tx_u(SkText* t, u32 n);
void tx_i(SkText* t, s32 n);
void tx_u2(SkText* t, u32 n);                 // two digits
void tx_hex(SkText* t, u32 n, u32 digits);
void tx_note(SkText* t, u32 pitch);           // "C#3"

#endif
