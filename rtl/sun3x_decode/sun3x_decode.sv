// sun3x_decode.sv - the Sun-3/80 physical address decode.
//
// Combinational: a physical address and function code in, which device
// answers and with what port size out. The 68030 sizes its own cycles
// from the port size (DSACK), so a host or CPU model does the dynamic
// bus sizing: an 8-bit port is on D31..24, a 16-bit port on D31..16.
//
// The map (doc/sun3x.md "Memory map"; the 3/80 boot PROM's own table of
// physical addresses at PROM 0xfefe1500..0xfefe1730 and NetBSD
// sun3x/obio.h):
//
//   0x00000000-0x3fffffff  main memory (the board decides what is fitted)
//   0x50000000-0x50ffffff  P4 device space (the P4 card answers or not)
//   0x60xxxxxx             I/O mapper descriptor table (8 KiB, mirrored)
//   0x61xxxxxx             system registers, one per 1 KiB slot (A12..10):
//                            0 enable  1 bus error  2 diagnostic
//                            3 (3/470 IDPROM: nothing on a 3/80)
//                            4 memory error, A2 = 0 control, 1 address
//                            5 interrupt   6, 7 nothing
//   0x62xxxxxx             Z8530s: A13 = 0 keyboard/mouse, 1 ttya/ttyb
//   0x63xxxxxx             boot PROM
//   0x64xxxxxx             MK48T02 (EEPROM, IDPROM and clock in one)
//   0x65xxxxxx             A13 = 1 LANCE; A13 = 0 (3/470 Intel) nothing
//   0x66xxxxxx             A12 = 0 ESP (53C90), 1 its DMA engine
//   0x6exxxxxx             A11..10: 0 82077 FDC, 1 FDC control, 2 FDC vector
//   0x6f00003c             printer port data latch (A1..A0 ignored)
//   0x6f000000-0x6f00003b  the printer port's other registers: the PROM
//                          writes 0x6f000030 at reset and in its level 1
//                          interrupt test (0xfefe7248, 0xfefe85d4) with
//                          no bus error handler of its own, and its
//                          monitor writes 0x6f000000 (0xfefe0c18)
//
// BOOT STATE (enable register bit 15 clear, the state after reset):
// every supervisor program fetch (FC 6) goes to the PROM whatever its
// address -- the Sun-3 architecture's EN.BOOT rule, which is what lets
// the 68030 take its reset vector from address 0 and run the PROM at
// 0xfefe0228 with the MMU off. That the 3/80 does it this way is
// unverified (doc/sun3x.md).
//
// FC 7 (CPU space: interrupt acknowledge, coprocessor) is not a memory
// access; `cpusp` says so and `miss` stays low.
//
// Everything else misses, and a missing cycle times out into a bus
// error (the host or the system registers latch TIMEOUT). Which address
// bits each device ignores (the mirrors) is unverified; this decode
// ignores every bit it does not name.
//
// SPDX-License-Identifier: GPL-2.0-or-later

`default_nettype none

module sun3x_decode
(
    input  var logic [31:2] addr,   // byte address bits 31..2
    input  var logic [2:0]  fc,
    input  var logic        boot,
    output var logic [4:0]  dev,
    output var logic [1:0]  port,   // 0: 8-bit, 1: 16-bit, 2: 32-bit
    output var logic        miss,
    output var logic        cpusp
);
    // device codes (sun3x_decode_pkg)
    localparam logic [4:0] DEV_NONE   = sun3x_decode_pkg::DEV_NONE;
    localparam logic [4:0] DEV_RAM    = sun3x_decode_pkg::DEV_RAM;
    localparam logic [4:0] DEV_P4     = sun3x_decode_pkg::DEV_P4;
    localparam logic [4:0] DEV_IOMMU  = sun3x_decode_pkg::DEV_IOMMU;
    localparam logic [4:0] DEV_ENA    = sun3x_decode_pkg::DEV_ENA;
    localparam logic [4:0] DEV_BER    = sun3x_decode_pkg::DEV_BER;
    localparam logic [4:0] DEV_DIAG   = sun3x_decode_pkg::DEV_DIAG;
    localparam logic [4:0] DEV_MECTL  = sun3x_decode_pkg::DEV_MECTL;
    localparam logic [4:0] DEV_MEADDR = sun3x_decode_pkg::DEV_MEADDR;
    localparam logic [4:0] DEV_INTREG = sun3x_decode_pkg::DEV_INTREG;
    localparam logic [4:0] DEV_ZS_KBD = sun3x_decode_pkg::DEV_ZS_KBD;
    localparam logic [4:0] DEV_ZS_TTY = sun3x_decode_pkg::DEV_ZS_TTY;
    localparam logic [4:0] DEV_PROM   = sun3x_decode_pkg::DEV_PROM;
    localparam logic [4:0] DEV_NVRAM  = sun3x_decode_pkg::DEV_NVRAM;
    localparam logic [4:0] DEV_LE     = sun3x_decode_pkg::DEV_LE;
    localparam logic [4:0] DEV_ESP    = sun3x_decode_pkg::DEV_ESP;
    localparam logic [4:0] DEV_ESPDMA = sun3x_decode_pkg::DEV_ESPDMA;
    localparam logic [4:0] DEV_FDC    = sun3x_decode_pkg::DEV_FDC;
    localparam logic [4:0] DEV_FCR    = sun3x_decode_pkg::DEV_FCR;
    localparam logic [4:0] DEV_FVR    = sun3x_decode_pkg::DEV_FVR;
    localparam logic [4:0] DEV_LPT    = sun3x_decode_pkg::DEV_LPT;
    localparam logic [4:0] DEV_LPTREG = sun3x_decode_pkg::DEV_LPTREG;
    always_comb begin
        dev = DEV_NONE;
        if (fc == 3'd7)
            dev = DEV_NONE;
        else if (boot && fc == 3'd6)
            dev = DEV_PROM;
        else if (addr[31:30] == 2'b00)
            dev = DEV_RAM;
        else case (addr[31:24])
            8'h50: dev = DEV_P4;
            8'h60: dev = DEV_IOMMU;
            8'h61: case (addr[12:10])
                3'd0: dev = DEV_ENA;
                3'd1: dev = DEV_BER;
                3'd2: dev = DEV_DIAG;
                3'd4: dev = addr[2] ? DEV_MEADDR : DEV_MECTL;
                3'd5: dev = DEV_INTREG;
                default: dev = DEV_NONE;
            endcase
            8'h62: dev = addr[13] ? DEV_ZS_TTY : DEV_ZS_KBD;
            8'h63: dev = DEV_PROM;
            8'h64: dev = DEV_NVRAM;
            8'h65: dev = addr[13] ? DEV_LE : DEV_NONE;
            8'h66: dev = addr[12] ? DEV_ESPDMA : DEV_ESP;
            8'h6e: case (addr[11:10])
                2'd0: dev = DEV_FDC;
                2'd1: dev = DEV_FCR;
                2'd2: dev = DEV_FVR;
                default: dev = DEV_NONE;
            endcase
            8'h6f: dev = (addr[23:6] == 18'h0) ? ((addr[5:2] == 4'hf) ? DEV_LPT : DEV_LPTREG) : DEV_NONE;
            default: dev = DEV_NONE;
        endcase
    end

    always_comb begin
        case (dev)
            DEV_RAM, DEV_P4, DEV_IOMMU, DEV_MEADDR, DEV_ESPDMA: port = 2'd2;
            DEV_ENA, DEV_LE:                                    port = 2'd1;
            default:                                            port = 2'd0;
        endcase
    end

    assign cpusp = fc == 3'd7;
    assign miss  = dev == DEV_NONE && !cpusp;
endmodule

`default_nettype wire
