# espdma.mk - the ESP DMA engine (rtl/sun3x_espdma) as sunchips_espdma.h.
# SPDX-License-Identifier: GPL-2.0-or-later
MODELS += sun3x_espdma
SHIMS  += espdma
TESTS  += test_espdma
SRC_sun3x_espdma := $(RTL)/sun3x_espdma/sun3x_espdma.sv
TOP_sun3x_espdma := sun3x_espdma
PAR_sun3x_espdma :=
