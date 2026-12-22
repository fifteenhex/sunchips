// tb_sun3x_espdma.cpp - the Sun-3/80 ESP DMA engine, against its sources.
//
//     make check-sun3x_espdma
//
// Sources, cited where used (doc/espdma.md has them in full):
//   NBSD-REG  NetBSD sys/arch/sun3/dev/dmareg.h: the register layout, the
//             CSR bits and which revisions have them
//   NBSD-DMA  NetBSD sys/arch/sun3/dev/dma.c, dmavar.h: dma_reset(),
//             dma_setup(), espdmaintr(), DMA_DRAIN, DMA_FLUSH, DMA_GO,
//             DMA_STOP, DMA_ISINTR
//   LNX       Linux drivers/scsi/sun3x_esp.c (irq_pending, reset_dma,
//             dma_drain, dma_invalidate, send_dma_cmd, dma_error) and
//             arch/m68k/include/asm/dvma.h (the bit names)
//   PROM      the Sun-3/80 boot PROM rev 3.0.3, its ESP check
//             (0xfefee0a6: CSR = 0x80, a delay, CSR = 0)
// and doc/espdma.md for the choices no document makes (marked UNVERIFIED
// where a check rests on one). None was obtained by running the core.
//
// The ESP is played here: a byte source (SCSI to memory) or sink (memory
// to SCSI) on the dack port of retrochips' esp53c96 built with DMA16 = 0,
// which takes a DACK only on a clock its dack_ok allows (one in three
// here, as its CLK enable and register cycles leave it). Memory is a
// byte array behind the DVMA port, answering after a few clocks.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Vsun3x_espdma.h"
#include "verilated.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

static Vsun3x_espdma *top;
static int fails, checks;
static unsigned long cyc;

static void ckv(const char *w, uint32_t got, uint32_t want) {
    checks++;
    if (got == want) printf("  ok   %s\n", w);
    else { printf("  FAIL %s: got %x want %x\n", w, got, want); fails++; }
}
static void ck(const char *w, bool c) { ckv(w, c ? 1 : 0, 1); }

// ---- the CSR bits (NBSD-REG; LNX's names in brackets) ----
enum : uint32_t {
    D_INT_PEND = 0x001,   // [DMA_HNDL_INTR]
    D_ERR_PEND = 0x002,   // [DMA_HNDL_ERROR]
    D_PACKCNT  = 0x00c,   // [DMA_FIFO_ISDRAIN]
    D_INT_EN   = 0x010,   // [DMA_INT_ENAB]
    D_FLUSH    = 0x020,   // [DMA_FIFO_INV]
    D_DRAIN    = 0x040,   // [DMA_FIFO_STDRAIN]
    D_RESET    = 0x080,   // [DMA_RST_SCSI]
    D_WRITE    = 0x100,   // [DMA_ST_WRITE]
    D_EN_DMA   = 0x200,   // [DMA_ENABLE]
    D_R_PEND   = 0x400,   // [DMA_PEND_READ]
    D_EN_CNT   = 0x2000,  // rev 1 [DMA_BCNT_ENAB]
    D_TC       = 0x4000,  // rev 1, 2 [DMA_TERM_CNTR]
    D_DEV_ID   = 0xf0000000u,
};

// ---- the ESP's side ----
static std::deque<uint8_t> esp_out;     // bytes the ESP has for memory
static std::vector<uint8_t> esp_in;     // bytes the ESP took from memory
static int esp_want = 0;                // bytes the ESP still asks for
static bool esp_irq = false;
static unsigned long esp_dacks;

// ---- memory behind the DVMA port ----
static uint8_t mem[1 << 16];
static int m_lat = 0;
static bool m_fail = false;             // the next access ends in m_err
static unsigned long m_reads, m_writes;
static int m_last_n;
static uint32_t m_last_addr;

static void drive_inputs() {
    // the ESP's dack_ok: its DREQ for the direction asked, on a clock that
    // is neither its CLK enable nor a register cycle (one in three)
    bool ready = top->esp_dack_rw ? !esp_out.empty() : esp_want > 0;
    top->esp_ok = ready && (cyc % 3 == 1);
    top->esp_rdata = esp_out.empty() ? 0xff : esp_out.front();
    top->esp_int = esp_irq;
}

static void clk() {
    drive_inputs();
    top->eval();
    // what the engine does on this clock
    bool dack = top->esp_dack;
    bool rw = top->esp_dack_rw;
    uint8_t wbyte = top->esp_wdata;
    // memory: answer a held request after m_lat clocks
    top->m_ack = 0; top->m_err = 0;
    if (top->m_req) {
        if (m_lat == 0) m_lat = 3;
        else if (--m_lat == 0) {
            uint32_t a = top->m_addr & 0xffff;
            int n = top->m_n;
            m_last_n = n; m_last_addr = top->m_addr;
            if (m_fail) { top->m_err = 1; m_fail = false; }
            else if (top->m_we) {
                m_writes++;
                for (int i = 0; i < n; i++)
                    mem[(a + i) & 0xffff] = top->m_wdata >> (8 * (3 - (((a + i) & 3))));
                top->m_ack = 1;
            } else {
                m_reads++;
                uint32_t w = 0;
                for (int i = 0; i < 4; i++) w = (w << 8) | mem[((a & ~3u) + i) & 0xffff];
                top->m_rdata = w;
                top->m_ack = 1;
            }
        }
    } else m_lat = 0;
    top->eval();
    top->clk = 0; top->eval();
    top->clk = 1; top->eval();
    cyc++;
    if (dack) {
        esp_dacks++;
        if (rw) { if (!esp_out.empty()) esp_out.pop_front(); }
        else { esp_in.push_back(wbyte); esp_want--; }
    }
    top->cs = 0; top->rd = 0; top->wr = 0; top->be = 0;
    top->m_ack = 0; top->m_err = 0;
}
static void run(int n) { for (int i = 0; i < n; i++) clk(); }

static void w32(int reg, uint32_t v) {
    top->cs = 1; top->wr = 1; top->regsel = reg; top->be = 0xf; top->din = v;
    clk();
}
static uint32_t r32(int reg) {
    top->cs = 1; top->rd = 1; top->regsel = reg; top->be = 0xf;
    drive_inputs();
    top->eval();
    uint32_t v = top->dout;
    clk();
    return v;
}
static uint32_t csr() { return r32(0); }
// wait for a CSR condition, as the drivers' DMAWAIT and udelay loops do
static bool wait_csr(uint32_t mask, uint32_t want, int lim = 2000) {
    for (int i = 0; i < lim; i++) {
        if ((csr() & mask) == want) return true;
        run(2);
    }
    return false;
}

static void reset() {
    top->rst = 1; run(2); top->rst = 0; run(1);
    esp_out.clear(); esp_in.clear(); esp_want = 0; esp_irq = false;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    top = new Vsun3x_espdma;
    top->clk = 0; top->cs = 0; top->rd = 0; top->wr = 0;
    reset();

    printf("reset state and revision\n");
    {
        uint32_t c = csr();
        // NBSD-DMA dmaattach: rev = CSR & D_DEV_ID; "The Sun3/80 used only
        // the old rev zero chip" (DMAREV_0 = 0); it panics on anything but
        // rev 0 or 1
        ckv("DEV_ID is rev 0 (NBSD-REG DMAREV_0)", c & D_DEV_ID, 0);
        ckv("no interrupt, no error, nothing packed", c & (D_INT_PEND | D_ERR_PEND | D_PACKCNT), 0);
        ckv("DMA requests off after reset", c & D_EN_DMA, 0);
        ckv("the ESP is not held in reset", top->esp_reset, 0);
        ckv("no interrupt to the CPU", top->irq, 0);
    }

    printf("the ESP's reset (CSR bit 7)\n");
    {
        // PROM 0xfefee0a6: movel #0x80,CSR; delay; movel #0,CSR -- and LNX
        // sun3x_esp_reset_dma(): val | DMA_RST_SCSI, then val & ~DMA_RST_SCSI
        w32(0, D_RESET);
        ckv("RESET set: the ESP's RESET pin asserted", top->esp_reset, 1);
        ck("RESET reads back set", csr() & D_RESET);
        run(20);
        ckv("held while the bit is set", top->esp_reset, 1);
        w32(0, 0);
        ckv("RESET cleared: the pin released", top->esp_reset, 0);
    }

    printf("the ESP's interrupt through the engine\n");
    {
        // LNX sun3x_esp_irq_pending(): CSR & (DMA_HNDL_INTR|DMA_HNDL_ERROR);
        // NBSD-DMA DMA_ISINTR the same with D_INT_PEND|D_ERR_PEND
        esp_irq = true;
        ck("ESP interrupting: INT_PEND reads set", csr() & D_INT_PEND);
        // NBSD-DMA dma_reset() and LNX reset_dma() set INT_EN "to enable
        // interrupts": without it nothing reaches the CPU
        ckv("INT_EN clear: no interrupt to the CPU", top->irq, 0);
        w32(0, D_INT_EN);
        drive_inputs(); top->eval();
        ckv("INT_EN set: the interrupt reaches the CPU", top->irq, 1);
        esp_irq = false;
        ckv("INT_PEND follows the ESP's line (cleared when it is)", csr() & D_INT_PEND, 0);
        drive_inputs(); top->eval();
        ckv("...and so does the CPU's interrupt", top->irq, 0);
        ck("INT_EN reads back", csr() & D_INT_EN);
        w32(0, 0);
    }

    printf("device to memory, an aligned buffer\n");
    {
        reset();
        memset(mem, 0xee, sizeof mem);
        // LNX send_dma_cmd: csr |= DMA_ENABLE | DMA_ST_WRITE ("write from
        // device to memory"), then the address; NBSD-DMA dma_setup: D_WRITE
        // for data in, then DMA_GO sets D_EN_DMA
        w32(0, D_INT_EN | D_WRITE | D_EN_DMA);
        w32(1, 0x1000);
        ckv("ADDR reads back", r32(1), 0x1000);
        for (int i = 0; i < 10; i++) esp_out.push_back(0x10 + i);
        run(200);
        ckv("every byte taken from the ESP", (uint32_t)esp_out.size(), 0);
        bool ok = true;
        for (int i = 0; i < 8; i++) ok &= mem[0x1000 + i] == 0x10 + i;
        ck("the two full longwords are in memory, in order", ok);
        ckv("written as longwords: two memory writes", (uint32_t)m_writes, 2);
        // the last two bytes wait in the packer: LNX dma_drain tests
        // DMA_FIFO_ISDRAIN (0xc) before draining, NBSD-DMA DMA_DRAIN waits
        // for D_PACKCNT to clear
        ckv("PACKCNT counts the two bytes held", (csr() & D_PACKCNT) >> 2, 2);
        ck("...and they are not in memory yet", mem[0x1008] == 0xee && mem[0x1009] == 0xee);
        // LNX: dma_write32(csr | DMA_FIFO_STDRAIN); poll until !ISDRAIN
        w32(0, csr() | D_DRAIN);
        ck("DRAIN: PACKCNT returns to 0", wait_csr(D_PACKCNT, 0));
        ck("DRAIN wrote the two bytes", mem[0x1008] == 0x18 && mem[0x1009] == 0x19);
        ck("...and only them", mem[0x100a] == 0xee && mem[0x100b] == 0xee);
        ckv("the drain is a two-byte write", (uint32_t)m_last_n, 2);
        ckv("DRAIN reads back 0 (a strobe; UNVERIFIED)", csr() & D_DRAIN, 0);
        ckv("ADDR past the ten bytes (UNVERIFIED: no driver reads it)", r32(1), 0x100a);
    }

    printf("device to memory, an unaligned buffer\n");
    {
        reset();
        memset(mem, 0xee, sizeof mem);
        m_writes = 0;
        // a DVMA buffer need not be longword aligned (NBSD-DMA dma_setup
        // loads ds_addr as it comes, LNX the mapped address)
        w32(0, D_WRITE | D_EN_DMA);
        w32(1, 0x2003);
        for (int i = 0; i < 6; i++) esp_out.push_back(0xa0 + i);
        run(200);
        ck("the first byte lands at the odd address", mem[0x2003] == 0xa0);
        ck("the byte below it untouched", mem[0x2002] == 0xee);
        ck("the next longword filled from its start", mem[0x2004] == 0xa1 && mem[0x2007] == 0xa4);
        ckv("one byte held for the next longword", (csr() & D_PACKCNT) >> 2, 1);
        w32(0, csr() | D_DRAIN);
        wait_csr(D_PACKCNT, 0);
        ck("drained to 0x2008", mem[0x2008] == 0xa5 && mem[0x2009] == 0xee);
        ckv("three writes: 1, 4 and 1 bytes", (uint32_t)m_writes, 3);
    }

    printf("EN_DMA gates the ESP's requests\n");
    {
        reset();
        // NBSD-REG D_EN_DMA "enable DMA requests"; NBSD-DMA DMA_STOP clears it
        w32(0, D_WRITE);
        w32(1, 0x3000);
        for (int i = 0; i < 4; i++) esp_out.push_back(0x55);
        run(100);
        ckv("EN_DMA clear: no byte taken", (uint32_t)esp_out.size(), 4);
        w32(0, D_WRITE | D_EN_DMA);
        run(100);
        ckv("EN_DMA set: the bytes move", (uint32_t)esp_out.size(), 0);
    }

    printf("FLUSH (LNX dma_invalidate, NBSD-DMA DMA_FLUSH)\n");
    {
        reset();
        memset(mem, 0xee, sizeof mem);
        w32(0, D_WRITE | D_EN_DMA);
        w32(1, 0x4000);
        esp_out.push_back(1); esp_out.push_back(2); esp_out.push_back(3);
        run(100);
        ckv("three bytes packed", (csr() & D_PACKCNT) >> 2, 3);
        // LNX: val &= ~(ENABLE|ST_WRITE|BCNT_ENAB); val |= FIFO_INV; write;
        // val &= ~FIFO_INV; write
        uint32_t v = csr() & ~(D_EN_DMA | D_WRITE | D_EN_CNT);
        w32(0, v | D_FLUSH);
        w32(0, v);
        w32(0, D_WRITE);
        ckv("FLUSH discarded the packed bytes", (csr() & D_PACKCNT) >> 2, 0);
        ck("...without writing them", mem[0x4000] == 0xee);
        ckv("FLUSH reads back 0 (a strobe; UNVERIFIED)", csr() & D_FLUSH, 0);
    }

    printf("memory to device\n");
    {
        reset();
        for (int i = 0; i < 16; i++) mem[0x5000 + i] = 0x30 + i;
        m_reads = 0;
        // LNX send_dma_cmd with write = 0: DMA_ENABLE, ST_WRITE clear
        w32(0, D_INT_EN | D_EN_DMA);
        w32(1, 0x5002);
        esp_want = 7;
        bool saw_rpend = false;
        for (int i = 0; i < 100 && esp_want > 0; i++) {
            if (csr() & D_R_PEND) saw_rpend = true;
            run(1);
        }
        ckv("the ESP got its seven bytes", (uint32_t)esp_in.size(), 7);
        bool ok = esp_in.size() == 7;
        for (size_t i = 0; ok && i < 7; i++) ok = esp_in[i] == 0x32 + i;
        ck("from ADDR on, in order", ok);
        // LNX dma_invalidate waits while DMA_PEND_READ ("DMA_VERS1/0/PLUS
        // Pending Read"); NBSD-DMA DMA_FLUSH waits on D_R_PEND
        ck("R_PEND seen while a memory read was out", saw_rpend);
        run(20);
        ckv("R_PEND clear when nothing is out", csr() & D_R_PEND, 0);
        ckv("three longword reads (0x5002, 0x5004, 0x5008)", (uint32_t)m_reads, 3);
        ckv("PACKCNT is a device-to-memory count: 0 here (UNVERIFIED)", csr() & D_PACKCNT, 0);
        ckv("ADDR counts the bytes handed over (UNVERIFIED)", r32(1), 0x5009);
    }

    printf("R_PEND is about reads, EN_DMA about both directions\n");
    {
        reset();
        // NBSD-REG: R_PEND "request pending" is what DMA_FLUSH and LNX's
        // invalidate wait on before touching FLUSH -- a pending READ (LNX
        // DMA_PEND_READ); a write on its way out is PACKCNT's business
        w32(0, D_WRITE | D_EN_DMA);
        w32(1, 0x7000);
        m_writes = 0;
        for (int i = 0; i < 12; i++) esp_out.push_back(0x40 + i);
        bool rp = false;
        for (int i = 0; i < 300; i++) if (csr() & D_R_PEND) rp = true;
        ckv("three longwords written", (uint32_t)m_writes, 3);
        ckv("R_PEND never set by them", rp, 0);
        // D_EN_DMA "enable DMA requests": with it clear the engine does not
        // fetch for the ESP either
        reset();
        m_reads = 0;
        w32(0, 0);
        w32(1, 0x5000);
        esp_want = 4;
        run(100);
        ckv("EN_DMA clear: no memory read for the ESP", (uint32_t)m_reads, 0);
        ckv("...and no byte handed over", (uint32_t)esp_in.size(), 0);
        esp_want = 0;
    }

    printf("a DVMA error\n");
    {
        reset();
        // NBSD-DMA espdmaintr: D_ERR_PEND -> stop DMA, FLUSH; LNX dma_error
        // tests DMA_HNDL_ERROR
        w32(0, D_INT_EN | D_WRITE | D_EN_DMA);
        w32(1, 0x6000);
        m_fail = true;
        for (int i = 0; i < 8; i++) esp_out.push_back(0x77);
        run(200);
        ck("ERR_PEND set by the failed write", csr() & D_ERR_PEND);
        drive_inputs(); top->eval();
        ckv("with INT_EN it interrupts the CPU", top->irq, 1);
        ckv("the engine stops: the ESP keeps the rest", (uint32_t)esp_out.size(), 4);
        uint32_t v = csr() & ~D_EN_DMA;
        w32(0, v);
        w32(0, v | D_FLUSH);
        ckv("FLUSH clears ERR_PEND", csr() & D_ERR_PEND, 0);
        drive_inputs(); top->eval();
        ckv("...and the interrupt", top->irq, 0);
    }

    printf("the other registers\n");
    {
        reset();
        // NBSD-REG: BCNT "only 24 bits"; rev 0 has no counter (D_EN_CNT is
        // REV1), so the register is storage here (UNVERIFIED)
        w32(2, 0xff123456);
        ckv("BCNT keeps 24 bits", r32(2), 0x00123456);
        run(50);
        ckv("...and does not count", r32(2), 0x00123456);
        w32(3, 0xdeadbeef);
        ckv("TEST reads back (UNVERIFIED)", r32(3), 0xdeadbeef);
        // later revisions' bits are not there on rev 0 (NBSD-REG)
        w32(0, D_WRITE | D_EN_CNT | D_TC | 0x000c0000 | 0x01000000);
        ckv("rev 1+ bits read 0", csr() & (D_EN_CNT | D_TC | 0x000c0000 | 0x01000000), 0);
        w32(0, D_PACKCNT | D_ERR_PEND | D_INT_PEND | D_R_PEND | D_DEV_ID);
        ckv("read-only bits ignore a write", csr(), 0);
        // byte lanes: a byte write to CSR's low byte leaves WRITE alone
        w32(0, D_WRITE);
        top->cs = 1; top->wr = 1; top->regsel = 0; top->be = 0x1; top->din = D_INT_EN;
        clk();
        ckv("a low-byte write keeps D15..8", csr() & (D_WRITE | D_INT_EN), D_WRITE | D_INT_EN);
    }

    printf("tb_sun3x_espdma: %d checks, %d failed\n", checks, fails);
    delete top;
    return fails ? 1 : 0;
}
