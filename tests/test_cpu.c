#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "device_timer.h"

// Encoders written from the spec, independent of instruction.h
#define R(f7, f3, rd, rs1, rs2) ((uint32_t)(f7) << 25 | (rs2) << 20 | (rs1) << 15 | (f3) << 12 | (rd) << 7 | 0x33)
#define I(op, f3, rd, rs1, imm) (((uint32_t)(imm) & 0xFFF) << 20 | (rs1) << 15 | (f3) << 12 | (rd) << 7 | (op))
#define S(f3, rs1, rs2, imm) ((((uint32_t)(imm) >> 5) & 0x7F) << 25 | (rs2) << 20 | (rs1) << 15 | (f3) << 12 | ((uint32_t)(imm) & 0x1F) << 7 | 0x23)
#define B(f3, rs1, rs2, imm) ((((uint32_t)(imm) >> 12) & 1) << 31 | (((uint32_t)(imm) >> 5) & 0x3F) << 25 | (rs2) << 20 | (rs1) << 15 | \
                              (f3) << 12 | (((uint32_t)(imm) >> 1) & 0xF) << 8 | (((uint32_t)(imm) >> 11) & 1) << 7 | 0x63)
#define U(op, rd, imm) (((uint32_t)(imm) & 0xFFFFF000) | (rd) << 7 | (op))
#define J(rd, imm) ((((uint32_t)(imm) >> 20) & 1) << 31 | (((uint32_t)(imm) >> 1) & 0x3FF) << 21 | (((uint32_t)(imm) >> 11) & 1) << 20 | \
                    (((uint32_t)(imm) >> 12) & 0xFF) << 12 | (rd) << 7 | 0x6F)

#define RAM MEMORY_RAM_BASE
#define RAM_END (MEMORY_RAM_BASE + MEMORY_RAM_SIZE)
#define ROM_END (MEMORY_ROM_BASE + MEMORY_ROM_SIZE)

static memory_t mem;
static cpu_t cpu;

// Fresh decode cache and the start of ROM/RAM zeroed, with word placed at pc if pc is in ROM
static void reset(uint32_t pc, uint32_t word)
{
    free(cpu.icache);
    mem.next_tick = 0; // the new CPU has not seen the devices yet
    memset(mem.rom, 0, 256);
    memset(mem.ram, 0, 256);
    uint8_t *p = memory_ptr(&mem, pc, 4, MEMORY_LOCATION_ROM); // ROM is written like the loader does, not via stores
    if (p)
        memcpy(p, &word, 4);
    assert(cpu_init(&cpu, &mem, pc));
}

// Runs one R/I-type instruction with x1=a, x2=b and returns x3
static uint32_t alu(uint32_t word, uint32_t a, uint32_t b)
{
    reset(0, word);
    cpu.regs.arr[1] = a;
    cpu.regs.arr[2] = b;
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.pc == 4);
    return cpu.regs.arr[3];
}

static void expect_error(uint32_t pc, uint32_t word)
{
    reset(pc & ~3u, word);
    cpu.pc = pc;
    assert(cpu_step(&cpu, &mem) == STEP_ERROR);
    assert(cpu.pc == pc);
}

void test_r_type()
{
    assert(alu(R(0x00, 0, 3, 1, 2), 5, 7) == 12);                     // ADD
    assert(alu(R(0x20, 0, 3, 1, 2), 5, 7) == 0xFFFFFFFEu);            // SUB
    assert(alu(R(0x00, 1, 3, 1, 2), 1, 33) == 2);                     // SLL masks to 5 bits
    assert(alu(R(0x00, 2, 3, 1, 2), 0xFFFFFFFFu, 1) == 1);            // SLT signed
    assert(alu(R(0x00, 3, 3, 1, 2), 0xFFFFFFFFu, 1) == 0);            // SLTU unsigned
    assert(alu(R(0x00, 4, 3, 1, 2), 0xF0F0, 0xFF00) == 0x0FF0);       // XOR
    assert(alu(R(0x00, 5, 3, 1, 2), 0x80000000u, 4) == 0x08000000u);  // SRL
    assert(alu(R(0x20, 5, 3, 1, 2), 0x80000000u, 36) == 0xF8000000u); // SRA masks to 5 bits
    assert(alu(R(0x00, 6, 3, 1, 2), 0xF0, 0x0F) == 0xFF);             // OR
    assert(alu(R(0x00, 7, 3, 1, 2), 0xF0, 0x3C) == 0x30);             // AND

    expect_error(0, R(0x20, 1, 3, 1, 2)); // funct7 0x20 only valid for SUB/SRA
    expect_error(0, R(0x02, 0, 3, 1, 2));
}

void test_m_ext()
{
    assert(alu(R(1, 0, 3, 1, 2), (uint32_t)-3, 5) == (uint32_t)-15);        // MUL
    assert(alu(R(1, 1, 3, 1, 2), 0x80000000u, 0x80000000u) == 0x40000000u); // MULH
    assert(alu(R(1, 1, 3, 1, 2), 0xFFFFFFFFu, 2) == 0xFFFFFFFFu);           // MULH -1*2
    assert(alu(R(1, 2, 3, 1, 2), 0xFFFFFFFFu, 0xFFFFFFFFu) == 0xFFFFFFFFu); // MULHSU -1*(2^32-1)
    assert(alu(R(1, 3, 3, 1, 2), 0xFFFFFFFFu, 0xFFFFFFFFu) == 0xFFFFFFFEu); // MULHU

    assert(alu(R(1, 4, 3, 1, 2), 7, (uint32_t)-2) == (uint32_t)-3); // DIV truncates
    assert(alu(R(1, 6, 3, 1, 2), (uint32_t)-7, 2) == (uint32_t)-1); // REM sign of dividend
    assert(alu(R(1, 5, 3, 1, 2), 0xFFFFFFFFu, 2) == 0x7FFFFFFFu);   // DIVU
    assert(alu(R(1, 7, 3, 1, 2), 0xFFFFFFFFu, 10) == 5);            // REMU

    // Division by zero and overflow, as the spec defines them
    assert(alu(R(1, 4, 3, 1, 2), 42, 0) == 0xFFFFFFFFu);
    assert(alu(R(1, 5, 3, 1, 2), 42, 0) == 0xFFFFFFFFu);
    assert(alu(R(1, 6, 3, 1, 2), 42, 0) == 42);
    assert(alu(R(1, 7, 3, 1, 2), 42, 0) == 42);
    assert(alu(R(1, 4, 3, 1, 2), 0x80000000u, 0xFFFFFFFFu) == 0x80000000u);
    assert(alu(R(1, 6, 3, 1, 2), 0x80000000u, 0xFFFFFFFFu) == 0);
}

void test_i_type()
{
    assert(alu(I(0x13, 0, 3, 1, -6), 5, 0) == 0xFFFFFFFFu);                   // ADDI negative imm
    assert(alu(I(0x13, 2, 3, 1, 0), 0xFFFFFFFFu, 0) == 1);                    // SLTI signed
    assert(alu(I(0x13, 3, 3, 1, -1), 5, 0) == 1);                             // SLTIU imm sign-extends then compares unsigned
    assert(alu(I(0x13, 4, 3, 1, -1), 0x1234, 0) == ~0x1234u);                 // XORI
    assert(alu(I(0x13, 6, 3, 1, 0x0F0), 0x0F, 0) == 0xFF);                    // ORI
    assert(alu(I(0x13, 7, 3, 1, -16), 0x12345678u, 0) == 0x12345670u);        // ANDI
    assert(alu(I(0x13, 1, 3, 1, 31), 1, 0) == 0x80000000u);                   // SLLI
    assert(alu(I(0x13, 5, 3, 1, 31), 0x80000000u, 0) == 1);                   // SRLI
    assert(alu(I(0x13, 5, 3, 1, 0x400 | 31), 0x80000000u, 0) == 0xFFFFFFFFu); // SRAI

    expect_error(0, I(0x13, 5, 3, 1, 0x200 | 1)); // bad shift funct7
    expect_error(0, I(0x13, 1, 3, 1, 0x400 | 1)); // SLLI has no arithmetic variant
    expect_error(0, I(0x13, 1, 3, 1, 0x020 | 1)); // shamt[5] set is illegal on RV32
}

void test_x0()
{
    reset(0, I(0x13, 0, 0, 0, 5)); // ADDI x0, x0, 5
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.regs.arr[0] == 0);
}

void test_loads()
{
    const uint8_t data[4] = {0x80, 0xFF, 0x34, 0x12};
    struct
    {
        uint32_t f3, want;
    } cases[] = {
        {0, 0xFFFFFF80u}, // LB
        {4, 0x80},        // LBU
        {1, 0xFFFFFF80u}, // LH
        {5, 0xFF80},      // LHU
        {2, 0x1234FF80u}, // LW
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
    {
        reset(0, I(0x03, cases[i].f3, 3, 1, -16));
        memcpy(mem.ram + 128, data, 4);
        cpu.regs.arr[1] = RAM + 144;
        assert(cpu_step(&cpu, &mem) == STEP_OK);
        assert(cpu.regs.arr[3] == cases[i].want);
    }

    reset(0, I(0x03, 2, 3, 1, 0)); // LW from ROM, as for .rodata
    memcpy(mem.rom + 128, data, 4);
    cpu.regs.arr[1] = 128;
    assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.regs.arr[3] == 0x1234FF80u);

    reset(0, I(0x03, 2, 3, 1, 0));
    cpu.regs.arr[1] = RAM_END - 2; // straddles the end of RAM
    assert(cpu_step(&cpu, &mem) == STEP_ERROR);
    reset(0, I(0x03, 2, 3, 1, 0));
    cpu.regs.arr[1] = RAM - 4; // unmapped gap below RAM
    assert(cpu_step(&cpu, &mem) == STEP_ERROR);
    expect_error(0, I(0x03, 3, 3, 1, 0)); // no LD on RV32
}

void test_stores()
{
    uint32_t want[3] = {0xDD, 0xCCDD, 0xAABBCCDD};
    for (uint32_t f3 = 0; f3 < 3; f3++)
    {
        reset(0, S(f3, 1, 2, -4));
        cpu.regs.arr[1] = RAM + 132;
        cpu.regs.arr[2] = 0xAABBCCDDu;
        assert(cpu_step(&cpu, &mem) == STEP_OK);
        uint32_t got = 0;
        assert(memory_read_word(&mem, RAM + 128, &got));
        assert(got == want[f3]);
    }

    reset(0, S(2, 1, 2, 0));
    cpu.regs.arr[1] = RAM_END;
    assert(cpu_step(&cpu, &mem) == STEP_ERROR);
}

void test_branches()
{
    struct
    {
        uint32_t f3, a, b;
        int taken;
    } cases[] = {
        {0, 5, 5, 1},
        {0, 5, 6, 0}, // BEQ
        {1, 5, 6, 1},
        {1, 5, 5, 0}, // BNE
        {4, 0xFFFFFFFFu, 1, 1},
        {4, 1, 0xFFFFFFFFu, 0}, // BLT signed
        {5, 1, 0xFFFFFFFFu, 1},
        {5, 3, 3, 1}, // BGE
        {5, 0xFFFFFFFFu, 1, 0},
        {6, 1, 0xFFFFFFFFu, 1},
        {6, 0xFFFFFFFFu, 1, 0}, // BLTU unsigned
        {7, 0xFFFFFFFFu, 1, 1},
        {7, 1, 0xFFFFFFFFu, 0}, // BGEU
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
    {
        for (int imm = -16; imm <= 16; imm += 32)
        { // backward and forward
            reset(64, B(cases[i].f3, 1, 2, imm));
            cpu.regs.arr[1] = cases[i].a;
            cpu.regs.arr[2] = cases[i].b;
            assert(cpu_step(&cpu, &mem) == STEP_OK);
            assert(cpu.pc == (cases[i].taken ? (uint32_t)(64 + imm) : 68));
        }
    }
    expect_error(0, B(2, 1, 2, 8));
}

void test_upper_and_jumps()
{
    reset(16, U(0x37, 3, 0xABCDE000u)); // LUI
    assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.regs.arr[3] == 0xABCDE000u);

    reset(16, U(0x17, 3, 0x1000)); // AUIPC
    assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.regs.arr[3] == 0x1010);

    reset(16, J(1, -8)); // JAL backward
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.regs.arr[1] == 20 && cpu.pc == 8);

    reset(16, I(0x67, 0, 1, 1, 5)); // JALR x1, 5(x1): target uses old x1, low bit cleared
    cpu.regs.arr[1] = 100;
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.regs.arr[1] == 20 && cpu.pc == 104);
}

void test_system_and_errors()
{
    reset(0, 0x00000073); // ECALL exit
    cpu.regs.abi.a7 = 93;
    assert(cpu_step(&cpu, &mem) == STEP_EXIT);

    expect_error(0, 0x00100073); // EBREAK
    expect_error(0, 0x00200073); // unknown SYSTEM
    expect_error(0, 0x0000007F); // unknown opcode
    expect_error(2, 0x00000013); // misaligned pc
    expect_error(ROM_END, 0);    // pc past end of ROM
    expect_error(RAM, 0);        // RAM is not executable
}

// Code lives in ROM, so stores to it fail and the inst_decoded instruction can never go stale
void test_rom_read_only()
{
    uint32_t sw = S(2, 0, 2, 0); // SW x2, 0(x0): overwrite itself
    for (uint32_t f3 = 0; f3 < 3; f3++)
    {
        reset(0, S(f3, 0, 2, 0)); // SB/SH/SW to address 0
        cpu.regs.arr[2] = 0xFFFFFFFFu;
        assert(cpu_step(&cpu, &mem) == STEP_ERROR);
        assert(cpu.pc == 0);
    }
    uint32_t got = 0;
    assert(memory_read_word(&mem, 0, &got) && got == sw);
}

#define SYS(f3, rd, rs1, csr) I(0x73, f3, rd, rs1, csr)
#define HANDLER 0x80u

// reset() with a trap handler installed and MIE on, so trap entry is observable
static void arm(uint32_t pc, uint32_t word)
{
    reset(pc, word);
    cpu.csr.mtvec = HANDLER;
    cpu.csr.mstatus = 0x8;
}

// Steps once and expects a trap: handler entered, trap CSRs set, MIE stacked, no register written
static void step_expect_trap(uint32_t cause, uint32_t tval)
{
    uint32_t pc = cpu.pc;
    register_file_t before = cpu.regs;
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.pc == HANDLER);
    assert(cpu.csr.mepc == pc && cpu.csr.mcause == cause && cpu.csr.mtval == tval);
    assert(cpu.csr.mstatus == 0x80); // MPIE = old MIE, MIE = 0
    assert(memcmp(&before, &cpu.regs, sizeof before) == 0);
}

static void run_one(void)
{
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.pc == 4);
}

void test_csr_ops()
{
    reset(0, SYS(1, 3, 1, 0x340)); // CSRRW x3, mscratch, x1
    cpu.csr.mscratch = 5;
    cpu.regs.arr[1] = 7;
    run_one();
    assert(cpu.regs.arr[3] == 5 && cpu.csr.mscratch == 7);

    reset(0, SYS(2, 3, 1, 0x340)); // CSRRS sets bits
    cpu.csr.mscratch = 0xF0;
    cpu.regs.arr[1] = 0x0F;
    run_one();
    assert(cpu.regs.arr[3] == 0xF0 && cpu.csr.mscratch == 0xFF);

    reset(0, SYS(3, 3, 1, 0x340)); // CSRRC clears bits
    cpu.csr.mscratch = 0xFF;
    cpu.regs.arr[1] = 0x0F;
    run_one();
    assert(cpu.regs.arr[3] == 0xFF && cpu.csr.mscratch == 0xF0);

    reset(0, SYS(5, 3, 31, 0x340)); // CSRRWI: rs1 field is the value
    run_one();
    assert(cpu.regs.arr[3] == 0 && cpu.csr.mscratch == 31);

    reset(0, SYS(6, 3, 0x11, 0x340)); // CSRRSI
    cpu.csr.mscratch = 0x100;
    run_one();
    assert(cpu.csr.mscratch == 0x111);

    reset(0, SYS(7, 3, 0x01, 0x340)); // CSRRCI
    cpu.csr.mscratch = 0x111;
    run_one();
    assert(cpu.regs.arr[3] == 0x111 && cpu.csr.mscratch == 0x110);

    reset(0, SYS(1, 0, 1, 0x340)); // CSRRW x0 still writes, x0 stays 0
    cpu.regs.arr[1] = 9;
    run_one();
    assert(cpu.csr.mscratch == 9 && cpu.regs.arr[0] == 0);
}

void test_csr_registers()
{
    // Read-only CSRs can be read when nothing is written
    reset(0, SYS(2, 3, 0, 0xF14)); // CSRRS x3, mhartid, x0
    cpu.regs.arr[3] = 0xDEAD;
    run_one();
    assert(cpu.regs.arr[3] == 0);
    reset(0, SYS(6, 3, 0, 0x301)); // CSRRSI x3, misa, 0
    run_one();
    assert(cpu.regs.arr[3] == 0x40001100u);

    // WARL fields: only legal bits stick
    reset(0, SYS(1, 0, 1, 0x300)); // mstatus: only MIE/MPIE writable, MPP reads as M
    cpu.regs.arr[1] = 0xFFFFFFFFu;
    run_one();
    assert(cpu.csr.mstatus == 0x88);
    reset(0, SYS(2, 3, 0, 0x300));
    cpu.csr.mstatus = 0x88;
    run_one();
    assert(cpu.regs.arr[3] == 0x1888);

    reset(0, SYS(1, 0, 1, 0x341)); // mepc is 4-byte aligned
    cpu.regs.arr[1] = 0x103;
    run_one();
    assert(cpu.csr.mepc == 0x100);

    reset(0, SYS(1, 0, 1, 0x305)); // mtvec: direct mode only
    cpu.regs.arr[1] = 0x81;
    run_one();
    assert(cpu.csr.mtvec == 0x80);
}

void test_traps()
{
    arm(0, I(0x03, 2, 3, 1, 0)); // LW from the unmapped gap below RAM
    cpu.regs.arr[1] = RAM - 4;
    cpu.regs.arr[3] = 0xDEAD;
    step_expect_trap(CAUSE_LOAD_FAULT, RAM - 4);

    arm(0, I(0x03, 0, 3, 1, 0)); // LB too
    cpu.regs.arr[1] = RAM_END;
    step_expect_trap(CAUSE_LOAD_FAULT, RAM_END);

    arm(0, S(2, 0, 2, 0x40)); // SW to ROM
    step_expect_trap(CAUSE_STORE_FAULT, 0x40);

    arm(0, 0x0000007F); // unknown opcode
    step_expect_trap(CAUSE_ILLEGAL, 0x7F);

    arm(0, SYS(1, 3, 1, 0x7C0)); // unknown CSR
    step_expect_trap(CAUSE_ILLEGAL, SYS(1, 3, 1, 0x7C0));

    arm(0, SYS(1, 3, 1, 0xF14)); // CSRRW to read-only mhartid
    step_expect_trap(CAUSE_ILLEGAL, SYS(1, 3, 1, 0xF14));

    arm(0, SYS(2, 3, 1, 0xF14)); // CSRRS with rs1 != x0 writes even if x1 == 0
    step_expect_trap(CAUSE_ILLEGAL, SYS(2, 3, 1, 0xF14));

    arm(16, 0x00100073); // EBREAK
    step_expect_trap(CAUSE_BREAKPOINT, 16);

    arm(16, 0x00000073); // ECALL goes to the handler, not the host, once mtvec is set
    cpu.regs.abi.a7 = 93;
    step_expect_trap(CAUSE_ECALL_M, 0);
}

void test_fetch_traps()
{
    arm(16, J(1, 6)); // JAL to a misaligned target faults on the jump, rd untouched
    step_expect_trap(CAUSE_FETCH_MISALIGNED, 22);

    arm(16, I(0x67, 0, 1, 1, 2)); // JALR x1, 2(x1)
    cpu.regs.arr[1] = 0x100;
    step_expect_trap(CAUSE_FETCH_MISALIGNED, 0x102);

    arm(16, B(0, 1, 2, 6)); // BEQ taken to a misaligned target
    step_expect_trap(CAUSE_FETCH_MISALIGNED, 22);

    reset(16, B(0, 1, 2, 6)); // not taken: no fault
    cpu.csr.mtvec = HANDLER;
    cpu.regs.arr[1] = 1;
    assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.pc == 20);

    arm(0, 0);
    cpu.pc = 2; // misaligned pc
    step_expect_trap(CAUSE_FETCH_MISALIGNED, 2);

    arm(0, 0);
    cpu.pc = RAM; // RAM is not executable
    step_expect_trap(CAUSE_FETCH_FAULT, RAM);
}

void test_mret()
{
    reset(0, 0x30200073);
    cpu.csr.mepc = 0x40;
    cpu.csr.mstatus = 0x80; // MPIE = 1
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.pc == 0x40 && cpu.csr.mstatus == 0x88); // MIE = MPIE, MPIE = 1

    reset(0, 0x30200073);
    cpu.csr.mepc = 0x40;
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.csr.mstatus == 0x80); // MPIE = 0 restores MIE = 0
}

// EBREAK -> handler skips it (mepc += 4) -> MRET back to the next instruction
void test_trap_round_trip()
{
    arm(0, 0x00100073);
    uint32_t handler[] = {
        SYS(2, 5, 0, 0x341), // csrr t0, mepc
        I(0x13, 0, 5, 5, 4), // addi t0, t0, 4
        SYS(1, 0, 5, 0x341), // csrw mepc, t0
        0x30200073,          // mret
    };
    memcpy(mem.rom + HANDLER, handler, sizeof handler);
    for (int i = 0; i < 5; i++)
        assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.pc == 4);
    assert(cpu.csr.mcause == CAUSE_BREAKPOINT);
    assert(cpu.csr.mstatus == 0x88); // MIE back on
}

// Cycles taken by one instruction with x1=a, x2=b
static uint64_t cost(uint32_t word, uint32_t a, uint32_t b)
{
    reset(16, word);
    cpu.regs.arr[1] = a;
    cpu.regs.arr[2] = b;
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    return cpu.cycles;
}

void test_cycles()
{
    assert(cost(R(0x00, 0, 3, 1, 2), 1, 2) == 1);   // ADD
    assert(cost(I(0x03, 2, 3, 1, 0), RAM, 0) == 2); // LW
    assert(cost(S(2, 1, 2, 0), RAM, 0) == 2);       // SW
    assert(cost(R(1, 0, 3, 1, 2), 3, 4) == 3);      // MUL
    assert(cost(R(1, 1, 3, 1, 2), 3, 4) == 4);      // MULH
    assert(cost(R(1, 4, 3, 1, 2), 8, 2) == 37);     // DIV
    assert(cost(B(0, 1, 2, 8), 1, 2) == 1);         // BEQ not taken
    assert(cost(B(0, 1, 2, 8), 1, 1) == 3);         // BEQ taken
    assert(cost(J(3, 8), 0, 0) == 2);               // JAL
    assert(cost(I(0x67, 0, 3, 1, 0), 32, 0) == 2);  // JALR
    assert(cost(0x30200073, 0, 0) == 2);            // MRET

    // mcycle/cycle and their high halves read the counter, including the reading instruction
    const uint32_t csr[] = {0xB00, 0xC00, 0xB80, 0xC80};
    for (int i = 0; i < 4; i++)
    {
        reset(0, SYS(2, 3, 0, csr[i])); // csrr x3, csr
        cpu.cycles = 0x200000005ull;
        assert(cpu_step(&cpu, &mem) == STEP_OK);
        assert(cpu.regs.arr[3] == (i < 2 ? 6u : 2u));
    }

    arm(0, 0x00100073); // EBREAK into a handler costs like a jump
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.cycles == 2);
}

#define WFI 0x10500073u
#define NOP I(0x13, 0, 0, 0, 0)
#define TIMER(reg) (TIMER_BASE + offsetof(timer_regs_t, reg))

// Adds a device to mem, so it has to run after the tests that expect an empty MMIO region
void test_timer_interrupt()
{
    static timer_state_t timer = {.cycles = &cpu.cycles};
    memory_device_t dev = device_timer_init(TIMER_BASE, &timer);
    assert(memory_add_device(&mem, &dev));

    reset(0, NOP);
    cpu.csr.mtvec = HANDLER;
    cpu.csr.mstatus = 0x8;
    cpu.csr.mie = 0x80;
    assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.pc == 4); // mtimecmp starts at its maximum: never fires

    assert(memory_write_word(&mem, TIMER(mtimecmp), 100));
    assert(memory_write_word(&mem, TIMER(mtimecmph), 0));
    memcpy(mem.rom + HANDLER, &(uint32_t){NOP}, 4);
    cpu.cycles = 100;
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu.csr.mcause == 0x80000007u && cpu.csr.mepc == 4); // taken before the instruction at pc
    assert(cpu.csr.mstatus == 0x80 && cpu.csr.mip == 0x80);
    assert(cpu.pc == HANDLER + 4 && cpu.cycles == 103); // entry (2) plus the handler's first instruction

    uint32_t now = 0;
    assert(memory_read_word(&mem, TIMER(mtime), &now) && now == cpu.cycles); // mtime is the cycle counter
    assert(!memory_write_word(&mem, TIMER(mtime), 0));                       // read-only

    // Masked by mstatus.MIE or by mie: pending but not taken
    for (int i = 0; i < 2; i++)
    {
        reset(0, NOP);
        cpu.csr.mtvec = HANDLER;
        cpu.csr.mstatus = i ? 0x8 : 0;
        cpu.csr.mie = i ? 0 : 0x80;
        cpu.cycles = 200;
        assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.pc == 4 && cpu.csr.mip == 0x80);
    }

    // WFI sleeps until the timer is pending and enabled, then resumes after itself
    for (int mie_bit = 0; mie_bit <= 8; mie_bit += 8)
    {
        reset(0, WFI);
        memcpy(mem.rom + 4, &(uint32_t){NOP}, 4);
        memcpy(mem.rom + HANDLER, &(uint32_t){NOP}, 4);
        cpu.csr.mtvec = HANDLER;
        cpu.csr.mstatus = mie_bit;
        cpu.csr.mie = 0x80;
        assert(cpu_step(&cpu, &mem) == STEP_OK && cpu.pc == 4);
        while (cpu.cycles < 100)
            assert(cpu_step(&cpu, &mem) == STEP_SLEEP && cpu.pc == 4);
        assert(cpu_step(&cpu, &mem) == STEP_OK);
        if (mie_bit) // interrupts on: into the handler, returning behind the WFI
            assert(cpu.pc == HANDLER + 4 && cpu.csr.mepc == 4);
        else // interrupts off: just wakes up and carries on
            assert(cpu.pc == 8);
    }

    // Asleep with no device left that could wake the CPU is an error, not a hang
    assert(memory_write_word(&mem, TIMER(mtimecmph), UINT32_MAX));
    assert(memory_write_word(&mem, TIMER(mtimecmp), UINT32_MAX));
    reset(0, WFI);
    assert(cpu_step(&cpu, &mem) == STEP_OK);
    assert(cpu_step(&cpu, &mem) == STEP_ERROR);
}

int main()
{
    assert(memory_init(&mem));
    test_r_type();
    test_m_ext();
    test_i_type();
    test_x0();
    test_loads();
    test_stores();
    test_branches();
    test_upper_and_jumps();
    test_system_and_errors();
    test_rom_read_only();
    test_csr_ops();
    test_csr_registers();
    test_traps();
    test_fetch_traps();
    test_mret();
    test_trap_round_trip();
    test_cycles();
    test_timer_interrupt();
    free(cpu.icache);
    memory_free(&mem);
    return 0;
}
