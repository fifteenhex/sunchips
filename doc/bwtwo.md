# bwtwo: Sun's P4 monochrome frame buffer

Status: **core (P4 register, card decode, video timing and shifter,
vertical interrupt) and a C bridge**. No pad layer and no pinout (see
Gaps). Verified in simulation only.

On a Sun-3/80 the monochrome display is a card on the CPU board's P4
connector: the MG3/MG4 frame buffer, 501-1402 (FEH, "MG4 Analog/ECL
Frame Buffer": 1152 x 900, 62 kHz, 66 Hz, oscillators 92.94 MHz and
100 MHz, "UNIX ID: /dev/bwtwo0", no jumpers or switches; with the
501-1483 DC-DC converter it drives a 1600 x 1280 monitor). The same
card goes in Sun-4/3xx and 4xx systems. Software calls it `bwtwo`.

## Files

| File                         | What it is                                                 |
| ---------------------------- | ---------------------------------------------------------- |
| `rtl/bwtwo/bwtwo.sv`         | the card's logic; video memory is outside it               |
| `tb/tb_bwtwo.cpp`            | testbench, built at 64 x 4 visible (80 x 8 total)          |
| `tb/mutants-bwtwo.sh`        | mutation suite                                             |
| `rtlbridge/sunchips_bwtwo.h` | the C model (`bwtwo.mk`, `bwtwo_shim.cpp`, `test_bwtwo.c`) |

## Sources

| Short name | Document                                                                                   |
| ---------- | ------------------------------------------------------------------------------------------ |
| P4         | Sun *P4 Bus Specification* rev 1.0 (10 Jul 1987) and *P4 Video Architecture* (27 Jul 1987) |
| FEH        | Sun *Field Engineer Handbook* vol. 1, 800-4006-04, Dec 1990, VID/GRA-39                    |
| NetBSD     | `sys/arch/sun3/dev/{bw2.c,fb.c,p4reg.h}` (read, not copied)                                |
| PROM       | the Sun-3/80 boot PROM 3.0.3 (its P4 probe and video tests)                                |

## The card in P4 device space

P4 "P4 Device Space": each P4 host decodes the top 8 bits of an address
and gives the card a 16 MB space; the 3/80's is at 0x50000000 (PROM
table: "P4 Video Reg 0x50300000", "VIDEOMEM_BASE 0x50400000"). P4
App. B, for ID 0x00FF or 0x01FF (monochrome):

| Offset            | What                                                                      |
| ----------------- | ------------------------------------------------------------------------- |
| 0x300000          | the P4 register, read/write, "may repeat within its 1 MB space"           |
| 0x400000-0x5fffff | monochrome video memory (2 MB allocated; 128 KiB used at 1152 x 900)      |
| anything else     | "An attempted access to ... an unused area ... will result in a time-out" |

All P4 ports are 32 bits wide (P4 "Port Size").

### The P4 register

P4 App. B:

| Bits   | Meaning                                                       |
| ------ | ------------------------------------------------------------- |
| D31-24 | ID: 0x00 (1600 x 1280) or 0x01 (1152 x 900)                   |
| D23-16 | ID: returns 0xff                                              |
| D15-8  | unused, returns 0xff                                          |
| D5     | video enable: writing 1 enables the screen                    |
| D2     | interrupt: reads 1 when one has occurred; writing 1 clears it |
| D1     | interrupt enable                                              |
| others | unused; "zeroes should be written to all unused bits"         |

NetBSD's `fb_pfour_id()` probes for the register by writing the type
bits inverted (`val ^ 0x7f000000`) and requiring them to read back
unchanged: the ID bytes are read only, which the model makes them. Its
`p4reg.h` names more of D7..0 than P4 does: 0x80 DIAG, 0x40
READBACKCLR, 0x10 SYNC, 0x08 VTRACE, 0x01 FIRSTHALF (or RESET), all
from later SunOS headers.

The model: ID from the `P4ID` parameter, D23..8 0xffff, D5 and D1 r/w,
D2 as P4 says, D3 the vertical retrace status (NetBSD's VTRACE, read
only), D7, D6, D4 and D0 stored with no effect. Only a write with byte
lane D7..0 enabled touches the control byte.

### The picture

P4 App. B: "Data bit 31 of word 0 of the frame buffer is the first
visible pixel in the upper left corner ... Consecutive words are
displayed along the horizontal scanline left to right ... '1' bits are
black on the screen and '0' bits are white."

The model fetches one 32-bit word per 32 visible pixels through its own
port (`fetch`, `fetch_addr`; the word arrives on `fetch_data` a clock
later) and shifts it out MSB first; word 0 of a frame is fetched at the
start of the frame's last line, so the pixel clock may run as fast as
the core clock. `lum` is 1 for a lit pixel; with video disabled nothing
is lit. Video memory is the board's: an access to it sets `vram_sel`
with the word index `vram_addr` and the board does the access.

### Timing

FEH gives 62 kHz and 66 Hz for 1152 x 900 from a 92.94 MHz oscillator.
92.94 MHz / 1504 = 61.80 kHz, and / 937 lines = 65.95 Hz, so the model's
totals are 1504 x 937. The split of the 352 horizontal and 37 vertical
blank pixels into porches and sync (40/128/184, 2/4/31) is not in any
document here: parameters, unverified. All video outputs are
registered, one pixel after their counter position.

### The interrupt

P4 "P4.INT_": "Assertion of this signal will create an auto-vectored
interrupt. The interrupt level is not specified. The P4 slave must hold
P4.INT_ active until it is serviced ... typically ... to tell the master
when a video blanking interval is occurring." The model sets D2 at the
first pixel of vertical blanking when D1 is set, holds it until a write
of 1 to D2, and drives `irq` = D2 AND D1. SunOS attaches `bwtwo0 at
obmem 0x50300000 pri 4` (QEMU notes), so it is level 4 on a 3/80.
NetBSD's driver does not use it.

### `video_on`

The core's `video_on` output is D5 as written (30 Dec): a machine that
shows the picture by reading the video memory itself, not by scanning
the card's pixels, needs to know whether the screen is on (the PROM
enables video after it has drawn, and a Sun-3/80 shows nothing before
that). smol68k's Sun-3/80 build (`rtl/sun3x/sun3x_machine.sv`) uses the
core for the register, the timing (VTRACE, the vertical interrupt) and
this bit only: its video memory is host memory, the card's own fetch port
has nothing behind it and the host draws the picture.

## Testbench and mutations

`make check-bwtwo` and `make mutants-bwtwo`. The testbench builds the
card at 64 x 4 visible, 80 x 8 total, and checks every pixel of a frame
against the VRAM it was fed (pixel clock at half and at the full core
clock), the decode of every region, NetBSD's probe, the sync positions
and widths, VTRACE, video enable and the interrupt's timing, hold,
clear and enable. `make area` measures it at full size (`bwtwo_full`).

## The C bridge

`rtlbridge/sunchips_bwtwo.h`: register accesses by P4 offset, video
memory left to the host (the bridge says which word an access is for),
`pixels()` to run the card from host VRAM and optionally render it. Two
builds: 1152 x 900 (ID 0x01) and 1600 x 1280 (ID 0x00). The cost per
pixel clock is in the header; running the card continuously takes
several cores, so a host renders VRAM itself.

## Gaps

* **No pad layer and no pinout.** The card's pins are the P4 connector,
  a 96-pin DIN whose pin assignment is drawn on P4 p.15; the text layer
  of that page is damaged OCR and has not been extracted. Nor is the P4
  bus cycle (P4AS_, P4DS_, DSACK0_/1_, IBUSY_, SIZE0/1) modelled: the
  core has a one-clock register port.
* **The analogue and ECL video outputs**, the DAC and the second
  (100 MHz) oscillator, whose use is not stated.
* **The 1600 x 1280 mode's own timing** (the hi-res build reuses the
  1152 x 900 porch widths).
* What D7, D6, D4 and D0 of the control byte do.

## Unverified facts

* The porch and sync widths and polarities (sync is active high here).
* VTRACE (D3) is "in vertical blanking" and read only. The PROM's video
  set-up does `bset #5`, `bclr #2`, `bset #3` on the control byte
  (0xfefe6ab2..0xfefe6abe): it writes D3 as 1, which suggests D3 is
  something writable on this card. NetBSD's name is the only witness
  for the model's reading.
* Reset leaves video and the interrupt disabled; the PROM turns video on
  (the `bset #5` above).
* The interrupt is set at the start of vertical blanking only while D1
  is set, and a pending interrupt survives D1 being cleared.
* The register repeats through all of 0x300000-0x3fffff and the 128 KiB
  of video memory through all of 0x400000-0x5fffff.
* QEMU's sun3x notes say SunOS 4.1.1 maps the frame buffer at
  0x50302000 (P4 register + 8 KiB) and that D23..8 read 0; both
  contradict P4 and are not modelled.
