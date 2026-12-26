#include <assert.h>
#include <unistd.h>

#include "device_uart.h"

#define BASE UART_BASE
#define TX (UART_BASE + offsetof(uart_regs_t, tx))
#define STATUS (UART_BASE + offsetof(uart_regs_t, status))
#define RX (UART_BASE + offsetof(uart_regs_t, rx))

static memory_t mem;
static uart_state_t uart = {.rx_fd = -1};
static int fds[2];

// Reads whatever the UART wrote so far; the pipe is non-empty only if a byte was sent
static size_t drain(char *buf, size_t cap)
{
    ssize_t n = read(fds[0], buf, cap);
    assert(n >= 0);
    return (size_t)n;
}

static void test_tx()
{
    char buf[8];

    // Every store width sends exactly one byte: the low one
    assert(memory_write_byte(&mem, TX, 'A'));
    assert(memory_write_half(&mem, TX, 0x4200 | 'B'));
    assert(memory_write_word(&mem, TX, 0x11223300 | 'C'));
    assert(drain(buf, sizeof buf) == 3);
    assert(buf[0] == 'A' && buf[1] == 'B' && buf[2] == 'C');
}

static void test_status()
{
    uint8_t b = 0;
    uint32_t w = 0;
    assert(memory_read_word(&mem, STATUS, &w) && w == 1); // always ready
    assert(memory_read_byte(&mem, STATUS, &b) && b == 1);
}

static void test_bad_accesses()
{
    uint32_t w = 0x55555555;
    assert(!memory_read_word(&mem, TX, &w) && w == 0x55555555); // TX is write-only
    assert(!memory_write_word(&mem, STATUS, 'X'));              // STATUS is read-only
    assert(!memory_write_byte(&mem, TX + 1, 'X'));              // inside TX, but not its first byte
    assert(!memory_write_word(&mem, RX, 'X'));                  // RX is read-only
    assert(!memory_write_word(&mem, BASE + 0xC, 'X'));          // unused offset
    assert(!memory_read_word(&mem, BASE + 0xC, &w));

    // None of the rejected stores reached the output
    assert(memory_write_byte(&mem, TX, '.'));
    char buf[8];
    assert(drain(buf, sizeof buf) == 1 && buf[0] == '.');
}

static void test_write_error()
{
    uart.fd = -1; // a failing host write becomes a store fault
    assert(!memory_write_byte(&mem, TX, 'X'));
    uart.fd = fds[1];
}

static void test_rx()
{
    int in[2];
    assert(pipe(in) == 0);
    uart.rx_fd = in[0];
    uint32_t w = 0;

    memory_tick(&mem, 0); // nothing typed yet: ask again one byte time later
    assert(mem.irqs == 0 && mem.next_tick == UART_RX_CYCLES);

    assert(write(in[1], "ab", 2) == 2);
    memory_tick(&mem, UART_RX_CYCLES);
    assert(mem.irqs == 1u << UART_IRQ);
    assert(memory_read_word(&mem, STATUS, &w) && w == (UART_STATUS_READY | UART_STATUS_RX));
    assert(memory_read_word(&mem, RX, &w) && w == 'a');
    assert(mem.next_tick == 0); // the load changed the interrupt, so devices get ticked again

    memory_tick(&mem, UART_RX_CYCLES + 1); // the next byte is still on the wire
    assert(mem.irqs == 0 && mem.next_tick == 2 * UART_RX_CYCLES);
    memory_tick(&mem, 2 * UART_RX_CYCLES);
    assert(memory_read_word(&mem, RX, &w) && w == 'b');

    close(in[1]); // end of input: never poll again
    memory_tick(&mem, 3 * UART_RX_CYCLES);
    assert(mem.irqs == 0 && mem.next_tick == UINT64_MAX && uart.rx_fd == -1);
    assert(memory_read_word(&mem, RX, &w) && w == 0); // empty reads as 0
    close(in[0]);
}

int main()
{
    assert(memory_init(&mem));
    assert(pipe(fds) == 0);
    uart.fd = fds[1];
    memory_device_t dev = device_uart_init(BASE, &uart);
    assert(memory_add_device(&mem, &dev));

    test_tx();
    test_status();
    test_bad_accesses();
    test_write_error();
    test_rx();

    close(fds[0]);
    close(fds[1]);
    memory_free(&mem);
    return 0;
}
