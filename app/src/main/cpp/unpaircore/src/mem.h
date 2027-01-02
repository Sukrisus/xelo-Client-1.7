#pragma once

#ifdef GPWN_USING_BUILD_CONFIG
#include "config.h"
#else
#ifndef GPWNAPI
#define GPWNAPI
#endif
#endif

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

GPWNAPI bool write_mem(void *Dest, void *Src, size_t len);
GPWNAPI bool read_mem(void *Dest, void *Src, size_t len);

GPWNAPI uintptr_t get_addr(uintptr_t Baseaddr, uintptr_t offsets[], int TotalOffset);
GPWNAPI void *mmap_near(void *hint, size_t size, int prot);

#ifdef __cplusplus
}
#endif
