#ifndef __DEVICE_TIMER_REGS_H__
#define __DEVICE_TIMER_REGS_H__

#include <stdint.h>

#define TIMER_BASE 0x10002000u

typedef struct
{
    uint32_t mtime;     ///< +0x0 read-only: CPU cycle count, low word
    uint32_t mtimeh;    ///< +0x4 read-only: high word
    uint32_t mtimecmp;  ///< +0x8 interrupt is pending while mtime >= mtimecmp
    uint32_t mtimecmph; ///< +0xC high word
} timer_regs_t;

#endif // __DEVICE_TIMER_REGS_H__
