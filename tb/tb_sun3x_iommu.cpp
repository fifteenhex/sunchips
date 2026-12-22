// tb_sun3x_iommu.cpp - the Sun-3/80 I/O mapper, checked against its sources.
//
//     make check-sun3x_iommu
//
// Every expectation is derived from the descriptor layout in NetBSD
// sys/arch/sun3/sun3x/iommu.h (DVMA page n = descriptor n, 8 KiB pages,
// 24-bit DVMA space, PA from bits 31..13, DT 01 valid, WP refuses
// writes), from the 3/80 boot PROM's reset code (a TC value stored in
// descriptor 0 is read back under the mask 0x01ffe007, PROM 0xfefe0268;
// its I/O Mapper RAM test reads every descriptor under 0x03ffe007, PROM
// 0xfefe7b10)
// and from doc/sun3x.md (reset leaves the table alone: it is memory).
// None was obtained by running the core.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Vsun3x_iommu.h"
#include "verilated.h"
#include <cstdint>
#include <cstdio>

static Vsun3x_iommu *top;
static int fails, checks;

static void ckv(const char *w, uint32_t got, uint32_t want) {
    checks++;
    if (got == want) printf("  ok   %s\n", w);
    else { printf("  FAIL %s: got %08x want %08x\n", w, got, want); fails++; }
}

static void idle() {
    top->cs = 0; top->rd = 0; top->wr = 0; top->xreq = 0;
}
static void clk() {
    top->clk = 0; top->eval();
    top->clk = 1; top->eval();
    idle(); top->eval();
}
static void wr(unsigned idx, uint32_t v, unsigned be = 0xf) {
    top->cs = 1; top->wr = 1; top->index = idx; top->be = be; top->din = v;
    clk();
}
static uint32_t rd(unsigned idx) {
    top->cs = 1; top->rd = 1; top->index = idx; top->be = 0xf; top->eval();
    uint32_t v = top->dout;
    clk();
    return v;
}
struct X { uint32_t pa; int err, cause, ci, bx, done_now, done_next, done_after; };
// one translation: request for one clock, result on the next clock
static X xl(uint32_t dva, int write) {
    X r{};
    top->xreq = 1; top->dva = dva; top->xwrite = write; top->eval();
    r.done_now = top->xdone;            // before the edge: the previous request
    clk();
    r.done_next = top->xdone;
    r.pa = top->pa; r.err = top->xerr; r.cause = top->xcause; r.ci = top->xci; r.bx = top->xbx;
    clk();
    r.done_after = top->xdone;
    return r;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    top = new Vsun3x_iommu;
    idle();
    top->rst = 1; clk(); clk(); top->rst = 0; clk();

    printf("descriptor storage (PROM mask 0x03ffe007)\n");
    wr(0, 0xffffffff);
    ckv("all ones reads back as the PROM test's mask", rd(0), 0x03ffe007);
    wr(0, 0x01234567);
    ckv("the PROM sentinel 0x01234567 reads back 0x01234007", rd(0), 0x01234007);
    wr(1, 0x00000040);
    ckv("CI is not stored under the mask", rd(1), 0);
    wr(1, 0x00000020);
    ckv("BX is not stored under the mask", rd(1), 0);
    wr(1, 0x00000018);
    ckv("M and U are not stored under the mask", rd(1), 0);
    wr(2, 0xfc000000);
    ckv("PA bits 31..26 are not stored", rd(2), 0);
    // the PROM's walking one reaches bit 25 and must read it back
    // (0xfefe7b04..0xfefe7b20); Linux maps with 0x03ffe000
    wr(2, 0x02000000);
    ckv("PA bit 25 is stored (PROM 0xfefe7b1a)", rd(2), 0x02000000);
    wr(2, 0x01000000);
    ckv("PA bit 24 is stored", rd(2), 0x01000000);
    wr(2, 0x00002000);
    ckv("PA bit 13 is stored", rd(2), 0x00002000);
    wr(2, 0x00001000);
    ckv("bit 12 is not stored", rd(2), 0);

    printf("byte lanes (be[3] = D31..24, the byte at offset 0)\n");
    wr(3, 0x01ffe007);
    wr(3, 0x00000000, 0x8);
    ckv("lane D31..24 written alone", rd(3), 0x00ffe007);
    wr(3, 0x00000000, 0x4);
    ckv("lane D23..16 written alone", rd(3), 0x0000e007);
    wr(3, 0x00000000, 0x2);
    ckv("lane D15..8 written alone", rd(3), 0x00000007);
    wr(3, 0x00000000, 0x1);
    ckv("lane D7..0 written alone", rd(3), 0x00000000);
    wr(3, 0xffffffff, 0x0);
    ckv("no lane enabled writes nothing", rd(3), 0x00000000);

    printf("the CPU port\n");
    top->cs = 1; top->rd = 0; top->wr = 1; top->index = 3; top->eval();
    ckv("dout_oe is off during a write", top->dout_oe, 0);
    idle(); top->cs = 0; top->rd = 1; top->eval();
    ckv("dout_oe is off without cs", top->dout_oe, 0);
    idle(); top->cs = 1; top->rd = 1; top->index = 0; top->eval();
    ckv("dout_oe is on for a read", top->dout_oe, 1);
    idle(); clk();
    wr(2047, 0x0155a001);
    ckv("the last descriptor (index 2047)", rd(2047), 0x0155a001);
    ckv("index 2047 is not index 1023", rd(1023) == 0x0155a001, 0);

    printf("translation\n");
    wr(5, 0x00a4c001);
    X r = xl(0x00a123, 0);
    ckv("valid page 5: pa = page address | offset", r.pa, 0x00a4c123);
    ckv("valid page 5: no error", r.err, 0);
    ckv("valid page 5: cause 0", r.cause, 0);
    ckv("xdone is not combinational", r.done_now, 0);
    ckv("xdone the clock after the request", r.done_next, 1);
    ckv("xdone lasts one clock", r.done_after, 0);
    r = xl(0x00bfff, 0);
    ckv("last byte of page 5 is still page 5", r.pa, 0x00a4dfff);
    wr(6, 0x01ffe001);
    r = xl(0x00c000, 1);
    ckv("first byte of page 6 (write)", r.pa, 0x01ffe000);
    ckv("page 6 write allowed", r.err, 0);
    r = xl(0xffe010, 0);
    ckv("the top page (DVMA 0xffe000) is descriptor 2047", r.pa, 0x0155a010);
    wr(4, 0x00400001);
    r = xl(0x009000, 0);
    ckv("page 4 offset 0x1000: offset bit 12 from the DVMA address", r.pa, 0x00401000);

    printf("descriptor types and protection\n");
    wr(7, 0x00200000);
    r = xl(0x00e000, 0);
    ckv("DT 00 is invalid", r.err, 1);
    ckv("DT 00 cause 1", r.cause, 1);
    wr(7, 0x00200002);
    r = xl(0x00e000, 0);
    ckv("DT 10 is an invalid code", r.err, 1);
    ckv("DT 10 cause 2", r.cause, 2);
    wr(7, 0x00200003);
    r = xl(0x00e000, 0);
    ckv("DT 11 is an invalid code", r.cause, 2);
    wr(7, 0x00200006);
    r = xl(0x00e000, 1);
    ckv("an invalid code wins over write protect", r.cause, 2);
    wr(8, 0x00300005);
    r = xl(0x010004, 0);
    ckv("write-protected page: a read is allowed", r.err, 0);
    ckv("write-protected page: read pa", r.pa, 0x00300004);
    r = xl(0x010004, 1);
    ckv("write-protected page: a write is refused", r.err, 1);
    ckv("write-protected page: cause 3", r.cause, 3);
    wr(8, 0x00300004);
    r = xl(0x010004, 1);
    ckv("invalid wins over write protect", r.cause, 1);
    r = xl(0x00a000, 0);
    ckv("CI and BX report 0 under the mask", r.ci | r.bx, 0);

    printf("the result holds until the next request\n");
    r = xl(0x00a010, 0);
    clk(); clk();
    ckv("pa held after xdone", top->pa, 0x00a4c010);

    printf("reset\n");
    top->rst = 1; clk(); top->rst = 0; clk();
    ckv("descriptors survive reset", rd(5), 0x00a4c001);
    ckv("the sentinel survives reset", rd(0), 0x01234007);
    ckv("xdone low after reset", top->xdone, 0);

    printf("tb_sun3x_iommu: %d checks, %d failed\n", checks, fails);
    delete top;
    return fails ? 1 : 0;
}
