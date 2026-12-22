/*
 * test_iommu.c - smoke test of the I/O mapper in libsunchips.a: that a
 * call reaches the model the way sunchips_iommu.h says. The chip is
 * tb/'s business. Prints the cost per call.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_iommu.h"
#include <stdio.h>
#include <time.h>

static int fails;
#define CK(w, c) do { if (c) printf("  ok   %s\n", w); else { printf("  FAIL %s\n", w); fails++; } } while (0)

int main(void) {
    SunchipsIommu *m = sunchips_iommu_new();
    uint32_t pa = 0;

    sunchips_iommu_write(m, 5 * 4, 0x00a4c001, 4);
    CK("long write, long read", sunchips_iommu_read(m, 5 * 4, 4) == 0x00a4c001);
    CK("word read of the high half", sunchips_iommu_read(m, 5 * 4, 2) == 0x00a4);
    CK("word read of the low half", sunchips_iommu_read(m, 5 * 4 + 2, 2) == 0xc001);
    CK("byte read at offset 1", sunchips_iommu_read(m, 5 * 4 + 1, 1) == 0xa4);
    sunchips_iommu_write(m, 5 * 4 + 3, 0x00, 1);
    CK("byte write at offset 3 clears DT", sunchips_iommu_read(m, 5 * 4, 4) == 0x00a4c000);
    CK("the generation counts writes", sunchips_iommu_generation(m) == 2);
    CK("invalid page", sunchips_iommu_translate(m, 0x00a123, 0, &pa) == SUNCHIPS_IOMMU_INVALID);
    sunchips_iommu_write(m, 5 * 4 + 2, 0xc005, 2);
    CK("write-protected page: write refused",
       sunchips_iommu_translate(m, 0x00a123, 1, &pa) == SUNCHIPS_IOMMU_WPROT);
    CK("write-protected page: read allowed", sunchips_iommu_translate(m, 0x00a123, 0, &pa) == 0);
    CK("pa", pa == 0x00a4c123);
    CK("DVMA bits above 23 ignored", sunchips_iommu_translate(m, 0xff00a123, 0, &pa) == 0 && pa == 0x00a4c123);
    sunchips_iommu_reset(m);
    CK("the table survives reset", sunchips_iommu_read(m, 5 * 4, 4) == 0x00a4c005);

    int n = 200000;
    clock_t t0 = clock();
    for (int i = 0; i < n; i++) sunchips_iommu_translate(m, 0x00a000 + (i & 0x1fff), 0, &pa);
    double ns = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n;
    printf("  cost: %.0f ns per translation\n", ns);
    t0 = clock();
    for (int i = 0; i < n; i++) sunchips_iommu_read(m, (i & 0x7ff) * 4, 4);
    ns = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n;
    printf("  cost: %.0f ns per table read\n", ns);

    sunchips_iommu_free(m);
    printf("test_iommu: %s\n", fails ? "FAILED" : "passed");
    return fails != 0;
}
