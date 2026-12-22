/*
 * sunchips_bwtwo.h - Sun's P4 monochrome frame buffer (rtl/bwtwo),
 * verilated, as a C object an emulator can drive.
 *
 * THE CARD sits in P4 device space (physical 0x50000000 on a 3/80);
 * offsets here are within that 16 MB space. read()/write() return
 *   SUNCHIPS_BWTWO_REG   the P4 register answered (*val for a read)
 *   SUNCHIPS_BWTWO_VRAM  video memory: *word is the word index in the
 *                        host's VRAM (128 KiB, or 256 KiB hi-res,
 *                        repeating through 0x400000-0x5fffff); the host
 *                        does the access itself
 *   SUNCHIPS_BWTWO_MISS  nothing on the card: the P4 master times out
 * The P4 register is a 32-bit port; size 1, 2 or 4 bytes, big-endian.
 *
 * VIDEO MEMORY IS THE HOST'S, as 32-bit words in host order, word 0 the
 * top left, bit 31 the leftmost pixel, 1 = black.
 *
 * TIME IS THE HOST'S: pixels() advances n pixel clocks, fetching display
 * words from the host's array as the card's shifter needs them, and, if
 * `out` is not NULL, stores each visible pixel's luminance (1 = lit,
 * i.e. white and video enabled) at out[y * width + x]. The vertical
 * interrupt (P4.INT_, level 4 on a 3/80) is irq(). frame_pixels() is one
 * whole frame including blanking: 1504 x 937 for 1152x900 (62 kHz,
 * 66 Hz at the card's 92.94 MHz); the hi-res build uses the same porch
 * widths around 1600x1280, which is unverified.
 *
 * COST, measured with test_bwtwo on this VM (CPU time, -O2, at a load
 * of about 48 on 12 cores, so an upper figure; two runs): 94-102 ns per
 * pixel clock. A frame is 1504 x 937 = 1.41 million of them, 133 ms of
 * host time at 94 ns against the 15 ms a frame lasts at 66 Hz: nine
 * cores to run the card in real time. A host draws from VRAM itself and runs the card only to
 * time the vertical interrupt and VTRACE, or in bursts.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SUNCHIPS_BWTWO_H
#define SUNCHIPS_BWTWO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SunchipsBwtwo SunchipsBwtwo;

enum { SUNCHIPS_BWTWO_REG = 0, SUNCHIPS_BWTWO_VRAM = 1, SUNCHIPS_BWTWO_MISS = 2 };

SunchipsBwtwo *sunchips_bwtwo_new(int hires);   /* 0: 1152x900, 1: 1600x1280 */
void sunchips_bwtwo_free(SunchipsBwtwo *b);
void sunchips_bwtwo_reset(SunchipsBwtwo *b);

int sunchips_bwtwo_width(const SunchipsBwtwo *b);
int sunchips_bwtwo_height(const SunchipsBwtwo *b);
uint64_t sunchips_bwtwo_frame_pixels(const SunchipsBwtwo *b);

int sunchips_bwtwo_read(SunchipsBwtwo *b, uint32_t off, int size, uint32_t *val, uint32_t *word);
int sunchips_bwtwo_write(SunchipsBwtwo *b, uint32_t off, int size, uint32_t val, uint32_t *word);

void sunchips_bwtwo_pixels(SunchipsBwtwo *b, uint64_t n, const uint32_t *vram, uint8_t *out);
int sunchips_bwtwo_irq(SunchipsBwtwo *b);
int sunchips_bwtwo_vsync(SunchipsBwtwo *b);

#ifdef __cplusplus
}
#endif
#endif
