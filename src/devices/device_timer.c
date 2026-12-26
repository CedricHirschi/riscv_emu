#include "device_timer.h"

#include <stddef.h>

_Static_assert(offsetof(timer_regs_t, mtimecmph) == 0xC, "TIMER layout is guest ABI");

#define TIMER_IRQ (1u << 7) // machine timer interrupt, mip.MTIP

static bool timer_read(memory_device_t *dev, uint32_t off, uint32_t len, uint32_t *val)
{
    const timer_state_t *t = dev->state;
    if (len != 4 || off % 4)
        return false;
    uint64_t reg = off < offsetof(timer_regs_t, mtimecmp) ? *t->cycles : t->cmp;
    *val = (uint32_t)(reg >> (off % 8 * 8));
    return true;
}

static bool timer_write(memory_device_t *dev, uint32_t off, uint32_t len, uint32_t val)
{
    timer_state_t *t = dev->state;
    if (len != 4 || off % 4 || off < offsetof(timer_regs_t, mtimecmp))
        return false;
    int shift = off % 8 * 8;
    t->cmp = (t->cmp & ~(0xFFFFFFFFull << shift)) | ((uint64_t)val << shift);
    return true;
}

static uint32_t timer_tick(memory_device_t *dev, uint64_t cycles, uint64_t *next)
{
    const timer_state_t *t = dev->state;
    if (cycles >= t->cmp)
        return TIMER_IRQ; // stays pending until mtimecmp is written
    if (t->cmp < *next)
        *next = t->cmp;
    return 0;
}

memory_device_t device_timer_init(uint32_t base, void *state)
{
    ((timer_state_t *)state)->cmp = UINT64_MAX;

    memory_device_t dev = {0};
    dev.base = base;
    dev.size = sizeof(timer_regs_t);
    dev.state = state;
    dev.read = timer_read;
    dev.write = timer_write;
    dev.tick = timer_tick;

    return dev;
}
