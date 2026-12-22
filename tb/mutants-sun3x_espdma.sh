#!/usr/bin/env bash
# mutants-sun3x_espdma.sh - put ESP DMA engine defects back;
# tb_sun3x_espdma must fail on each.
#
# The defects this engine grows: a revision ID that is not 0, the ESP's
# reset inverted or ignored, INT_PEND latched instead of live, INT_EN
# ignored, the error not reaching the CPU or not cleared by FLUSH, the
# packer's lanes or its count wrong, a full longword not written, DRAIN
# ignored, a partial longword written whole, the transfer direction
# inverted, EN_DMA ignored, R_PEND missing, ADDR stepping wrong, a read
# fetching the wrong longword, BCNT counting or wider than 24 bits, and
# a later revision's bit stored.
#
# SPDX-License-Identifier: GPL-2.0-or-later
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
. tb/mutlib.sh

MUT_TOP=sun3x_espdma
MUT_TB=tb/tb_sun3x_espdma.cpp
MUT_SRC="sun3x_espdma/sun3x_espdma.sv"
MUT_INC="sun3x_espdma"
F=sun3x_espdma/sun3x_espdma.sv
mut_init

mutate "revision 1 in DEV_ID" $F '
s = s.replace("parameter logic [3:0] REV = 4\x27h0", "parameter logic [3:0] REV = 4\x27h8")'
mutate "ESP reset inverted" $F '
s = s.replace("assign esp_reset   = reset_q;", "assign esp_reset   = !reset_q;")'
mutate "ESP reset not driven" $F '
s = s.replace("assign esp_reset   = reset_q;", "assign esp_reset   = 1\x27b0;")'
mutate "INT_PEND not the ESP line" $F '
s = s.replace("err_pend, esp_int};", "err_pend, 1\x27b0};")'
mutate "INT_EN ignored" $F '
s = s.replace("assign irq = int_en && (esp_int || err_pend);", "assign irq = esp_int || err_pend;")'
mutate "an error does not interrupt" $F '
s = s.replace("assign irq = int_en && (esp_int || err_pend);", "assign irq = int_en && esp_int;")'
mutate "FLUSH leaves ERR_PEND" $F '
s = s.replace("                pcnt <= \x270;\n                err_pend <= 1\x27b0;", "                pcnt <= \x270;")'
mutate "FLUSH leaves the packed bytes" $F '
s = s.replace("            if (do_flush) begin\n                pcnt <= \x270;", "            if (do_flush) begin")'
mutate "FLUSH on the DRAIN bit" $F '
s = s.replace("wire do_flush = csr_wr && be[0] && din[5];", "wire do_flush = csr_wr && be[0] && din[6];")'
mutate "packer lanes reversed" $F '
s = s.replace("pbuf[31 - 8 * wlane -: 8] <= esp_rdata;", "pbuf[8 * wlane +: 8] <= esp_rdata;")'
mutate "packer ignores the start offset" $F '
s = s.replace("wire [1:0] wlane = off + pcnt[1:0];", "wire [1:0] wlane = pcnt[1:0];")'
mutate "PACKCNT off by one" $F '
s = s.replace("(pcnt == 3\x27d4) ? 2\x27d3 : pcnt[1:0];", "(pcnt == 3\x27d4) ? 2\x27d3 : pcnt[1:0] - 2\x27d1;")'
mutate "PACKCNT in the wrong bits" $F '
s = s.replace("int_en, packcnt, err_pend, esp_int};", "int_en, 2\x27d0, err_pend, esp_int};")'
mutate "a full longword is not written" $F '
s = s.replace("(pcnt == 3\x27d4 || 3\x27(off) + pcnt == 3\x27d4 || drain_pend)", "(drain_pend)")'
mutate "DRAIN ignored" $F '
s = s.replace("if (do_drain && write_q && pcnt != 3\x27d0) drain_pend <= 1\x27b1;", "")'
mutate "a partial longword written whole" $F '
s = s.replace("mn     <= want_wr ? pcnt : 3\x27d4 - 3\x27(off);", "mn     <= want_wr ? 3\x27d4 : 3\x27d4 - 3\x27(off);")'
mutate "direction inverted to the ESP" $F '
s = s.replace("assign esp_dack_rw = write_q;", "assign esp_dack_rw = !write_q;")'
mutate "EN_DMA ignored" $F '
s = s.replace("wire take_w = en_dma && write_q", "wire take_w = write_q")'
mutate "EN_DMA ignored for reads" $F '
s = s.replace("wire want_rd = !mbusy && en_dma &&", "wire want_rd = !mbusy &&")'
mutate "R_PEND never set" $F '
s = s.replace("mbusy && !mwrite, en_dma", "1\x27b0, en_dma")'
mutate "R_PEND set by writes too" $F '
s = s.replace("mbusy && !mwrite, en_dma", "mbusy, en_dma")'
mutate "ADDR not advanced by a write" $F '
s = s.replace("addr_q[23:0] <= addr_q[23:0] + 24\x27(mn);", "addr_q[23:0] <= addr_q[23:0];")'
mutate "ADDR not advanced per byte read" $F '
s = s.replace("                    addr_q[23:0] <= addr_q[23:0] + 24\x27d1;\n", "")'
mutate "a read takes the wrong lane" $F '
s = s.replace("wire [1:0] rlane = off;", "wire [1:0] rlane = off + 2\x27d1;")'
mutate "a read fetches a whole longword count" $F '
s = s.replace("mn     <= want_wr ? pcnt : 3\x27d4 - 3\x27(off);", "mn     <= want_wr ? pcnt : 3\x27d4;")'
mutate "a DVMA error ignored" $F '
s = s.replace("if (!mdrop) err_pend <= 1\x27b1;", "begin end")'
mutate "BCNT keeps 32 bits" $F '
s = s.replace("2\x27d2: dout = {8\x27h0, bcnt_q};", "2\x27d2: dout = {8\x27hff, bcnt_q};")'
mutate "TEST not stored" $F '
s = s.replace("default: dout = test_q;", "default: dout = 32\x27h0;")'
mutate "EN_CNT stored" $F '
s = s.replace("wire [31:0] csr = {REV, 17\x27d0,", "wire [31:0] csr = {REV, 14\x27d0, write_q, 2\x27d0,")'
mutate "CSR byte lanes ignored" $F '
s = s.replace("                if (be[1]) begin\n                    write_q <= din[8];", "                begin\n                    write_q <= din[8];")'
mut_done
