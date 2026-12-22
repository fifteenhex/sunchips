# bwtwo.mk - the P4 monochrome frame buffer (rtl/bwtwo) as sunchips_bwtwo.h,
# built twice: 1152x900 (P4 ID 0x01) and 1600x1280 (P4 ID 0x00).
# SPDX-License-Identifier: GPL-2.0-or-later
MODELS += bwtwo bwtwo_hires
SHIMS  += bwtwo
TESTS  += test_bwtwo
SRC_bwtwo       := $(RTL)/bwtwo/bwtwo.sv
TOP_bwtwo       := bwtwo
PAR_bwtwo       :=
SRC_bwtwo_hires := $(RTL)/bwtwo/bwtwo.sv
TOP_bwtwo_hires := bwtwo
PAR_bwtwo_hires := -GP4ID=0 -GHACT=1600 -GVACT=1280
