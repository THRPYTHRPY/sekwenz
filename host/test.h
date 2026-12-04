// A test bench: a project, its notes and an engine, with the unit's calls made by hand.
#ifndef SK_TEST_H
#define SK_TEST_H

#include <cstdio>

#include "../src/core/codec.h"
#include "../src/core/engine.h"
#include "host.h"

extern int failures, checks;
#define CHECK(what) \
    do { \
        ++checks; \
        if (!(what)) { \
            ++failures; \
            printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #what); \
        } \
    } while (0)
#define CHECK_EQ(a, b) \
    do { \
        ++checks; \
        long long va = (long long)(a), vb = (long long)(b); \
        if (va != vb) { \
            ++failures; \
            printf("  FAILED %s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #a, va, vb); \
        } \
    } while (0)

struct Rig {
    Project pj;
    Store st;
    Undo un;
    Engine en;
    Bench bench;
    unsigned count;     // the next tick's count
    unsigned instrument;
};
extern Rig rig;

void rig_start();
void rig_tick(unsigned ticks = 1, unsigned clock = EN_CLOCK_OWN, unsigned jumped = 0);
void rig_note(unsigned part, unsigned start, unsigned pitch, unsigned vel = 100, unsigned len = 24);   // into the shown pattern
unsigned rig_track(unsigned part = 0);
// The notes begun since `from`, as "at:pitch" joined by spaces: easy to hold against a line.
std::string rig_begun(size_t from = 0, bool with_velocity = false);

void test_core();
void test_ui();

#endif
