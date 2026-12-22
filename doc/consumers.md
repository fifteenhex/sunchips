# How a machine repository uses sunchips

As retrochips (read its `doc/consumers.md`): a git submodule (url
`/workspace/git/sunchips.git`), compiling the RTL in place. Each
`rtl/<block>/block.mk` is the file list; `make -s srclist B=<block>`
prints it:

```
make -s -C sunchips srclist B=sun3x_sysregs
rtl/sun3x_decode/sun3x_decode_pkg.sv rtl/sun3x_sysregs/sun3x_sysregs.sv
```

Add `rtl/sunchips.vlt` to a Verilator run that lints these files.

`rtlbridge/` builds `libsunchips.a`; an emulator that links another
verilated library should build these sources into that one instead, as
macchips does with retrochips, so that one copy of the Verilator runtime
is linked.

## Current consumers

None yet. The QEMU `sun3x` machine (branch `sun3` of
`/workspace/git/qemu.git`) is the obvious first; doc/sun3x.md "What a
machine model needs" lists what it would take.
