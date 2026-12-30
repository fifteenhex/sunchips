// tb_bwtwo.cpp - the P4 monochrome frame buffer, against the P4 spec.
//
//     make check-bwtwo     (built small: 64 x 4 visible, 80 x 8 total)
//
// Expectations from the Sun P4 Bus Specification rev 1.0 and its "P4
// Video Architecture" (App. A: ID 0x01 = 1152x900 mono; App. B: register
// at 0x300000 repeating in its 1 MB, video memory from 0x400000, bit 31
// of word 0 the top left pixel, 1 = black, D5 video enable, D2 interrupt
// read pending / write 1 to clear, D1 interrupt enable, ID bytes read
// only), NetBSD sun3/dev/fb.c (the P4 probe that flips the type bits and
// expects them back unchanged; p4reg.h VTRACE = D3) and doc/bwtwo.md for
// the timing choices. None was obtained by running the core.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Vbwtwo.h"
#include "verilated.h"
#include <cstdint>
#include <cstdio>
#include <vector>

static const int HACT = 64, HFP = 4, HSYNC = 8, HBP = 4, VACT = 4, VFP = 1, VSYNC = 2, VBP = 1;
static const int HTOT = HACT + HFP + HSYNC + HBP, VTOT = VACT + VFP + VSYNC + VBP;
static const int WPL = HACT / 32;           // words per line

static Vbwtwo *top;
static int fails, checks;
static uint32_t vram[1 << 15];

static void ckv(const char *w, uint32_t got, uint32_t want) {
    checks++;
    if (got == want) printf("  ok   %s\n", w);
    else { printf("  FAIL %s: got %x want %x\n", w, got, want); fails++; }
}

struct Px { int lum, hs, vs, blank, irq; };
static std::vector<Px> frame;     // outputs after each pixel, in display order
static std::vector<uint32_t> fetches;

static void idle() { top->cs = 0; top->rd = 0; top->wr = 0; top->pix_en = 0; }
// one core clock; the VRAM answers a fetch on the following clock
static void clk() {
    top->eval();
    int f = top->fetch;
    uint32_t fa = top->fetch_addr;
    if (f) fetches.push_back(fa);
    top->clk = 0; top->eval();
    top->clk = 1; top->eval();
    if (f) top->fetch_data = vram[fa & 0x7fff];
    idle(); top->eval();
}
// one pixel: an idle clock then a clock with pix_en (pixel clock = half
// the core clock), or with gap = 0 a pixel on every clock
static int gap = 1;     // 1: pix_en every other clock, 0: every clock
static void pixel() {
    if (gap) clk();
    top->pix_en = 1;
    clk();
    frame.push_back({top->lum, top->hsync, top->vsync, top->blank, top->irq});
}
static void pixels(int n) { for (int i = 0; i < n; i++) pixel(); }

static uint32_t rdp(uint32_t off) {
    top->cs = 1; top->rd = 1; top->addr = off >> 2; top->be = 0xf; top->eval();
    uint32_t v = top->dout;
    clk();
    return v;
}
static void wrp(uint32_t off, uint32_t v, int be = 0xf) {
    top->cs = 1; top->wr = 1; top->addr = off >> 2; top->be = be; top->din = v;
    clk();
}
static void sel(uint32_t off) {
    top->cs = 1; top->rd = 1; top->addr = off >> 2; top->be = 0xf; top->eval();
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    top = new Vbwtwo;
    idle();
    for (int i = 0; i < WPL * VACT; i++)
        vram[i] = 0x80000001u ^ (0x01010101u * (unsigned)(i * 37 + 5)) ^ (i << 8);
    vram[0] = 0xf0f0aaaa;
    top->rst = 1; clk(); clk(); top->rst = 0; clk();

    printf("the P4 register (App. B)\n");
    uint32_t r = rdp(0x300000);
    ckv("ID 0x01 (1152x900), 0xff, 0xff; video off after reset", r & 0xfffffff7, 0x01ffff00);
    ckv("reset puts the beam in vertical retrace (VTRACE, D3)", r & 8, 8);
    ckv("the register repeats in its 1 MB (0x3ffffc)", rdp(0x3ffffc) & 0xfffffff7, 0x01ffff00);
    ckv("and at 0x300004", rdp(0x300004) & 0xfffffff7, 0x01ffff00);
    wrp(0x300000, 0xfe00ff00);
    ckv("the ID bytes are read only", rdp(0x300000) & 0xffffff00, 0x01ffff00);
    {   // NetBSD fb_pfour_id(): flip the type bits, expect them back unchanged
        uint32_t save = rdp(0x300000), val = save & ~1u;
        wrp(0x300000, val ^ 0x7f000000);
        ckv("NetBSD's P4 probe sees a P4 register", (rdp(0x300000) ^ val) & 0x7f000000, 0);
        ckv("and decodes P4_ID_BW", (val >> 24) & 0xf0, 0x00);
        ckv("and P4_SIZE_1152X900", (val >> 24) & 0x0f, 0x01);
    }
    wrp(0x300000, 0x00000020);
    ckv("D5 video enable reads back", rdp(0x300000) & 0x27, 0x20);
    ckv("video_on follows D5", top->video_on, 1);
    wrp(0x300000, 0x00000000);
    ckv("and is clear with D5", top->video_on, 0);
    wrp(0x300000, 0x00000020);
    wrp(0x300000, 0x000000d3);
    ckv("D7, D6, D4, D0 store; D1 int enable", rdp(0x300000) & 0xf7, 0xd3);
    wrp(0x300000, 0x00000020, 0xe);
    ckv("a write without lane D7..0 changes nothing", rdp(0x300000) & 0xf7, 0xd3);
    wrp(0x300000, 0x00000020);

    printf("the card's decode\n");
    sel(0x400000);
    ckv("0x400000 is video memory", top->vram_sel, 1);
    ckv("word 0", top->vram_addr, 0);
    ckv("the register does not answer it", top->dout_oe, 0);
    ckv("not a miss", top->miss, 0);
    idle(); sel(0x400004);
    ckv("0x400004 is word 1", top->vram_addr, 1);
    idle(); sel(0x41fffc);
    ckv("0x41fffc is the last word of 128 KiB", top->vram_addr, 0x7fff);
    idle(); sel(0x420000);
    ckv("0x420000 repeats word 0", top->vram_addr, 0);
    idle(); sel(0x5ffffc);
    ckv("0x5ffffc is still video memory", top->vram_sel, 1);
    for (uint32_t off : {0x000000u, 0x100000u, 0x200000u, 0x2ffffcu, 0x600000u, 0xfffffcu}) {
        char b[64];
        idle(); sel(off);
        snprintf(b, sizeof b, "0x%06x: no response (miss)", off);
        ckv(b, top->miss && !top->vram_sel && !top->dout_oe, 1);
    }
    idle(); sel(0x300000);
    ckv("the register: dout_oe, not a miss", top->dout_oe && !top->miss && !top->vram_sel, 1);
    idle(); top->cs = 1; top->wr = 1; top->addr = 0x300000 >> 2; top->eval();
    ckv("no dout_oe on a write", top->dout_oe, 0);
    idle(); top->cs = 0; top->rd = 1; top->addr = 0x300000 >> 2; top->eval();
    ckv("no dout_oe without cs", top->dout_oe, 0);
    idle(); top->eval();
    ckv("no cs: no miss, no vram_sel", top->miss | top->vram_sel, 0);
    clk();

    printf("one frame (64 x 4 visible, 80 x 8 total)\n");
    // reset parks the beam at the start of the frame's last line, where
    // word 0 is fetched, so the frame starts HTOT pixel clocks later
    frame.clear(); fetches.clear();
    pixels(HTOT);
    frame.clear();
    pixels(HTOT * VTOT);
    int bad = 0, hs_bad = 0, vs_bad = 0, bl_bad = 0;
    for (int y = 0; y < VTOT; y++)
        for (int x = 0; x < HTOT; x++) {
            const Px &p = frame[y * HTOT + x];
            int act = x < HACT && y < VACT;
            int want = 0;
            if (act) {
                uint32_t w = vram[y * WPL + x / 32];
                want = !((w >> (31 - x % 32)) & 1);
            }
            bad += p.lum != want;
            bl_bad += p.blank != !act;
            hs_bad += p.hs != (x >= HACT + HFP && x < HACT + HFP + HSYNC);
            vs_bad += p.vs != (y >= VACT + VFP && y < VACT + VFP + VSYNC);
        }
    ckv("every pixel: bit 31 first, words left to right, 1 = black", bad, 0);
    ckv("blank exactly outside 64 x 4", bl_bad, 0);
    ckv("hsync for HSYNC pixels after HACT + HFP", hs_bad, 0);
    ckv("vsync for VSYNC lines after VACT + VFP", vs_bad, 0);
    ckv("top left pixel of 0xf0f0aaaa is black", frame[0].lum, 0);
    ckv("pixel 4 of 0xf0f0aaaa is white", frame[4].lum, 1);
    // word 0 before the frame, one per 32 visible pixels, and word 0
    // again at the start of the frame's last line for the next frame
    ckv("fetches: one before, one per 32 visible pixels, one for the next", fetches.size(), 2 + WPL * VACT);
    int fbad = 0;
    for (size_t i = 0; i + 1 < fetches.size(); i++) fbad += fetches[i] != i;
    ckv("fetched in order from word 0", fbad, 0);
    ckv("the next frame starts from word 0 again", fetches.back(), 0);

    printf("the same frame with a pixel on every clock\n");
    gap = 0;
    frame.clear();
    pixels(HTOT * VTOT);
    bad = 0;
    for (int y = 0; y < VACT; y++)
        for (int x = 0; x < HACT; x++) {
            uint32_t w = vram[y * WPL + x / 32];
            bad += frame[y * HTOT + x].lum != !((w >> (31 - x % 32)) & 1);
        }
    ckv("every pixel, pix_en on every clock", bad, 0);
    gap = 1;

    printf("vertical retrace status (NetBSD p4reg.h VTRACE)\n");
    pixels(10);                 // into line 0
    ckv("VTRACE clear during the visible lines", rdp(0x300000) & 8, 0);
    pixels(HTOT * VACT);        // into vertical blanking
    ckv("VTRACE set in vertical blanking", rdp(0x300000) & 8, 8);
    pixels(HTOT * VTOT - 10 - HTOT * VACT);   // back to the frame start

    printf("video enable\n");
    wrp(0x300000, 0);
    frame.clear();
    pixels(HTOT * VTOT);
    int lit = 0;
    for (const Px &p : frame) lit += p.lum;
    ckv("video off: nothing lit", lit, 0);
    ckv("video off: sync still runs", frame[HACT + HFP].hs, 1);
    wrp(0x300000, 0x20);

    printf("the interrupt (App. B)\n");
    frame.clear();
    pixels(HTOT * VTOT);
    int irqs = 0;
    for (const Px &p : frame) irqs += p.irq;
    ckv("interrupt disabled: none", irqs, 0);
    ckv("and nothing pending", rdp(0x300000) & 4, 0);
    wrp(0x300000, 0x22);
    frame.clear();
    pixels(HTOT * VTOT);
    int first = -1;
    for (size_t i = 0; i < frame.size(); i++) if (frame[i].irq) { first = i; break; }
    ckv("enabled: raised at the first pixel of vertical blanking", first, HTOT * VACT - 1);
    ckv("and held", frame.back().irq, 1);
    ckv("D2 reads 1: one has occurred", rdp(0x300000) & 4, 4);
    wrp(0x300000, 0x20);
    ckv("disabling the interrupt drops the line", top->irq, 0);
    ckv("but it stays pending", rdp(0x300000) & 4, 4);
    wrp(0x300000, 0x22);
    ckv("re-enabled: the line again", top->irq, 1);
    wrp(0x300000, 0x26);
    ckv("writing 1 to D2 clears it", top->irq, 0);
    ckv("D2 reads 0", rdp(0x300000) & 4, 0);
    frame.clear();
    pixels(HTOT * VACT - 2);
    irqs = 0;
    for (const Px &p : frame) irqs += p.irq;
    ckv("not raised again before the next blanking", irqs, 0);
    pixels(2);
    ckv("raised again at the next one", top->irq, 1);
    wrp(0x300000, 0x22);
    ckv("writing 0 to D2 does not clear it", top->irq, 1);

    printf("reset\n");
    top->rst = 1; clk(); top->rst = 0; clk();
    ckv("reset clears video, interrupt enable and pending", rdp(0x300000) & 0xf7, 0);
    ckv("reset drops the interrupt", top->irq, 0);

    printf("tb_bwtwo: %d checks, %d failed\n", checks, fails);
    delete top;
    return fails ? 1 : 0;
}
