#include <stdint.h>

#include "print.h"

#include "device_uart_regs.h"

#define UART ((volatile uart_regs_t *)UART_BASE)

static volatile char ring[64];
static volatile uint32_t head; // written by the handler only
static uint32_t tail;

void uart_handler(void)
{
    ring[head % sizeof ring] = UART->rx;
    head++;
}

// Sleeps until a byte arrives. Interrupts are off between the check and the WFI, so none slips through
static char getchar_blocking(void)
{
    __asm__ volatile("csrci mstatus, 8");
    while (tail == head)
    {
        __asm__ volatile("wfi");
        __asm__ volatile("csrsi mstatus, 8"); // take the interrupt
        __asm__ volatile("csrci mstatus, 8");
    }
    __asm__ volatile("csrsi mstatus, 8");
    return ring[tail++ % sizeof ring];
}

// Echoes each line back until "exit"
int main(void)
{
    __asm__ volatile("csrs mie, %0" ::"r"(1 << UART_IRQ));

    char line[64];
    uint32_t len = 0;
    for (;;)
    {
        char c = getchar_blocking();
        if (c != '\n')
        {
            if (len < sizeof line - 1)
                line[len++] = c;
            continue;
        }
        line[len] = '\0';
        if (len == 4 && line[0] == 'e' && line[1] == 'x' && line[2] == 'i' && line[3] == 't')
            return 0;
        printf("echo: %s\n", line);
        len = 0;
    }
}
