#pragma once

#ifdef GPWN_USING_BUILD_CONFIG
#include "config.h"
#else
#ifndef GPWNAPI
#define GPWNAPI
#endif
#endif

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void *address;          // where to place hook
    void *fake;             // the fake function
    void *trampoline_addr;  // allocated address to place the copied bytes
    int flags;              // flags
} hook_handle;

#if defined(__aarch64__)
#define GPWN_AARCH64_LEGACYHOOK 0x1 /* 5 instructions, 20 bytes */
#define GPWN_AARCH64_MICROHOOK  0x2 /* 3 instructions, 12 bytes */
#define GPWN_AARCH64_NANOHOOK   0x3 /* 1 instructions, 4 bytes  */
#elif defined(__arm__)
#define GPWN_ARM_LEGACYHOOK     0x1 /* 3 instructions, 12 bytes */
#define GPWN_ARM_NANOHOOK       0x2 /* 1 instructions, 4 bytes  */
#endif

GPWNAPI hook_handle* hook_addr(void *address, void *fake, void **original_func, int flags);
GPWNAPI bool rm_hook(hook_handle *handle);

#ifdef __cplusplus
}
#endif
