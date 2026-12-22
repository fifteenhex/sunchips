/*
 * test_bwtwo.c - smoke test of the frame buffer in libsunchips.a: that a
 * call reaches the model the way sunchips_bwtwo.h says, that the
 * geometry the shim assumes is the model's, and one whole frame drawn
 * from host VRAM. Prints the cost per pixel clock.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_bwtwo.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int fails;
#define CK(w, c) do { if (c) printf("  ok   %s\n", w); else { printf("  FAIL %s\n", w); fails++; } } while (0)

static uint32_t vram[1 << 16];

int main(void) {
    SunchipsBwtwo *b = sunchips_bwtwo_new(0);
    uint32_t v = 0, word = 0;
    int w = sunchips_bwtwo_width(b), h = sunchips_bwtwo_height(b);

    CK("P4 register", sunchips_bwtwo_read(b, 0x300000, 4, &v, &word) == SUNCHIPS_BWTWO_REG &&
       (v & 0xffffff00) == 0x01ffff00);
    CK("P4 ID byte", sunchips_bwtwo_read(b, 0x300000, 1, &v, &word) == 0 && v == 0x01);
    CK("video memory word index", sunchips_bwtwo_read(b, 0x400010, 4, &v, &word) == SUNCHIPS_BWTWO_VRAM && word == 4);
    CK("DAC space: nothing", sunchips_bwtwo_read(b, 0x200000, 4, &v, &word) == SUNCHIPS_BWTWO_MISS);
    CK("byte write to the control byte", sunchips_bwtwo_write(b, 0x300003, 1, 0x22, &word) == 0);
    CK("video and interrupt enable read back", sunchips_bwtwo_read(b, 0x300003, 1, &v, &word) == 0 && (v & 0x27) == 0x22);

    /* a diagonal on white */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (x == y) vram[(y * w + x) / 32] |= 0x80000000u >> (x % 32);
    uint8_t *out = calloc((size_t)w * h, 1);
    uint64_t fp = sunchips_bwtwo_frame_pixels(b);
    /* reset parks the beam at the start of the last line: one line to go */
    sunchips_bwtwo_pixels(b, fp / (uint64_t)(h + 37), vram, NULL);
    sunchips_bwtwo_pixels(b, fp, vram, out);
    int bad = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            bad += out[(size_t)y * w + x] != (x != y);
    CK("one frame drawn from host VRAM: a black diagonal on white", bad == 0);
    CK("vertical interrupt raised", sunchips_bwtwo_irq(b) == 1);

    /* the shim's frame length is the model's: count vsync rising edges */
    int edges = 0, last = sunchips_bwtwo_vsync(b);
    uint64_t first = 0, second = 0;
    for (uint64_t i = 0; i < 2 * fp + 10 && edges < 2; i++) {
        sunchips_bwtwo_pixels(b, 1, vram, NULL);
        int vs = sunchips_bwtwo_vsync(b);
        if (vs && !last) { if (edges == 0) first = i; else second = i; edges++; }
        last = vs;
    }
    CK("vsync period is frame_pixels()", edges == 2 && second - first == fp);

    uint64_t n = 2000000;
    clock_t t0 = clock();
    sunchips_bwtwo_pixels(b, n, vram, NULL);
    printf("  cost: %.0f ns per pixel clock\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n);
    sunchips_bwtwo_free(b);

    b = sunchips_bwtwo_new(1);
    CK("hi-res build: P4 ID 0x00", sunchips_bwtwo_read(b, 0x300000, 1, &v, &word) == 0 && v == 0x00);
    CK("hi-res build: 256 KiB of video memory", sunchips_bwtwo_read(b, 0x43fffc, 4, &v, &word) == 1 && word == 0xffff);
    sunchips_bwtwo_free(b);
    free(out);
    printf("test_bwtwo: %s\n", fails ? "FAILED" : "passed");
    return fails != 0;
}
