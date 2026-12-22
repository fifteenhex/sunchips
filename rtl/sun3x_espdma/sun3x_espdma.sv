// sun3x_espdma.sv - the Sun-3/80 ESP DMA engine ("DMA" gate array, rev 0).
//
// Sun's DVMA engine in front of the NCR 53C90 ESP at 0x66001000: four
// 32-bit registers, a byte packer between the ESP's eight-bit DMA bus and
// the 32-bit system bus, the ESP's reset, and the route of the ESP's
// interrupt to the CPU (level 2). doc/espdma.md has every statement here
// with its source; the short names are its:
//
//   NBSD-REG  NetBSD sys/arch/sun3/dev/dmareg.h (the register layout and
//             which bits each revision has)
//   NBSD-DMA  NetBSD sys/arch/sun3/dev/dma.c and dmavar.h (the driver:
//             "The Sun3/80 used only the old rev zero chip")
//   LNX       Linux drivers/scsi/sun3x_esp.c and arch/m68k/include/asm/
//             dvma.h (the other driver of the same part)
//   PROM      the Sun-3/80 boot PROM rev 3.0.3 (its ESP check pulses CSR
//             bit 7: 0xfefee0a6..0xfefee0c0)
//
// REGISTERS (NBSD-REG; offsets in the 16-byte block, A3..A2):
//
//   0x0 CSR   31..28 DEV_ID (0: rev 0, the Sunray DMA)
//             10 R_PEND  a memory read is outstanding (read only)
//              9 EN_DMA  take the ESP's DMA requests
//              8 WRITE   device to memory
//              7 RESET   the ESP's RESET pin, held while set
//              6 DRAIN   write the packed bytes to memory (strobe, reads 0)
//              5 FLUSH   discard the packed bytes, clear ERR_PEND (strobe)
//              4 INT_EN  pass INT_PEND and ERR_PEND to the CPU
//           3..2 PACKCNT bytes waiting in the packer (read only)
//              1 ERR_PEND a DVMA cycle failed (read only)
//              0 INT_PEND the ESP's interrupt (read only, live)
//   0x4 ADDR  the DVMA address of the next byte
//   0x8 BCNT  byte count: stored, not counted (the counter is rev 1's)
//   0xc TEST  stored
//
// Bits NBSD-REG marks as later revisions' (EN_CNT, TC, the burst size,
// the clock options, the auto next address, the loaded flags) are not
// stored and read 0 here.
//
// THE PACKER. The ESP moves one byte per DACK cycle (the 53C90's DMA bus
// is DB7-0); the system bus moves longwords. Device to memory, bytes go
// into the lane ADDR + PACKCNT names, and when the longword is full (or
// on DRAIN) the bytes are written with their byte enables and ADDR moves
// past them. Memory to device, the longword holding ADDR is read when the
// ESP asks and the packer is empty, and its bytes from ADDR on are handed
// over one per DACK, ADDR counting them. That ADDR counts the bytes that
// have reached memory (and not the bytes taken from the ESP) is
// unverified: neither driver reads ADDR back to compute a residue (both
// use the ESP's transfer counter and its FIFO flags).
//
// THE DVMA PORT puts out a 24-bit DVMA address (the I/O mapper's space)
// and 1 to 4 bytes inside one longword, the byte at offset 0 on m_wdata
// 31..24, as the 68030's lanes are. m_req is held until m_ack (one
// clock); m_err ends the access as failed: ERR_PEND sets and the engine
// stops until FLUSH.
//
// One clock, synchronous reset.
//
// SPDX-License-Identifier: GPL-2.0-or-later

`default_nettype none

module sun3x_espdma #(
    parameter logic [3:0] REV = 4'h0     // CSR 31..28 (NBSD-REG DMAREV_0)
) (
    input  var logic        clk,
    input  var logic        rst,

    // CPU port: a 32-bit port; reg = A3..A2
    input  var logic        cs,
    input  var logic        rd,
    input  var logic        wr,
    input  var logic [1:0]  regsel,
    input  var logic [3:0]  be,          // be[3] = D31..24
    input  var logic [31:0] din,
    output var logic [31:0] dout,
    output var logic        dout_oe,

    // the ESP (retrochips esp53c96 with DMA16 = 0: its dack port)
    input  var logic        esp_int,     // INT/ asserted
    output var logic        esp_reset,   // RESET pin
    output var logic        esp_dack,    // a DACK cycle on this clock
    output var logic        esp_dack_rw, // 1: out of the chip (device to memory)
    output var logic [7:0]  esp_wdata,   // into the chip
    input  var logic [7:0]  esp_rdata,   // out of the chip
    input  var logic        esp_ok,      // the ESP takes a DACK on this clock

    // DVMA master
    output var logic        m_req,
    output var logic        m_we,
    output var logic [23:0] m_addr,      // the first byte
    output var logic [2:0]  m_n,         // 1..4 bytes, inside one longword
    output var logic [31:0] m_wdata,     // lanes, offset 0 on 31..24
    input  var logic        m_ack,
    input  var logic        m_err,
    input  var logic [31:0] m_rdata,     // lanes

    output var logic        irq          // to the interrupt logic (level 2)
);
    // ---- registers ----
    logic        int_en, reset_q, write_q, en_dma, err_pend;
    logic [31:0] addr_q;
    logic [23:0] bcnt_q;
    logic [31:0] test_q;

    // ---- the packer ----
    logic [31:0] pbuf;          // lanes, as the longword at ADDR & ~3
    logic [2:0]  pcnt;          // bytes held (device to memory: 0..4)
    logic        mbusy;         // a DVMA access is outstanding
    logic        mwrite;        // ...and it is a write
    logic        mdrop;         // ...whose result FLUSH has discarded

    wire [1:0] off  = addr_q[1:0];
    // device to memory: the lane the next byte goes into
    wire [1:0] wlane = off + pcnt[1:0];
    // memory to device: the lane the next byte comes from
    wire [1:0] rlane = off;

    // what the strobes and the stored bits of a CSR write are
    wire csr_wr  = cs && wr && regsel == 2'd0;
    wire do_flush = csr_wr && be[0] && din[5];
    wire do_drain = csr_wr && be[0] && din[6];

    // ---- the ESP side ----
    // (a byte is taken only while the longword it would go into has room)
    wire take_w = en_dma && write_q && !err_pend && !mbusy && 3'(off) + pcnt != 3'd4;
    wire take_r = en_dma && !write_q && !err_pend && !mbusy && pcnt != 3'd0;
    assign esp_dack_rw = write_q;
    assign esp_dack    = (take_w || take_r) && esp_ok;
    assign esp_wdata   = pbuf[31 - 8 * rlane -: 8];
    assign esp_reset   = reset_q;

    // ---- the DVMA side ----
    // a write goes out when the longword is full, or on DRAIN; a read when
    // the ESP wants a byte and the packer is empty
    logic        drain_pend;
    wire want_wr = !mbusy && pcnt != 3'd0 && write_q &&
                   (pcnt == 3'd4 || 3'(off) + pcnt == 3'd4 || drain_pend);
    wire want_rd = !mbusy && en_dma && !write_q && !err_pend && pcnt == 3'd0 && esp_ok;

    logic [23:0] ma;
    logic [2:0]  mn;
    logic        mw;
    always_ff @(posedge clk) begin
        if (rst) begin
            int_en <= 1'b0; reset_q <= 1'b0; write_q <= 1'b0; en_dma <= 1'b0;
            err_pend <= 1'b0;
            addr_q <= '0; bcnt_q <= '0; test_q <= '0;
            pbuf <= '0; pcnt <= '0;
            mbusy <= 1'b0; mwrite <= 1'b0; mdrop <= 1'b0; drain_pend <= 1'b0;
            ma <= '0; mn <= '0; mw <= 1'b0;
        end else begin
            // ---- CPU writes ----
            if (csr_wr) begin
                if (be[0]) begin
                    int_en  <= din[4];
                    reset_q <= din[7];
                end
                if (be[1]) begin
                    write_q <= din[8];
                    en_dma  <= din[9];
                end
            end
            if (cs && wr && regsel == 2'd1) begin
                if (be[3]) addr_q[31:24] <= din[31:24];
                if (be[2]) addr_q[23:16] <= din[23:16];
                if (be[1]) addr_q[15:8]  <= din[15:8];
                if (be[0]) addr_q[7:0]   <= din[7:0];
            end
            if (cs && wr && regsel == 2'd2) begin
                if (be[2]) bcnt_q[23:16] <= din[23:16];
                if (be[1]) bcnt_q[15:8]  <= din[15:8];
                if (be[0]) bcnt_q[7:0]   <= din[7:0];
            end
            if (cs && wr && regsel == 2'd3) begin
                if (be[3]) test_q[31:24] <= din[31:24];
                if (be[2]) test_q[23:16] <= din[23:16];
                if (be[1]) test_q[15:8]  <= din[15:8];
                if (be[0]) test_q[7:0]   <= din[7:0];
            end

            // ---- bytes to and from the ESP ----
            if (esp_dack) begin
                if (write_q) begin
                    pbuf[31 - 8 * wlane -: 8] <= esp_rdata;
                    pcnt <= pcnt + 3'd1;
                end else begin
                    pcnt <= pcnt - 3'd1;
                    addr_q[23:0] <= addr_q[23:0] + 24'd1;
                end
            end

            // ---- DVMA ----
            if (!mbusy && (want_wr || want_rd)) begin
                mbusy  <= 1'b1;
                mwrite <= want_wr;
                mdrop  <= 1'b0;
                ma     <= addr_q[23:0];
                mn     <= want_wr ? pcnt : 3'd4 - 3'(off);
                mw     <= want_wr;
            end else if (mbusy && (m_ack || m_err)) begin
                mbusy <= 1'b0;
                if (m_err) begin
                    if (!mdrop) err_pend <= 1'b1;
                end else if (!mdrop) begin
                    if (mwrite) begin
                        addr_q[23:0] <= addr_q[23:0] + 24'(mn);
                        pcnt <= '0;
                        drain_pend <= 1'b0;
                    end else begin
                        pbuf <= m_rdata;
                        pcnt <= mn;
                    end
                end
            end

            // ---- strobes ----
            if (do_drain && write_q && pcnt != 3'd0) drain_pend <= 1'b1;
            if (do_drain && (!write_q || pcnt == 3'd0)) drain_pend <= 1'b0;
            if (do_flush) begin
                pcnt <= '0;
                err_pend <= 1'b0;
                drain_pend <= 1'b0;
                if (mbusy) mdrop <= 1'b1;
            end
        end
    end

    assign m_req   = mbusy;
    assign m_we    = mw;
    assign m_addr  = ma;
    assign m_n     = mn;
    assign m_wdata = pbuf;

    // ---- reads ----
    // PACKCNT is two bits: a full longword on its way to memory reads 3
    wire [1:0] packcnt = !write_q ? 2'd0 : (pcnt == 3'd4) ? 2'd3 : pcnt[1:0];
    wire [31:0] csr = {REV, 17'd0, mbusy && !mwrite, en_dma, write_q, reset_q,
                       1'b0, 1'b0, int_en, packcnt, err_pend, esp_int};
    always_comb begin
        dout = 32'h0;
        if (cs && rd)
            case (regsel)
                2'd0: dout = csr;
                2'd1: dout = addr_q;
                2'd2: dout = {8'h0, bcnt_q};
                default: dout = test_q;
            endcase
    end
    assign dout_oe = cs && rd;

    assign irq = int_en && (esp_int || err_pend);

endmodule

`default_nettype wire
