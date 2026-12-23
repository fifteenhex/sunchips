#!/usr/bin/env bash
# mutants-sun3x_sysregs.sh - put system register defects back;
# tb_sun3x_sysregs must fail on each.
#
# The defects this glue grows: an enable bit stored that the layout
# draws as 0, boot state from the wrong bit, a bus error cause ORed
# instead of loaded, a parity error latched without CHECK or over a
# frozen one, the lane nibble active high or set with nothing latched, the unfreeze on the wrong
# byte, a CPU parity error raising level 7, the clock flip-flop set
# while disabled or not cleared by the acknowledge pulse, a level off by
# one, the master enable ignored, the timer one count out, and the
# acknowledge vectoring the wrong level.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
. tb/mutlib.sh

MUT_TOP=sun3x_sysregs
MUT_TB=tb/tb_sun3x_sysregs.cpp
MUT_SRC="sun3x_decode/sun3x_decode_pkg.sv sun3x_sysregs/sun3x_sysregs.sv"
MUT_INC="sun3x_decode sun3x_sysregs"
MUT_TOP_PARAMS="-GTIMER_DIV=8"
F=sun3x_sysregs/sun3x_sysregs.sv
mut_init

# ---- enable register ----
mutate "enable bit 12 stored" $F '
s = s.replace("16\x27hefff & ~16\x27h0080", "16\x27hffff & ~16\x27h0080")'
mutate "enable bit 7 stored" $F '
s = s.replace("16\x27hefff & ~16\x27h0080", "16\x27hefff")'
mutate "boot state from bit 14" $F '
s = s.replace("assign boot      = !ena_q[15];", "assign boot      = !ena_q[14];")'
mutate "enable byte lanes crossed" $F '
s = s.replace("{{8{be[3]}}, {8{be[2]}}}", "{{8{be[2]}}, {8{be[3]}}}")'
mutate "reset does not clear the enable register" $F '
s = s.replace("            ena_q    <= 16\x27h0;\n", "")'

# ---- bus error register ----
mutate "bus error causes ORed" $F '
s = s.replace("ber_q <= berr_cause;", "ber_q <= ber_q | berr_cause;")'
mutate "memory error cause 0x20" $F '
s = s.replace("ber_q <= 8\x27h80;", "ber_q <= 8\x27h20;")'
mutate "bus error register cleared by a read" $F '
s = s.replace("            if (cpu_berr)\n                ber_q <= 8\x27h80;", "            if (cs && rd && dev == DEV_BER)\n                ber_q <= 8\x27h0;\n            else if (cpu_berr)\n                ber_q <= 8\x27h80;")'

# ---- diagnostic and aux ----
mutate "LEDs reset to all dark" $F '
s = s.replace("diag_q   <= 8\x27h0;", "diag_q   <= 8\x27hff;")'
mutate "diagnostic register write-only" $F '
s = s.replace("DEV_DIAG:   dout = {diag_q, 24\x27h0};", "DEV_DIAG:   dout = 32\x27h0;")'
mutate "printer port registers not answered" $F '
s = s.replace("DEV_FCR, DEV_FVR, DEV_LPT, DEV_LPTREG: dout_oe", "DEV_FCR, DEV_FVR, DEV_LPT: dout_oe")'
mutate "printer port register writes the latch" $F '
s = s.replace("if (w8 && dev == DEV_LPT)    lpt_q", "if (w8 && (dev == DEV_LPT || dev == DEV_LPTREG))    lpt_q")'
mutate "printer latch bit 0 stuck" $F '
s = s.replace("lpt_q  <= din[31:24];", "lpt_q  <= din[31:24] & 8\x27hfe;")'
mutate "8-bit registers written from D23..16" $F '
s = s.replace("wire w8  = cs && wr && be[3];", "wire w8  = cs && wr && (be[3] || be[2]);")'
mutate "FVR and FCR crossed" $F '
s = s.replace("if (w8 && dev == DEV_FCR)    fcr_q", "if (w8 && dev == DEV_FVR)    fcr_q")
s = s.replace("if (w8 && dev == DEV_FVR)    fvr_q", "if (w8 && dev == DEV_FCR)    fvr_q")'

# ---- memory errors ----
mutate "parity errors latched without CHECK" $F '
s = s.replace("wire me_take = perr && me_check && !me_intr;", "wire me_take = perr && !me_intr;")'
mutate "CPU bus error without CHECK" $F '
s = s.replace("assign cpu_berr = perr && me_check && !perr_dvma;", "assign cpu_berr = perr && !perr_dvma;")'
mutate "a second error overwrites a frozen one" $F '
s = s.replace("wire me_take = perr && me_check && !me_intr;", "wire me_take = perr && me_check;")'
mutate "lane nibble active high" $F '
s = s.replace("me_intr ? ~me_lanes : 4\x27h0", "me_intr ? me_lanes : 4\x27h0")'
mutate "lane nibble 0xf with nothing latched" $F '
s = s.replace("me_intr ? ~me_lanes : 4\x27h0", "~me_lanes")'
mutate "lane nibble bit order reversed" $F '
s = s.replace("me_lanes <= perr_lanes;", "me_lanes <= {perr_lanes[0], perr_lanes[1], perr_lanes[2], perr_lanes[3]};")'
mutate "unfreeze from any byte of the address register" $F '
s = s.replace("(cs && wr && dev == DEV_MEADDR && be[3])", "(cs && wr && dev == DEV_MEADDR)")'
mutate "clearing CHECK does not clear the error" $F '
s = s.replace(" ||\n                    (cs && wr && dev == DEV_MECTL && be[3] && !din[28]);", ";")'
mutate "any control write clears the error" $F '
s = s.replace("(cs && wr && dev == DEV_MECTL && be[3] && !din[28])", "(cs && wr && dev == DEV_MECTL && be[3])")'
mutate "a CPU parity error raises level 7" $F '
s = s.replace("wire me_nmi = me_intr && me_iena && me_dvma;", "wire me_nmi = me_intr && me_iena;")'
mutate "a DVMA parity error is a CPU bus error" $F '
s = s.replace("assign cpu_berr = perr && me_check && !perr_dvma;", "assign cpu_berr = perr && me_check;")'
mutate "DVMA level 7 without IENA" $F '
s = s.replace("wire me_nmi = me_intr && me_iena && me_dvma;", "wire me_nmi = me_intr && me_dvma;")'
mutate "address register without the DVMA flag" $F '
s = s.replace("{me_dvma, 1\x27b0, me_addr}", "{2\x27b0, me_addr}")'
mutate "TEST and CHECK crossed" $F '
s = s.replace("me_test  <= din[29];\n                me_check <= din[28];", "me_test  <= din[28];\n                me_check <= din[29];")'

# ---- interrupts ----
mutate "clock flip-flop set while disabled" $F '
s = s.replace("            if (!int_q[5])                 ff5 <= 1\x27b0;\n            else if (tmr_tick)             ff5 <= 1\x27b1;", "            if (tmr_tick)                  ff5 <= 1\x27b1;\n            else if (!int_q[5])            ff5 <= 1\x27b0;")
s = s.replace("assign lvl[5] = ff5 && int_q[5];", "assign lvl[5] = ff5;")'
mutate "clock flip-flop not cleared by the acknowledge pulse" $F '
s = s.replace("            if (!int_q[5])                 ff5 <= 1\x27b0;\n            else if (tmr_tick)", "            if (tmr_tick && int_q[5])")
s = s.replace("assign lvl[5] = ff5 && int_q[5];", "assign lvl[5] = ff5;")'
mutate "level 7 clock enabled by bit 6" $F '
s = s.replace("if (!int_q[7])                 ff7", "if (!int_q[6])                 ff7")
s = s.replace("assign lvl[7] = (ff7 && int_q[7]) || me_nmi;", "assign lvl[7] = (ff7 && int_q[6]) || me_nmi;")'
mutate "soft interrupt 2 on level 1" $F '
s = s.replace("assign lvl[2] = int_q[2] || irq_esp;", "assign lvl[2] = irq_esp;")
s = s.replace("assign lvl[1] = int_q[1] || irq_lpt;", "assign lvl[1] = int_q[1] || int_q[2] || irq_lpt;")'
mutate "LANCE on level 2" $F '
s = s.replace("assign lvl[3] = int_q[3] || irq_le;", "assign lvl[3] = int_q[3];")
s = s.replace("assign lvl[2] = int_q[2] || irq_esp;", "assign lvl[2] = int_q[2] || irq_esp || irq_le;")'
mutate "FDC on level 5" $F '
s = s.replace("assign lvl[6] = irq_scc || irq_fdc;", "assign lvl[6] = irq_scc;")
s = s.replace("assign lvl[5] = ff5 && int_q[5];", "assign lvl[5] = (ff5 && int_q[5]) || irq_fdc;")'
mutate "master enable ignored" $F '
s = s.replace("        if (int_q[0]) begin\n            for", "        if (1\x27b1) begin\n            for")'
mutate "priority encoder takes the lowest level" $F '
s = s.replace("for (int i = 1; i <= 7; i++)", "for (int i = 7; i >= 1; i--)")'
mutate "timer period TIMER_DIV + 1" $F '
s = s.replace("tcnt <= (tcnt == TW\x27(TIMER_DIV - 1)) ? \x27\x270 : tcnt + 1\x27b1;".replace("\x27\x27", "\x27"), "tcnt <= (tcnt == TW\x27(TIMER_DIV)) ? \x270 : tcnt + 1\x27b1;")
s = s.replace("assign tmr_tick = tmr_en && tcnt == TW\x27(TIMER_DIV - 1);", "assign tmr_tick = tmr_en && tcnt == TW\x27(TIMER_DIV);")'
mutate "tick lasts as long as the count" $F '
s = s.replace("assign tmr_tick = tmr_en && tcnt == TW\x27(TIMER_DIV - 1);", "assign tmr_tick = tcnt == TW\x27(TIMER_DIV - 1);")'

# ---- interrupt acknowledge ----
mutate "every level autovectors" $F '
s = s.replace("assign avec     = iack && !(iack_lvl == 3\x27d6 && irq_fdc);", "assign avec     = iack;")'
mutate "level 6 never autovectors (the SCC vectored)" $F '
s = s.replace("assign avec     = iack && !(iack_lvl == 3\x27d6 && irq_fdc);", "assign avec     = iack && iack_lvl != 3\x27d6;")'
mutate "SCC answers before the FDC" $F '
s = s.replace("assign iack_fdc = iack && iack_lvl == 3\x27d6 && irq_fdc;", "assign iack_fdc = iack && iack_lvl == 3\x27d6 && irq_fdc && !irq_scc;")
s = s.replace("assign avec     = iack && !(iack_lvl == 3\x27d6 && irq_fdc);", "assign avec     = iack && !(iack_lvl == 3\x27d6 && irq_fdc && !irq_scc);")'
mutate "FVR not driven during its acknowledge" $F '
s = s.replace("        if (iack_fdc)\n            dout_oe = 1\x27b1;\n", "")'

# ---- the CPU port ----
mutate "dout_oe on writes" $F '
s = s.replace("DEV_FCR, DEV_FVR, DEV_LPT, DEV_LPTREG: dout_oe = cs && rd;", "DEV_FCR, DEV_FVR, DEV_LPT, DEV_LPTREG: dout_oe = cs;")'

mut_done
