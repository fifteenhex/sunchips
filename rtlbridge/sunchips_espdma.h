/*
 * sunchips_espdma.h - the Sun-3/80 ESP DMA engine (rtl/sun3x_espdma, Sun's
 * rev 0 "DMA" gate array at 0x66001000), verilated, as a C object an
 * emulator can drive.
 *
 * THE REGISTERS are four longwords at 0x66001000 (CSR, ADDR, BCNT, TEST;
 * NetBSD sun3/dev/dmareg.h), a 32-bit port. read and write take a byte
 * offset into the 16-byte block and a size of 1, 2 or 4 bytes,
 * big-endian, as the 68030 puts them on a 32-bit port.
 *
 * THE ENGINE moves bytes between the ESP (the host's 53C90 model: its
 * DREQ and one byte per DACK) and DVMA space (the host's I/O mapper and
 * memory) when the guest has set EN_DMA. The host calls
 * sunchips_espdma_run() with its callbacks whenever the ESP may want
 * data; the model packs bytes into longwords and puts out 1 to 4 bytes of
 * one longword per DVMA access, as doc/espdma.md describes.
 *
 * THE ESP'S RESET pin is CSR bit 7 (sunchips_espdma_esp_reset()), and the
 * ESP's interrupt goes through the engine: give the ESP's INT/ to
 * set_esp_int(); sunchips_espdma_irq() is the request the board puts on
 * level 2 (INT_EN and either the ESP's interrupt or a DVMA error).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SUNCHIPS_ESPDMA_H
#define SUNCHIPS_ESPDMA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SunchipsEspdma SunchipsEspdma;

typedef struct {
    /* the ESP's DREQ for a direction: to_memory 1 = SCSI to memory */
    int (*esp_ready)(void *user, int to_memory);
    /* one DACK cycle: take a byte from the ESP, or give it one */
    uint8_t (*esp_take)(void *user);
    void (*esp_give)(void *user, uint8_t b);
    /* DVMA: n (1..4) bytes at a 24-bit DVMA address, inside one longword;
     * 0 = done, -1 = the cycle failed (an invalid mapping, a bus error) */
    int (*dvma_read)(void *user, uint32_t dva, uint8_t *buf, int n);
    int (*dvma_write)(void *user, uint32_t dva, const uint8_t *buf, int n);
    void *user;
} SunchipsEspdmaHost;

SunchipsEspdma *sunchips_espdma_new(void);
void sunchips_espdma_free(SunchipsEspdma *m);
void sunchips_espdma_reset(SunchipsEspdma *m);

uint32_t sunchips_espdma_read(SunchipsEspdma *m, uint32_t offset, int size);
void sunchips_espdma_write(SunchipsEspdma *m, uint32_t offset, uint32_t val, int size);

void sunchips_espdma_set_esp_int(SunchipsEspdma *m, int level);
int sunchips_espdma_esp_reset(const SunchipsEspdma *m);
int sunchips_espdma_irq(const SunchipsEspdma *m);

/* clock the engine at most `clocks` model clocks, or until it has
 * nothing to do (the ESP not asking, nothing to write out); returns the
 * bytes it moved between the ESP and DVMA space */
int sunchips_espdma_run(SunchipsEspdma *m, const SunchipsEspdmaHost *h, int clocks);

#ifdef __cplusplus
}
#endif
#endif
