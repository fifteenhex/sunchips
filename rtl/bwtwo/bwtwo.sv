// bwtwo.sv - Sun's P4 monochrome frame buffer (the 3/80's "bwtwo", the
// MG3/MG4 card, 501-1402): the P4 register, the address decode of the
// card's slice of P4 device space, and the video timing and shifter.
//
// The video RAM itself is memory, not Sun logic: the core says which
// accesses are for it (`vram_sel`, `vram_addr`) and fetches display words
// through its own port, and the board or a testbench holds the bits.
//
// P4 DEVICE SPACE (Sun P4 Bus Specification rev 1.0, "P4 Video
// Architecture" App. B; offsets within the 16 MB space, which the 3/80
// puts at physical 0x50000000):
//
//   0x300000-0x3fffff  the P4 register (32 bits; repeats in its 1 MB)
//   0x400000-0x5fffff  video memory (128 KiB, or 256 KiB for 1600x1280,
//                      repeating through the 2 MB)
//   anything else      no response: the P4 master times out
//
// THE P4 REGISTER (App. B):
//   D31..24  ID, read only: 0x01 for 1152x900, 0x00 for 1600x1280
//   D23..16  ID, reads 0xff     D15..8  unused, reads 0xff
//   D7..0    5 video enable (r/w), 2 interrupt pending (reads 1 when one
//            has occurred; writing 1 clears it), 1 interrupt enable (r/w)
//   NetBSD's p4reg.h names the other bits of D7..0 (7 DIAG, 6
//   READBACKCLR, 4 SYNC, 3 VTRACE, 0 FIRSTHALF/RESET). 3 is modelled as
//   the vertical retrace status, read only; 7, 6, 4 and 0 are stored and
//   do nothing (doc/bwtwo.md: unverified).
//
// THE PICTURE (App. B): bit 31 of word 0 is the top left pixel, words run
// left to right then down, a 1 is black. `lum` is 1 for a lit (white)
// pixel; with video disabled the screen is dark.
//
// TIMING: one pixel per `pix_en` (as often as every clock). HACT x VACT visible; the porch and sync
// widths are parameters whose defaults are unverified, chosen so the
// totals (1504 x 937) give the 62 kHz and 66 Hz the FE handbook lists for
// this card from its 92.94 MHz oscillator. Every video output is
// registered, one pixel after the counter position it belongs to.
//
// THE INTERRUPT (P4.INT_, `irq`): pending is set at the first pixel of
// vertical blanking while the enable bit is set, and held until written
// clear; `irq` is pending AND enabled.
//
// SPDX-License-Identifier: GPL-2.0-or-later

`default_nettype none

module bwtwo #(
    parameter logic [7:0] P4ID  = 8'h01,
    parameter int         HACT  = 1152,
    parameter int         HFP   = 40,
    parameter int         HSYNC = 128,
    parameter int         HBP   = 184,
    parameter int         VACT  = 900,
    parameter int         VFP   = 2,
    parameter int         VSYNC = 4,
    parameter int         VBP   = 31,
    parameter int         VW    = (P4ID == 8'h00) ? 16 : 15   // VRAM word address bits
) (
    input  var logic          clk,
    input  var logic          rst,

    // P4 slave: an access to the card's P4 device space
    input  var logic          cs,
    input  var logic          rd,
    input  var logic          wr,
    input  var logic [23:2]   addr,
    input  var logic [3:0]    be,
    input  var logic [31:0]   din,
    output var logic [31:0]   dout,
    output var logic          dout_oe,
    output var logic          vram_sel,
    output var logic [VW-1:0] vram_addr,
    output var logic          miss,

    // video memory port: fetch_data is the word at fetch_addr, the clock
    // after fetch
    output var logic          fetch,
    output var logic [VW-1:0] fetch_addr,
    input  var logic [31:0]   fetch_data,

    // video
    input  var logic          pix_en,
    output var logic          lum,
    output var logic          hsync,
    output var logic          vsync,
    output var logic          blank,
    output var logic          irq,
    // D5 as written: the picture is on (a host that renders the video
    // memory itself shows black while it is off)
    output var logic          video_on
);
    localparam int HTOT = HACT + HFP + HSYNC + HBP;
    localparam int VTOT = VACT + VFP + VSYNC + VBP;
    localparam int HW = $clog2(HTOT);
    localparam int YW = $clog2(VTOT);

    // ---- the P4 register ----
    logic video_en, int_en, int_pend;
    logic [3:0] spare;          // D7, D6, D4, D0
    logic [HW-1:0] h;
    logic [YW-1:0] v;
    wire  vtrace = v >= YW'(VACT);

    wire p4reg = addr[23:20] == 4'h3;
    wire vram  = addr[23:21] == 3'b010;     // 0x400000-0x5fffff

    assign vram_sel  = cs && vram;
    assign vram_addr = addr[VW+1:2];
    assign miss      = cs && !p4reg && !vram;

    wire [7:0] ctl = {spare[3], spare[2], video_en, spare[1], vtrace, int_pend, int_en, spare[0]};
    assign dout    = (cs && rd && p4reg) ? {P4ID, 8'hff, 8'hff, ctl} : 32'h0;
    assign dout_oe = cs && rd && p4reg;

    wire wctl = cs && wr && p4reg && be[0];

    // ---- timing ----
    wire h_last = h == HW'(HTOT - 1);
    wire v_last = v == YW'(VTOT - 1);
    wire active = h < HW'(HACT) && v < YW'(VACT);
    wire vblank_start = pix_en && h_last && v == YW'(VACT - 1);

    always_ff @(posedge clk) begin
        if (rst) begin
            // the start of the frame's last (blank) line, where the first
            // display word is fetched, so a frame starts HTOT pixels later
            h <= '0;
            v <= YW'(VTOT - 1);
        end else if (pix_en) begin
            h <= h_last ? '0 : h + 1'b1;
            if (h_last)
                v <= v_last ? '0 : v + 1'b1;
        end
    end

    always_ff @(posedge clk) begin
        if (rst) begin
            video_en <= 1'b0;
            int_en   <= 1'b0;
            int_pend <= 1'b0;
            spare    <= 4'h0;
        end else begin
            if (wctl) begin
                video_en <= din[5];
                int_en   <= din[1];
                spare    <= {din[7], din[6], din[4], din[0]};
            end
            if (wctl && din[2])
                int_pend <= 1'b0;
            else if (vblank_start && int_en)
                int_pend <= 1'b1;
        end
    end
    assign irq = int_pend && int_en;
    assign video_on = video_en;

    // ---- fetch and shift ----
    logic [VW-1:0] wptr;
    logic [31:0]   buf_q, shift;
    logic          fetch_q;
    wire group = active && h[4:0] == 5'd0;
    // word 0 of the next frame is fetched at the start of the frame's
    // last line, well before it is needed whatever pix_en's rate
    wire frame_pre = pix_en && h == '0 && v_last;

    assign fetch      = (pix_en && group) || frame_pre;
    assign fetch_addr = frame_pre ? '0 : wptr;

    wire [31:0] cur = group ? buf_q : shift;

    always_ff @(posedge clk) begin
        if (rst) begin
            wptr    <= '0;
            buf_q   <= 32'h0;
            shift   <= 32'h0;
            fetch_q <= 1'b0;
            lum     <= 1'b0;
            hsync   <= 1'b0;
            vsync   <= 1'b0;
            blank   <= 1'b1;
        end else begin
            fetch_q <= fetch;
            if (fetch_q)
                buf_q <= fetch_data;
            if (frame_pre)
                wptr <= VW'(1);
            else if (pix_en && group)
                wptr <= wptr + 1'b1;
            if (pix_en) begin
                if (active)
                    shift <= {cur[30:0], 1'b0};
                lum   <= active && video_en && !cur[31];
                blank <= !active;
                hsync <= h >= HW'(HACT + HFP) && h < HW'(HACT + HFP + HSYNC);
                vsync <= v >= YW'(VACT + VFP) && v < YW'(VACT + VFP + VSYNC);
            end
        end
    end

    wire unused = &{1'b0, be[3:1], din[31:8], din[3], addr[19:2]};   // mirrors
endmodule

`default_nettype wire
