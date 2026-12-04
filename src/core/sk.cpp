#include "sk.h"

u32 sk_udiv(u32 n, u32 d) {
    if (d == 0) return 0;
    if (d == 1) return n;
    u32 q = 0, r = 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) {
            r -= d;
            q |= 1u << i;
        }
    }
    return q;
}

u32 sk_umod(u32 n, u32 d) {
    if (d == 0) return 0;
    if (n < d) return n;
    u32 r = 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) r -= d;
    }
    return r;
}

s32 sk_sdiv(s32 n, s32 d) {
    u32 un = n < 0 ? (u32)0 - (u32)n : (u32)n, ud = d < 0 ? (u32)0 - (u32)d : (u32)d;
    u32 q = sk_udiv(un, ud);
    return ((n < 0) != (d < 0)) ? -(s32)q : (s32)q;
}

void sk_copy(void* to, const void* from, u32 bytes) {
    u8* t = (u8*)to;
    const u8* f = (const u8*)from;
    if (t == f || bytes == 0) return;
    u32 aligned = ((((u32)(unsigned long)t) | ((u32)(unsigned long)f) | bytes) & 3u) == 0;
    if (t < f) {
        if (aligned) {
            u32* tw = (u32*)to;
            const u32* fw = (const u32*)from;
            for (u32 n = bytes >> 2; n; --n) *tw++ = *fw++;
        } else {
            for (; bytes; --bytes) *t++ = *f++;
        }
    } else {
        if (aligned) {
            u32* tw = (u32*)to + (bytes >> 2);
            const u32* fw = (const u32*)from + (bytes >> 2);
            for (u32 n = bytes >> 2; n; --n) *--tw = *--fw;
        } else {
            t += bytes;
            f += bytes;
            for (; bytes; --bytes) *--t = *--f;
        }
    }
}

void sk_zero(void* to, u32 bytes) {
    u8* t = (u8*)to;
    for (; bytes; --bytes) *t++ = 0;
}

u32 sk_hash(u32 a, u32 b, u32 c) {
    u32 h = a * 0x9e3779b1u + 0x7f4a7c15u;
    h ^= h >> 15;
    h = (h + b) * 0x85ebca6bu;
    h ^= h >> 13;
    h = (h + c) * 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

u32 sk_rand(u32* state) {
    u32 x = *state ? *state : 0x2545f491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

u32 sk_len(const char* s) {
    u32 n = 0;
    while (s[n]) ++n;
    return n;
}

int sk_same(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

int sk_ends(const char* s, const char* tail) {
    u32 n = sk_len(s), m = sk_len(tail);
    if (m > n) return 0;
    return sk_same(s + (n - m), tail);
}

void tx_start(SkText* t, char* out, u32 room) {
    t->out = out;
    t->at = 0;
    t->room = room;
    if (room) out[0] = 0;
}

void tx_c(SkText* t, char c) {
    if (t->at + 1 < t->room) {
        t->out[t->at++] = c;
        t->out[t->at] = 0;
    }
}

void tx_s(SkText* t, const char* s) {
    while (*s) tx_c(t, *s++);
}

void tx_u(SkText* t, u32 n) {
    char digits[12];
    u32 k = 0;
    do {
        u32 q = sk_udiv(n, 10);
        digits[k++] = (char)('0' + (n - q * 10));
        n = q;
    } while (n != 0 && k < sizeof digits);
    while (k > 0) tx_c(t, digits[--k]);
}

void tx_i(SkText* t, s32 n) {
    if (n < 0) {
        tx_c(t, '-');
        tx_u(t, (u32)0 - (u32)n);
    } else {
        tx_u(t, (u32)n);
    }
}

void tx_u2(SkText* t, u32 n) {
    if (n < 10) tx_c(t, '0');
    tx_u(t, n);
}

void tx_hex(SkText* t, u32 n, u32 digits) {
    static const char HEX[] = "0123456789abcdef";
    for (u32 i = digits; i > 0; --i) tx_c(t, HEX[(n >> ((i - 1) * 4)) & 15u]);
}

void tx_note(SkText* t, u32 pitch) {
    static const char NAMES[12][3] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    u32 octave = sk_udiv(pitch, 12);
    tx_s(t, NAMES[pitch - octave * 12]);
    tx_i(t, (s32)octave - 1);
}
