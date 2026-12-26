#include "device_uart.h"

#include <errno.h>
#include <poll.h>
#include <unistd.h>
#include <stddef.h>

_Static_assert(offsetof(uart_regs_t, tx) == 0x0 && offsetof(uart_regs_t, status) == 0x4 && offsetof(uart_regs_t, rx) == 0x8, "UART layout is guest ABI");

static bool uart_read(memory_device_t *dev, uint32_t off, uint32_t len, uint32_t *val)
{
    (void)len;
    uart_state_t *u = dev->state;
    switch (off)
    {
    case offsetof(uart_regs_t, status):
        *val = UART_STATUS_READY | (u->rx_full ? UART_STATUS_RX : 0); // TX is always ready
        return true;
    case offsetof(uart_regs_t, rx):
        *val = u->rx_full ? u->rx : 0;
        u->rx_full = false;
        return true;
    default:
        return false;
    }
}

static uint32_t uart_tick(memory_device_t *dev, uint64_t cycles, uint64_t *next)
{
    uart_state_t *u = dev->state;
    if (!u->rx_full && u->rx_fd >= 0 && cycles >= u->rx_due)
    {
        u->rx_due = cycles + UART_RX_CYCLES;
        struct pollfd p = {.fd = u->rx_fd, .events = POLLIN};
        if (poll(&p, 1, 0) == 1)
        {
            ssize_t n = read(u->rx_fd, &u->rx, 1);
            if (n == 1)
                u->rx_full = true;
            else if (n == 0 || (errno != EINTR && errno != EAGAIN))
                u->rx_fd = -1;
        }
    }
    if (u->rx_full)
        return 1u << UART_IRQ;
    if (u->rx_fd >= 0 && u->rx_due < *next)
        *next = u->rx_due;
    return 0;
}

static bool uart_write(memory_device_t *dev, uint32_t off, uint32_t len, uint32_t val)
{
    (void)len;
    if (off != offsetof(uart_regs_t, tx))
        return false;
    uint8_t c = val;
    return write(((uart_state_t *)dev->state)->fd, &c, 1) == 1; // unbuffered, same as the write syscall
}

memory_device_t device_uart_init(uint32_t base, void *state)
{
    memory_device_t dev = {0};
    dev.base = base;
    dev.size = sizeof(uart_regs_t);
    dev.state = state;
    dev.read = uart_read;
    dev.write = uart_write;
    dev.tick = uart_tick;

    return dev;
}
