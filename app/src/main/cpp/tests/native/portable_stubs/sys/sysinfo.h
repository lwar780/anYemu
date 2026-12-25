#pragma once
#if defined(__APPLE__)
// Utility regression tests do not exercise Linux host-memory probes.
struct sysinfo {
    long uptime;
    unsigned long totalram, freeram;
    unsigned int mem_unit;
};
static inline int sysinfo(struct sysinfo* i) {
    i->uptime = 0; i->totalram = 0; i->freeram = 0; i->mem_unit = 1;
    return 0;
}
#else
#include_next <sys/sysinfo.h>
#endif
