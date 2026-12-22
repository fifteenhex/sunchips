#!/usr/bin/env bash
# mutants-sun3x_iommu.sh - put I/O mapper defects back; tb_sun3x_iommu must
# fail on each.
#
# The defects an I/O mapper model grows: storing bits the PROM masks off
# (or losing ones it keeps), clearing the table on reset, the page index
# taken from the wrong DVMA bits, the offset taken from the descriptor,
# an invalid code treated as valid, write protection ignored or applied
# to reads, the cause priority crossed, byte lanes swapped, and a result
# one clock early, late or held.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
. tb/mutlib.sh

MUT_TOP=sun3x_iommu
MUT_TB=tb/tb_sun3x_iommu.cpp
MUT_SRC="sun3x_iommu/sun3x_iommu.sv"
MUT_INC="sun3x_iommu"
F=sun3x_iommu/sun3x_iommu.sv
mut_init

# ---- storage ----
mutate "every bit stored (no PDE mask)" $F '
s = s.replace("& PDE_MASK;", ";")'
mutate "PDE mask without page address bit 25 (the reset code's mask)" $F '
s = s.replace("32\x27h03ffe007", "32\x27h01ffe007")'
mutate "PDE mask without page address bit 24" $F '
s = s.replace("32\x27h03ffe007", "32\x27h02ffe007")'
mutate "PDE mask keeps CI and BX" $F '
s = s.replace("32\x27h03ffe007", "32\x27h03ffe067")'
mutate "PDE mask without write protect" $F '
s = s.replace("32\x27h03ffe007", "32\x27h03ffe003")'
mutate "reset clears descriptor 0" $F '
s = s.replace("        if (cs && wr)\n            table_q[cpu_i]", "        if (rst)\n            table_q[0] <= 32\x27h0;\n        else if (cs && wr)\n            table_q[cpu_i]")'
mutate "byte lanes reversed" $F '
s = s.replace("{{8{be[3]}}, {8{be[2]}}, {8{be[1]}}, {8{be[0]}}}", "{{8{be[0]}}, {8{be[1]}}, {8{be[2]}}, {8{be[3]}}}")'
mutate "a write replaces the whole word whatever the lanes" $F '
s = s.replace("((table_q[cpu_i] & ~lane_mask) | (din & lane_mask)) & PDE_MASK", "din & PDE_MASK")'
mutate "CPU index one bit short (1024 entries)" $F '
s = s.replace("wire [IW-1:0] cpu_i = index[IW-1:0];", "wire [IW-1:0] cpu_i = {1\x27b0, index[IW-2:0]};")'

# ---- CPU port ----
mutate "dout_oe on writes too" $F '
s = s.replace("assign dout_oe = cs && rd;", "assign dout_oe = cs;")'
mutate "dout_oe without cs" $F '
s = s.replace("assign dout_oe = cs && rd;", "assign dout_oe = rd;")'

# ---- translation ----
mutate "page index from DVMA bits 22..12" $F '
s = s.replace("wire [IW-1:0] dva_i = dva[13 +: IW];", "wire [IW-1:0] dva_i = dva[12 +: IW];")'
mutate "offset bit 12 from the descriptor" $F '
s = s.replace("pa     <= {pde[31:13], dva[12:0]};", "pa     <= {pde[31:12], dva[11:0]};")'
mutate "DT 1x treated as valid" $F '
s = s.replace("        else if (pde[1])\n            cause_n = 2\x27d2;\n", "")'
mutate "DT 11 valid, only 10 refused" $F '
s = s.replace("else if (pde[1])", "else if (pde[1:0] == 2\x27b10)")'
mutate "write protect ignored" $F '
s = s.replace("else if (xwrite && pde[2])", "else if (1\x27b0)")'
mutate "write protect refuses reads too" $F '
s = s.replace("else if (xwrite && pde[2])", "else if (pde[2])")'
mutate "write protect checked before validity" $F '
s = s.replace("""        if (pde[1:0] == 2\x27b00)
            cause_n = 2\x27d1;""", """        if (xwrite && pde[2])
            cause_n = 2\x27d3;
        else if (pde[1:0] == 2\x27b00)
            cause_n = 2\x27d1;""")'
mutate "xerr set on success" $F '
s = s.replace("xerr   <= cause_n != 2\x27d0;", "xerr   <= 1\x27b1;")'
mutate "xdone held high" $F '
s = s.replace("xdone <= xreq;", "xdone <= xreq || xdone;")'
mutate "xdone combinational" $F '
s = s.replace("            xdone <= xreq;\n", "")
s = s.replace("    output var logic        xdone,", "    output var logic        xdone_q,")
s = s.replace("xdone  <= 1\x27b0;", "xdone_q <= 1\x27b0;")
s = s.replace("endmodule", "    assign xdone = xreq;\nendmodule")
s = s.replace("    output var logic        xdone_q,", "    output var logic        xdone,\n    output var logic        xdone_q,")'
mutate "result not held: pa cleared when idle" $F '
s = s.replace("""            if (xreq) begin
                pa     <= {pde[31:13], dva[12:0]};""", """            if (!xreq) pa <= 32\x27h0;
            if (xreq) begin
                pa     <= {pde[31:13], dva[12:0]};""")'
mutate "CI reported from the DT bit" $F '
s = s.replace("xci    <= pde[6];", "xci    <= pde[0];")'

mut_done
