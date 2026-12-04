// sekwenz: the three functions the compiler may call by itself when a structure is copied or cleared. The pack is
// linked without any library, so they stand here.
typedef __SIZE_TYPE__ rt_size;

extern "C" void* memcpy(void* to, const void* from, rt_size bytes) {
    unsigned char* t = (unsigned char*)to;
    const unsigned char* f = (const unsigned char*)from;
    for (rt_size i = 0; i < bytes; ++i) t[i] = f[i];
    return to;
}

extern "C" void* memmove(void* to, const void* from, rt_size bytes) {
    unsigned char* t = (unsigned char*)to;
    const unsigned char* f = (const unsigned char*)from;
    if (t < f) {
        for (rt_size i = 0; i < bytes; ++i) t[i] = f[i];
    } else if (t > f) {
        for (rt_size i = bytes; i > 0; --i) t[i - 1] = f[i - 1];
    }
    return to;
}

extern "C" void* memset(void* to, int value, rt_size bytes) {
    unsigned char* t = (unsigned char*)to;
    for (rt_size i = 0; i < bytes; ++i) t[i] = (unsigned char)value;
    return to;
}
