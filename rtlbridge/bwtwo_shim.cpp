/*
 * bwtwo_shim.cpp - sunchips_bwtwo.h over the verilated bwtwo, built twice
 * (1152x900 and 1600x1280). One core clock is one pixel clock (pix_en
 * held high); a register access is a core clock with pix_en low, so it
 * takes no pixel time.
 *
 * The geometry constants below are the RTL defaults (rtl/bwtwo/bwtwo.sv)
 * and the hi-res build's overrides (bwtwo.mk); test_bwtwo checks them
 * against the model's own sync outputs.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_bwtwo.h"
#include "Vbwtwo.h"
#include "Vbwtwo_hires.h"
#include "verilated.h"

namespace {

struct Card {
    virtual ~Card() {}
    virtual void step(bool pix, const uint32_t *vram, uint32_t mask) = 0;
    virtual void bus(uint32_t off, int rd, int wr, unsigned be, uint32_t din) = 0;
    virtual uint32_t dout() = 0;
    virtual int vram_sel() = 0;
    virtual uint32_t vram_addr() = 0;
    virtual int miss() = 0;
    virtual int lum() = 0;
    virtual int blank() = 0;
    virtual int vsync() = 0;
    virtual int irq() = 0;
    virtual void reset() = 0;
    virtual void fin() = 0;
};

template <class M> struct CardT : Card {
    M *m = new M;
    CardT() { idle(); }
    ~CardT() { delete m; }
    void idle() { m->cs = 0; m->rd = 0; m->wr = 0; m->pix_en = 0; }
    void edge() {
        m->clk = 0; m->eval();
        m->clk = 1; m->eval();
    }
    void step(bool pix, const uint32_t *vram, uint32_t mask) override {
        m->pix_en = pix;
        m->eval();
        bool f = m->fetch;
        uint32_t a = m->fetch_addr;
        edge();
        if (f) m->fetch_data = vram ? vram[a & mask] : 0;
        idle();
        m->eval();
    }
    void bus(uint32_t off, int rd, int wr, unsigned be, uint32_t din) override {
        m->cs = 1; m->rd = rd; m->wr = wr; m->addr = (off >> 2) & 0x3fffff; m->be = be; m->din = din;
        m->eval();
    }
    uint32_t dout() override { return m->dout; }
    int vram_sel() override { return m->vram_sel; }
    uint32_t vram_addr() override { return m->vram_addr; }
    int miss() override { return m->miss; }
    int lum() override { return m->lum; }
    int blank() override { return m->blank; }
    int vsync() override { return m->vsync; }
    int irq() override { return m->irq; }
    void reset() override {
        m->rst = 1; edge(); edge(); m->rst = 0; edge(); idle(); m->eval();
    }
    void fin() override { m->final(); }
};

}  // namespace

struct SunchipsBwtwo {
    Card *c;
    int w, h, htot, vtot;
    uint32_t mask;          /* VRAM words - 1 */
    uint64_t pos;           /* pixel clocks since the frame start */
};

SunchipsBwtwo *sunchips_bwtwo_new(int hires) {
    SunchipsBwtwo *b = new SunchipsBwtwo;
    if (hires) { b->c = new CardT<Vbwtwo_hires>; b->w = 1600; b->h = 1280; b->mask = 0xffff; }
    else       { b->c = new CardT<Vbwtwo>;       b->w = 1152; b->h = 900;  b->mask = 0x7fff; }
    b->htot = b->w + 40 + 128 + 184;
    b->vtot = b->h + 2 + 4 + 31;
    sunchips_bwtwo_reset(b);
    return b;
}

void sunchips_bwtwo_free(SunchipsBwtwo *b) { b->c->fin(); delete b->c; delete b; }

void sunchips_bwtwo_reset(SunchipsBwtwo *b) {
    b->c->reset();
    b->pos = (uint64_t)b->htot * (b->vtot - 1);   /* reset parks at the last line's start */
}

int sunchips_bwtwo_width(const SunchipsBwtwo *b) { return b->w; }
int sunchips_bwtwo_height(const SunchipsBwtwo *b) { return b->h; }
uint64_t sunchips_bwtwo_frame_pixels(const SunchipsBwtwo *b) { return (uint64_t)b->htot * b->vtot; }

static unsigned lanes(uint32_t off, int size) {
    unsigned be = size == 4 ? 0xf : size == 2 ? 0x3 : 0x1;
    return (be << (4 - size - (off & 3))) & 0xf;
}

static int access(SunchipsBwtwo *b, uint32_t off, int size, int write, uint32_t *val, uint32_t *word) {
    int sh = 8 * (4 - size - (off & 3));
    uint32_t mask = size == 4 ? 0xffffffffu : (1u << (8 * size)) - 1;
    b->c->bus(off, !write, write, lanes(off, size), write ? (*val & mask) << sh : 0);
    int res;
    if (b->c->vram_sel()) { res = SUNCHIPS_BWTWO_VRAM; if (word) *word = b->c->vram_addr(); }
    else if (b->c->miss()) res = SUNCHIPS_BWTWO_MISS;
    else { res = SUNCHIPS_BWTWO_REG; if (!write) *val = (b->c->dout() >> sh) & mask; }
    b->c->step(false, nullptr, 0);   /* the access clock, no pixel time */
    return res;
}

int sunchips_bwtwo_read(SunchipsBwtwo *b, uint32_t off, int size, uint32_t *val, uint32_t *word) {
    return access(b, off, size, 0, val, word);
}
int sunchips_bwtwo_write(SunchipsBwtwo *b, uint32_t off, int size, uint32_t val, uint32_t *word) {
    return access(b, off, size, 1, &val, word);
}

void sunchips_bwtwo_pixels(SunchipsBwtwo *b, uint64_t n, const uint32_t *vram, uint8_t *out) {
    uint64_t frame = (uint64_t)b->htot * b->vtot;
    for (uint64_t i = 0; i < n; i++) {
        b->c->step(true, vram, b->mask);
        uint64_t p = b->pos;
        b->pos = (b->pos + 1) % frame;
        if (out) {
            int x = (int)(p % b->htot), y = (int)(p / b->htot);
            if (x < b->w && y < b->h) out[(size_t)y * b->w + x] = (uint8_t)b->c->lum();
        }
    }
}

int sunchips_bwtwo_irq(SunchipsBwtwo *b) { return b->c->irq(); }
int sunchips_bwtwo_vsync(SunchipsBwtwo *b) { return b->c->vsync(); }
