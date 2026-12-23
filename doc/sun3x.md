# Sun-3/80 ("Hydra"): the Sun-specific logic

The Sun-3/80 is a 20 MHz MC68030 with its on-chip MMU and a 20 MHz
MC68882 (Hardware Configuration Guide p.16). Around the CPU it has a set
of catalogue parts and a set of things that are Sun's own. This document
is the memory map, every Sun-specific register, what software (the boot
PROM, SunOS 4.1.1, NetBSD/sun3x, Linux/sun3x) expects of each, and which
document settles each fact. It ends with what is modelled, the gaps, the
unverified facts, and what a machine model would need.

## What belongs here and what does not

| Part on the board                                                | Where it belongs          | Notes                                                                             |
| ---------------------------------------------------------------- | ------------------------- | --------------------------------------------------------------------------------- |
| Am7990 LANCE (Ethernet)                                          | retrochips                | DMA goes through the I/O mapper                                                   |
| NCR 53C90 ESP (SCSI)                                             | retrochips                | see "A correction to the brief" below                                             |
| Z8530 SCC x2                                                     | retrochips                | keyboard/mouse and ttya/ttyb                                                      |
| MK48T02 (NVRAM, IDPROM, clock)                                   | retrochips                | the 3/80 has no Intersil 7170 and no separate IDPROM                              |
| Intel 82072/82077 FDC                                            | retrochips                | NetBSD `fd.c` drives it as an 82072; MAME models an 82077                         |
| DVMA I/O mapper                                                  | **here**: `sun3x_iommu`   | 2048-entry page table at 0x60000000                                               |
| enable, bus error, diagnostic, memory error, interrupt registers | **here**: `sun3x_sysregs` | the 0x61000000 page                                                               |
| clock interrupt source and interrupt glue                        | **here**: `sun3x_sysregs` | 100 Hz timer, priority encoder, acknowledge                                       |
| floppy control/vector, printer data latch                        | **here**: `sun3x_sysregs` | the "auxiliary" latches                                                           |
| physical address decode                                          | **here**: `sun3x_decode`  | including boot state                                                              |
| bwtwo (P4 monochrome frame buffer)                               | **here**: `bwtwo`         | a P4 card (MG3/MG4, 501-1402), not on the CPU board                               |
| ESP DMA engine at 0x66001000                                     | **here**: `sun3x_espdma`  | Sun's "DMA" gate array, rev 0 (NetBSD `dma.c`); [espdma.md](espdma.md)            |
| parity generation/checking, DRAM control                         | the machine model         | the memory is the host's; `sun3x_sysregs` takes its error reports (smol68k sun3x) |

### A correction to the brief

The brief lists an **NCR 5380** among the 3/80's catalogue parts. The
3/80's SCSI controller is an **NCR 53C90-family ESP** with a Sun DMA
engine beside it: the PROM's self-test calls it "ESP SCSI Controller
Check" and prints its FIFO flags; NetBSD attaches `esp0 at obio0 addr
0x66000000` with `dma0 at obio0 addr 0x66001000` (`GENERIC3X`; `esp.c`:
"The 3/80 esp runs at 20 MHz"); Linux has `drivers/scsi/sun3x_esp.c`;
MAME instantiates an `NCR53C90`. The 5380 ("si") is the Sun-3/50's and
3/60's. The QEMU `sun3x` machine on branch `sun3` of
`/workspace/git/qemu.git` used a 5380 as a stand-in and its own notes
record that the PROM's ESP check fails because of it.

The brief also says no QEMU sun3x machine exists. One does, on that
branch (`hw/m68k/sun3x.c`), from an earlier session: it boots the
genuine 3.0.3 PROM and SunOS 4.1.1 with C models of everything here.
It is used below as a record of what software did when run, and is
cited as unverified wherever it is the only witness.

## Sources

| Short name | What                                                                                       | Where (`/workspace/files/`)                                            |
| ---------- | ------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------- |
| PROM       | Sun-3/80 boot PROM rev 3.0.3, disassembled with `m68k-linux-gnu-objdump`                   | `sunos-sun3x/sun3_80_v3.0.3.bin` (SHA-1 matches MAME's `sun3_80` set)  |
| ARCH       | Sun *Sun-3 Architecture* rev 2.0 prelim, May 1985                                          | `sunchips-refs/bitsavers/Sun-3_Architecture_Manual_Ver_2.0_May85.pdf`  |
| P4         | Sun *P4 Bus Specification* rev 1.0 and *P4 Video Architecture*, Jul 1987                   | `sunchips-refs/bitsavers/Sun_P4_Bus_Specification_1.0_prelim_*.pdf`    |
| FEH        | Sun *Field Engineer Handbook* vol. 1, 800-4006-04, Dec 1990                                | `sunchips-refs/bitsavers/800-4006-04_*.pdf`                            |
| HCG        | Sun *Sun-3 Hardware Configuration Guide*, Nov 1989                                         | `sunchips-refs/bitsavers/Sun-3_Hardware_Configuration_Guide_Nov89.pdf` |
| NetBSD     | NetBSD trunk `sys/arch/sun3/{sun3x,sun3,dev,include,conf}` (BSD; read, not copied)         | `sunchips-refs/netbsd/`                                                |
| Linux      | `arch/m68k/sun3x/`, `arch/m68k/include/asm/sun3x*.h`, `dvma.h` (GPL-2.0; read, not copied) | `/workspace/src/linux`                                                 |
| MAME       | `src/mame/sun/sun3x.cpp` (BSD-3-Clause; read, not copied)                                  | `sunchips-refs/mame/sun3x.cpp`                                         |
| QEMU       | the `sun3x` machine and its notes, branch `sun3` (an empirical record, not a document)     | `/workspace/git/qemu.git`, `hw/m68k/sun3x-NOTES.md`                    |
| SunOS      | SunOS 4.1.1's own autoconfiguration lines, captured under QEMU                             | `sun3-logs/sunos-4.1.1-installed-multiuser-sun3x.log`                  |

ARCH describes the Sun-3 (68020 and Sun's own MMU). The 3/80 keeps the
Sun-3's device registers in a new place and changes some of them; where
ARCH is used for the 3/80, NetBSD's sun3x code or the PROM confirms that
the register is the same one. There is **no Sun-3/80 hardware manual,
schematic or "Sun-3x architecture" document on bitsavers**, so the PROM
is the main witness of the 3/80's own behaviour.

## Memory map

Physical addresses. The PROM keeps a table of the devices it maps, with
physical and virtual address and a name, at PROM 0xfefe1500..0xfefe1730
(a `pea phys; pea virt; pea "name"; jsr printf` sequence per device);
its 3/80 list is the first column of evidence below. NetBSD
`sun3x/obio.h` and `obmem.h` agree with every entry.

| Physical              | Device                                 | Port | Source                                      |
| --------------------- | -------------------------------------- | ---- | ------------------------------------------- |
| 0x00000000-0x3fffffff | main memory (4-16 MB, up to 40 MB)     | 32   | NetBSD `OBMEM_RAM_END`; HCG; MAME notes     |
| 0x50000000-0x50ffffff | P4 device space (frame buffer card)    | 32   | PROM table (P4 DAC/Video Reg/VIDEOMEM); P4  |
| 0x5c000000            | FPA (3/470 only; nothing on a 3/80)    | -    | NetBSD `OBIO_FPA_ADDR`                      |
| 0x60000000            | I/O mapper table, 2048 x 32 bits       | 32   | PROM "IOMAPPER"; NetBSD `iommu.h`           |
| 0x61000000            | enable register (16 bits)              | 16   | PROM "Sys ENA Reg" (`movew`); NetBSD        |
| 0x61000400            | bus error register                     | 8    | PROM "Bus ERR Reg" (`moveb`); NetBSD        |
| 0x61000800            | diagnostic register (LEDs)             | 8    | PROM (45 references); NetBSD `OBIO_DIAGREG` |
| 0x61000c00            | IDPROM (3/470 only; nothing on a 3/80) | -    | NetBSD `OBIO_IDPROM1`; PROM's 3/470 list    |
| 0x61001000            | memory error control/status            | 8    | PROM "Mem Err Reg"; NetBSD `memerr.h`       |
| 0x61001004            | memory error address                   | 32   | PROM (`movel`); NetBSD `memerr.h`           |
| 0x61001400            | interrupt register                     | 8    | PROM "Int Reg"; NetBSD `interreg.h`         |
| 0x62000000            | Z8530: keyboard, mouse                 | 8    | PROM "Keybrd Mouse"                         |
| 0x62002000            | Z8530: ttya, ttyb                      | 8    | PROM "Serial Port"                          |
| 0x63000000            | boot PROM, 128 KiB                     | (8)  | PROM 0xfefe717e (see Boot)                  |
| 0x64000000            | MK48T02: NVRAM 0x000-0x7d7             | 8    | PROM "EEPROM"; NetBSD                       |
| 0x640007d8            | MK48T02: IDPROM (32 bytes)             | 8    | PROM "IDPROM"; NetBSD `OBIO_IDPROM2`        |
| 0x640007f8            | MK48T02: clock registers               | 8    | PROM "TOD"; NetBSD `OBIO_CLOCK2`            |
| 0x65000000            | Intel Ethernet (3/470 only)            | -    | NetBSD `OBIO_INTEL_ETHER`                   |
| 0x65002000            | LANCE (RDP, RAP)                       | 16   | PROM "le Ethernet"                          |
| 0x66000000            | ESP (registers at a 4-byte stride)     | 8    | NetBSD; MAME (`umask32(0xff000000)`)        |
| 0x66001000            | ESP DMA engine (CSR, ADDR, BCNT, TEST) | 32   | NetBSD `dmareg.h`; Linux `dvma.h`           |
| 0x68000000-0x6d000000 | caches and ECC (3/470 only)            | -    | NetBSD; PROM's 3/470 list                   |
| 0x6e000000            | FDC                                    | 8    | PROM "FDC"                                  |
| 0x6e000400            | FDC control register                   | 8    | PROM "FDC_CNTRL_REG"; Linux `sun3xflop.h`   |
| 0x6e000800            | FDC vector register                    | 8    | PROM "FDC_VEC_REG"; NetBSD `fd.c`           |
| 0x6f00003c            | printer port data (A1..A0 ignored)     | 8    | PROM "PRINTER_PORT"                         |
| 0x6f000000-0x6f00003b | printer port, its other registers      | 8    | PROM 0xfefe7248, 0xfefe85d4, 0xfefe0c18     |

Port widths: the registers the PROM touches only with `moveb` are
treated as 8-bit ports, the enable register (`movew`) as 16, the memory
error address (`movel`, masked with `andil`) as 32. One is settled by
the PROM's own long accesses: `movel #0,0x61001000` and
`movel 0x61001000,%d0; andil #0xf,%d0` (PROM 0xfefe7fd2..0xfefe7fe2) only
make sense if the 68030 splits the long into four byte cycles to an
8-bit port that ignores A1..A0, so that the low byte read is the
register. The width of the PROM's own port is not known (see
unverified facts).

Linux's `SUN3X_DIAGREG` is 0x61001800. The PROM never uses that address
and uses 0x61000800 45 times; NetBSD and MAME say 0x61000800. Linux's
header is wrong (it never uses the constant).

### Boot state and the PROM

After reset the enable register is 0 (NetBSD `enable.h`: "cleared when
the system is reset"), so `ENA_NOTBOOT` (bit 15) is 0: boot state. The
68030 takes its reset vector from address 0 and the PROM's vector says
SSP 0xfef60c00, PC 0xfefe0228; the PROM's first instructions run with
the MMU off at 0xfefe0228. The PROM is physically at **0x63000000**:
PROM 0xfefe717e..0xfefe71ae computes `0x63000000 + (0xfefe7860 &
0x1ffff)`, loads TC from there with `pmove`, and sets VBR to
0x63000000, both with the MMU off. Neither address 0 nor 0xfefe0228 is
that, so in boot state program fetches must reach the PROM whatever
their address. ARCH 4.8 gives exactly that rule for the Sun-3's
EN.BOOT ("forces all supervisor program fetches to the EPROM device
independent of the setting of the memory management"); `sun3x_decode`
applies it to function code 6. That the 3/80 does it this way is an
inference (unverified).

### The reset sequence (PROM 0xfefe0228)

1. clear CAAR, CACR = 0x809 (clear both caches, enable the instruction
   cache);
2. `movew #0,0x61000000` (enable register: boot state, everything off),
   `moveb #0,0x61001400` (interrupts off), `movel #0,0x61001004`
   (unfreeze the memory error registers);
3. `moveb 0x61000400,%d7; btst #0`: with bit 0 of the bus error
   register clear it takes the cold path (0xfefe7150). Otherwise
   `pmove %tc,0x60000000` stores the MMU's TC in I/O mapper descriptor 0
   (memory that needs no parity initialisation, unlike main memory),
   reads it back, masks it with **0x01ffe007** and compares it with
   0x01234007: the cold path loads TC with 0x01234567 (from PROM
   0xfefe7860), so a match means the reset came during the cold path,
   and it starts again. The mask says which bits a descriptor keeps;
4. `moveb #0xfd,0x61000800` (LEDs), set up its page tables and turn on
   the MMU (TC 0x80d07660), then VBR = 0xfef60c00.

## The I/O mapper (`sun3x_iommu`)

All DVMA (the LANCE and the ESP's DMA engine; the floppy is not a DMA
device here) goes through it. NetBSD `sun3x/iommu.h` describes it: the
DVMA space is 24 bits, 2048 pages of 8 KiB, one 32-bit descriptor per
page at 0x60000000 + 4n, read and written by the CPU as memory:

| Bits  | Field  | Meaning (NetBSD `iommu.h`)               |
| ----- | ------ | ---------------------------------------- |
| 31-13 | page   | physical address bits 31..13             |
| 12-7  | unused |                                          |
| 6     | CI     | cache inhibit (system caches)            |
| 5     | BX     | full-block transfer (I/O cache hint)     |
| 4     | M      | modified                                 |
| 3     | U      | used                                     |
| 2     | WP     | write protect: devices may not write     |
| 1-0   | DT     | 00 invalid, 01 valid, 1x an invalid code |

A device with fewer than 24 address bits is wired to the top of DVMA
space ("each is wired so that the end of its address space is always
flush against the end of the DVMA address space"). Linux keeps the top
1 MB (128 entries) for the PROM (`dvma.h`: "the prom takes the top
meg"), so its own maps run from DVMA 0.

What software writes:

* NetBSD `iommu_enter()`: `(pa & 0xffffe000) | 1`; `iommu_remove()`: 0.
* Linux `dvma_map_iommu()`: `(pa & 0x03ffe000) | 1`, then ORs in
  `IOMMU_FULL_BLOCK` (0x20); unmapping writes 0.
* The PROM's I/O Mapper RAM test walks a one through every descriptor and
  compares what it reads back through the mask **0x03ffe007** (PROM
  0xfefe7b04..0xfefe7b20), where a full 32-bit memory would need no
  mask, and Linux masks the page address with 0x03ffe000. The model
  stores only those bits (page address 25..13, WP, DT), so a 3/80 can
  map 64 MB of physical memory for DVMA; that the other bits are absent
  rather than merely unreliable is unverified, and so is what they read
  as (0 here). The PROM's reset code reads descriptor 0 back through a
  narrower 0x01ffe007 (0xfefe0262..0xfefe026e) for its own sentinel; an
  earlier version of the model took that mask, and the PROM's own test
  failed on bit 25 when the machine ran it.
* Reset does not clear the table: it is memory (unverified).

## The system registers (`sun3x_sysregs`)

### Enable register, 0x61000000 (16 bits)

NetBSD `sun3x/enable.h`, cleared at reset:

| Bit | Name    | Meaning (NetBSD)         | On the 3/80                                                                                            |
| --- | ------- | ------------------------ | ------------------------------------------------------------------------------------------------------ |
| 15  | NOTBOOT | 0 boot state, 1 normal   | see Boot state                                                                                         |
| 14  | FPP     | enable the 68881/2       | NetBSD `enable_fpu()`; Linux head.S `oriw #0x4000`                                                     |
| 13  | SDVMA   | enable system DVMA       | the PROM clears it (and 8, 6, 5, 4) at 0xfefe71be                                                      |
| 12  | 0       |                          | reads 0 (modelled)                                                                                     |
| 11  | VIDEO   | enable video display     | NetBSD `enable_video()`, used only for a bwtwo without a P4 register                                   |
| 10  | RES     | 0 high resolution, 1 low |                                                                                                        |
| 9   | FPA     | enable the FPA           | no FPA on a 3/80                                                                                       |
| 8   | DIA     | "diagnostic switch"      | the PROM sets it on an error (0xfefe9d94) and clears it per subtest (0xfefe9c34): writable on the 3/80 |
| 7   | 0       |                          | reads 0 (modelled)                                                                                     |
| 6   | CCH     | system cache             | 3/470                                                                                                  |
| 5   | IOC     | I/O cache                | 3/470                                                                                                  |
| 4   | LBK     | VME loopback             | 3/470                                                                                                  |
| 3   | DCH     | cache debug              | 3/470                                                                                                  |
| 2-0 | -       | unused                   |                                                                                                        |

The model stores every bit except 12 and 7 and drives `ena[15:0]` out
for the board; it acts on bit 15 only (boot state). The PROM's "System
Enable Register Read Test" exists; which bits a 3/80 really implements
is unverified.

### Bus error register, 0x61000400 (8 bits)

ARCH 4.10: latches the cause of the most recent CPU bus error (not
DVMA), so stacked errors lose the earlier cause. The Sun-3 layout is D7
INVALID, D6 PROTERR, D5 TIMEOUT, D4 VMEBUSERR, D3 FPABERR, D2 FPAENERR.
On the 3/80 there is no Sun MMU and no VMEbus:

* **0x80 is a memory (parity) error.** The SunOS 4.1.1 kernel's bus
  error path tests machine type 0x42 and `btst #7` of this register
  before reading the memory error registers (QEMU notes, from the
  kernel binary: unverified here).
* **0x20 is a timeout** (MAME's `cause_buserr_r`, ARCH's TIMEOUT).
* **0x04 is the FPA enable error** (MAME's `fpa_r`, 3/460 only).
* **Bit 0 is read by the PROM at reset** (`btst #0`, PROM 0xfefe0252)
  to choose between cold and warm start. What sets it is not known.
* The PROM writes 0 to it once (0xfefeb276); ARCH calls it read-only.

The model loads (not ORs) the cause on each error, keeps it across
reads (ARCH; MAME clears it on read), and stores a CPU write.

### Diagnostic register, 0x61000800 (8 bits)

ARCH 4.11: eight LEDs, 0 lights one, all lit after power-on reset. The
PROM writes patterns there constantly (`moveb #0xfd` at reset, `#0` and
`#1` as a heartbeat) and reads bit 0 back (`btst #0,0x61000800`,
0xfefe9fa2), so on the 3/80 it is readable; ARCH calls it write-only.
NetBSD `leds.c` cycles patterns from the clock interrupt when idle.

### Memory error registers, 0x61001000 and 0x61001004

ARCH 5.5/5.5.1 (parity memory), confirmed for the 3/80 by NetBSD
`memerr.h` and the PROM:

| Bit (control) | Name      | ARCH                               | 3/80                                                                                  |
| ------------- | --------- | ---------------------------------- | ------------------------------------------------------------------------------------- |
| 7             | INTR      | error latched (read only)          |                                                                                       |
| 6             | IENA      | level 7 interrupt enable           |                                                                                       |
| 5             | TEST      | write inverted parity              |                                                                                       |
| 4             | CHECK     | check parity on reads              |                                                                                       |
| 3-0           | ERR24..00 | bad byte D31..24 .. D7..0, 1 = bad | **0 = bad** with an error latched (0x7/0xb/0xd/0xe for byte 0/1/2/3); **0 with none** |

The address register freezes the failing address (ARCH: virtual address,
context and a DVMA bit in D31). The PROM compares it masked with
0x3fffffff against the physical address it corrupted (0xfefe7f82..8e).
Error capture is frozen until a write to D31..24 of the address
register or until CHECK is cleared (ARCH); the kernel acknowledges with
`andil #0xc0000000` on the address register (QEMU notes).

**A CPU parity error is a bus error, not a level-7 interrupt, on the
3/80.** ARCH says errors are reported on level 7. But the PROM's forced
parity test (0xfefe7ee8..0xfefe7f80) sets IENA|TEST|CHECK (0x70), sets
the interrupt register to 0x01 (master enable only), runs at IPL 0, and
hooks only **vector 2** (bus error, VBR 0x20000 + 8) for its
continuation; level 7's vector is not set. A level-7 interrupt would
take an unset vector. The QEMU work reached the same conclusion from
the same code and from the kernel. So: a CPU read with bad parity and
CHECK set ends in a bus error and loads 0x80 into the bus error
register. The kernel's level-7 handler checks INTR before reporting,
which fits level 7 being for DVMA cycles (that last is unverified).

### Interrupt register, 0x61001400 (8 bits)

ARCH 5.7 and NetBSD `interreg.h` (same bits on sun3 and sun3x):

| Bit | Name    | Meaning                                                       |
| --- | ------- | ------------------------------------------------------------- |
| 7   | CLK7    | clock interrupt on level 7                                    |
| 6   | -       | reserved, reads and writes, no effect (ARCH)                  |
| 5   | CLK5    | clock interrupt on level 5                                    |
| 4   | VIDEO   | video interrupt on level 4 (ARCH: on-board frame buffer)      |
| 3-1 | SOFT3-1 | software interrupt on level 3, 2, 1, held until cleared       |
| 0   | ALL     | master enable: "if this bit is off, no interrupts will occur" |

ARCH: "a level 5 interrupt request is set on the rising edge of the
clock interrupt output. The level 5 interrupt request is cleared by
momentarily turning off the EN.INT5 bit." NetBSD's `clock_intr()` does
exactly that (`bclr`/`bset` of bit 5), and its `set_clk_mode()` clears
both clock bits "to clear the flip-flops". Linux pulses it the same way
(`sun3x_sched_init()`: "Pulse enable low to get the clock started").

### The clock interrupt source

The MK48T02 has no interrupt output (MAME: "the timekeeper has no
interrupt output, so 3/80 includes a dedicated timer circuit"). NetBSD
attaches the Mostek clock at priority 5 and runs `hz` = 100 from it;
MAME ticks it at 100 Hz. The model divides a host-supplied enable by
`TIMER_DIV`. Its source and rate on the board are unverified.

### Interrupt levels

| Level | Source on a 3/80                    | Vector               | Source of the claim                              |
| ----- | ----------------------------------- | -------------------- | ------------------------------------------------ |
| 7     | clock (CLK7); memory error (DVMA)   | autovector (NMI)     | ARCH 8.1; PROM "parity error (level 7)" strings  |
| 6     | both Z8530s; the FDC                | autovector; FDC: FVR | ARCH 8.1; NetBSD `fdc0 ... ipl 6 vect 0x40`      |
| 5     | clock (CLK5)                        | autovector           | ARCH; NetBSD `clock.c`                           |
| 4     | P4 card (P4.INT_)                   | autovector           | P4 ("auto-vectored"); QEMU notes (SunOS `pri 4`) |
| 3     | LANCE; SOFT3                        | autovector           | NetBSD `le0 ... ipl 3`; SunOS `le0 ... pri 3`    |
| 2     | ESP (through its DMA engine); SOFT2 | autovector           | NetBSD `esp0 ... ipl 2`; SunOS `sm0 ... pri 2`   |
| 1     | printer port; SOFT1                 | autovector           | SunOS `pp0 at obio 0x6f000000 pri 1`             |

SunOS prints `zs0 ... pri 3`: that is the software level its tty code
runs at; the SCCs interrupt on level 6 (QEMU notes, where retargeting
them to 3 broke SunOS). They autovector: the board runs no INTACK
cycle for them ("Our ZS chips all share a common, autovectored
interrupt", NetBSD `sun3/dev/zs.c`; QEMU's sun3x does the same), and
SunOS 4.1.1, given the vector a Z8530 answers with, prints `spurious
level 6 interrupt` (smol68k's machine did that until 23 Dec).

### Floppy control, floppy vector and printer latches

* **FDC control, 0x6e000400**: Linux `sun3xflop.h` writes TC (0x01),
  EJECT (0x02), MTRON (0x04), DSEL1 (0x08), DSEL0 (0x10) and keeps a
  shadow; it never reads it. TC is pulsed by writing it then 0. MAME
  returns a drive type in the read value instead. The model stores the
  byte and reads it back.
* **FDC vector, 0x6e000800**: NetBSD writes the interrupt vector there
  (`*fdc->sc_reg_fvr = vec`, 0x40 from `GENERIC3X`), Linux writes 0x40,
  SunOS uses 0x5c. The board answers the FDC's level-6 acknowledge with
  it.
* **Printer data, 0x6f00003c**: the PROM writes progress codes to it,
  and its "Printer Controller Check" reports "Data Error Expected 0x%x,
  OBS 0x%x": the latch reads back.
* **The rest of the printer port, 0x6f000000-0x6f00003b**: the PROM
  writes 0 to 0x6f000030 at reset (0xfefe7248) and in its level 1
  interrupt test (0xfefe85d4), each with only the PROM's own vectors in
  place, and its monitor writes a byte to 0x6f000000 (0xfefe0c18), so
  these addresses answer rather than time out. What the registers are is
  not known: the model takes writes and reads 0 (a gap).

### IDPROM and NVRAM (in the MK48T02, a retrochips part)

Not Sun logic, but what software expects of its contents: the IDPROM is
32 bytes at 0x640007d8, format byte 0x01, machine type **0x42**
(Linux `machines.h`: `SM_SUN3X` 0x40 | `SM_3_80` 0x02; `prom.c` checks
the 0x40), Ethernet
address in bytes 2..7, and the first 16 bytes XOR to 0 (NetBSD
`sun3x/idprom.c` `idprom_cksum()`).
NVRAM byte 0x1f selects the console (Linux `SUN3X_EEPROM_CONS`; NetBSD
`eeprom.h`); 0x70b is the 3/80's power-on mode (FEH: 0x06 normal boot,
0x12 diagnostic). SunOS and the PROM probe the 3/470's IDPROM at
0x61000c00 first and need that probe to bus-error (QEMU notes).

## The bwtwo

See [bwtwo.md](bwtwo.md). The 3/80 has no on-board frame buffer
(MAME notes; FEH lists only P4 cards for it); the monochrome option is
the P4 card 501-1402 (FEH "MG4 Analog/ECL Frame Buffer": 1152 x 900,
62 kHz, 66 Hz, 92.94 MHz oscillator; `/dev/bwtwo0`), and P4 device space
is 0x50000000.

## What is modelled

| Block           | What                                                              | Checks | Mutations | `make area`               |
| --------------- | ----------------------------------------------------------------- | ------ | --------- | ------------------------- |
| `sun3x_iommu`   | descriptor table and translation                                  | 47     | 23        | 177499 cells, 32798 flops |
| `sun3x_decode`  | the physical map, port widths, boot state, CPU space              | 74     | 25        | 121 cells, 0 flops        |
| `sun3x_sysregs` | the eight registers, three latches, clock source, interrupt logic | 129    | 43        | 428 cells, 108 flops      |
| `sun3x_espdma`  | the ESP DMA engine: registers, packer, ESP reset and interrupt    | 61     | 30        | 836 cells, 159 flops      |
| `bwtwo`         | P4 register, card decode, timing, shifter, vertical interrupt     | 58     | 30        | 326 cells, 111 flops      |

Checks are each testbench's own count (`tb/tb_<block>.cpp`, `make
check`), mutations the suite's (`tb/mutants-<block>.sh`, every one
caught), cells and flops yosys's generic synthesis. The I/O mapper's
figure is its table built as flops: 2048 descriptors of the 15 stored
bits are 32768 of the 32798; an FPGA build puts the table in RAM. The
bwtwo figure is at full size (`bwtwo_full`).

## Gaps (behaviour the real board has and the model lacks)

* **The ESP's DMA engine**: built (`sun3x_espdma`); its own gaps are in
  [espdma.md](espdma.md).
* **The bus cycle timer**: a 3/80 must end a cycle nothing answers with
  a bus error after some time. `sun3x_decode` says when nothing will
  answer; who counts and how long is not modelled.
* **The parity generator and checker and the DRAM controller**: the
  memory is the host's. smol68k's Sun-3/80 machine keeps the bytes
  written with TEST set and checks them (its "parity window"), which is
  what the PROM's parity tests need.
* **The printer port** other than its data latch (strobe, status, its
  level-1 interrupt source): its other registers answer and read 0.
* **The keyboard/mouse and serial line drivers**, the Ethernet
  transceiver and other analogue parts.
* **No pin tables.** No document gives the pinout of any 3/80 gate array
  (there is no 3/80 schematic on bitsavers), so none of these blocks
  has a pad layer or pinout. The P4 connector's pin table is in P4
  (p.15) but its text layer is damaged OCR; a bwtwo pad layer needs it
  extracted from a rendering.
* **The 3/470** (the other sun3x): its Intersil clock, IDPROM, caches
  and ECC are not modelled.

## Unverified facts (modelled where no document says)

* Boot state redirects supervisor program fetches (FC 6) to the PROM,
  and nothing else (ARCH's Sun-3 rule applied to the 3/80).
* Every decode mirror: each device ignores every address bit the decode
  does not name (the 0x61 page decodes A12..A10, the memory error pair
  A2, the MK48T02 2 KiB, the I/O mapper 8 KiB, and so on).
* The PROM's port width (modelled as 8 bits).
* The I/O mapper stores only 0x03ffe007, unimplemented bits read 0, and
  reset leaves the table alone.
* The I/O mapper does not update U and M; descriptor code 1x refuses
  the transfer as invalid; write protect is checked after validity.
* Enable register bits 12 and 7 read 0 and every other bit stores.
* The bus error register's bit 0, its writability, and that a read does
  not clear it.
* The diagnostic register reads back (from the PROM's `btst`).
* The memory error lane bits are active low on the 3/80 with an error
  latched, and read 0 with none (both from the PROM's expected values,
  0xfefe7fa2..0xfefe7fe8, 0xfefe7dd4 and 0xfefe8024).
* The printer port's page 0x6f000000-0x6f00003f answers, and the data
  latch ignores A1..A0.
* A DVMA parity error raises level 7 when IENA is set; a CPU one never
  does.
* The memory error address register holds the physical address in
  D29..0 and the DVMA flag in D31.
* A control-register write does not clear a latched error unless it
  clears CHECK (ARCH).
* EN.INT4 does not gate the P4 interrupt; the P4 request goes straight
  to level 4 under the master enable.
* The master enable gates level 7 too (ARCH says "no interrupts").
* At level 6 the FDC's vector register answers while the FDC asks.
* The FDC control register reads back what was written.
* The clock source is 100 Hz.

## What a machine model needs

The QEMU `sun3x` machine (branch `sun3`) already exists with C models
of all of this. To run these blocks instead, through
`rtlbridge/libsunchips.a`:

1. Route every physical access through `sunchips_sun3x_decode()`; send
   the system registers to `sunchips_sun3x_read/write()` (which do the
   68030's bus sizing) and raise a 68030 bus error when it says BERR.
2. Put the PROM at 0x63000000 and honour boot state: while
   `sunchips_sun3x_boot()` is 1, program fetches go to the PROM. QEMU's
   machine instead maps the PROM at 0xfefe0000 and a writable copy at
   0x63000000; with boot state neither is needed.
3. Call `sunchips_sun3x_clock()` at 100 Hz and feed `set_irq()` from the
   SCCs (level 6), the FDC (6), the LANCE (3), the ESP (2), the P4 card
   (4) and the printer (1); drive the CPU's IPL from `ipl()` and answer
   interrupt acknowledges with `iack()`.
4. Translate DVMA from the LANCE and ESP DMA through
   `sunchips_iommu_translate()`, caching per 8 KiB page against
   `sunchips_iommu_generation()`.
5. Report parity errors with `sunchips_sun3x_parity()` if the host keeps
   poisoned bytes for the PROM's forced parity test (QEMU's machine does).
6. Map the bwtwo's P4 register through `sunchips_bwtwo_read/write()`,
   keep VRAM as host memory, and run the card in bursts for VTRACE and
   the level-4 interrupt.
7. The ESP DMA engine (`sunchips_espdma.h`) beside a 53C90 model (the
   QEMU machine uses a 5380, which the PROM's self-test refuses).

## What the PROM found

smol68k's Sun-3/80 machine (branch `intern-sun3x-20261222`, its
`docs/sun3x.md`) runs these blocks under the genuine 3/80 boot PROM, and
the PROM disagreed with this repository three times. Each was settled by
the PROM's own code, cited above, and each testbench now checks it:

| What the testbench had             | What the PROM needs                | Where                  |
| ---------------------------------- | ---------------------------------- | ---------------------- |
| I/O mapper keeps 0x01ffe007        | bit 25 too: 0x03ffe007             | 0xfefe7b10, 0xfefe7b1a |
| memory error nibble 0xf when clear | 0: exactly 0x40 after writing IENA | 0xfefe7ddc, 0xfefe8028 |
| only 0x6f00003c answers            | 0x6f000030 too, written at reset   | 0xfefe7248, 0xfefe85d4 |

The first is the kind no testbench here could have found: the mask was
read out of the PROM, from the wrong one of its two uses.
