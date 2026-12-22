# Sun P4 monochrome frame buffer (bwtwo). SPDX-License-Identifier: GPL-2.0-or-later
BLOCKS += bwtwo
SRC_bwtwo    := $(COMMON) rtl/bwtwo/bwtwo.sv
PARAMS_bwtwo := -GHACT=64 -GHFP=4 -GHSYNC=8 -GHBP=4 -GVACT=4 -GVFP=1 -GVSYNC=2 -GVBP=1
# the full 1152x900 timing for `make area`
AREA_ONLY += bwtwo_full
SRC_bwtwo_full := $(SRC_bwtwo)
TOP_bwtwo_full := bwtwo
