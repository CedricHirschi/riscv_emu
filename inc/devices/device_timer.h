#ifndef __DEVICE_TIMER_H__
#define __DEVICE_TIMER_H__

#include "memory.h"
#include "device_timer_regs.h"

/**
 * @brief State structure for the machine timer device.
 *
 */
typedef struct
{
    const uint64_t *cycles; ///< CPU cycle counter read as mtime, set by the caller
    uint64_t cmp;           ///< Compare value, set to the maximum by device_timer_init()
} timer_state_t;

memory_device_t device_timer_init(uint32_t base, void *state);

#endif // __DEVICE_TIMER_H__
