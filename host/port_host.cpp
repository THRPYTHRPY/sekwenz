// The port, answered on the computer. The font is open-field's own (MIT), taken from its source by host/font.py
// when the tests are built, so that a picture here has the letters the unit will draw.
#include "host.h"

#include <zlib.h>

#include <cstdio>
#include <cstring>

Host host;

static const unsigned char FONT[95][7] = {
#include "font.inc"
};

void host_reset() {
    host = Host();
}

void host_clear_screen() {
    memset(host.screen, 0, sizeof host.screen);
}

unsigned host_pixel(int x, int y) {
    if (x < 0 || y < 0 || x >= PORT_WIDE || y >= PORT_TALL) return 0;
    return host.screen[y * PORT_WIDE + x];
}

int port_note_on(u32 note, u32 velocity, u32 flags) {
    if (note > 127 || velocity == 0 || velocity > 127 || host.sounding[note]) {
        ++host.refused;
        return 0;
    }
    host.sounding[note] = 1;
    host.notes.push_back({ host.clock, 1, note, velocity, flags, 0 });
    return 1;
}

int port_note_off(u32 note, u32 flags) {
    if (note > 127 || !host.sounding[note]) {
        ++host.refused;
        return 0;
    }
    host.sounding[note] = 0;
    host.notes.push_back({ host.clock, 0, note, 0, flags, 0 });
    return 1;
}

int port_note_bend(u32 note, s32 cents) {
    host.notes.push_back({ host.clock, 2, note, 0, 0, cents });
    return 1;
}

void port_restart() {
    ++host.restarts;
}

u32 port_mask() {
    return 0;
}

void port_unmask(u32) {
}

u32 port_ms() {
    return host.ms;
}

void port_box(void* canvas, int x, int y, int w, int h, u32 colour) {
    if (!canvas) return;
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < PORT_TALL; ++yy) {
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < PORT_WIDE; ++xx) host.screen[yy * PORT_WIDE + xx] = (unsigned short)colour;
    }
}

void port_line(void* canvas, int x0, int y0, int x1, int y1, int width, u32 colour) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy;
    int half = width / 2;
    for (;;) {
        port_box(canvas, x0 - half, y0 - half, width, width, colour);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

int port_text(void* canvas, int x, int y, const char* text, u32 colour, int scale) {
    if (!text || scale < 1 || scale > 8) return 0;
    int n = (int)strlen(text);
    if (n == 0) return 0;
    for (int i = 0; i < n; ++i) {
        unsigned c = (unsigned char)text[i];
        if (c < 0x20 || c > 0x7e) c = '?';
        const unsigned char* rows = FONT[c - 0x20];
        for (int r = 0; r < 7; ++r) {
            for (int b = 0; b < 5; ++b) {
                if (rows[r] & (0x10 >> b)) port_box(canvas, x + i * 6 * scale + b * scale, y + r * scale, scale, scale, colour);
            }
        }
    }
    return (n * 6 - 1) * scale;
}

int port_read(u32 folder, const char* name, void* buffer, u32 room) {
    auto& files = host.files[folder & 1];
    auto it = files.find(name);
    if (it == files.end()) return PORT_NO_FILE;
    if (it->second.size() > room) return -2;
    memcpy(buffer, it->second.data(), it->second.size());
    return (int)it->second.size();
}

int port_write(u32 folder, const char* name, const void* data, u32 bytes) {
    if (bytes > 1048576) return -2;
    host.files[folder & 1][name] = std::string((const char*)data, bytes);
    return (int)bytes;
}

int port_list(u32 folder, char* names, u32 room) {
    u32 at = 0;
    int count = 0;
    for (auto& f : host.files[folder & 1]) {
        if (at + f.first.size() + 1 > room) break;
        memcpy(names + at, f.first.c_str(), f.first.size() + 1);
        at += (u32)f.first.size() + 1;
        ++count;
    }
    return count;
}

int port_remove(u32 folder, const char* name) {
    return host.files[folder & 1].erase(name) ? 0 : PORT_NO_FILE;
}

int port_tape_get(char* out, u32 room) {
    if (!host.tape_ready) return PORT_NOT_NOW;
    if (host.tape.empty()) return PORT_NO_FILE;
    if (host.tape.size() + 1 > room) return -2;
    memcpy(out, host.tape.c_str(), host.tape.size() + 1);
    return (int)host.tape.size();
}

int port_tape_set(const char* text) {
    if (!host.tape_ready) return PORT_NOT_NOW;
    host.tape = text ? text : "";
    return 0;
}

void port_log(const char* text) {
    host.log.push_back(text);
}

int port_layer() {
    return host.plain ? 0 : 1;
}

static void chunk(FILE* f, const char* kind, const unsigned char* data, unsigned bytes) {
    unsigned char head[8] = { (unsigned char)(bytes >> 24), (unsigned char)(bytes >> 16), (unsigned char)(bytes >> 8), (unsigned char)bytes,
                              (unsigned char)kind[0], (unsigned char)kind[1], (unsigned char)kind[2], (unsigned char)kind[3] };
    fwrite(head, 1, 8, f);
    if (bytes) fwrite(data, 1, bytes, f);
    unsigned long crc = crc32(0, head + 4, 4);
    if (bytes) crc = crc32(crc, data, bytes);
    unsigned char tail[4] = { (unsigned char)(crc >> 24), (unsigned char)(crc >> 16), (unsigned char)(crc >> 8), (unsigned char)crc };
    fwrite(tail, 1, 4, f);
}

// The screen twice its size, so that a picture is easy to look at.
void host_png(const char* path) {
    const int zoom = 2, w = PORT_WIDE * zoom, h = PORT_TALL * zoom;
    std::vector<unsigned char> raw((size_t)h * (w * 3 + 1));
    for (int y = 0; y < h; ++y) {
        unsigned char* row = &raw[(size_t)y * (w * 3 + 1)];
        *row++ = 0;
        for (int x = 0; x < w; ++x) {
            unsigned p = host.screen[(y / zoom) * PORT_WIDE + x / zoom];
            unsigned r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
            *row++ = (unsigned char)((r << 3) | (r >> 2));
            *row++ = (unsigned char)((g << 2) | (g >> 4));
            *row++ = (unsigned char)((b << 3) | (b >> 2));
        }
    }
    uLongf packed_bytes = compressBound((uLong)raw.size());
    std::vector<unsigned char> packed(packed_bytes);
    compress2(packed.data(), &packed_bytes, raw.data(), (uLong)raw.size(), 6);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    static const unsigned char magic[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    fwrite(magic, 1, 8, f);
    unsigned char ihdr[13] = { (unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
                               (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 2, 0, 0, 0 };
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", packed.data(), (unsigned)packed_bytes);
    chunk(f, "IEND", 0, 0);
    fclose(f);
}
