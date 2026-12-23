/*
 * sunchips_sun3x.h - the Sun-3/80 address decode and system registers
 * (rtl/sun3x_decode, rtl/sun3x_sysregs), verilated, as a C object an
 * emulator can drive: the enable, bus error, diagnostic, memory error and
 * interrupt registers, the floppy control/vector and printer latches, the
 * clock interrupt and the interrupt priority and acknowledge logic.
 *
 * ACCESSES BY PHYSICAL ADDRESS. read() and write() take a physical
 * address, a size of 1, 2 or 4 and the 68030 function code. The decode
 * says which device answers and how wide its port is; for a register in
 * this object the shim splits the access into port cycles exactly as a
 * 68030's dynamic bus sizing would (an 8-bit port sees one byte per
 * cycle on D31..24, at successive addresses), and returns
 *   SUNCHIPS_SUN3X_OK     done here (*val set for a read)
 *   SUNCHIPS_SUN3X_OTHER  another device answers: decode() says which,
 *                         and the host handles it
 *   SUNCHIPS_SUN3X_BERR   nothing answers: the bus error register has
 *                         been loaded with TIMEOUT (0x20); the host
 *                         raises a bus error
 * decode() alone is cheap enough to use for the whole map.
 *
 * TIME IS THE HOST'S. sunchips_sun3x_clock() is one period of the clock
 * interrupt source (the 3/80's 100 Hz timer: the library is built with
 * TIMER_DIV = 1). Registers settle within the call that writes them.
 *
 * INTERRUPTS. A host sets each device's request level with set_irq() and
 * reads the priority level the CPU sees with ipl(). iack() answers an
 * interrupt acknowledge at a level: AUTOVECTOR, VECTOR (*vector is the
 * floppy vector register), SCC (the Z8530 supplies the vector) or
 * NONE (nothing requesting at level 6: a spurious interrupt).
 *
 * PARITY. The memory is the host's; it reports a parity error found on a
 * read with parity(), and the return value says whether that CPU cycle
 * ends in a bus error. par_check()/par_test() say what the guest has
 * asked of the memory controller (check reads; store inverted parity).
 *
 * COST, measured with test_sun3x on this VM (CPU time, -O2, at a load
 * of about 48 on 12 cores, so an upper figure; two runs): 136-171 ns per
 * byte register read, 19-21 ns per decode, 86-95 ns per clock interrupt
 * period (100 a second: nothing).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SUNCHIPS_SUN3X_H
#define SUNCHIPS_SUN3X_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SunchipsSun3x SunchipsSun3x;

/* devices, as rtl/sun3x_decode/sun3x_decode_pkg.sv numbers them */
enum {
    SUNCHIPS_DEV_NONE = 0, SUNCHIPS_DEV_RAM, SUNCHIPS_DEV_P4, SUNCHIPS_DEV_IOMMU,
    SUNCHIPS_DEV_ENA, SUNCHIPS_DEV_BER, SUNCHIPS_DEV_DIAG, SUNCHIPS_DEV_MECTL,
    SUNCHIPS_DEV_MEADDR, SUNCHIPS_DEV_INTREG, SUNCHIPS_DEV_ZS_KBD, SUNCHIPS_DEV_ZS_TTY,
    SUNCHIPS_DEV_PROM, SUNCHIPS_DEV_NVRAM, SUNCHIPS_DEV_LE, SUNCHIPS_DEV_ESP,
    SUNCHIPS_DEV_ESPDMA, SUNCHIPS_DEV_FDC, SUNCHIPS_DEV_FCR, SUNCHIPS_DEV_FVR,
    SUNCHIPS_DEV_LPT, SUNCHIPS_DEV_LPTREG,
};

enum { SUNCHIPS_SUN3X_OK = 0, SUNCHIPS_SUN3X_OTHER = 1, SUNCHIPS_SUN3X_BERR = 2 };

/* interrupt sources for set_irq() */
enum {
    SUNCHIPS_IRQ_LPT = 0,   /* level 1 */
    SUNCHIPS_IRQ_ESP,       /* level 2 */
    SUNCHIPS_IRQ_LE,        /* level 3 */
    SUNCHIPS_IRQ_P4,        /* level 4 */
    SUNCHIPS_IRQ_SCC,       /* level 6 */
    SUNCHIPS_IRQ_FDC,       /* level 6 */
};

/* level 6 is the FVR's vector while the floppy asks; the SCCs autovector */
enum { SUNCHIPS_IACK_NONE = 0, SUNCHIPS_IACK_AUTOVECTOR, SUNCHIPS_IACK_VECTOR };

SunchipsSun3x *sunchips_sun3x_new(void);
void sunchips_sun3x_free(SunchipsSun3x *s);
void sunchips_sun3x_reset(SunchipsSun3x *s);    /* power-on reset */

/* the decode: device, and port width in bytes (1, 2, 4) */
int sunchips_sun3x_decode(SunchipsSun3x *s, uint32_t addr, int fc, int *port_bytes);

int sunchips_sun3x_read(SunchipsSun3x *s, uint32_t addr, int size, int fc, uint32_t *val);
int sunchips_sun3x_write(SunchipsSun3x *s, uint32_t addr, int size, int fc, uint32_t val);

/* load the bus error register with a cause the host detected */
void sunchips_sun3x_buserr(SunchipsSun3x *s, uint8_t cause);

void sunchips_sun3x_clock(SunchipsSun3x *s);    /* one clock interrupt period */
void sunchips_sun3x_set_irq(SunchipsSun3x *s, int src, int level);
int sunchips_sun3x_ipl(SunchipsSun3x *s);
int sunchips_sun3x_iack(SunchipsSun3x *s, int level, uint8_t *vector);

/* returns 1 when that cycle is a CPU bus error */
int sunchips_sun3x_parity(SunchipsSun3x *s, unsigned lanes, uint32_t addr, int dvma);
int sunchips_sun3x_par_check(SunchipsSun3x *s);
int sunchips_sun3x_par_test(SunchipsSun3x *s);

uint16_t sunchips_sun3x_enable(SunchipsSun3x *s);   /* the enable register */
int sunchips_sun3x_boot(SunchipsSun3x *s);          /* 1 = boot state */
uint8_t sunchips_sun3x_leds(SunchipsSun3x *s);      /* 0 = lit */
uint8_t sunchips_sun3x_fcr(SunchipsSun3x *s);
uint8_t sunchips_sun3x_lpt(SunchipsSun3x *s);

#ifdef __cplusplus
}
#endif
#endif
