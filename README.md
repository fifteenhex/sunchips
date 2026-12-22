# sunchips

SystemVerilog recreations of the logic in Sun workstations that is
**Sun's own** -- the gate arrays and glue around the catalogue chips --
starting with the Sun-3/80 ("Hydra", MC68030 + MC68882). The catalogue
parts on the same boards (LANCE, 53C90 ESP, Z8530, MK48T02, 82072/82077)
belong in retrochips.

It follows retrochips' (and amigachips') method: a tested synchronous
core per block, a testbench whose every expectation comes from a
document, a mutation suite that proves the testbench can fail, a C model
an emulator can link (`rtlbridge/`), and docs that keep gaps (missing
behaviour) apart from unverified facts (modelled behaviour no document
confirms).

## State

| Block           | Function                                                         | Core | Pads | Pinout | Bridge | Doc                            |
| --------------- | ---------------------------------------------------------------- | ---- | ---- | ------ | ------ | ------------------------------ |
| `sun3x_iommu`   | DVMA I/O mapper (2048 descriptors, translation)                  | yes  | no   | no     | yes    | [doc/sun3x.md](doc/sun3x.md)   |
| `sun3x_decode`  | physical address decode, port widths, boot state                 | yes  | --   | --     | yes    | [doc/sun3x.md](doc/sun3x.md)   |
| `sun3x_sysregs` | system registers, clock source, interrupt logic, aux latches     | yes  | no   | no     | yes    | [doc/sun3x.md](doc/sun3x.md)   |
| `bwtwo`         | P4 monochrome frame buffer: P4 register, decode, timing, shifter | yes  | no   | no     | yes    | [doc/bwtwo.md](doc/bwtwo.md)   |
| `sun3x_espdma`  | the ESP's DMA engine, Sun "DMA" rev 0 at 0x66001000              | yes  | no   | no     | yes    | [doc/espdma.md](doc/espdma.md) |

[doc/sun3x.md](doc/sun3x.md) is the 3/80's memory map and every
Sun-specific register, what the PROM, SunOS, NetBSD and Linux expect of
each and which document settles it. [doc/roadmap.md](doc/roadmap.md)
says what comes next.

No pin tables: no document gives the pinout of a 3/80 gate array (there
is no 3/80 schematic on bitsavers). Every figure here is from
simulation; nothing has been compared with a real Sun-3/80.

**The blocks run the real 3/80 boot PROM**, inside smol68k's Sun-3/80
machine (smol68k branch `intern-sun3x-20261222`, `docs/sun3x.md`), with
retrochips' Z85C30s, MK48T02, Am7990, 53C90 and 82072 beside them. The
PROM is the testbench there, and it found three things the testbenches
here had wrong, each now fixed with the PROM address that settles it
(doc/sun3x.md "What the PROM found"): the I/O mapper keeps page address
bit 25 too, the memory error register's lane nibble reads 0 when
nothing is latched, and the printer port answers more than its data
latch.

## Building and testing

Needs `verilator` (5.x) and `yosys`. The documents are in
`/workspace/files/sunchips-refs/` (see its README).

```
make check      lint, then every testbench
make mutants    put known defects back; every one must fail its testbench
make area       yosys cell and flop counts
make pins       re-run every pin-table extraction (none yet)
make -C rtlbridge check    the C library and its smoke tests
```

See [AGENTS.md](AGENTS.md) for the procedure.

## Licence

**GNU General Public License version 2 or later** (GPL-2.0-or-later);
see `LICENSE` and the SPDX line in every file. The build skeleton
(`Makefile`, `tb/mutlib.sh`, `tools/pins.sh`, `rtlbridge/Makefile`) is
taken from retrochips, which is GPL-2.0-or-later by the same project.
MAME (BSD-3-Clause), NetBSD (BSD) and Linux (GPL-2.0) are read as
references for what software expects; nothing is copied from them.
