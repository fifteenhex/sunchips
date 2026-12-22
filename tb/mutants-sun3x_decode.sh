#!/usr/bin/env bash
# mutants-sun3x_decode.sh - put decode defects back; tb_sun3x_decode must
# fail on each.
#
# The defects an address decode grows: a select bit off by one, a
# polarity crossed, a 3/470-only device answering on a 3/80, a slot that
# should time out answering, the boot-state redirect too broad or
# missing, a port size wrong, and CPU space treated as a timeout.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
. tb/mutlib.sh

MUT_TOP=sun3x_decode
MUT_TB=tb/tb_sun3x_decode.cpp
MUT_SRC="sun3x_decode/sun3x_decode_pkg.sv sun3x_decode/sun3x_decode.sv"
MUT_INC="sun3x_decode"
F=sun3x_decode/sun3x_decode.sv
mut_init

mutate "RAM decoded up to 0x7fffffff" $F '
s = s.replace("else if (addr[31:30] == 2\x27b00)", "else if (addr[31] == 1\x27b0)")'
mutate "0x61 page slots from A11..A9" $F '
s = s.replace("8\x27h61: case (addr[12:10])", "8\x27h61: case (addr[11:9])")'
mutate "the 3/470 IDPROM slot answers as diagnostic" $F '
s = s.replace("                3\x27d2: dev = DEV_DIAG;", "                3\x27d2, 3\x27d3: dev = DEV_DIAG;")'
mutate "diagnostic at slot 6 (Linux 0x61001800)" $F '
s = s.replace("                3\x27d2: dev = DEV_DIAG;", "                3\x27d6: dev = DEV_DIAG;")'
mutate "memory error control and address crossed" $F '
s = s.replace("addr[2] ? DEV_MEADDR : DEV_MECTL", "addr[2] ? DEV_MECTL : DEV_MEADDR")'
mutate "memory error address selected by A3" $F '
s = s.replace("addr[2] ? DEV_MEADDR : DEV_MECTL", "addr[3] ? DEV_MEADDR : DEV_MECTL")'
mutate "ZS chips crossed" $F '
s = s.replace("addr[13] ? DEV_ZS_TTY : DEV_ZS_KBD", "addr[13] ? DEV_ZS_KBD : DEV_ZS_TTY")'
mutate "the Intel ether address answers as LANCE" $F '
s = s.replace("8\x27h65: dev = addr[13] ? DEV_LE : DEV_NONE;", "8\x27h65: dev = DEV_LE;")'
mutate "ESP and its DMA crossed" $F '
s = s.replace("addr[12] ? DEV_ESPDMA : DEV_ESP", "addr[12] ? DEV_ESP : DEV_ESPDMA")'
mutate "FDC control and vector crossed" $F '
s = s.replace("                2\x27d1: dev = DEV_FCR;\n                2\x27d2: dev = DEV_FVR;", "                2\x27d1: dev = DEV_FVR;\n                2\x27d2: dev = DEV_FCR;")'
mutate "FDC slot 3 answers" $F '
s = s.replace("                2\x27d2: dev = DEV_FVR;\n                default: dev = DEV_NONE;", "                default: dev = DEV_FVR;")'
mutate "the whole printer page answers" $F '
s = s.replace("((addr[5:2] == 4\x27hf) ? DEV_LPT : DEV_LPTREG)", "DEV_LPT")'
mutate "printer page bus-errors but for the latch" $F '
s = s.replace("((addr[5:2] == 4\x27hf) ? DEV_LPT : DEV_LPTREG)", "((addr[5:2] == 4\x27hf) ? DEV_LPT : DEV_NONE)")'
mutate "printer page not bounded" $F '
s = s.replace("(addr[23:6] == 18\x27h0)", "(addr[23:16] == 8\x27h0)")'
mutate "P4 space decoded as 0x5X" $F '
s = s.replace("8\x27h50: dev = DEV_P4;", "8\x27h50, 8\x27h51, 8\x27h5c: dev = DEV_P4;")'
mutate "no boot-state redirect" $F '
s = s.replace("else if (boot && fc == 3\x27d6)", "else if (1\x27b0)")'
mutate "boot redirect for every supervisor access" $F '
s = s.replace("else if (boot && fc == 3\x27d6)", "else if (boot && fc[2])")'
mutate "boot redirect for every program fetch" $F '
s = s.replace("else if (boot && fc == 3\x27d6)", "else if (boot && fc[1:0] == 2\x27d2)")'
mutate "boot redirect whatever the state" $F '
s = s.replace("else if (boot && fc == 3\x27d6)", "else if (fc == 3\x27d6)")'
mutate "CPU space is a miss" $F '
s = s.replace("assign miss  = dev == DEV_NONE && !cpusp;", "assign miss  = dev == DEV_NONE;")'
mutate "CPU space decoded as memory" $F '
s = s.replace("        if (fc == 3\x27d7)\n            dev = DEV_NONE;\n        else if", "        if")'
mutate "enable register as an 8-bit port" $F '
s = s.replace("DEV_ENA, DEV_LE:", "DEV_LE:")'
mutate "memory error address as an 8-bit port" $F '
s = s.replace("DEV_RAM, DEV_P4, DEV_IOMMU, DEV_MEADDR, DEV_ESPDMA:", "DEV_RAM, DEV_P4, DEV_IOMMU, DEV_ESPDMA:")'
mutate "LANCE as a 32-bit port" $F '
s = s.replace("DEV_ENA, DEV_LE:", "DEV_ENA:")
s = s.replace("DEV_MEADDR, DEV_ESPDMA:", "DEV_MEADDR, DEV_ESPDMA, DEV_LE:")'
mutate "ESP DMA as an 8-bit port" $F '
s = s.replace("DEV_MEADDR, DEV_ESPDMA:", "DEV_MEADDR:")'

mut_done
