# Roadmap

## Sun-3/80

| Block                          | State                   | Next                                                                      |
| ------------------------------ | ----------------------- | ------------------------------------------------------------------------- |
| I/O mapper                     | core, testbench, bridge | nothing known missing                                                     |
| address decode                 | core, testbench, bridge | a bus cycle timer for the timeout                                         |
| system registers               | core, testbench, bridge | the rest of the printer port                                              |
| bwtwo (P4 mono)                | core, testbench, bridge | the P4 bus cycle and a pad layer once the connector table is extracted    |
| ESP DMA engine (rev 0 "DMA")   | not started             | next: NetBSD `dma.c`/`dmareg.h`, Linux `sun3x_esp.c`, the PROM's ESP test |
| parity generator, DRAM control | not started             | after the DMA engine                                                      |

What decides the order: the PROM's self-test needs the ESP and its DMA
engine to reach the `>` prompt unattended (QEMU notes), so that is
next. Each block's unverified facts are listed in its doc; the most
consequential are the boot-state rule and the I/O mapper's stored bits,
both inferred from the PROM rather than read in a document.

## Other Sun machines

The same method would serve the Sun-3/60 (Sun MMU, on-board bwtwo, 5380
"si") and the early SPARCstations, whose ESP DMA engines share the
3/80's register layout. Neither is started.
