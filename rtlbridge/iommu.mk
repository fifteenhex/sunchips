# iommu.mk - the I/O mapper (rtl/sun3x_iommu) as sunchips_iommu.h.
# SPDX-License-Identifier: GPL-2.0-or-later
MODELS += sun3x_iommu
SHIMS  += iommu
TESTS  += test_iommu
SRC_sun3x_iommu := $(RTL)/sun3x_iommu/sun3x_iommu.sv
TOP_sun3x_iommu := sun3x_iommu
PAR_sun3x_iommu :=
