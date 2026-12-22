# Sun-3/80 system registers and interrupt glue. SPDX-License-Identifier: GPL-2.0-or-later
BLOCKS += sun3x_sysregs
SRC_sun3x_sysregs    := $(COMMON) rtl/sun3x_decode/sun3x_decode_pkg.sv rtl/sun3x_sysregs/sun3x_sysregs.sv
PARAMS_sun3x_sysregs := -GTIMER_DIV=8
