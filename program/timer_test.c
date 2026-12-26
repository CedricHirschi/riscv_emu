#include <stdint.h>

#include "print.h"

#include "device_timer_regs.h"

#define TIMER ((volatile timer_regs_t *)TIMER_BASE)
#define PERIOD 10000 // cycles

static volatile uint32_t ticks;

void timer_handler(void)
{
    ticks++;
    TIMER->mtimecmp += PERIOD; // short run: mtime stays within the low word
}

int main(void)
{
    TIMER->mtimecmp = TIMER->mtime + PERIOD;
    TIMER->mtimecmph = 0;
    __asm__ volatile("csrs mie, %0" ::"r"(1 << 7)); // MTIE
    __asm__ volatile("csrsi mstatus, 8");           // MIE

    while (ticks < 3)
        __asm__ volatile("wfi");

    printf("%d ticks\n", ticks);
    return 0;
}
