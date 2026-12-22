/*
 * iommu_shim.cpp - sunchips_iommu.h over the verilated sun3x_iommu.
 *
 * Plumbing only; the logic is rtl/sun3x_iommu/sun3x_iommu.sv. A table
 * access is one model clock; a translation is a request clock and the
 * result is read after it.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_iommu.h"
#include "Vsun3x_iommu.h"
#include "verilated.h"

struct SunchipsIommu {
    Vsun3x_iommu *m;
    uint64_t gen;
};

static void edge(Vsun3x_iommu *m) {
    m->clk = 0; m->eval();
    m->clk = 1; m->eval();
    m->cs = 0; m->rd = 0; m->wr = 0; m->xreq = 0;
    m->eval();
}

SunchipsIommu *sunchips_iommu_new(void) {
    SunchipsIommu *s = new SunchipsIommu;
    s->m = new Vsun3x_iommu;
    s->gen = 0;
    s->m->cs = 0; s->m->rd = 0; s->m->wr = 0; s->m->xreq = 0;
    sunchips_iommu_reset(s);
    return s;
}

void sunchips_iommu_free(SunchipsIommu *s) {
    s->m->final();
    delete s->m;
    delete s;
}

void sunchips_iommu_reset(SunchipsIommu *s) {
    s->m->rst = 1; edge(s->m); edge(s->m);
    s->m->rst = 0; edge(s->m);
}

/* byte lanes of a size-byte access at offset on a 32-bit port */
static unsigned lanes(uint32_t offset, int size) {
    unsigned be = size == 4 ? 0xf : size == 2 ? 0x3 : 0x1;
    return (be << (4 - size - (offset & 3))) & 0xf;
}

uint32_t sunchips_iommu_read(SunchipsIommu *s, uint32_t offset, int size) {
    Vsun3x_iommu *m = s->m;
    m->cs = 1; m->rd = 1; m->index = (offset >> 2) & 0x7ff; m->be = 0xf;
    m->eval();
    uint32_t w = m->dout;
    edge(m);
    int sh = 8 * (4 - size - (offset & 3));
    uint32_t mask = size == 4 ? 0xffffffffu : (1u << (8 * size)) - 1;
    return (w >> sh) & mask;
}

void sunchips_iommu_write(SunchipsIommu *s, uint32_t offset, uint32_t val, int size) {
    Vsun3x_iommu *m = s->m;
    int sh = 8 * (4 - size - (offset & 3));
    m->cs = 1; m->wr = 1; m->index = (offset >> 2) & 0x7ff;
    m->be = lanes(offset, size);
    m->din = size == 4 ? val : (val << sh);
    edge(m);
    s->gen++;
}

uint64_t sunchips_iommu_generation(const SunchipsIommu *s) { return s->gen; }

int sunchips_iommu_translate(SunchipsIommu *s, uint32_t dva, int write, uint32_t *pa) {
    Vsun3x_iommu *m = s->m;
    m->xreq = 1; m->dva = dva & 0xffffff; m->xwrite = write ? 1 : 0;
    edge(m);
    if (pa) *pa = m->pa;
    return m->xerr ? m->xcause : SUNCHIPS_IOMMU_OK;
}
