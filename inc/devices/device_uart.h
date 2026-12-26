#ifndef __DEVICE_UART_H__
#define __DEVICE_UART_H__

#include "memory.h"
#include "device_uart_regs.h"

/**
 * @brief State structure for the UART device.
 *
 */
typedef struct
{
    int fd;          ///< File descriptor for transmitted bytes.
    int rx_fd;       ///< File descriptor received bytes come from, -1 for none or after end of input
    bool rx_full;    ///< A received byte is waiting in rx
    uint8_t rx;      ///< Received byte
    uint64_t rx_due; ///< Cycle from which the next byte may arrive
} uart_state_t;

memory_device_t device_uart_init(uint32_t base, void *state);

#endif // __DEVICE_UART_H__
