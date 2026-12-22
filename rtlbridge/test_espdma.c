/*
 * test_espdma.c - the ESP DMA engine through sunchips_espdma.h: a smoke
 * test of the library (register access, a transfer each way, the
 * interrupt), not of the chip (tb/tb_sun3x_espdma.cpp is that).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_espdma.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static int fails;
#define CK(what, cond) do { if (cond) printf("  ok   %s\n", what); \
    else { printf("  FAIL %s\n", what); fails++; } } while (0)

static uint8_t esp_q[64]; static int esp_n, esp_i;   /* bytes the ESP has */
static uint8_t got[64];   static int got_n, want_n;  /* bytes it takes */
static uint8_t mem[0x10000];

static int ready(void *u, int to_mem) { (void)u; return to_mem ? esp_i < esp_n : got_n < want_n; }
static uint8_t take(void *u) { (void)u; return esp_q[esp_i++]; }
static void give(void *u, uint8_t b) { (void)u; got[got_n++] = b; }
static int dr(void *u, uint32_t dva, uint8_t *buf, int n) { (void)u; memcpy(buf, &mem[dva & 0xffff], n); return 0; }
static int dw(void *u, uint32_t dva, const uint8_t *buf, int n) { (void)u; memcpy(&mem[dva & 0xffff], buf, n); return 0; }

int main(void) {
    SunchipsEspdma *e = sunchips_espdma_new();
    SunchipsEspdmaHost h = { ready, take, give, dr, dw, NULL };
    uint32_t v;
    CK("CSR after reset: rev 0, nothing", sunchips_espdma_read(e, 0, 4) == 0);
    sunchips_espdma_write(e, 4, 0x00001000, 4);
    CK("ADDR read back", sunchips_espdma_read(e, 4, 4) == 0x1000);
    CK("ADDR's low byte alone", sunchips_espdma_read(e, 7, 1) == 0x00);
    sunchips_espdma_write(e, 0, 0x80, 4);
    CK("CSR bit 7 is the ESP's reset", sunchips_espdma_esp_reset(e) == 1);
    sunchips_espdma_write(e, 0, 0x00, 4);

    /* SCSI to memory: ten bytes, two longwords and a drain */
    for (int i = 0; i < 10; i++) esp_q[i] = (uint8_t)(0x40 + i);
    esp_n = 10; esp_i = 0;
    sunchips_espdma_write(e, 0, 0x310, 4);        /* INT_EN | WRITE | EN_DMA */
    int n = sunchips_espdma_run(e, &h, 1000);
    CK("ten bytes taken from the ESP", n == 10 && esp_i == 10);
    CK("two packed", (sunchips_espdma_read(e, 0, 4) & 0xc) == 0x8);
    sunchips_espdma_write(e, 0, 0x350, 4);        /* DRAIN */
    sunchips_espdma_run(e, &h, 100);
    v = sunchips_espdma_read(e, 0, 4);
    CK("drained", (v & 0xc) == 0);
    CK("all ten in memory", mem[0x1000] == 0x40 && mem[0x1009] == 0x49 && mem[0x100a] == 0);

    /* memory to SCSI: six bytes from 0x1002 */
    sunchips_espdma_write(e, 0, 0x210, 4);        /* INT_EN | EN_DMA */
    sunchips_espdma_write(e, 4, 0x1002, 4);
    want_n = 6; got_n = 0;
    sunchips_espdma_run(e, &h, 1000);
    CK("six bytes to the ESP, from 0x1002", got_n == 6 && got[0] == 0x42 && got[5] == 0x47);

    /* the interrupt */
    CK("no interrupt", sunchips_espdma_irq(e) == 0);
    sunchips_espdma_set_esp_int(e, 1);
    CK("the ESP's interrupt with INT_EN: level 2", sunchips_espdma_irq(e) == 1);
    CK("...and INT_PEND", sunchips_espdma_read(e, 3, 1) & 1);

    clock_t t0 = clock();
    for (int i = 0; i < 100000; i++) sunchips_espdma_read(e, 0, 4);
    printf("  cost: %.0f ns per register read\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / 100000);
    sunchips_espdma_free(e);
    printf("test_espdma: %s\n", fails ? "FAILED" : "passed");
    return fails ? 1 : 0;
}
