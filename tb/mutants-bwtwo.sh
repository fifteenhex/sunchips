#!/usr/bin/env bash
# mutants-bwtwo.sh - put frame buffer defects back; tb_bwtwo must fail on
# each.
#
# The defects a frame buffer model grows: the ID writable or wrong, the
# register or video memory decoded at the wrong offset, a mirror missing,
# pixels in the wrong bit order or polarity, a word fetched twice or
# skipped, the shifter a pixel out, sync a pixel or line out, video
# enable ignored, the interrupt at the wrong time, not held, cleared by
# the wrong write or not gated by its enable.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
. tb/mutlib.sh

MUT_TOP=bwtwo
MUT_TB=tb/tb_bwtwo.cpp
MUT_SRC="bwtwo/bwtwo.sv"
MUT_INC="bwtwo"
MUT_TOP_PARAMS="-GHACT=64 -GHFP=4 -GHSYNC=8 -GHBP=4 -GVACT=4 -GVFP=1 -GVSYNC=2 -GVBP=1"
F=bwtwo/bwtwo.sv
mut_init

# ---- the P4 register and decode ----
mutate "ID byte 1 reads 0 (as QEMU has it)" $F '
s = s.replace("{P4ID, 8\x27hff, 8\x27hff, ctl}", "{P4ID, 8\x27h00, 8\x27hff, ctl}")'
mutate "ID bytes writable" $F '
s = s.replace("{P4ID, 8\x27hff, 8\x27hff, ctl}", "{idw, 8\x27hff, 8\x27hff, ctl}")
s = s.replace("    logic video_en, int_en, int_pend;", "    logic video_en, int_en, int_pend;\n    logic [7:0] idw;\n    always_ff @(posedge clk) if (rst) idw <= P4ID; else if (cs && wr && p4reg && be[3]) idw <= din[31:24];")'
mutate "register decoded at 0x200000" $F '
s = s.replace("wire p4reg = addr[23:20] == 4\x27h3;", "wire p4reg = addr[23:20] == 4\x27h2;")'
mutate "register only at its base, not repeated" $F '
s = s.replace("wire p4reg = addr[23:20] == 4\x27h3;", "wire p4reg = addr[23:2] == 22\x27h0c0000;")'
mutate "video memory only 1 MB" $F '
s = s.replace("wire vram  = addr[23:21] == 3\x27b010;", "wire vram  = addr[23:20] == 4\x27h4;")'
mutate "video memory word address one bit high" $F '
s = s.replace("assign vram_addr = addr[VW+1:2];", "assign vram_addr = addr[VW+2:3];")'
mutate "everything else answers" $F '
s = s.replace("assign miss      = cs && !p4reg && !vram;", "assign miss      = 1\x27b0;")'
mutate "dout_oe on writes" $F '
s = s.replace("assign dout_oe = cs && rd && p4reg;", "assign dout_oe = cs && p4reg;")'
mutate "control byte written from any lane" $F '
s = s.replace("wire wctl = cs && wr && p4reg && be[0];", "wire wctl = cs && wr && p4reg;")'
mutate "video enable on D4" $F '
s = s.replace("video_en <= din[5];", "video_en <= din[4];")'
mutate "video_on stuck on" $F '
s = s.replace("assign video_on = video_en;", "assign video_on = 1\x27b1;")'
mutate "video_on is the interrupt enable" $F '
s = s.replace("assign video_on = video_en;", "assign video_on = int_en;")'
mutate "VTRACE reads 0" $F '
s = s.replace("spare[1], vtrace, int_pend", "spare[1], 1\x27b0, int_pend")'

# ---- the picture ----
mutate "pixels LSB first" $F '
s = s.replace("shift <= {cur[30:0], 1\x27b0};", "shift <= {1\x27b0, cur[31:1]};")
s = s.replace("!cur[31];", "!cur[0];")'
mutate "1 = white" $F '
s = s.replace("lum   <= active && video_en && !cur[31];", "lum   <= active && video_en && cur[31];")'
mutate "video enable ignored" $F '
s = s.replace("lum   <= active && video_en && !cur[31];", "lum   <= active && !cur[31];")'
mutate "a word shown for 31 pixels" $F '
s = s.replace("wire group = active && h[4:0] == 5\x27d0;", "wire group = active && (h[4:0] == 5\x27d0 || h[4:0] == 5\x27d31);")'
mutate "fetch pointer not advanced" $F '
s = s.replace("                wptr <= wptr + 1\x27b1;", "                wptr <= wptr;")'
mutate "word 0 prefetched only one pixel ahead" $F '
s = s.replace("wire frame_pre = pix_en && h == \x270 && v_last;", "wire frame_pre = pix_en && h_last && v_last;")'
mutate "next frame does not restart at word 0" $F '
s = s.replace("            if (frame_pre)\n                wptr <= VW\x27(1);\n            else if", "            if")'
mutate "fetch data taken the same clock" $F '
s = s.replace("            if (fetch_q)\n                buf_q <= fetch_data;", "            if (fetch)\n                buf_q <= fetch_data;")'
mutate "blank one pixel wide of the picture" $F '
s = s.replace("wire active = h < HW\x27(HACT) && v < YW\x27(VACT);", "wire active = h <= HW\x27(HACT) && v < YW\x27(VACT);")'
mutate "hsync a pixel early" $F '
s = s.replace("hsync <= h >= HW\x27(HACT + HFP) && h < HW\x27(HACT + HFP + HSYNC);", "hsync <= h >= HW\x27(HACT + HFP - 1) && h < HW\x27(HACT + HFP + HSYNC - 1);")'
mutate "hsync one pixel too long" $F '
s = s.replace("h < HW\x27(HACT + HFP + HSYNC);", "h <= HW\x27(HACT + HFP + HSYNC);")'
mutate "vsync a line early" $F '
s = s.replace("vsync <= v >= YW\x27(VACT + VFP) && v < YW\x27(VACT + VFP + VSYNC);", "vsync <= v >= YW\x27(VACT + VFP - 1) && v < YW\x27(VACT + VFP + VSYNC - 1);")'
mutate "line one pixel longer" $F '
s = s.replace("wire h_last = h == HW\x27(HTOT - 1);", "wire h_last = h == HW\x27(HTOT);")'

# ---- the interrupt ----
mutate "interrupt raised at the frame start" $F '
s = s.replace("wire vblank_start = pix_en && h_last && v == YW\x27(VACT - 1);", "wire vblank_start = pix_en && h_last && v_last;")'
mutate "interrupt raised while disabled" $F '
s = s.replace("else if (vblank_start && int_en)", "else if (vblank_start)")
s = s.replace("assign irq = int_pend && int_en;", "assign irq = int_pend;")'
mutate "irq not gated by its enable" $F '
s = s.replace("assign irq = int_pend && int_en;", "assign irq = int_pend;")'
mutate "interrupt cleared by writing 0 to D2" $F '
s = s.replace("if (wctl && din[2])", "if (wctl && !din[2])")'
mutate "interrupt a pulse, not held" $F '
s = s.replace("            if (wctl && din[2])\n                int_pend <= 1\x27b0;\n            else if (vblank_start && int_en)\n                int_pend <= 1\x27b1;", "            int_pend <= vblank_start && int_en;")'
mutate "pending lost when disabled" $F '
s = s.replace("            if (wctl && din[2])", "            if (wctl && (din[2] || !din[1]))")'

mut_done
