/*
 * test_sun3x.c - smoke test of the decode and system registers in
 * libsunchips.a: that a call reaches the model the way sunchips_sun3x.h
 * says, including the 68030 bus sizing. Prints the cost per call.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sunchips_sun3x.h"
#include <stdio.h>
#include <time.h>

static int fails;
#define CK(w, c) do { if (c) printf("  ok   %s\n", w); else { printf("  FAIL %s\n", w); fails++; } } while (0)

int main(void) {
    SunchipsSun3x *s = sunchips_sun3x_new();
    uint32_t v = 0;
    uint8_t vec = 0;
    int port = 0;

    CK("boot state after reset", sunchips_sun3x_boot(s) == 1);
    CK("decode: the reset vector fetch goes to the PROM",
       sunchips_sun3x_decode(s, 0, 6, &port) == SUNCHIPS_DEV_PROM);
    CK("write the enable register (word)", sunchips_sun3x_write(s, 0x61000000, 2, 5, 0x8000) == SUNCHIPS_SUN3X_OK);
    CK("boot state left", sunchips_sun3x_boot(s) == 0 && sunchips_sun3x_enable(s) == 0x8000);
    CK("decode: FC 6 at 0 is RAM now", sunchips_sun3x_decode(s, 0, 6, &port) == SUNCHIPS_DEV_RAM && port == 4);
    CK("decode: the keyboard SCC is an 8-bit port",
       sunchips_sun3x_decode(s, 0x62000004, 5, &port) == SUNCHIPS_DEV_ZS_KBD && port == 1);
    CK("another device's address is OTHER", sunchips_sun3x_read(s, 0x62000004, 1, 5, &v) == SUNCHIPS_SUN3X_OTHER);

    /* the PROM's long access to the 8-bit memory error control register */
    sunchips_sun3x_write(s, 0x61001000, 4, 5, 0x00000070);
    CK("a long write to an 8-bit port: the last byte (0x70) stays",
       sunchips_sun3x_read(s, 0x61001000, 1, 5, &v) == 0 && v == 0x70);
    sunchips_sun3x_read(s, 0x61001000, 4, 5, &v);
    CK("a long read: four byte cycles, so the low byte is the register", (v & 0xff) == 0x70 && v == 0x70707070);
    CK("par_check and par_test reach the host", sunchips_sun3x_par_check(s) && sunchips_sun3x_par_test(s));
    CK("a CPU parity error is a bus error", sunchips_sun3x_parity(s, 0x8, 0x2000, 0) == 1);
    sunchips_sun3x_read(s, 0x61000400, 1, 5, &v);
    CK("bus error register 0x80", v == 0x80);
    sunchips_sun3x_read(s, 0x61001004, 4, 5, &v);
    CK("memory error address", v == 0x2000);
    sunchips_sun3x_write(s, 0x61001004, 4, 5, 0);
    sunchips_sun3x_write(s, 0x61001000, 1, 5, 0);

    CK("nothing at 0x61000c00: BERR", sunchips_sun3x_read(s, 0x61000c00, 1, 5, &v) == SUNCHIPS_SUN3X_BERR);
    sunchips_sun3x_read(s, 0x61000400, 1, 5, &v);
    CK("bus error register TIMEOUT", v == 0x20);

    sunchips_sun3x_write(s, 0x61001400, 1, 5, 0x21);
    sunchips_sun3x_clock(s);
    CK("the clock interrupt at level 5", sunchips_sun3x_ipl(s) == 5);
    CK("level 5 autovectors", sunchips_sun3x_iack(s, 5, &vec) == SUNCHIPS_IACK_AUTOVECTOR);
    sunchips_sun3x_write(s, 0x61001400, 1, 5, 0x01);
    sunchips_sun3x_write(s, 0x61001400, 1, 5, 0x21);
    CK("acknowledged by pulsing bit 5", sunchips_sun3x_ipl(s) == 0);
    sunchips_sun3x_write(s, 0x6e000800, 1, 5, 0x40);
    sunchips_sun3x_set_irq(s, SUNCHIPS_IRQ_FDC, 1);
    CK("the floppy at level 6", sunchips_sun3x_ipl(s) == 6);
    CK("vectored by the FVR", sunchips_sun3x_iack(s, 6, &vec) == SUNCHIPS_IACK_VECTOR && vec == 0x40);
    sunchips_sun3x_set_irq(s, SUNCHIPS_IRQ_FDC, 0);
    sunchips_sun3x_set_irq(s, SUNCHIPS_IRQ_SCC, 1);
    CK("the SCC autovectors", sunchips_sun3x_iack(s, 6, &vec) == SUNCHIPS_IACK_AUTOVECTOR);
    sunchips_sun3x_set_irq(s, SUNCHIPS_IRQ_SCC, 0);
    sunchips_sun3x_write(s, 0x61000800, 1, 5, 0xfd);
    CK("LEDs", sunchips_sun3x_leds(s) == 0xfd);
    sunchips_sun3x_write(s, 0x6f00003c, 1, 5, 0xa5);
    CK("printer latch", sunchips_sun3x_lpt(s) == 0xa5);

    int n = 200000;
    clock_t t0 = clock();
    for (int i = 0; i < n; i++) sunchips_sun3x_read(s, 0x61001400, 1, 5, &v);
    printf("  cost: %.0f ns per byte register read\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n);
    t0 = clock();
    for (int i = 0; i < n; i++) sunchips_sun3x_decode(s, 0x62000000 + (i & 0xff), 5, &port);
    printf("  cost: %.0f ns per decode\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n);
    t0 = clock();
    for (int i = 0; i < n; i++) sunchips_sun3x_clock(s);
    printf("  cost: %.0f ns per clock interrupt period\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / n);

    sunchips_sun3x_free(s);
    printf("test_sun3x: %s\n", fails ? "FAILED" : "passed");
    return fails != 0;
}
