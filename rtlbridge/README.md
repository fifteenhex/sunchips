# rtlbridge

The sunchips blocks, verilated, as one static library with a C header
each, so an emulator can call them in place of its own models.

```
make            build/libsunchips.a
make check      the library's own smoke tests (test_*.c)
```

| Header              | Model(s)                                  | Notes                                                                                     |
| ------------------- | ----------------------------------------- | ----------------------------------------------------------------------------------------- |
| `sunchips_sun3x.h`  | `sun3x_decode`, `sun3x_sysregs`           | accesses by physical address with the 68030's bus sizing; clock, interrupts, parity       |
| `sunchips_iommu.h`  | `sun3x_iommu`                             | the descriptor table and translation                                                      |
| `sunchips_bwtwo.h`  | `bwtwo` twice: 1152 x 900 and 1600 x 1280 | P4 register; VRAM is the host's; pixel clocks on demand                                   |
| `sunchips_espdma.h` | `sun3x_espdma`                            | the ESP DMA engine's registers; `run()` moves bytes between the host's ESP and DVMA space |

The Makefile is retrochips' (`<part>.mk` fragments appending to
`MODELS`, `SHIMS`, `TESTS`), and so are the conventions: functions are
`sunchips_<shim>_*`, time is the host's, a cost figure measured on this
VM goes in the header. Link with `-lstdc++ -lpthread -lm`.

The tests check the LIBRARY -- that a call reaches the model the way the
header says -- not the logic, which is `tb/`'s business.

## Cost

Measured by each `test_*.c` on this VM at a load of about 48 on 12
cores, so upper figures; the range is two runs:

| Call                      | Cost                   | At the rate a host needs it                                |
| ------------------------- | ---------------------- | ---------------------------------------------------------- |
| decode                    | 19-21 ns               | per CPU access if the host uses it for its whole map       |
| system register byte read | 136-171 ns             | rare                                                       |
| clock interrupt period    | 86-95 ns               | 100 a second                                               |
| I/O mapper translation    | 76-121 ns              | once per 8 KiB page if cached                              |
| bwtwo pixel clock         | 94-102 ns              | 1.41 M per frame: nine cores at 66 Hz, so run it in bursts |
| ESP DMA register read     | 180 ns (epyc, one run) | a few per SCSI command                                     |
