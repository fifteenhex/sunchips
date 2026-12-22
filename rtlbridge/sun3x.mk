# sun3x.mk - the address decode and system registers (rtl/sun3x_decode,
# rtl/sun3x_sysregs) as sunchips_sun3x.h. The clock interrupt source is
# built with TIMER_DIV = 1: the host calls sunchips_sun3x_clock() once per
# clock interrupt period (100 Hz on a 3/80).
# SPDX-License-Identifier: GPL-2.0-or-later
MODELS += sun3x_decode sun3x_sysregs
SHIMS  += sun3x
TESTS  += test_sun3x
SRC_sun3x_decode  := $(RTL)/sun3x_decode/sun3x_decode_pkg.sv $(RTL)/sun3x_decode/sun3x_decode.sv
TOP_sun3x_decode  := sun3x_decode
PAR_sun3x_decode  :=
SRC_sun3x_sysregs := $(RTL)/sun3x_decode/sun3x_decode_pkg.sv $(RTL)/sun3x_sysregs/sun3x_sysregs.sv
TOP_sun3x_sysregs := sun3x_sysregs
PAR_sun3x_sysregs := -GTIMER_DIV=1
