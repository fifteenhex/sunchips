// tb_sun3x_decode.cpp - the Sun-3/80 address decode, against its sources.
//
//     make check-sun3x_decode
//
// Every physical address below is from the 3/80 boot PROM's own table of
// device addresses (PROM 0xfefe1500..0xfefe1730, which prints each device
// with its physical and virtual address) or NetBSD sun3x/obio.h and
// obmem.h; the port sizes and the slot boundaries are from doc/sun3x.md.
// None was obtained by running the core.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Vsun3x_decode.h"
#include "verilated.h"
#include <cstdint>
#include <cstdio>

enum { NONE, RAM, P4, IOMMU, ENA, BER, DIAG, MECTL, MEADDR, INTREG, ZS_KBD,
       ZS_TTY, PROM, NVRAM, LE, ESP, ESPDMA, FDC, FCR, FVR, LPT, LPTREG };
enum { P8, P16, P32 };

static Vsun3x_decode *top;
static int fails, checks;

static void dec(uint32_t a, int fc, int boot) {
    top->addr = a >> 2; top->fc = fc; top->boot = boot; top->eval();
}
static void ck(const char *w, uint32_t a, int dev, int port, int fc = 5, int boot = 0) {
    dec(a, fc, boot);
    checks++;
    int miss = dev == NONE && fc != 7;
    if (top->dev == dev && (dev == NONE || top->port == port) && top->miss == miss &&
        top->cpusp == (fc == 7))
        printf("  ok   %-44s %08x\n", w, a);
    else {
        printf("  FAIL %-44s %08x: dev %d port %d miss %d cpusp %d, want dev %d port %d miss %d\n",
               w, a, top->dev, top->port, top->miss, top->cpusp, dev, port, miss);
        fails++;
    }
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    top = new Vsun3x_decode;

    printf("the PROM's device table (3/80 list)\n");
    ck("Keybrd Mouse", 0x62000000, ZS_KBD, P8);
    ck("Serial Port", 0x62002000, ZS_TTY, P8);
    ck("EEPROM", 0x64000000, NVRAM, P8);
    ck("TOD", 0x640007f8, NVRAM, P8);
    ck("IDPROM (3/80)", 0x640007d8, NVRAM, P8);
    ck("Mem Err Reg", 0x61001000, MECTL, P8);
    ck("Int Reg", 0x61001400, INTREG, P8);
    ck("le Ethernet", 0x65002000, LE, P16);
    ck("Sys ENA Reg", 0x61000000, ENA, P16);
    ck("Bus ERR Reg", 0x61000400, BER, P8);
    ck("VIDEOMEM_BASE (P4 space)", 0x50400000, P4, P32);
    ck("P4 Video Reg", 0x50300000, P4, P32);
    ck("P4 DAC (P4 space)", 0x50200000, P4, P32);
    ck("P4 ENA Plane (P4 space)", 0x50600000, P4, P32);
    ck("IOMAPPER", 0x60000000, IOMMU, P32);
    ck("FDC", 0x6e000000, FDC, P8);
    ck("FDC_CNTRL_REG", 0x6e000400, FCR, P8);
    ck("FDC_VEC_REG", 0x6e000800, FVR, P8);
    ck("PRINTER_PORT", 0x6f00003c, LPT, P8);

    printf("NetBSD obio.h / obmem.h\n");
    ck("OBIO_DIAGREG", 0x61000800, DIAG, P8);
    ck("memory error address register", 0x61001004, MEADDR, P32);
    ck("OBIO_EMULEX_SCSI", 0x66000000, ESP, P8);
    ck("OBIO_EMULEX_DMA", 0x66001000, ESPDMA, P32);
    ck("ESP register 15 (4-byte stride)", 0x6600003c, ESP, P8);
    ck("DMA test register", 0x6600100c, ESPDMA, P32);
    ck("RAM at 0", 0x00000000, RAM, P32);
    ck("RAM, last byte below OBMEM_RAM_END", 0x3fffffff, RAM, P32);
    ck("the last I/O mapper descriptor", 0x60001ffc, IOMMU, P32);
    ck("PROM physical (0x63007860: the PROM reads its TC there)", 0x63007860, PROM, P8);
    ck("ZS kbd channel A data", 0x62000006, ZS_KBD, P8);
    ck("ZS tty channel A data", 0x62002006, ZS_TTY, P8);

    printf("what a 3/80 does not have: a timeout\n");
    ck("OBMEM_RAM_END (0x40000000)", 0x40000000, NONE, 0);
    ck("OBIO_FPA_ADDR (3/470 only)", 0x5c000000, NONE, 0);
    ck("OBIO_IDPROM1 (3/470 only)", 0x61000c00, NONE, 0);
    ck("0x61001800 (Linux SUN3X_DIAGREG; the PROM never uses it)", 0x61001800, NONE, 0);
    ck("0x61001c00", 0x61001c00, NONE, 0);
    ck("OBIO_INTEL_ETHER (3/470 only)", 0x65000000, NONE, 0);
    ck("OBIO_CLOCK1 0x64002000 is the MK48T02 mirror", 0x64002000, NVRAM, P8);
    ck("OBIO_PCACHE_TAGS (3/470 only)", 0x68000000, NONE, 0);
    ck("OBIO_ECCPARREG (3/470 only)", 0x6a1e0000, NONE, 0);
    ck("OBIO_IOC_TAGS (3/470 only)", 0x6c000000, NONE, 0);
    ck("OBIO_IOC_FLUSH (3/470 only)", 0x6d000000, NONE, 0);
    ck("0x67000000", 0x67000000, NONE, 0);
    ck("0x6e000c00", 0x6e000c00, NONE, 0);
    // the PROM writes 0x6f000030 at reset (0xfefe7248) and in its level 1
    // test (0xfefe85d4) with only the PROM's own vectors installed, and its
    // monitor writes 0x6f000000 (0xfefe0c18): the page answers
    ck("printer port register 0x6f000030 (PROM 0xfefe7248)", 0x6f000030, LPTREG, P8);
    ck("printer port page 0x6f000000 (PROM 0xfefe0c18)", 0x6f000000, LPTREG, P8);
    ck("the data latch ignores A1..A0: 0x6f00003e", 0x6f00003e, LPT, P8);
    ck("past the printer page: 0x6f000040", 0x6f000040, NONE, 0);
    ck("0x6f010030", 0x6f010030, NONE, 0);
    ck("0x51000000 (past P4 space)", 0x51000000, NONE, 0);
    ck("0x4fffffff", 0x4fffffff, NONE, 0);
    ck("0x5fffffff", 0x5fffffff, NONE, 0);
    ck("0x7c000000 (past OBIO_MAX_ADDRESS)", 0x7c000000, NONE, 0);
    ck("0xfefe0228 with boot state off", 0xfefe0228, NONE, 0, 6, 0);

    printf("slot boundaries in the 0x61 page (A12..A10)\n");
    ck("0x610003fc: still the enable slot", 0x610003fc, ENA, P16);
    ck("0x610007fc: still bus error", 0x610007fc, BER, P8);
    ck("0x61000bfc: still diagnostic", 0x61000bfc, DIAG, P8);
    ck("0x61001008: control again (A2 = 0)", 0x61001008, MECTL, P8);
    ck("0x6100100c: address again (A2 = 1)", 0x6100100c, MEADDR, P32);
    ck("0x610017fc: still interrupt", 0x610017fc, INTREG, P8);
    ck("0x61002000: slot 0 again", 0x61002000, ENA, P16);
    ck("0x62001ffc: still kbd (A13 = 0)", 0x62001ffc, ZS_KBD, P8);
    ck("0x66000ffc: still ESP (A12 = 0)", 0x66000ffc, ESP, P8);
    ck("0x6e0007fc: still FDC control", 0x6e0007fc, FCR, P8);
    ck("0x6e000bfc: still FDC vector", 0x6e000bfc, FVR, P8);
    ck("0x50ffffff: last byte of P4 space", 0x50fffffc, P4, P32);

    printf("boot state and function codes\n");
    ck("reset vector fetch at 0 in boot state (FC 6)", 0x00000000, PROM, P8, 6, 1);
    ck("PROM entry 0xfefe0228 in boot state (FC 6)", 0xfefe0228, PROM, P8, 6, 1);
    ck("boot state, supervisor data (FC 5) to RAM", 0x00000000, RAM, P32, 5, 1);
    ck("boot state, supervisor data (FC 5) to the enable reg", 0x61000000, ENA, P16, 5, 1);
    ck("boot state, user program (FC 2) is not redirected", 0x00001000, RAM, P32, 2, 1);
    ck("normal state, FC 6 at 0 is RAM", 0x00000000, RAM, P32, 6, 0);
    ck("CPU space (FC 7) is not a miss", 0xfffffff0, NONE, 0, 7, 0);
    ck("CPU space (FC 7) in boot state", 0x00000000, NONE, 0, 7, 1);

    printf("tb_sun3x_decode: %d checks, %d failed\n", checks, fails);
    delete top;
    return fails ? 1 : 0;
}
