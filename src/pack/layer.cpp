// sekwenz: the pack with its "sekwenz lock" layer (recipe.json's last ask). build.py puts plain.cpp in this
// file's place, and takes the ask off the card, for the pack a base before 47 can hold.
#include "../core/port.h"

int port_layer() { return 1; }
