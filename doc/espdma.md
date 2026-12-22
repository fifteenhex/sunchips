# sun3x_espdma: the Sun-3/80's ESP DMA engine

Status: **core, testbench, mutation suite and a C bridge**. No pad layer
and no pinout (no 3/80 schematic gives the gate array's pins). Verified
in simulation only, and inside the smol68k Sun-3/80 machine (smol68k
`docs/sun3x.md`), where the 3/80 boot PROM resets the ESP through it
and an INQUIRY's data arrives through it and the I/O mapper.

The 3/80's SCSI controller is an NCR 53C90 ESP at 0x66000000 with Sun's
DMA engine beside it at 0x66001000 (NetBSD `GENERIC3X`: `esp0 at obio0
addr 0x66000000`, `dma0 at obio0 addr 0x66001000`). The engine is the
same gate array, by register layout, that the first SPARCstations put in
front of their ESPs; the 3/80 has the oldest revision: "The Sun3/80 used
only the old rev zero chip" (NetBSD `sun3/dev/dma.c`). It moves bytes
between the ESP's eight-bit DMA bus and 32-bit DVMA space (the I/O
mapper translates its addresses, sunchips `sun3x_iommu`), resets the ESP,
and carries the ESP's interrupt to the CPU on level 2.

## Files

| File                               | What it is                                                    |
| ---------------------------------- | ------------------------------------------------------------- |
| `rtl/sun3x_espdma/sun3x_espdma.sv` | the engine; the ESP and DVMA space are outside it             |
| `tb/tb_sun3x_espdma.cpp`           | testbench: 61 checks, the ESP and memory played in C++        |
| `tb/mutants-sun3x_espdma.sh`       | mutation suite: 30 mutations                                  |
| `rtlbridge/sunchips_espdma.h`      | the C model (`espdma.mk`, `espdma_shim.cpp`, `test_espdma.c`) |

## Sources

| Short name | What                                                                                                 |
| ---------- | ---------------------------------------------------------------------------------------------------- |
| NBSD-REG   | NetBSD `sys/arch/sun3/dev/dmareg.h`: the registers, the CSR bits and which revision has each         |
| NBSD-DMA   | NetBSD `sys/arch/sun3/dev/dma.c`, `dmavar.h`, `esp.c`: the driver (reset, setup, drain, flush, go)   |
| LNX        | Linux `drivers/scsi/sun3x_esp.c` and `arch/m68k/include/asm/dvma.h`: the other driver, the bit names |
| PROM       | the Sun-3/80 boot PROM rev 3.0.3: its ESP SCSI Controller Check (0xfefee0a6..0xfefee166)             |

All are in `/workspace/files/sunchips-refs/` (NetBSD) or the Linux tree;
no Sun document of the gate array is known. MAME's `sun3x.cpp` has the
ESP and no DMA engine.

## Registers

Four longwords, a 32-bit port (NBSD-REG `DMAREG_SIZE` 0x10; LNX
`DMA_CSR`..`DMA_TEST`); A3..A2 select one, the rest of the 4 KiB slot
mirrors them (the decode's; unverified).

| Offset | Name | Here                                                                                      |
| ------ | ---- | ----------------------------------------------------------------------------------------- |
| 0x0    | CSR  | below                                                                                     |
| 0x4    | ADDR | the DVMA address of the next byte; 24 bits count, 31..24 stored and never carried into    |
| 0x8    | BCNT | 24 bits stored (NBSD-REG `D_BCNT_MASK`), not counted: the counter is rev 1's (`D_EN_CNT`) |
| 0xc    | TEST | 32 bits stored                                                                            |

### CSR

NBSD-REG's layout, with LNX's names; "rev 0" is what this block builds:

| Bit   | NBSD-REG                               | LNX                                        | Here                                                        |
| ----- | -------------------------------------- | ------------------------------------------ | ----------------------------------------------------------- |
| 31-28 | `D_DEV_ID`                             | `DMA_DEVICE_ID`                            | 0, `DMAREV_0` (parameter `REV`)                             |
| 27-26 | `D_NA_LOADED`, `D_A_LOADED`            | `DMA_LOADED_NADDR`, `DMA_LOADED_ADDR`      | later revisions: reads 0                                    |
| 25    | `D_DMA_ON`                             | `DMA_SCSI_ON`                              | not on rev 0: reads 0                                       |
| 24    | `D_EN_NEXT`                            | `DMA_AUTO_NADDR`                           | not on rev 0: reads 0                                       |
| 23-21 | `D_TCI_DIS`, `D_FASTER`, `D_TWO_CYCLE` | `DMA_CNTR_DISAB`, `DMA_3CLKS`, `DMA_2CLKS` | rev 2/3: reads 0                                            |
| 19-18 | `D_BURST_*`                            | `DMA_BRST_SZ`                              | not on rev 0: reads 0                                       |
| 14    | `D_TC`                                 | `DMA_TERM_CNTR`                            | rev 1, 2: reads 0                                           |
| 13    | `D_EN_CNT`                             | `DMA_BCNT_ENAB`                            | rev 1: reads 0                                              |
| 12-11 | `D_BYTEADR`                            | `DMA_READ_AHEAD`                           | rev 1: reads 0                                              |
| 10    | `D_R_PEND`                             | `DMA_PEND_READ`                            | a memory read is out (LNX: "DMA_VERS1/0/PLUS Pending Read") |
| 9     | `D_EN_DMA`                             | `DMA_ENABLE`                               | take the ESP's requests                                     |
| 8     | `D_WRITE`                              | `DMA_ST_WRITE`                             | device to memory                                            |
| 7     | `D_RESET`                              | `DMA_RST_SCSI`                             | the ESP's RESET pin while set                               |
| 6     | `D_DRAIN`                              | `DMA_FIFO_STDRAIN`                         | write the packed bytes out; a strobe, reads 0               |
| 5     | `D_FLUSH`                              | `DMA_FIFO_INV`                             | discard the packed bytes, clear ERR_PEND; a strobe, reads 0 |
| 4     | `D_INT_EN`                             | `DMA_INT_ENAB`                             | pass the interrupt to the CPU                               |
| 3-2   | `D_PACKCNT`                            | `DMA_FIFO_ISDRAIN`                         | bytes waiting in the packer, device to memory               |
| 1     | `D_ERR_PEND`                           | `DMA_HNDL_ERROR`                           | a DVMA cycle failed                                         |
| 0     | `D_INT_PEND`                           | `DMA_HNDL_INTR`                            | the ESP's interrupt, live                                   |

What each driver does with them, which is what the testbench checks:

* reset: CSR | RESET, then without (LNX `sun3x_esp_reset_dma`; the PROM
  writes 0x80 then 0, 0xfefee0a6); then INT_EN (both drivers);
* a transfer: WRITE for data in, INT_EN, ADDR, EN_DMA (NBSD-DMA
  `dma_setup`, `DMA_GO`; LNX `send_dma_cmd` sets ENABLE first and the
  address after it);
* its end: wait for R_PEND clear, DRAIN, wait for PACKCNT 0 (NBSD-DMA
  `DMA_DRAIN`, LNX `sun3x_esp_dma_drain`), EN_DMA off;
* an error: ERR_PEND, then EN_DMA off and FLUSH (NBSD-DMA `espdmaintr`);
* LNX's invalidate: wait for R_PEND clear, clear ENABLE, WRITE and
  BCNT_ENAB, set FLUSH, clear it.
* the interrupt: both drivers' "is it ours" test is CSR & (INT_PEND |
  ERR_PEND); NetBSD attaches the ESP at level 2 (`ipl 2`).

## The packer

The 53C90's DMA bus is DB7-0, one byte per DACK cycle; the system bus is
32 bits. Device to memory, each byte goes into the lane ADDR + PACKCNT
names; when the longword is full the bytes are written with their byte
enables and ADDR moves past them, and DRAIN writes a partial one. A
buffer need not be longword aligned: the first write is then the bytes up
to the next longword. Memory to device, the longword holding ADDR is
read when the ESP asks and the packer is empty, and its bytes from ADDR
on are given to the ESP one per DACK, ADDR counting them.

The DVMA port carries a 24-bit DVMA address and 1 to 4 bytes inside one
longword, on the 68030's lanes (offset 0 on 31..24), held until
acknowledged; a failed cycle sets ERR_PEND and the engine stops until
FLUSH. The ESP port is retrochips `esp53c96`'s `dack` port with `DMA16`
0 (one byte per DACK, taken on a clock its `dack_ok` allows).

## Gaps (behaviour the gate array has and this block does not)

* **Pins and pads**: no document gives them.
* **Prefetch**: the engine reads only when the ESP asks and the packer is
  empty. A real rev 0 may read ahead (R_PEND's existence and the drivers'
  care with it suggest so); nothing here needs it.
* **The burst and the bus cycle**: each DVMA access is one 1-4 byte
  cycle; the gate array's own bus timing and any burst are not modelled.
* **What a write to ADDR does to bytes already packed** (they go to the
  new address here; both drivers drain or flush first).

## Unverified (modelled, no document says)

* That rev 0 has none of the bits NBSD-REG marks REV1 or later (they read
  0 and are not stored).
* DRAIN and FLUSH are strobes that read back 0. (LNX writes FLUSH and
  then clears it, which a level would also satisfy.)
* PACKCNT counts device-to-memory bytes only and reads 0 memory to
  device; a full longword on its way out reads 3.
* ADDR counts bytes that reached memory (device to memory) and bytes
  handed to the ESP (memory to device); its 24 bits wrap without carrying
  into bit 24 ("we cannot cross a 16Mb boundary", NBSD-DMA). Neither
  driver reads it back.
* BCNT and TEST store what is written and do nothing.
* RESET resets the ESP only, not the engine's own state.
* R_PEND is set for the whole of a memory read and never for a write.
* A FLUSH while a DVMA cycle is out lets the cycle finish and drops its
  result.
* The register block mirrors through its 4 KiB slot.
