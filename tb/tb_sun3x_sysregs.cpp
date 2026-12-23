// tb_sun3x_sysregs.cpp - the Sun-3/80 system registers, against their sources.
//
//     make check-sun3x_sysregs        (built with TIMER_DIV = 8)
//
// Sources, cited where used: the Sun-3 Architecture Manual rev 2.0
// (interrupt register 5.7, memory error registers 5.5, bus error register
// 4.10, diagnostic register 4.11), NetBSD sun3x/enable.h (the 16-bit
// enable register), sun3/interreg.h and sun3x/clock.c (the clock
// interrupt and its acknowledge), the Sun-3/80 boot PROM rev 3.0.3 (PROM
// addresses below), Linux sun3xflop.h (the floppy control bits) and
// doc/sun3x.md for the choices no document makes. None was obtained by
// running the core.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Vsun3x_sysregs.h"
#include "verilated.h"
#include <cstdint>
#include <cstdio>

enum { NONE, RAM, P4, IOMMU, ENA, BER, DIAG, MECTL, MEADDR, INTREG, ZS_KBD,
       ZS_TTY, PROM, NVRAM, LE, ESP, ESPDMA, FDC, FCR, FVR, LPT, LPTREG };
static const int TDIV = 8;      // the testbench build's TIMER_DIV

static Vsun3x_sysregs *top;
static int fails, checks;

static void ckv(const char *w, uint32_t got, uint32_t want) {
    checks++;
    if (got == want) printf("  ok   %s\n", w);
    else { printf("  FAIL %s: got %x want %x\n", w, got, want); fails++; }
}

static void idle() {
    top->cs = 0; top->rd = 0; top->wr = 0; top->be = 0; top->dev = NONE;
    top->berr_load = 0; top->perr = 0; top->tmr_en = 0; top->iack = 0;
}
static void clk() {
    top->clk = 0; top->eval();
    top->clk = 1; top->eval();
    idle(); top->eval();
}
// an 8-bit port access: the byte on D31..24
static void w8(int dev, uint8_t v) {
    top->cs = 1; top->wr = 1; top->dev = dev; top->be = 0x8; top->din = (uint32_t)v << 24;
    clk();
}
static uint8_t r8(int dev) {
    top->cs = 1; top->rd = 1; top->dev = dev; top->be = 0x8; top->eval();
    uint8_t v = top->dout >> 24;
    clk();
    return v;
}
static void w16(uint16_t v, int be = 0xc) {
    top->cs = 1; top->wr = 1; top->dev = ENA; top->be = be; top->din = (uint32_t)v << 16;
    clk();
}
static uint16_t r16() {
    top->cs = 1; top->rd = 1; top->dev = ENA; top->be = 0xc; top->eval();
    uint16_t v = top->dout >> 16;
    clk();
    return v;
}
static void w32(int dev, uint32_t v, int be = 0xf) {
    top->cs = 1; top->wr = 1; top->dev = dev; top->be = be; top->din = v;
    clk();
}
static uint32_t r32(int dev) {
    top->cs = 1; top->rd = 1; top->dev = dev; top->be = 0xf; top->eval();
    uint32_t v = top->dout;
    clk();
    return v;
}
static void tmr(int n) {
    for (int i = 0; i < n; i++) { top->tmr_en = 1; clk(); clk(); }
}
// a parity error reported by the memory controller; returns cpu_berr as
// it stood during that clock
static int parity(int lanes, uint32_t addr, int dvma) {
    top->perr = 1; top->perr_lanes = lanes; top->perr_addr = addr; top->perr_dvma = dvma;
    top->eval();
    int b = top->cpu_berr;
    clk();
    return b;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    top = new Vsun3x_sysregs;
    idle();
    top->irq_lpt = top->irq_esp = top->irq_le = top->irq_p4 = top->irq_scc = top->irq_fdc = 0;
    top->rst = 1; clk(); clk(); top->rst = 0; clk();

    printf("reset state\n");
    ckv("enable register cleared (NetBSD enable.h)", r16(), 0);
    ckv("boot state after reset (ENA_NOTBOOT = 0)", top->boot, 1);
    ckv("all LEDs lit after reset (Sun-3 4.11)", top->leds, 0);
    ckv("interrupt register cleared", r8(INTREG), 0);
    ckv("no interrupt pending", top->ipl, 0);
    ckv("parity checking off", top->par_check, 0);

    printf("enable register (16-bit port, D31..16)\n");
    w16(0xffff);
    ckv("bits 12 and 7 read 0, the rest store", r16(), 0xef7f);
    ckv("ena output", top->ena, 0xef7f);
    ckv("bit 15 set leaves boot state", top->boot, 0);
    w16(0x0000, 0x4);
    ckv("lane D23..16 alone writes bits 7..0", r16(), 0xef00);
    w16(0x0000, 0x8);
    ckv("lane D31..24 alone writes bits 15..8", r16(), 0x0000);
    ckv("bit 15 clear: boot state again", top->boot, 1);
    w16(0x0100);
    ckv("bit 8 is writable (the PROM sets it at 0xfefe9d94)", r16(), 0x0100);
    w16(0x6000);
    ckv("FPP and DVMA bits", r16(), 0x6000);
    ckv("bit 14 alone is still boot state", top->boot, 1);
    w16(0x8000);
    ckv("bit 15 alone leaves it", top->boot, 0);
    w16(0);

    printf("bus error register (Sun-3 4.10: the most recent cause)\n");
    ckv("clear after reset", r8(BER), 0);
    top->berr_load = 1; top->berr_cause = 0x20; clk();
    ckv("a timeout loads 0x20", r8(BER), 0x20);
    ckv("reading does not clear it", r8(BER), 0x20);
    top->berr_load = 1; top->berr_cause = 0x04; clk();
    ckv("the next cause replaces it, not ORed", r8(BER), 0x04);
    w8(BER, 0);
    ckv("the PROM writes 0 to it (0xfefeb276)", r8(BER), 0);

    printf("diagnostic register (Sun-3 4.11, 0 = lit)\n");
    w8(DIAG, 0xfd);
    ckv("the PROM's 0xfd (0xfefe0292) reaches the LEDs", top->leds, 0xfd);
    ckv("and reads back (the PROM tests bit 0, 0xfefe9fa2)", r8(DIAG), 0xfd);
    w8(DIAG, 0x01);
    ckv("bit 0 reads back", r8(DIAG) & 1, 1);

    printf("interrupt register (Sun-3 5.7)\n");
    w8(INTREG, 0xff);
    ckv("all eight bits read back", r8(INTREG), 0xff);
    w8(INTREG, 0x02);
    ckv("soft level 1 without the master enable: nothing", top->ipl, 0);
    w8(INTREG, 0x03);
    ckv("soft level 1 with the master enable", top->ipl, 1);
    w8(INTREG, 0x05);
    ckv("soft level 2", top->ipl, 2);
    w8(INTREG, 0x09);
    ckv("soft level 3", top->ipl, 3);
    w8(INTREG, 0x0f);
    ckv("levels 1, 2, 3 together: 3", top->ipl, 3);
    w8(INTREG, 0x01);
    ckv("soft requests stay until cleared, and clear", top->ipl, 0);

    printf("device interrupt levels (Sun-3 8.1, NetBSD GENERIC3X, SunOS)\n");
    top->irq_lpt = 1; top->eval();
    ckv("printer at level 1 (SunOS pp0 pri 1)", top->ipl, 1);
    top->irq_esp = 1; top->eval();
    ckv("ESP at level 2", top->ipl, 2);
    top->irq_le = 1; top->eval();
    ckv("LANCE at level 3", top->ipl, 3);
    top->irq_p4 = 1; top->eval();
    ckv("P4 at level 4", top->ipl, 4);
    top->irq_scc = 1; top->eval();
    ckv("SCC at level 6", top->ipl, 6);
    top->irq_scc = 0; top->irq_fdc = 1; top->eval();
    ckv("FDC at level 6 (NetBSD fdc0 ipl 6)", top->ipl, 6);
    w8(INTREG, 0x00);
    ckv("master enable off: no interrupt at all", top->ipl, 0);
    w8(INTREG, 0x01);
    top->irq_fdc = 0; top->irq_p4 = 0; top->eval();
    ckv("LANCE again once 4 and 6 drop", top->ipl, 3);
    top->irq_le = 0; top->eval();
    ckv("ESP", top->ipl, 2);
    top->irq_esp = 0; top->eval();
    ckv("printer", top->ipl, 1);
    top->irq_lpt = 0; top->eval();
    ckv("none", top->ipl, 0);

    printf("the clock interrupt (Sun-3 5.7; NetBSD clock_intr)\n");
    tmr(TDIV - 1);
    ckv("no tick before TIMER_DIV timer clocks", top->tmr_tick, 0);
    top->tmr_en = 1; top->eval();
    ckv("the tick on the TIMER_DIV-th", top->tmr_tick, 1);
    clk();
    ckv("one clock long", top->tmr_tick, 0);
    w8(INTREG, 0x01);
    tmr(TDIV);
    ckv("level 5 disabled: a tick sets nothing", top->ipl, 0);
    w8(INTREG, 0x21);
    ckv("enabling level 5 does not replay the missed tick", top->ipl, 0);
    w8(INTREG, 0x01);
    tmr(TDIV - 1);
    top->tmr_en = 1;    // the tick and the write enabling level 5 together
    top->cs = 1; top->wr = 1; top->dev = INTREG; top->be = 8; top->din = 0x21000000;
    clk(); clk();
    ckv("a tick in the clock that enables level 5 sets nothing", top->ipl, 0);
    tmr(TDIV);
    ckv("the next one does", top->ipl, 5);
    w8(INTREG, 0x01);
    w8(INTREG, 0x21);
    tmr(TDIV - 1);
    ckv("level 5 enabled: nothing before the tick", top->ipl, 0);
    tmr(1);
    ckv("the tick requests level 5", top->ipl, 5);
    tmr(1);
    ckv("the request holds", top->ipl, 5);
    w8(INTREG, 0x01);
    w8(INTREG, 0x21);
    ckv("pulsing bit 5 low clears it (NetBSD bclr/bset)", top->ipl, 0);
    tmr(TDIV);
    ckv("and the next tick sets it again", top->ipl, 5);
    w8(INTREG, 0x20);
    ckv("master enable off hides it", top->ipl, 0);
    w8(INTREG, 0x21);
    ckv("master back on: still pending", top->ipl, 5);
    w8(INTREG, 0x01);
    w8(INTREG, 0x81);
    tmr(TDIV);
    ckv("bit 7 enables the clock at level 7", top->ipl, 7);
    w8(INTREG, 0xa1);
    ckv("level 7 pending, level 5 just enabled: 7", top->ipl, 7);
    w8(INTREG, 0x21);
    ckv("bit 7 off clears the level 7 request", top->ipl, 0);
    tmr(TDIV);
    ckv("and level 5 alone", top->ipl, 5);
    w8(INTREG, 0x01);

    printf("memory error registers, parity (Sun-3 5.5.1; the 3/80 PROM)\n");
    ckv("no error: the lane nibble reads 0 (PROM 0xfefe7dd4, 0xfefe8024)", r8(MECTL), 0x00);
    ckv("an error with CHECK off is not a bus error", parity(0x8, 0x1000, 0), 0);
    ckv("and not latched", r8(MECTL), 0x00);
    w8(MECTL, 0x70);
    ckv("the PROM writes IENA|TEST|CHECK (0xfefe7f32)", r8(MECTL), 0x70);
    ckv("TEST reaches the memory controller", top->par_test, 1);
    ckv("CHECK reaches the memory controller", top->par_check, 1);
    ckv("a CPU read with bad byte 0 is a bus error", parity(0x8, 0x20000, 0), 1);
    ckv("the bus error register says memory error", r8(BER), 0x80);
    ckv("bad byte 0: nibble 0x7 (PROM 0xfefe7fa6)", r8(MECTL) & 0x8f, 0x87);
    ckv("the address register holds it", r32(MEADDR), 0x20000);
    ckv("no level 7 for a CPU cycle", top->ipl, 0);
    parity(0x4, 0x30001, 0);
    ckv("a second error while frozen keeps the first", r8(MECTL) & 0x0f, 0x7);
    ckv("and its address", r32(MEADDR), 0x20000);
    w32(MEADDR, 0x00000000, 0x1);
    ckv("a write to D7..0 of the address register does not unfreeze", r8(MECTL) & 0x8f, 0x87);
    w32(MEADDR, 0x00000000);
    ckv("a write to D31..24 of the address register does", r8(MECTL) & 0x8f, 0x00);
    ckv("and leaves the enables (Sun-3: D6..4 unaffected)", r8(MECTL) & 0x70, 0x70);
    parity(0x4, 0x30001, 0);
    ckv("bad byte 1: nibble 0xb", r8(MECTL) & 0x0f, 0xb);
    w32(MEADDR, 0);
    parity(0x2, 0x30002, 0);
    ckv("bad byte 2: nibble 0xd", r8(MECTL) & 0x0f, 0xd);
    w32(MEADDR, 0);
    parity(0x1, 0x30003, 0);
    ckv("bad byte 3: nibble 0xe", r8(MECTL) & 0x0f, 0xe);
    ckv("address of byte 3", r32(MEADDR), 0x30003);
    w8(MECTL, 0x50);
    ckv("rewriting the enables with CHECK on keeps the error", r8(MECTL), 0xde);
    w8(MECTL, 0x40);
    ckv("clearing CHECK clears the error (Sun-3 5.5)", r8(MECTL), 0x40);
    w8(MECTL, 0x50);
    ckv("a DVMA cycle is not a CPU bus error", parity(0x8, 0x3ffffff0, 1), 0);
    ckv("the DVMA error is latched", r8(MECTL), 0xd7);
    ckv("the address register flags DVMA in bit 31", r32(MEADDR), 0xbffffff0);
    ckv("IENA set: a DVMA error is level 7", top->ipl, 7);
    w8(MECTL, 0x10);
    ckv("IENA off: no level 7", top->ipl, 0);
    w8(MECTL, 0x50);
    ckv("IENA back on: level 7 again", top->ipl, 7);
    w8(INTREG, 0x00);
    ckv("the master enable gates it too", top->ipl, 0);
    w8(INTREG, 0x01);
    w32(MEADDR, 0xc0000000);
    ckv("the kernel ack (andil #0xc0000000) clears it", top->ipl, 0);
    w8(MECTL, 0x00);
    ckv("bus errors only with CHECK set", parity(0xf, 0x100, 0), 0);
    // the PROM's parity test (0xfefe7dc4..0xfefe7de4): IENA alone, nothing
    // latched, and a byte read must give back exactly 0x40
    w8(MECTL, 0x40);
    ckv("IENA alone reads back as 0x40 (PROM 0xfefe7ddc)", r8(MECTL), 0x40);
    // its forced test after an error (0xfefe7fd8..0xfefe8034): clear,
    // CHECK, clean write and read, clear, then the nibble must be 0
    w8(MECTL, 0x70);
    parity(0x2, 0x40002, 0);
    ckv("an error latched: nibble 0xd", r8(MECTL) & 0x0f, 0xd);
    w32(MECTL, 0x00000000);
    w8(MECTL, 0x10);
    w8(MECTL, 0x00);
    ckv("cleared: the nibble is 0 again (PROM 0xfefe8028)", r8(MECTL) & 0x0f, 0x0);

    printf("auxiliary latches\n");
    w8(FCR, 0x15);
    ckv("FDC control TC|MTRON|DSEL0 (Linux sun3xflop.h)", top->fcr, 0x15);
    ckv("FDC control reads back", r8(FCR), 0x15);
    w8(FVR, 0x40);
    ckv("FDC vector 0x40 (NetBSD GENERIC3X vect 0x40)", top->fvr, 0x40);
    ckv("FDC vector reads back", r8(FVR), 0x40);
    for (int v : {0x00, 0x55, 0xaa, 0xff}) {
        char b[64]; snprintf(b, sizeof b, "printer latch %02x reads back", v);
        w8(LPT, v);
        ckv(b, r8(LPT), v);
    }
    ckv("printer latch output", top->lpt, 0xff);
    // the printer port's other registers: the PROM writes 0x6f000030 at
    // reset and in its level 1 test (0xfefe7248, 0xfefe85d4) with only its
    // own vectors in place, so the page answers; what they hold is a gap
    w8(LPT, 0x5a);
    w8(LPTREG, 0xff);
    top->cs = 1; top->rd = 1; top->dev = LPTREG; top->be = 0x8; top->eval();
    ckv("0x6f000030 answers (dout_oe)", top->dout_oe, 1);
    ckv("and reads 0", top->dout >> 24, 0);
    clk();
    ckv("writing it leaves the data latch alone", r8(LPT), 0x5a);

    printf("interrupt acknowledge\n");
    top->irq_fdc = 1; top->irq_scc = 1;
    top->iack = 1; top->iack_lvl = 6; top->eval();
    ckv("level 6 with the FDC requesting: the FVR answers", top->iack_fdc, 1);
    ckv("with the vector on D31..24", top->dout >> 24, 0x40);
    ckv("and drives the bus", top->dout_oe, 1);
    ckv("not an autovector", top->avec, 0);
    idle(); top->irq_fdc = 0;
    top->iack = 1; top->iack_lvl = 6; top->eval();
    ckv("level 6, SCC only: an autovector (no INTACK to the SCCs)", top->avec, 1);
    ckv("not the FVR", top->iack_fdc, 0);
    ckv("the FVR does not drive the bus", top->dout_oe, 0);
    idle(); top->irq_scc = 0;
    for (int l : {1, 2, 3, 4, 5, 7}) {
        char b[64]; snprintf(b, sizeof b, "level %d autovectors", l);
        top->iack = 1; top->iack_lvl = l; top->eval();
        ckv(b, top->avec, 1);
        idle();
    }
    top->eval();
    ckv("no acknowledge, no autovector", top->avec, 0);

    printf("the CPU port\n");
    top->cs = 1; top->rd = 1; top->dev = ZS_KBD; top->eval();
    ckv("another device: dout_oe off", top->dout_oe, 0);
    idle(); top->cs = 1; top->wr = 1; top->dev = INTREG; top->be = 8; top->din = 0x01000000; top->eval();
    ckv("a write: dout_oe off", top->dout_oe, 0);
    idle(); top->cs = 0; top->rd = 1; top->dev = INTREG; top->eval();
    ckv("no cs: dout_oe off", top->dout_oe, 0);
    idle(); top->cs = 1; top->rd = 1; top->dev = INTREG; top->eval();
    ckv("a read of the interrupt register drives the bus", top->dout_oe, 1);
    idle(); clk();
    w8(INTREG, 0x21);
    top->cs = 1; top->wr = 1; top->dev = DIAG; top->be = 0x4; top->din = 0x00ff0000; clk();
    ckv("an 8-bit register ignores lane D23..16", r8(DIAG), 0x01);

    printf("reset\n");
    w16(0x8000);
    w8(MECTL, 0x50);
    top->rst = 1; clk(); top->rst = 0; clk();
    ckv("reset clears the enable register", r16(), 0);
    ckv("reset clears the memory error enables (Sun-3 5.5)", r8(MECTL), 0x00);
    ckv("reset clears the interrupt register", r8(INTREG), 0);
    ckv("reset lights the LEDs", top->leds, 0);

    printf("tb_sun3x_sysregs: %d checks, %d failed\n", checks, fails);
    delete top;
    return fails ? 1 : 0;
}
