#include "print.h"

#include "device_exit_regs.h"
#include "device_uart_regs.h"

#define EXIT ((volatile exit_regs_t *)EXIT_BASE)

// Programs that enable the timer interrupt override this; the handler has to move mtimecmp forward
__attribute__((weak)) void timer_handler(void)
{
    __asm__ volatile("csrc mie, %0" ::"r"(1 << 7));
}

// Same for the UART receive interrupt; the handler has to read rx
__attribute__((weak)) void uart_handler(void)
{
    __asm__ volatile("csrc mie, %0" ::"r"(1 << UART_IRQ));
}

__attribute__((interrupt("machine"), aligned(4))) void trap_handler(void)
{
    uint32_t cause, epc, tval;
    __asm__ volatile("csrr %0, mcause" : "=r"(cause));
    __asm__ volatile("csrr %0, mepc" : "=r"(epc));
    __asm__ volatile("csrr %0, mtval" : "=r"(tval));

    if (cause == 0x80000007u)
    {
        timer_handler();
        return;
    }
    if (cause == (0x80000000u | UART_IRQ))
    {
        uart_handler();
        return;
    }
    if (cause == 3)
    { // EBREAK: report and continue after it
        printf("breakpoint at 0x%x\n", epc);
        __asm__ volatile("csrw mepc, %0" ::"r"(epc + 4));
        return; // compiler emits mret
    }
    printf("trap: cause=%d mepc=0x%x mtval=0x%x\n", cause, epc, tval);
    EXIT->code = 128 + cause; // fatal: exit through the exit device
    for (;;)
    {
    }
}
