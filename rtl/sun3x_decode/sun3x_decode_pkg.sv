// sun3x_decode_pkg.sv - the device codes sun3x_decode puts out.
// The numbering is the C bridge's too (sunchips_sysregs.h); append, never
// renumber. Modules refer to them as sun3x_decode_pkg::DEV_* (yosys reads
// scoped package names but not `import`).
//
// SPDX-License-Identifier: GPL-2.0-or-later

package sun3x_decode_pkg;
    localparam logic [4:0] DEV_NONE   = 5'd0;
    localparam logic [4:0] DEV_RAM    = 5'd1;
    localparam logic [4:0] DEV_P4     = 5'd2;
    localparam logic [4:0] DEV_IOMMU  = 5'd3;
    localparam logic [4:0] DEV_ENA    = 5'd4;
    localparam logic [4:0] DEV_BER    = 5'd5;
    localparam logic [4:0] DEV_DIAG   = 5'd6;
    localparam logic [4:0] DEV_MECTL  = 5'd7;
    localparam logic [4:0] DEV_MEADDR = 5'd8;
    localparam logic [4:0] DEV_INTREG = 5'd9;
    localparam logic [4:0] DEV_ZS_KBD = 5'd10;
    localparam logic [4:0] DEV_ZS_TTY = 5'd11;
    localparam logic [4:0] DEV_PROM   = 5'd12;
    localparam logic [4:0] DEV_NVRAM  = 5'd13;
    localparam logic [4:0] DEV_LE     = 5'd14;
    localparam logic [4:0] DEV_ESP    = 5'd15;
    localparam logic [4:0] DEV_ESPDMA = 5'd16;
    localparam logic [4:0] DEV_FDC    = 5'd17;
    localparam logic [4:0] DEV_FCR    = 5'd18;
    localparam logic [4:0] DEV_FVR    = 5'd19;
    localparam logic [4:0] DEV_LPT    = 5'd20;
    localparam logic [4:0] DEV_LPTREG = 5'd21;
endpackage
