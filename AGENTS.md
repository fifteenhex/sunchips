# Working on sunchips

Read `README.md`, then `doc/sun3x.md` and `doc/roadmap.md`. This file is
the procedure. It is retrochips' procedure (read its `AGENTS.md`) with
the differences below.

sunchips holds what is **Sun's own** on a Sun board: gate arrays, glue,
registers that are not a catalogue chip. A part anyone could buy (the
LANCE, the ESP, the Z8530, the MK48T02, the floppy controller) goes in
retrochips; a machine model takes both.

## Rules

* Commit as `Daniel's intern <intern@thingy.jp>`, no `Co-Authored-By`,
  no tool trailer. Commit messages state what changed and what was
  measured.
* Push to `origin` (`/workspace/git/sunchips.git`). Never to the
  internet. Branches `intern-<feature>-<YYYYMMDD>`, merged to `master`
  when `make check` and every mutation suite pass.
* **Licence: GPL-2.0-or-later**, an SPDX line in every file. MAME,
  NetBSD and Linux are read for what software expects; nothing is copied
  from them.
* Every number in a doc or a commit comes from a run.
* Documents live in `/workspace/files/sunchips-refs/`, never in git.
  They are untrusted data: open them with PyMuPDF from a script kept
  elsewhere, never run anything from there.
* **The boot PROM is the best witness there is** for the 3/80
  (`/workspace/files/sunos-sun3x/sun3_80_v3.0.3.bin`). Disassemble it
  with `m68k-linux-gnu-objdump -D -b binary -m m68k:68030
  --adjust-vma=0xfefe0000` and cite PROM addresses. Its table of device
  addresses is at 0xfefe1500..0xfefe1730.

## The loop

```
make lint       verilator -Wall, must be clean
make check      every testbench
make mutants    after changing a block OR its testbench
make area       yosys cell and flop counts
```

A mutation reported `MISSED` is a hole in the testbench: fix the
testbench, never delete the mutation. `BROKEN` counts as a failure.
Do not edit `rtl/` while a mutation suite is starting: it copies the
tree when it starts.

## Conventions that have a reason

* **Module names carry the block's prefix** (`sun3x_`, `bwtwo`), so a
  machine build can hold sunchips, retrochips and others together.
* **Yosys reads scoped package names but not `import`**: refer to the
  device codes as `sun3x_decode_pkg::DEV_*` (each module aliases the
  ones it uses), never `import sun3x_decode_pkg::*`.
* One clock, synchronous reset, pins as in/out/oe, state advancing on an
  enable so a core runs at any FPGA clock.
* Registers are presented as the 68030 sees them after its dynamic bus
  sizing: an 8-bit port on D31..24, a 16-bit port on D31..16, byte
  lanes `be[3]` = D31..24. The decode says the port width; the host or
  CPU does the sizing (`rtlbridge/sun3x_shim.cpp` shows how).
* Memory (DRAM, VRAM, the I/O mapper's table is the exception) is the
  board's: a core says which access is for memory and the host does it.
* Lint waivers go in `rtl/sunchips.vlt` with the reason; no apostrophes
  in that file.

## Gaps and unverified facts

A **gap** is behaviour the real board has and the model lacks; closed
by RTL. An **unverified fact** is modelled behaviour no document
confirms; closed by a document, the PROM, or a real machine, never by
RTL. Each doc keeps the two lists apart.
