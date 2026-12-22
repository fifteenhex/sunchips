// sun3x_decode_pkg.sv - the device codes sun3x_decode puts out.
// The numbering is the C bridge's too (sunchips_sysregs.h); append, never
// renumber.
//
// SPDX-License-Identifier: GPL-2.0-or-later

package sun3x_decode_pkg;
    typedef enum logic [4:0] {
        DEV_NONE   = 5'd0,
        DEV_RAM    = 5'd1,
        DEV_P4     = 5'd2,
        DEV_IOMMU  = 5'd3,
        DEV_ENA    = 5'd4,
        DEV_BER    = 5'd5,
        DEV_DIAG   = 5'd6,
        DEV_MECTL  = 5'd7,
        DEV_MEADDR = 5'd8,
        DEV_INTREG = 5'd9,
        DEV_ZS_KBD = 5'd10,
        DEV_ZS_TTY = 5'd11,
        DEV_PROM   = 5'd12,
        DEV_NVRAM  = 5'd13,
        DEV_LE     = 5'd14,
        DEV_ESP    = 5'd15,
        DEV_ESPDMA = 5'd16,
        DEV_FDC    = 5'd17,
        DEV_FCR    = 5'd18,
        DEV_FVR    = 5'd19,
        DEV_LPT    = 5'd20
    } dev_e;
endpackage
