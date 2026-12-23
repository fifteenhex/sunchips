// sun3x_sysregs.sv - the Sun-3/80 system registers and interrupt glue.
//
// Everything on the 3/80 that is neither a catalogue chip nor memory and
// that the CPU reaches as a register (doc/sun3x.md "System registers"):
//
//   0x61000000  enable register (16 bits, D31..16)
//   0x61000400  bus error register (cause of the last CPU bus error)
//   0x61000800  diagnostic register (the eight LEDs, 0 = lit)
//   0x61001000  memory error control/status (parity)
//   0x61001004  memory error address (32 bits)
//   0x61001400  interrupt register
//   0x6e000400  floppy control register (the "auxiliary" latch)
//   0x6e000800  floppy vector register
//   0x6f00003c  printer port data latch
//   0x6f000000-0x6f00003b  the printer port's other registers: answered,
//               writes dropped, reads 0 (a gap: nothing says what they are)
//
// plus the 100 Hz clock interrupt source (the MK48T02 has no interrupt
// output, so the board has a timer of its own), the clock interrupt
// flip-flops of the Sun-3 interrupt register, the interrupt priority
// encoder and the interrupt acknowledge decision.
//
// THE BUS. `cs` with `dev` from sun3x_decode says which register this
// clock's access is for; `rd`/`wr` and the byte lanes `be` (be[3] =
// D31..24) qualify it, one access per clock. An 8-bit register is on
// D31..24 and a 16-bit one on D31..16, as the 68030 puts them for a port
// of that size; the host does the dynamic bus sizing.
//
// MEMORY ERRORS. The memory controller reports a parity error on a read
// with `perr` (one clock), the failing byte lanes (`perr_lanes`, 1 = bad,
// bit 3 = D31..24), the address and whether the cycle was DVMA. With
// CHECK set the first error is latched (INTR) until a write to the
// address register's D31..24 or CHECK cleared. A CPU cycle ends in a bus
// error (`cpu_berr`, combinational, and the bus error register loads
// 0x80); a DVMA cycle raises level 7 when IENA is set. With an error
// latched the lane nibble reads 0 for a bad lane and 1 for a good one:
// the 3/80 PROM's forced parity test expects 0x7, 0xb, 0xd, 0xe for a bad
// byte 0, 1, 2, 3 (PROM 0xfefe7fa2..0xfefe7fe8). With none latched it
// reads 0: the PROM's parity test reads the register back as exactly the
// 0x40 it wrote (0xfefe7dd4..0xfefe7de4) and, after clearing an error,
// requires the nibble to be 0 (0xfefe8024..0xfefe8034).
//
// SPDX-License-Identifier: GPL-2.0-or-later

`default_nettype none

module sun3x_sysregs
#(
    parameter int TIMER_DIV = 10000    // tmr_en pulses per clock interrupt
) (
    input  var logic        clk,
    input  var logic        rst,          // power-on (and watchdog) reset

    // CPU port
    input  var logic        cs,
    input  var logic [4:0]  dev,
    input  var logic        rd,
    input  var logic        wr,
    input  var logic [3:0]  be,
    input  var logic [31:0] din,
    output var logic [31:0] dout,
    output var logic        dout_oe,

    // enable register and LEDs
    output var logic [15:0] ena,
    output var logic        boot,         // boot state: enable bit 15 clear
    output var logic [7:0]  leds,         // diagnostic register, 0 = lit

    // bus errors from elsewhere (a timeout): load the cause register
    input  var logic        berr_load,
    input  var logic [7:0]  berr_cause,

    // parity
    input  var logic        perr,
    input  var logic [3:0]  perr_lanes,
    input  var logic [31:0] perr_addr,
    input  var logic        perr_dvma,
    output var logic        par_check,
    output var logic        par_test,
    output var logic        cpu_berr,

    // the clock interrupt source: one pulse per period of the timer clock
    input  var logic        tmr_en,
    output var logic        tmr_tick,

    // device interrupt requests, high = requesting
    input  var logic        irq_lpt,      // level 1
    input  var logic        irq_esp,      // level 2 (through its DMA engine)
    input  var logic        irq_le,       // level 3
    input  var logic        irq_p4,       // level 4 (P4.INT_)
    input  var logic        irq_scc,      // level 6, autovectored
    input  var logic        irq_fdc,      // level 6, vectored by the FVR
    output var logic [2:0]  ipl,          // 0: nothing pending

    // interrupt acknowledge (a CPU space cycle at level iack_lvl)
    input  var logic        iack,
    input  var logic [2:0]  iack_lvl,
    output var logic        avec,         // terminate with an autovector
    output var logic        iack_fdc,     // the FVR is on D31..24

    // auxiliary latches
    output var logic [7:0]  fcr,          // floppy control: TC, EJECT, MTRON, DSEL1, DSEL0
    output var logic [7:0]  fvr,
    output var logic [7:0]  lpt
);
    // device codes (sun3x_decode_pkg)
    localparam logic [4:0] DEV_ENA    = sun3x_decode_pkg::DEV_ENA;
    localparam logic [4:0] DEV_BER    = sun3x_decode_pkg::DEV_BER;
    localparam logic [4:0] DEV_DIAG   = sun3x_decode_pkg::DEV_DIAG;
    localparam logic [4:0] DEV_MECTL  = sun3x_decode_pkg::DEV_MECTL;
    localparam logic [4:0] DEV_MEADDR = sun3x_decode_pkg::DEV_MEADDR;
    localparam logic [4:0] DEV_INTREG = sun3x_decode_pkg::DEV_INTREG;
    localparam logic [4:0] DEV_FCR    = sun3x_decode_pkg::DEV_FCR;
    localparam logic [4:0] DEV_FVR    = sun3x_decode_pkg::DEV_FVR;
    localparam logic [4:0] DEV_LPT    = sun3x_decode_pkg::DEV_LPT;
    localparam logic [4:0] DEV_LPTREG = sun3x_decode_pkg::DEV_LPTREG;
    // ---- register file ----
    logic [15:0] ena_q;
    logic [7:0]  ber_q, diag_q, int_q, fcr_q, fvr_q, lpt_q;
    logic        me_intr, me_iena, me_test, me_check, me_dvma;
    logic [3:0]  me_lanes;          // 1 = that lane had the error
    logic [29:0] me_addr;           // physical addresses are below 0x40000000
    logic        ff5, ff7;

    wire w8  = cs && wr && be[3];   // an 8-bit register, written on D31..24

    // enable register: bits 12 and 7 are drawn as 0 in the layout
    localparam logic [15:0] ENA_RW = 16'hefff & ~16'h0080;
    wire [15:0] ena_wmask = {{8{be[3]}}, {8{be[2]}}};

    // ---- the clock interrupt source ----
    localparam int TW = TIMER_DIV > 1 ? $clog2(TIMER_DIV) : 1;
    logic [TW-1:0] tcnt;
    always_ff @(posedge clk) begin
        if (rst)
            tcnt <= '0;
        else if (tmr_en)
            tcnt <= (tcnt == TW'(TIMER_DIV - 1)) ? '0 : tcnt + 1'b1;
    end
    assign tmr_tick = tmr_en && tcnt == TW'(TIMER_DIV - 1);

    // ---- memory error capture ----
    wire me_take = perr && me_check && !me_intr;
    assign cpu_berr = perr && me_check && !perr_dvma;
    wire me_clear = (cs && wr && dev == DEV_MEADDR && be[3]) ||
                    (cs && wr && dev == DEV_MECTL && be[3] && !din[28]);

    always_ff @(posedge clk) begin
        if (rst) begin
            ena_q    <= 16'h0;
            ber_q    <= 8'h0;
            diag_q   <= 8'h0;
            int_q    <= 8'h0;
            fcr_q    <= 8'h0;
            fvr_q    <= 8'h0;
            lpt_q    <= 8'h0;
            me_intr  <= 1'b0;
            me_iena  <= 1'b0;
            me_test  <= 1'b0;
            me_check <= 1'b0;
            me_dvma  <= 1'b0;
            me_lanes <= 4'h0;
            me_addr  <= 30'h0;
            ff5      <= 1'b0;
            ff7      <= 1'b0;
        end else begin
            if (cs && wr && dev == DEV_ENA)
                ena_q <= (ena_q & ~ena_wmask) | (din[31:16] & ena_wmask & ENA_RW);
            if (w8 && dev == DEV_DIAG)   diag_q <= din[31:24];
            if (w8 && dev == DEV_INTREG) int_q  <= din[31:24];
            if (w8 && dev == DEV_FCR)    fcr_q  <= din[31:24];
            if (w8 && dev == DEV_FVR)    fvr_q  <= din[31:24];
            if (w8 && dev == DEV_LPT)    lpt_q  <= din[31:24];

            // the bus error register: the cause of the most recent one
            if (cpu_berr)
                ber_q <= 8'h80;
            else if (berr_load)
                ber_q <= berr_cause;
            else if (w8 && dev == DEV_BER)
                ber_q <= din[31:24];

            if (w8 && dev == DEV_MECTL) begin
                me_iena  <= din[30];
                me_test  <= din[29];
                me_check <= din[28];
            end
            if (me_clear) begin
                me_intr  <= 1'b0;
                me_lanes <= 4'h0;
            end else if (me_take) begin
                me_intr  <= 1'b1;
                me_lanes <= perr_lanes;
                me_dvma  <= perr_dvma;
                me_addr  <= perr_addr[29:0];
            end

            // clock flip-flops: set by the tick when enabled, held clear
            // while the enable bit is off
            if (!int_q[5])                 ff5 <= 1'b0;
            else if (tmr_tick)             ff5 <= 1'b1;
            if (!int_q[7])                 ff7 <= 1'b0;
            else if (tmr_tick)             ff7 <= 1'b1;
        end
    end

    // ---- reads ----
    always_comb begin
        dout = 32'h0;
        if (cs && rd) begin
            case (dev)
                DEV_ENA:    dout = {ena_q & ENA_RW, 16'h0};
                DEV_BER:    dout = {ber_q, 24'h0};
                DEV_DIAG:   dout = {diag_q, 24'h0};
                DEV_MECTL:  dout = {me_intr, me_iena, me_test, me_check, me_intr ? ~me_lanes : 4'h0, 24'h0};
                DEV_MEADDR: dout = {me_dvma, 1'b0, me_addr};
                DEV_INTREG: dout = {int_q, 24'h0};
                DEV_FCR:    dout = {fcr_q, 24'h0};
                DEV_FVR:    dout = {fvr_q, 24'h0};
                DEV_LPT:    dout = {lpt_q, 24'h0};
                default:    dout = 32'h0;
            endcase
        end else if (iack_fdc)
            dout = {fvr_q, 24'h0};
    end

    always_comb begin
        case (dev)
            DEV_ENA, DEV_BER, DEV_DIAG, DEV_MECTL, DEV_MEADDR, DEV_INTREG,
            DEV_FCR, DEV_FVR, DEV_LPT, DEV_LPTREG: dout_oe = cs && rd;
            default:                   dout_oe = 1'b0;
        endcase
        if (iack_fdc)
            dout_oe = 1'b1;
    end

    // ---- interrupts ----
    wire me_nmi = me_intr && me_iena && me_dvma;
    wire [7:1] lvl;
    assign lvl[7] = (ff7 && int_q[7]) || me_nmi;
    assign lvl[6] = irq_scc || irq_fdc;
    assign lvl[5] = ff5 && int_q[5];
    assign lvl[4] = irq_p4;
    assign lvl[3] = int_q[3] || irq_le;
    assign lvl[2] = int_q[2] || irq_esp;
    assign lvl[1] = int_q[1] || irq_lpt;

    always_comb begin
        ipl = 3'd0;
        if (int_q[0]) begin
            for (int i = 1; i <= 7; i++)
                if (lvl[i]) ipl = 3'(i);
        end
    end

    // interrupt acknowledge: the FDC's vector register answers level 6
    // while the FDC is asking; everything else, the SCCs included,
    // autovectors. The board runs no INTACK cycle for the Z8530s:
    // "Our ZS chips all share a common, autovectored interrupt" (NetBSD
    // sun3/dev/zs.c), and SunOS 4.1.1 takes vector 24 and prints
    // "spurious level 6 interrupt" when the SCC is made to answer.
    assign iack_fdc = iack && iack_lvl == 3'd6 && irq_fdc;
    assign avec     = iack && !(iack_lvl == 3'd6 && irq_fdc);

    // ---- outputs ----
    assign ena       = ena_q;
    assign boot      = !ena_q[15];
    assign leds      = diag_q;
    assign par_check = me_check;
    assign par_test  = me_test;
    assign fcr       = fcr_q;
    assign fvr       = fvr_q;
    assign lpt       = lpt_q;

    // INTREG bits 6 (reserved) and 4 (video, see doc) are stored only
    wire unused = &{1'b0, din[15:0], perr_addr[31:30], int_q[6], int_q[4], be[1:0]};
endmodule

`default_nettype wire
