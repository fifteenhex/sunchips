/*
 * espdma_shim.cpp - sunchips_espdma.h over the verilated sun3x_espdma.
 *
 * Plumbing only; the logic is rtl/sun3x_espdma/sun3x_espdma.sv. A register
 * access is one model clock. run() clocks the model, answering its ESP
 * port from the host's callbacks (DACK is combinational on the ESP's
 * readiness, so the byte the ESP gives is fetched only when the model has
 * taken it) and its DVMA port on the clock after the request.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_espdma.h"
#include "Vsun3x_espdma.h"
#include "verilated.h"

struct SunchipsEspdma {
    Vsun3x_espdma *m;
    int esp_int;
};

static void quiet(Vsun3x_espdma *m) {
    m->cs = 0; m->rd = 0; m->wr = 0; m->esp_ok = 0; m->m_ack = 0; m->m_err = 0;
}
static void edge(SunchipsEspdma *s) {
    Vsun3x_espdma *m = s->m;
    m->esp_int = s->esp_int;
    m->clk = 0; m->eval();
    m->clk = 1; m->eval();
    quiet(m);
    m->eval();
}

SunchipsEspdma *sunchips_espdma_new(void) {
    SunchipsEspdma *s = new SunchipsEspdma;
    s->m = new Vsun3x_espdma;
    s->esp_int = 0;
    quiet(s->m);
    sunchips_espdma_reset(s);
    return s;
}

void sunchips_espdma_free(SunchipsEspdma *s) {
    s->m->final();
    delete s->m;
    delete s;
}

void sunchips_espdma_reset(SunchipsEspdma *s) {
    s->m->rst = 1; edge(s); edge(s);
    s->m->rst = 0; edge(s);
}

/* byte lanes of a size-byte access at offset on a 32-bit port */
static unsigned lanes(uint32_t offset, int size) {
    unsigned be = size == 4 ? 0xf : size == 2 ? 0x3 : 0x1;
    return (be << (4 - size - (offset & 3))) & 0xf;
}

uint32_t sunchips_espdma_read(SunchipsEspdma *s, uint32_t offset, int size) {
    Vsun3x_espdma *m = s->m;
    m->esp_int = s->esp_int;
    m->cs = 1; m->rd = 1; m->regsel = (offset >> 2) & 3; m->be = lanes(offset, size);
    m->eval();
    uint32_t w = m->dout;
    edge(s);
    int sh = 8 * (4 - size - (offset & 3));
    uint32_t mask = size == 4 ? 0xffffffffu : (1u << (8 * size)) - 1;
    return (w >> sh) & mask;
}

void sunchips_espdma_write(SunchipsEspdma *s, uint32_t offset, uint32_t val, int size) {
    Vsun3x_espdma *m = s->m;
    int sh = 8 * (4 - size - (offset & 3));
    m->cs = 1; m->wr = 1; m->regsel = (offset >> 2) & 3;
    m->be = lanes(offset, size);
    m->din = size == 4 ? val : (val << sh);
    edge(s);
}

void sunchips_espdma_set_esp_int(SunchipsEspdma *s, int level) {
    s->esp_int = level ? 1 : 0;
    s->m->esp_int = s->esp_int;
    s->m->eval();
}
int sunchips_espdma_esp_reset(const SunchipsEspdma *s) { return s->m->esp_reset; }
int sunchips_espdma_irq(const SunchipsEspdma *s) { return s->m->irq; }

int sunchips_espdma_run(SunchipsEspdma *s, const SunchipsEspdmaHost *h, int clocks) {
    Vsun3x_espdma *m = s->m;
    int moved = 0, idle = 0;
    for (int c = 0; c < clocks; c++) {
        m->esp_int = s->esp_int;
        m->eval();
        int to_mem = m->esp_dack_rw;
        m->esp_ok = h->esp_ready(h->user, to_mem) ? 1 : 0;
        m->eval();
        int dack = m->esp_dack;
        if (dack) {
            if (to_mem) m->esp_rdata = h->esp_take(h->user);
            else h->esp_give(h->user, (uint8_t)m->esp_wdata);
            moved++;
        }
        int req = m->m_req;
        if (req) {
            uint32_t dva = m->m_addr;
            int n = m->m_n;
            uint8_t buf[4] = {0, 0, 0, 0};
            int off = dva & 3, rc;
            if (m->m_we) {
                for (int i = 0; i < n; i++) buf[i] = (uint8_t)(m->m_wdata >> (8 * (3 - (off + i))));
                rc = h->dvma_write(h->user, dva, buf, n);
            } else {
                rc = h->dvma_read(h->user, dva, buf, n);
                uint32_t w = 0;
                for (int i = 0; i < n; i++) w |= (uint32_t)buf[i] << (8 * (3 - (off + i)));
                m->m_rdata = w;
            }
            m->m_ack = rc == 0; m->m_err = rc != 0;
        }
        m->eval();
        m->clk = 0; m->eval();
        m->clk = 1; m->eval();
        quiet(m);
        m->eval();
        /* nothing asked and nothing on its way out: stop early */
        if (!dack && !req && !m->m_req) {
            if (++idle >= 4) break;
        } else idle = 0;
    }
    return moved;
}
