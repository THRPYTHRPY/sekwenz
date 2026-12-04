// sekwenz on the computer: stand-ins for what the base gives on the unit, and what the tests read back.
#ifndef SK_HOST_H
#define SK_HOST_H

#include <map>
#include <string>
#include <vector>

#include "../src/core/port.h"

struct HostNote {
    unsigned at;        // the test's clock: the tick's count when the call came
    int on;             // 1 begins, 0 ends, 2 a bend
    unsigned note, velocity, flags;
    int cents;
};

struct Host {
    std::vector<HostNote> notes;
    std::map<std::string, std::string> files[2];
    std::string tape;                   // the tape's value; empty for none
    int tape_ready = 1;
    unsigned ms = 0;
    unsigned clock = 0;                 // set by the test before each tick
    unsigned restarts = 0;
    unsigned sounding[128] = {};
    unsigned refused = 0;
    int plain = 0;                      // 1: stand in for the pack built without its lock layer
    std::vector<std::string> log;
    unsigned short screen[PORT_WIDE * PORT_TALL] = {};
};

extern Host host;

void host_reset();
void host_clear_screen();
void host_png(const char* path);        // the screen as a PNG file
unsigned host_pixel(int x, int y);

#endif
