#ifndef __DEVICE_UART_REGS_H__
#define __DEVICE_UART_REGS_H__

#include <stdint.h>

#define UART_BASE 0x10000000u

typedef struct
{
    uint32_t tx;     ///< +0x0 write-only: low byte is sent
    uint32_t status; ///< +0x4 read-only: bit 0 = ready to send
    uint32_t rx;     ///< +0x8 read-only: received byte, reading it clears UART_STATUS_RX
} uart_regs_t;

#define UART_STATUS_READY 0x1u
#define UART_STATUS_RX 0x2u // a received byte is waiting

#define UART_IRQ 16          // fast interrupt 0: pending while UART_STATUS_RX is set
#define UART_RX_CYCLES 8680u // least cycles between received bytes: 115200 baud at 100 MHz

#endif // __DEVICE_UART_REGS_H__
