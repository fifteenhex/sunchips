// sun3x_iommu.sv - the Sun-3/80 DVMA I/O mapper ("IOMAPPER").
//
// A table of 2048 page descriptors, one per 8 KiB page of the 24-bit DVMA
// space, that the CPU reads and writes as ordinary memory at physical
// 0x60000000 and that translates every DVMA address a device (LANCE, the
// ESP's DMA engine) puts out into a physical system-bus address. See
// doc/sun3x.md "I/O mapper" for the sources of every statement here.
//
// Descriptor (NetBSD sun3x/iommu.h; Linux arch/m68k/sun3x/dvma.c):
//
//   31            13 12      7   6    5   4   3   2    1  0
//   | page address  | unused | CI | BX | M | U | WP | DT  |
//
//   DT 01 valid, 00 invalid, 1x an invalid code. WP refuses device
//   writes. CI and BX are hints to system caches the 3/80 does not have.
//
// IMPLEMENTED BITS. The 3/80 boot PROM's I/O Mapper RAM test writes a
// walking one through every descriptor and compares what it reads back
// under the mask 0x03ffe007 (PROM 0xfefe7b10, 0xfefe7b1a: `andil
// #0x03ffe007`), i.e. page address bits 25..13 plus WP and DT, and Linux
// masks the page address with 0x03ffe000: a 3/80 maps 64 MiB of physical
// memory for DVMA. That mask is the parameter PDE_MASK; bits outside it
// are not stored and read as 0 (what they read as on a real board is
// unverified). NetBSD writes all of 31..13. (The PROM's reset code uses a
// narrower 0x01ffe007 for its own sentinel, PROM 0xfefe0268; the test is
// the one that says which bits exist: an earlier version of this block
// took the reset code's mask and the PROM's own test failed on bit 25.)
//
// Reset does not clear the table: it is memory (unverified).
//
// THE CPU PORT is a 32-bit port (byte lanes be[3] = D31..24 = the byte
// at offset 0, big-endian), one access per clock with `cs` and `rd`/`wr`;
// `index` is address bits 12..2. dout is combinational and dout_oe comes
// from the same decode.
//
// THE TRANSLATION PORT: `xreq` with `dva` and `xwrite` for one clock; one
// clock later `xdone` pulses with the result: `pa` (page address from the
// descriptor, offset from the DVMA address), `xerr` and `xcause`:
//   0 ok, 1 invalid descriptor (DT 00), 2 invalid code (DT 1x),
//   3 write to a write-protected page.
// U and M are not updated by translation (unverified: NetBSD says they
// are "set when the cpu has accessed/modified the page"; nothing reads
// them, and under the PROM mask they are not stored at all).
//
// SPDX-License-Identifier: GPL-2.0-or-later

`default_nettype none

module sun3x_iommu #(
    parameter int          NENT     = 2048,
    parameter logic [31:0] PDE_MASK = 32'h03ffe007
) (
    input  var logic        clk,
    input  var logic        rst,

    // CPU port: the descriptor table at 0x60000000
    input  var logic        cs,
    input  var logic        rd,
    input  var logic        wr,
    input  var logic [10:0] index,
    input  var logic [3:0]  be,
    input  var logic [31:0] din,
    output var logic [31:0] dout,
    output var logic        dout_oe,

    // translation port
    input  var logic        xreq,
    input  var logic [23:0] dva,
    input  var logic        xwrite,
    output var logic        xdone,
    output var logic [31:0] pa,
    output var logic        xerr,
    output var logic [1:0]  xcause,
    output var logic        xci,
    output var logic        xbx
);
    localparam int IW = $clog2(NENT);

    logic [31:0] table_q [NENT];

    wire [IW-1:0] cpu_i = index[IW-1:0];
    wire [IW-1:0] dva_i = dva[13 +: IW];

    wire [31:0] lane_mask = {{8{be[3]}}, {8{be[2]}}, {8{be[1]}}, {8{be[0]}}};

    always_ff @(posedge clk) begin
        if (cs && wr)
            table_q[cpu_i] <= ((table_q[cpu_i] & ~lane_mask) | (din & lane_mask)) & PDE_MASK;
    end

    assign dout    = (cs && rd) ? table_q[cpu_i] : 32'h0;
    assign dout_oe = cs && rd;

    // ---- translation ----
    wire [31:0] pde = table_q[dva_i];
    // U, M and bits 12..7 carry nothing a translation uses
    wire        unused_pde = &{1'b0, pde[12:7], pde[4:3]};
    logic [1:0] cause_n;
    always_comb begin
        if (pde[1:0] == 2'b00)
            cause_n = 2'd1;
        else if (pde[1])
            cause_n = 2'd2;
        else if (xwrite && pde[2])
            cause_n = 2'd3;
        else
            cause_n = 2'd0;
    end

    always_ff @(posedge clk) begin
        if (rst) begin
            xdone  <= 1'b0;
            pa     <= 32'h0;
            xerr   <= 1'b0;
            xcause <= 2'd0;
            xci    <= 1'b0;
            xbx    <= 1'b0;
        end else begin
            xdone <= xreq;
            if (xreq) begin
                pa     <= {pde[31:13], dva[12:0]};
                xerr   <= cause_n != 2'd0;
                xcause <= cause_n;
                xci    <= pde[6];
                xbx    <= pde[5];
            end
        end
    end
endmodule

`default_nettype wire
