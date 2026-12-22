/*
 * sun3x_shim.cpp - sunchips_sun3x.h over the verilated sun3x_decode and
 * sun3x_sysregs.
 *
 * Plumbing only. Each port cycle is one sysregs clock; the dynamic bus
 * sizing below is the 68030's (MC68030 UM 7.2.1): an operand is split
 * into cycles of the port's width, the first at the operand's address,
 * each cycle's bytes on the port's high lanes.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_sun3x.h"
#include "Vsun3x_decode.h"
#include "Vsun3x_sysregs.h"
#include "verilated.h"

struct SunchipsSun3x {
    Vsun3x_decode *d;
    Vsun3x_sysregs *r;
    uint8_t irq[6];
};

static void idle(Vsun3x_sysregs *r) {
    r->cs = 0; r->rd = 0; r->wr = 0; r->be = 0; r->dev = 0;
    r->berr_load = 0; r->perr = 0; r->tmr_en = 0; r->iack = 0;
}
static void edge(Vsun3x_sysregs *r) {
    r->clk = 0; r->eval();
    r->clk = 1; r->eval();
    idle(r);
    r->eval();
}

SunchipsSun3x *sunchips_sun3x_new(void) {
    SunchipsSun3x *s = new SunchipsSun3x();
    s->d = new Vsun3x_decode;
    s->r = new Vsun3x_sysregs;
    idle(s->r);
    sunchips_sun3x_reset(s);
    return s;
}

void sunchips_sun3x_free(SunchipsSun3x *s) {
    s->d->final(); s->r->final();
    delete s->d; delete s->r; delete s;
}

void sunchips_sun3x_reset(SunchipsSun3x *s) {
    s->r->rst = 1; edge(s->r); edge(s->r);
    s->r->rst = 0; edge(s->r);
}

static int is_mine(int dev) {
    switch (dev) {
    case SUNCHIPS_DEV_ENA: case SUNCHIPS_DEV_BER: case SUNCHIPS_DEV_DIAG:
    case SUNCHIPS_DEV_MECTL: case SUNCHIPS_DEV_MEADDR: case SUNCHIPS_DEV_INTREG:
    case SUNCHIPS_DEV_FCR: case SUNCHIPS_DEV_FVR: case SUNCHIPS_DEV_LPT:
    case SUNCHIPS_DEV_LPTREG:
        return 1;
    }
    return 0;
}

int sunchips_sun3x_decode(SunchipsSun3x *s, uint32_t addr, int fc, int *port_bytes) {
    Vsun3x_decode *d = s->d;
    d->addr = addr >> 2; d->fc = fc & 7; d->boot = !(s->r->ena >> 15);
    d->eval();
    if (port_bytes) *port_bytes = d->port == 2 ? 4 : d->port == 1 ? 2 : 1;
    return d->dev;
}

/* one port cycle of `n` bytes at addr; data is right-justified */
static uint32_t cycle(SunchipsSun3x *s, int dev, int port, uint32_t addr, int n, int write, uint32_t data) {
    Vsun3x_sysregs *r = s->r;
    /* byte k of a port is D31-8k..D24-8k: the port's lanes start at D31 */
    int top = (int)(addr & (uint32_t)(port - 1));
    unsigned be = 0;
    for (int i = 0; i < n; i++) be |= 1u << (3 - (top + i));
    int sh = 8 * (4 - top - n);
    r->cs = 1; r->dev = dev; r->be = be;
    uint32_t v = 0;
    if (write) {
        r->wr = 1; r->din = data << sh;
    } else {
        r->rd = 1; r->eval();
        v = (r->dout >> sh) & (n == 4 ? 0xffffffffu : (1u << (8 * n)) - 1);
    }
    edge(r);
    return v;
}

static int access(SunchipsSun3x *s, uint32_t addr, int size, int fc, int write, uint32_t *val) {
    int port;
    int dev = sunchips_sun3x_decode(s, addr, fc, &port);
    if (dev == SUNCHIPS_DEV_NONE) {
        if ((fc & 7) == 7) return SUNCHIPS_SUN3X_OTHER;
        sunchips_sun3x_buserr(s, 0x20);
        return SUNCHIPS_SUN3X_BERR;
    }
    if (!is_mine(dev)) return SUNCHIPS_SUN3X_OTHER;
    uint32_t result = 0;
    int left = size;
    uint32_t a = addr;
    while (left > 0) {
        int room = port - (int)(a & (uint32_t)(port - 1));
        int n = left < room ? left : room;
        uint32_t part = 0;
        if (write) part = (*val >> (8 * (left - n))) & (n == 4 ? 0xffffffffu : (1u << (8 * n)) - 1);
        uint32_t got = cycle(s, dev, port, a, n, write, part);
        if (!write) result = (n == 4) ? got : (result << (8 * n)) | got;
        a += n; left -= n;
        /* a later cycle of the same operand may decode elsewhere */
        if (left > 0 && sunchips_sun3x_decode(s, a, fc, &port) != dev) break;
    }
    if (!write) *val = result;
    return SUNCHIPS_SUN3X_OK;
}

int sunchips_sun3x_read(SunchipsSun3x *s, uint32_t addr, int size, int fc, uint32_t *val) {
    return access(s, addr, size, fc, 0, val);
}
int sunchips_sun3x_write(SunchipsSun3x *s, uint32_t addr, int size, int fc, uint32_t val) {
    return access(s, addr, size, fc, 1, &val);
}

void sunchips_sun3x_buserr(SunchipsSun3x *s, uint8_t cause) {
    s->r->berr_load = 1; s->r->berr_cause = cause;
    edge(s->r);
}

static void drive_irqs(SunchipsSun3x *s) {
    Vsun3x_sysregs *r = s->r;
    r->irq_lpt = s->irq[SUNCHIPS_IRQ_LPT]; r->irq_esp = s->irq[SUNCHIPS_IRQ_ESP];
    r->irq_le = s->irq[SUNCHIPS_IRQ_LE];   r->irq_p4 = s->irq[SUNCHIPS_IRQ_P4];
    r->irq_scc = s->irq[SUNCHIPS_IRQ_SCC]; r->irq_fdc = s->irq[SUNCHIPS_IRQ_FDC];
    r->eval();
}

void sunchips_sun3x_clock(SunchipsSun3x *s) {
    s->r->tmr_en = 1;
    edge(s->r);
}

void sunchips_sun3x_set_irq(SunchipsSun3x *s, int src, int level) {
    if (src < 0 || src > 5) return;
    s->irq[src] = level ? 1 : 0;
    drive_irqs(s);
}

int sunchips_sun3x_ipl(SunchipsSun3x *s) {
    s->r->eval();
    return s->r->ipl;
}

int sunchips_sun3x_iack(SunchipsSun3x *s, int level, uint8_t *vector) {
    Vsun3x_sysregs *r = s->r;
    r->iack = 1; r->iack_lvl = level & 7; r->eval();
    int res = SUNCHIPS_IACK_NONE;
    if (r->avec) res = SUNCHIPS_IACK_AUTOVECTOR;
    else if (r->iack_fdc) { res = SUNCHIPS_IACK_VECTOR; if (vector) *vector = r->dout >> 24; }
    else if (r->iack_scc) res = SUNCHIPS_IACK_SCC;
    r->iack = 0; r->eval();
    return res;
}

int sunchips_sun3x_parity(SunchipsSun3x *s, unsigned lanes, uint32_t addr, int dvma) {
    Vsun3x_sysregs *r = s->r;
    r->perr = 1; r->perr_lanes = lanes & 0xf; r->perr_addr = addr; r->perr_dvma = dvma ? 1 : 0;
    r->eval();
    int berr = r->cpu_berr;
    edge(r);
    return berr;
}

int sunchips_sun3x_par_check(SunchipsSun3x *s) { return s->r->par_check; }
int sunchips_sun3x_par_test(SunchipsSun3x *s) { return s->r->par_test; }
uint16_t sunchips_sun3x_enable(SunchipsSun3x *s) { return s->r->ena; }
int sunchips_sun3x_boot(SunchipsSun3x *s) { return s->r->boot; }
uint8_t sunchips_sun3x_leds(SunchipsSun3x *s) { return s->r->leds; }
uint8_t sunchips_sun3x_fcr(SunchipsSun3x *s) { return s->r->fcr; }
uint8_t sunchips_sun3x_lpt(SunchipsSun3x *s) { return s->r->lpt; }
