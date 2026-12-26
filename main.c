#include <inttypes.h>
#include <stdio.h>
#include <time.h>

#include "elf_parse.h"
#include "memory.h"
#include "cpu.h"

#include "device_uart.h"
#include "device_exit.h"
#include "device_timer.h"

#define MAX_ITER 1000000000

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: %s <elf_file>\n", argv[0]);
        return 1;
    }
    FILE *file = fopen(argv[1], "rb");
    if (!file)
    {
        fprintf(stderr, "Failed to open %s\n", argv[1]);
        return 1;
    }

    memory_t mem;
    if (!memory_init(&mem))
    {
        fprintf(stderr, "Failed to allocate memory\n");
        fclose(file);
        return 1;
    }

    uart_state_t uart_state = {.fd = 1, .rx_fd = 0}; // stdout, stdin
    memory_device_t uart_dev = device_uart_init(UART_BASE, &uart_state);
    if (!memory_add_device(&mem, &uart_dev))
    {
        fprintf(stderr, "Failed to add UART device\n");
        memory_free(&mem);
        fclose(file);
        return 1;
    }

    exit_state_t exit_state = {.exited = false, .code = 0};
    memory_device_t exit_dev = device_exit_init(EXIT_BASE, &exit_state);
    if (!memory_add_device(&mem, &exit_dev))
    {
        fprintf(stderr, "Failed to add EXIT device\n");
        memory_free(&mem);
        fclose(file);
        return 1;
    }

    cpu_t cpu;
    timer_state_t timer_state = {.cycles = &cpu.cycles};
    memory_device_t timer_dev = device_timer_init(TIMER_BASE, &timer_state);
    if (!memory_add_device(&mem, &timer_dev))
    {
        fprintf(stderr, "Failed to add TIMER device\n");
        memory_free(&mem);
        fclose(file);
        return 1;
    }

    uint32_t entry;
    if (!elf_read(file, &mem, &entry))
    {
        fprintf(stderr, "Failed to parse ELF file\n");
        memory_free(&mem);
        fclose(file);
        return 1;
    }

    fclose(file);

    if (!cpu_init(&cpu, &mem, entry))
    {
        fprintf(stderr, "Failed to allocate CPU\n");
        memory_free(&mem);
        return 1;
    }

    printf("\n");
    fflush(stdout);

    step_t r = STEP_OK;
    size_t i = 0;      // instructions
    uint64_t idle = 0; // cycles asleep in WFI: not limited, a program may wait for input as long as it likes
    clock_t start_time = clock();
    while (i < MAX_ITER && r == STEP_OK && !exit_state.exited)
    {
        r = cpu_step(&cpu, &mem);
        if (r == STEP_SLEEP)
        {
            idle++;
            r = STEP_OK;
        }
        else
        {
            i++;
        }
    }
    clock_t end_time = clock();

    printf("\n");
    if (r == STEP_OK && !exit_state.exited)
    {
        fprintf(stderr, "Maximum number of iterations reached\n");
        memory_free(&mem);
        return 1;
    }
    if (r == STEP_ERROR)
    {
        memory_free(&mem);
        return 1;
    }

    if (exit_state.exited)
    {
        printf("> Program exited with code %d\n", exit_state.code);
    }
    else
    {
        printf("> Program did not exit properly\n");
    }
    double elapsed = (double)(end_time - start_time) / CLOCKS_PER_SEC;
    printf(">   Time:       %.2f ms\n", elapsed * 1000);
    printf(">   Cycles:     %" PRIu64 " (CPI %.2f)\n", cpu.cycles, (double)(cpu.cycles - idle) / i);
    printf(">   Speed:      %.2f MHz (emulated cycles per host second)\n", cpu.cycles / elapsed / 1000000);

    int exit_code = exit_state.code & 0xFF; // truncate exit code to 8 bits like a POSIX process
    memory_free(&mem);
    return exit_code;
}
