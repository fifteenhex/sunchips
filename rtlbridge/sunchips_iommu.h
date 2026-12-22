/*
 * sunchips_iommu.h - the Sun-3/80 DVMA I/O mapper (rtl/sun3x_iommu),
 * verilated, as a C object an emulator can drive.
 *
 * THE TABLE is 2048 page descriptors at physical 0x60000000 (8 KiB, a
 * 32-bit port; the decode mirrors it through 0x60xxxxxx). read and write
 * take a byte offset into it and a size of 1, 2 or 4 bytes, big-endian,
 * as the 68030 would put them on a 32-bit port. Only the bits the 3/80
 * PROM keeps (0x01ffe007: page address 24..13, WP, DT) are stored; the
 * rest read 0. reset() leaves the table alone: it is memory.
 *
 * TRANSLATE takes a 24-bit DVMA address (a device with fewer address
 * bits is wired to the top of DVMA space: OR in the missing ones) and
 * whether the device writes, and returns the cause:
 *   0 ok (*pa set), 1 invalid descriptor, 2 invalid descriptor code,
 *   3 write to a write-protected page.
 * A host translates once per page and caches the result until the guest
 * writes that descriptor; sunchips_iommu_generation() counts table
 * writes so a cache can tell.
 *
 * TIME. Nothing here depends on time: an access and a translation each
 * cost the model one or two of its clocks, which this object spends on
 * its own.
 *
 * COST, measured with test_iommu on this VM (CPU time, -O2, at a load
 * of about 48 on 12 cores, so an upper figure): 76-121 ns per
 * translation, 89-95 ns per table read, over two runs. A DVMA burst translated byte by byte would be
 * expensive; translate once per 8 KiB page and cache.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SUNCHIPS_IOMMU_H
#define SUNCHIPS_IOMMU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SunchipsIommu SunchipsIommu;

enum {
    SUNCHIPS_IOMMU_OK = 0,
    SUNCHIPS_IOMMU_INVALID = 1,
    SUNCHIPS_IOMMU_BADCODE = 2,
    SUNCHIPS_IOMMU_WPROT = 3,
};

SunchipsIommu *sunchips_iommu_new(void);
void sunchips_iommu_free(SunchipsIommu *m);
void sunchips_iommu_reset(SunchipsIommu *m);

uint32_t sunchips_iommu_read(SunchipsIommu *m, uint32_t offset, int size);
void sunchips_iommu_write(SunchipsIommu *m, uint32_t offset, uint32_t val, int size);
uint64_t sunchips_iommu_generation(const SunchipsIommu *m);

int sunchips_iommu_translate(SunchipsIommu *m, uint32_t dva, int write, uint32_t *pa);

#ifdef __cplusplus
}
#endif
#endif
