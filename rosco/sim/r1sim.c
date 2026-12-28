#include <math.h>
/*
 * r1sim - rosco_m68k r1.x simulator for testing EmuTOS without the board
 *
 * 68010 (Musashi), 1MB RAM, MC68901 MFP (timers C & D, USART, interrupts,
 * GPIO) and an SDHC card in SPI mode on the GPIOs. The r1 has no bus error
 * timeout, so accessing an undecoded address, which would hang the real board,
 * is a fatal error here.
 *
 * usage: r1sim [-v] [-p] [-x screen] [-t seconds] [-o outfile] ROSCODE1.BIN card.img [-e text | -s text | -d secs | -r command]...
 *   -p makes the card act like the Pi Pico SD emulator: read only, slow to
 *   answer reads, and silent on commands the rosco firmware doesn't use.
 *   -x fits a Xosera card, and saves its screen for showscreen.py. A bitmap
 *   screen is saved as a PBM picture (an 8-bit one with doubled pixels as PPM), and -X FILE saves one at that point, and
 *   reports whether EmuTOS has copied all of it to the card.
 *   -e waits for text to be output, -s types text (\r, \e and \xNN are understood).
 *   -r runs a host shell command, for example to change the card image
 *   while the program runs (as the Pico SD emulator can).
 *   -d waits for a number of simulated seconds.
 *   After the last one, runs for another 2 simulated seconds.
 *
 * This file is distributed under the GPL, version 2 or later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "m68k.h"

#define CPU_HZ 10000000.0
#define MFP_HZ 3686400.0

static uint8_t ram[0x100000];
static double now;                      /* seconds */
static int verbose;
static FILE *out;

/* The last instruction addresses, shown after a fatal error */
static unsigned pc_hist[32], pc_pos;
void r1sim_instr_hook(unsigned pc) { pc_hist[pc_pos++ & 31] = pc; }

static void die(const char *what, unsigned a)
{
    fflush(stdout);
    fprintf(stderr, "\nLast instructions:");
    for (unsigned k = 0; k < 32; k++) fprintf(stderr, "%s%06x", k % 8 ? " " : "\n  ", pc_hist[(pc_pos + k) & 31]);
    fprintf(stderr, "\n*** FATAL at %.3fs: %s 0x%06x, PC=0x%06x SR=0x%04x SP=0x%06x\n", now, what, a,
            m68k_get_reg(NULL, M68K_REG_PPC), m68k_get_reg(NULL, M68K_REG_SR), m68k_get_reg(NULL, M68K_REG_SP));
    exit(2);
}

/* ---------------------------------------------------------------- SD card */
static FILE *card;
static uint32_t card_sectors;
static struct {
    int cs, sck, bits, outbit, idle, appcmd, tries, multi_rd, wr, multi_wr, wr_n;
    uint8_t in, cur;
    uint8_t q[700]; int qh, qt;
    uint8_t cmd[6]; int cmdn;
    uint8_t wbuf[514];
    uint32_t sector;
    unsigned long cmds, reads, writes, busy_refusals;
} sd = { .cs = 1, .idle = 1, .cur = 0xff, .outbit = 1 };

static int pico;       /* -p: act like the Pico SD emulator: few commands, others get no reply; writes answer late */
static int pico_busy;  /* -b: with -p, refuse requests 40 ms in every 300, as during a Pico snapshot */
static int pico_ro;    /* -r: with -p, like the older read-only Pico firmware: CMD24 gets no reply */
static double sd_ready; /* and CMD17 gets no reply at all until the data has been fetched */
static void sdq(int b) { sd.q[sd.qt++] = b; }
static void sdq_data(const uint8_t *p, int n)
{
    sdq(0xff); sdq(0xfe);
    for (int i = 0; i < n; i++) sdq(p[i]);
    sdq(0x12); sdq(0x34);
}
static void sdq_sector(void)
{
    uint8_t b[512];
    if (sd.sector >= card_sectors) { sdq(0x08); return; }
    fseek(card, (long)sd.sector * 512, SEEK_SET);
    if (fread(b, 1, 512, card) != 512) memset(b, 0, 512);
    sdq_data(b, 512); sd.sector++; sd.reads++;
}
static void sd_command(void)
{
    int c = sd.cmd[0] & 0x3f, app = sd.appcmd;
    uint32_t arg = sd.cmd[1] << 24 | sd.cmd[2] << 16 | sd.cmd[3] << 8 | sd.cmd[4];
    uint8_t r1 = sd.idle, reg[64] = {0};
    sd.qh = sd.qt = 0; sd.appcmd = 0; sd.cmds++; sd.multi_rd = 0;
    if (verbose) fprintf(stderr, "[%.4f] SD %sCMD%d %08x\n", now, app ? "A" : "", c, arg);
    if (pico && !(app ? c == 41 : c == 0 || c == 8 || c == 9 || c == 12 || c == 17 || (c == 24 && !pico_ro) || c == 55 || c == 58 || c == 59)) {
        if (verbose) fprintf(stderr, "         (ignored)\n");
        return;
    }
    sdq(0xff);
    if (app && c == 41) { if (++sd.tries > 2) sd.idle = 0; sdq(sd.idle); return; }
    if (app && c == 51) { sdq(r1); reg[0] = 0x02; reg[1] = 0x35; sdq_data(reg, 8); return; }
    if (app && c == 13) { sdq(r1); sdq(0); sdq_data(reg, 64); return; }
    switch (c) {
    case 0:  if (sd.cmd[5] != 0x95) { sdq(0x08); return; } sd.idle = 1; sd.tries = 0; sdq(1); break;
    case 8:  if (sd.cmd[5] != 0x87) { sdq(0x09); return; } sdq(r1); sdq(0); sdq(0); sdq(arg >> 8 & 0xf); sdq(arg); break;
    case 9: { uint32_t cs = card_sectors / 1024 - 1;
             reg[0] = 0x40; reg[1] = 0x0e; reg[3] = 0x32; reg[4] = 0x5b; reg[5] = 0x59;
             reg[7] = cs >> 16; reg[8] = cs >> 8; reg[9] = cs; reg[15] = 1;
             sdq(r1); sdq_data(reg, 16); break; }
    case 10: memcpy(reg, "\3SDSIMSD", 8); sdq(r1); sdq_data(reg, 16); break;
    case 12: sd.qt = 0; sdq(0xff); sdq(0xff); sdq(r1); sdq(0); sdq(0); sdq(0xff); break;
    case 13: sdq(r1); sdq(0); break;
    case 16: sdq(r1); break;
    case 17: if (pico) sd_ready = now + .0015;
             if (pico_busy && fmod(now, .3) < .04) { sd.busy_refusals++; sdq(r1); sdq(0x09); break; }
             sdq(r1); sd.sector = arg; sdq_sector(); break;
    case 18: sdq(r1); sd.sector = arg; sdq_sector(); sd.multi_rd = 1; break;
    case 24: case 25: sdq(r1); sd.sector = arg; sd.wr = 1; sd.multi_wr = c == 25; sd.wr_n = -1; break;
    case 59: sdq(r1); break;
    case 55: sdq(r1); sd.appcmd = 1; break;
    case 58: sdq(r1); sdq(sd.idle ? 0 : 0xc0); sdq(0xff); sdq(0x80); sdq(0); break;
    default: sdq(r1 | 4); break;
    }
}
static void sd_byte(uint8_t b)
{
    if (sd.wr && sd.qh == sd.qt) {
        if (sd.wr_n < 0) {
            if (b == (sd.multi_wr ? 0xfc : 0xfe)) sd.wr_n = 0;
            else if (sd.multi_wr && b == 0xfd) { sd.wr = 0; sd.qh = sd.qt = 0; sdq(0xff); sdq(0); sdq(0); sdq(0xff); }
            goto next;
        }
        sd.wbuf[sd.wr_n++] = b;
        if (sd.wr_n == 514 && pico_busy && fmod(now, .3) < .04) {
            sd.busy_refusals++; sd.qh = sd.qt = 0; sd_ready = now + .003; sdq(0x0d);
            sd.wr_n = -1; sd.wr = 0; goto next;
        }
        if (sd.wr_n == 514) {
            fseek(card, (long)sd.sector++ * 512, SEEK_SET); fwrite(sd.wbuf, 1, 512, card); fflush(card); sd.writes++;
            sd.qh = sd.qt = 0;
            if (pico) { sd_ready = now + .003; sdq(0x05); }  /* the Pico idles (0xFF) until its write is done */
            else { sdq(0x05); sdq(0); sdq(0); sdq(0xff); }
            sd.wr_n = -1; if (!sd.multi_wr) sd.wr = 0;
        }
        goto next;
    }
    if (sd.cmdn || (b & 0xc0) == 0x40) {
        sd.cmd[sd.cmdn++] = b;
        if (sd.cmdn == 6) { sd.cmdn = 0; sd_command(); }
    }
next:
    if (sd.qh == sd.qt && sd.multi_rd) { sd.qh = sd.qt = 0; sdq_sector(); }
    sd.cur = sd.qh < sd.qt && now >= sd_ready ? sd.q[sd.qh++] : 0xff;
}
static void sd_pins(uint8_t p)          /* GPIO output levels */
{
    int cs = p >> 2 & 1, sck = p >> 3 & 1, copi = p >> 4 & 1;
    if (cs != sd.cs) {
        sd.cs = cs; sd.bits = 0; sd.cmdn = 0;
        if (cs) { sd.cur = 0xff; sd.qh = sd.qt = 0; sd.multi_rd = sd.wr = 0; }
        sd.outbit = 1;
    }
    if (!cs && sck != sd.sck) {
        if (sck) { sd.in = sd.in << 1 | copi; if (++sd.bits == 8) { sd.bits = 0; sd_byte(sd.in); } }
        else sd.outbit = sd.cur >> (7 - sd.bits) & 1;
    }
    sd.sck = sck;
}

/* ------------------------------------------------------------------- MFP */
enum { GPDR, AER, DDR, IERA, IERB, IPRA, IPRB, ISRA, ISRB, IMRA, IMRB, VR,
       TACR, TBCR, TCDCR, TADR, TBDR, TCDR, TDDR, SCR, UCR, RSR, TSR, UDR, NREG };
static uint8_t m[NREG];
static const int presc[8] = { 0, 4, 10, 16, 50, 64, 100, 200 };
static double tc_next, td_next, tx_done, rx_next;
static int tx_buf = -1, tx_shift = -1, overruns;
static unsigned long rom_writes;
static const char *rx = ""; static char obuf[1 << 20]; static size_t olen, opos;

static double period(int ctl, int cnt) { return presc[ctl & 7] ? presc[ctl & 7] * (cnt ? cnt : 256) / MFP_HZ : 0; }
static double chartime(void) { return period(m[TCDCR], m[TDDR]) * 2 * 16 * 10; }
static unsigned w16(int hi) { return m[hi] << 8 | m[hi + 1]; }
static void irq(void)
{
    unsigned p = w16(IPRA) & w16(IMRA), s = w16(ISRA);
    m68k_set_irq(p && p > s && (s == 0 || (31 - __builtin_clz(p)) > (31 - __builtin_clz(s))) ? 4 : 0);
}
static void event(int ch)
{
    if (w16(IERA) >> ch & 1) { m[ch > 7 ? IPRA : IPRB] |= 1 << (ch & 7); irq(); }
}
static int iack(int level)
{
    unsigned p = w16(IPRA) & w16(IMRA); int ch;
    if (level != 4 || !p) return M68K_INT_ACK_SPURIOUS;
    ch = 31 - __builtin_clz(p);
    m[ch > 7 ? IPRA : IPRB] &= ~(1 << (ch & 7));
    if (m[VR] & 8) m[ch > 7 ? ISRA : ISRB] |= 1 << (ch & 7);
    irq();
    return (m[VR] & 0xf0) | ch;
}
static unsigned mfp_read(int r)
{
    switch (r) {
    case GPDR: return (m[GPDR] & m[DDR]) | (((sd.cs ? 1 : sd.outbit) << 5 | 0x40) & ~m[DDR]);
    case UDR:  m[RSR] &= 0x3f; return m[UDR];
    case TSR:  return (m[TSR] & 0x7f) | (tx_buf < 0 ? 0x80 : 0);
    default:   return m[r];
    }
}
static void mfp_write(int r, uint8_t v)
{
    if ((r == TDDR || (r == TCDCR && (v ^ m[TCDCR]) & 7)) && tx_shift >= 0)
        fprintf(stderr, "\n*** warning at %.3fs: baud clock changed while sending '%c'\n", now, tx_shift);
    switch (r) {
    case IPRA: case IPRB: case ISRA: case ISRB: m[r] &= v; break;
    case IERA: case IERB: m[r] = v; m[r + 2] &= v; break;
    case UDR:
        if (!(m[TSR] & 1) || !chartime()) { fprintf(stderr, "\n*** warning at %.3fs: UART write while off\n", now); break; }
        if (tx_buf >= 0) fprintf(stderr, "\n*** warning: UART transmit overrun\n");
        tx_buf = v; break;
    case RSR: m[r] = (m[r] & 0x80) | (v & 0x7f); break;
    case TCDCR:
        if ((v ^ m[r]) & 0x70) tc_next = now + period(v >> 4, m[TCDR]);
        if ((v ^ m[r]) & 7) td_next = now + period(v, m[TDDR]);
        m[r] = v; break;
    default: m[r] = v;
    }
    if (r == GPDR || r == DDR) sd_pins(m[GPDR] | ~m[DDR]);
    irq();
}
static void mfp_run(void)
{
    double p;
    if ((p = period(m[TCDCR] >> 4, m[TCDR]))) while (now >= tc_next) { tc_next += p; event(5); }
    if ((p = period(m[TCDCR], m[TDDR])))      while (now >= td_next) { td_next += p; event(4); }
    if (tx_shift >= 0 && now >= tx_done) {
        putchar(tx_shift); fflush(stdout); if (out) fputc(tx_shift, out);
        if (olen < sizeof obuf - 1) obuf[olen++] = tx_shift;
        tx_shift = -1;
    }
    if (tx_shift < 0 && tx_buf >= 0 && chartime()) {
        double err = 10 / chartime() / 9600 - 1;
        if (err > .02 || err < -.02) fprintf(stderr, "\n*** warning: sending at %.0f baud\n", 10 / chartime());
        tx_shift = tx_buf; tx_buf = -1; tx_done = now + chartime(); event(10);
    }
    if (*rx && now >= rx_next && (m[RSR] & 1) && chartime()) {
        if (m[RSR] & 0x80) {
            m[RSR] |= 0x40;
            if (!overruns++) fprintf(stderr, "\n*** first UART receive overrun at %.3fs, PC=0x%06x SR=0x%04x\n",
                                     now, m68k_get_reg(NULL, M68K_REG_PC), m68k_get_reg(NULL, M68K_REG_SR));
        }
        else { m[UDR] = *rx; m[RSR] |= 0x80; event(12); }
        rx++; rx_next = now + chartime();
    }
}

/* ------------------------------------------- Xosera video, v0.27 gateware */
static const char *xfile;       /* -x: fitted, and where to save the screen */
static uint16_t xm[16], xr[0x10000], vram[0x10000]; static uint8_t xhi, xdhi;
static int xbad; static unsigned long xblits;
static void xbug(const char *w, unsigned a) { if (xbad++ < 10) fprintf(stderr, "\n*** Xosera: %s 0x%04x PC=%06x\n", w, a, m68k_get_reg(NULL, M68K_REG_PPC)); }
/* The v0.27 blitter, run to completion when BLIT_WORDS is written: D = A & B ^ C
 * per word, with nibble shift, first/last word masks and transparency. */
static void x_blit(void)
{
    uint16_t ctrl = xr[0x20], shift = xr[0x29], a = xr[0x22], b = xr[0x24], c = xr[0x26], d = xr[0x28];
    int decr = ctrl >> 4 & 1, sh = (shift & 3) * 4, t = ctrl >> 8;
    uint16_t lastA = 0, lastB = 0;
    for (unsigned line = 0; line <= xr[0x2a]; line++) {
        for (unsigned w = 0; w <= xr[0x2b]; w++) {
            uint16_t va = ctrl & 1 ? a : vram[a], vb = ctrl & 2 ? b : vram[b], sa = va, sb = vb;
            if (sh && !(ctrl & 1)) { sa = decr ? (va << sh | lastA >> (16 - sh)) : (lastA << (16 - sh) | va >> sh); lastA = va; }
            if (sh && !(ctrl & 2)) { sb = decr ? (vb << sh | lastB >> (16 - sh)) : (lastB << (16 - sh) | vb >> sh); lastB = vb; }
            uint16_t cc = ctrl & 8 ? sb : c, r = (sa & (ctrl & 4 ? ~sb : sb)) ^ cc;
            int m = 15;
            if (ctrl & 0x20) { m = ((sb >> 8 & 255) != t ? 12 : 0) | ((sb & 255) != t ? 3 : 0); }
            else for (int n = 0; n < 4; n++) if ((sb >> (12 - 4 * n) & 15) == ((n & 1 ? t : t >> 4) & 15)) m &= ~(8 >> n);
            if (w == 0) m &= shift >> 12;
            if (w == xr[0x2b]) m &= shift >> 8 & 15;
            uint16_t old = vram[d], keep = 0;
            for (int n = 0; n < 4; n++) if (!(m & 8 >> n)) keep |= 0xf000 >> 4 * n;
            vram[d] = (old & keep) | (r & ~keep);
            int step = decr ? -1 : 1;
            if (!(ctrl & 1)) a += step;
            if (!(ctrl & 2)) b += step;
            d += step;
        }
        if (ctrl & 1) a ^= xr[0x21]; else a += xr[0x21];
        if (ctrl & 2) b ^= xr[0x23]; else b += xr[0x23];
        c ^= xr[0x25];
        d += xr[0x27];
    }
    xblits++;
}
static unsigned x_read(unsigned a)
{
    int r = a >> 2 & 15, lo = a >> 1 & 1; uint16_t v = xm[r];
    if (r == 1 && xm[0] == 8) {         /* XR_SCANLINE: 525 lines at 60 Hz, 480 shown */
        int line = (int)(now * 60 * 525) % 525;
        v = line | (line >= 480 ? 0x8000 : 0);
    } else if (r == 1) v = xr[xm[0]];
    else if (r == 6 || r == 7) v = vram[xm[3]];
    else if (r == 14 || r == 15) v = vram[xm[13]];
    else if (r == 9) v = now * 10000;
    if (lo && (r == 6 || r == 7)) xm[3] += xm[2];
    if (lo && (r == 14 || r == 15)) xm[13] += xm[12];
    return lo ? v & 0xff : v >> 8;
}
static void x_write(unsigned a, unsigned b)
{
    int r = a >> 2 & 15; uint16_t v;
    int data = r == 6 || r == 7 || r == 14 || r == 15;  /* these have their own latch */
    if (!(a >> 1 & 1)) { if (data) xdhi = b; else xhi = b; return; }
    v = (data ? xdhi : xhi) << 8 | b;
    if (r == 1) {
        if (xm[0] >= 0x2c && xm[0] < 0x4000) xbug("write to XR", xm[0]);
        xr[xm[0]] = v;
        if (xm[0]++ == 0x2b) x_blit();
    } else if (r == 6 || r == 7) { vram[xm[5]] = v; xm[5] += xm[4]; }
    else if (r == 14 || r == 15) { vram[xm[13]] = v; xm[13] += xm[12]; }
    else if (r == 8) { if (v >> 4) xbug("SYS_CTRL", v); xm[8] = v; }
    else if (r > 8 && r < 12) xbug("write to XM", r);
    else xm[r] = v;
}
static void x_init(void)        /* as the firmware leaves it, with a full screen */
{
    static const uint16_t pa[] = { 0, 15, 0, 106 };
    memcpy(xr + 0x10, pa, sizeof pa); xr[0x18] = 0x80; xr[0x19] = 15; xr[0x1b] = 106;
    xr[0] = 0x808; xr[7] = xr[13] = 848; xr[14] = 480; xm[2] = xm[4] = 1; xm[8] = 15;
    for (int i = 0; i < 0x10000; i++) vram[i] = 0x0258;
    static const char id[] = "Xosera v0.27";  /* build info at the end of copper memory */
    for (int i = 0; i < 6; i++) xr[0xc7f0 + i] = id[2 * i] << 8 | id[2 * i + 1];
    xr[0xc7fe] = 0x5157; xr[0xc7ff] = 0x0027;           /* a made-up git hash */
}
static void x_save(const char *name)    /* columns, rows, palette, cells */
{
    FILE *f = fopen(name, "wb"); int w = xr[0x13], h = xr[14] / ((xr[0x11] & 15) + 1);
    if (xr[0x10] == 0x40) {             /* 1 bit per pixel bitmap */
        int stale = 0, first = 0;
        h = xr[14];
        if (xr[7] != w * 8 || xr[0x8000] != 0xfff || xr[0x800f]) xbug("odd bitmap mode", xr[7]);
        fprintf(f, "P4\n%d %d\n", w * 8, h);
        for (int i = 0; i < w * h; i++) {
            uint16_t c = vram[(uint16_t)(xr[0x12] + i)];
            if (c >> 8 != 0x0f) xbug("odd colour at", i);
            fputc(c & 255, f);
            unsigned base = ram[0x44f] << 16 | ram[0x450] << 8 | ram[0x451];    /* v_bas_ad */
            if (base + i < sizeof ram && ram[base + i] != (c & 255) && stale++ == 0) first = i;
        }
        if (stale) fprintf(stderr, "\n*** %s: %d bytes differ from RAM, the first at line %d, byte %d\n", name, stale, first / w, first % w);
        fclose(f); return;
    }
    if ((xr[0x10] & ~0x80) == 0x65) {   /* 8 bits per pixel bitmap, pixels doubled: a PPM picture */
        int lw = xr[0x13], pw = lw * 2, ph = xr[14] / 2;
        if (xr[7] != pw * 2 || xr[0x14] || xr[0x16]) xbug("odd 8-bit bitmap mode", xr[7]);
        fprintf(f, "P6\n%d %d\n255\n", pw, ph);
        for (int y = 0; y < ph; y++)
            for (int x = 0; x < pw; x++) {
                uint16_t wd = vram[(uint16_t)(xr[0x12] + y * lw + x / 2)];
                uint16_t c = xr[0x8000 + (x & 1 ? wd & 255 : wd >> 8)];
                fputc((c >> 8 & 15) * 17, f); fputc((c >> 4 & 15) * 17, f); fputc((c & 15) * 17, f);
            }
        fclose(f); return;
    }
    if (xr[0x10] || xr[0x16] || xr[0x14]) xbug("odd display mode", xr[0x10]);
    fprintf(f, "%d %d\n", w, h);
    for (int i = 0; i < 16; i++) fprintf(f, "%04x ", xr[0x8000 + i]);
    for (int y = 0; y < h; y++) { fputc('\n', f); for (int x = 0; x < w; x++) fprintf(f, "%04x ", vram[(uint16_t)(xr[0x12] + y * w + x)]); }
    fclose(f);
}
#define IS_X(a) ((a) >= 0xf80060 && (a) < 0xf800a0 && !((a) & 1))

/* ------------------------------------------------------------------- bus */
static unsigned rd8(unsigned a)
{
    a &= 0xffffff;
    if (a < 0x100000) return ram[a];
    if (a >= 0xfc0000) return 0xff;             /* ROM */
    if (IS_X(a)) { if (xfile) return x_read(a - 0xf80060); m68k_pulse_bus_error(); }
    if (a >= 0xf80000 && a & 1) return (a >> 1 & 31) < NREG ? mfp_read(a >> 1 & 31) : 0xff;
    die("read of undecoded address", a); return 0;
}
static void wr8(unsigned a, unsigned v)
{
    a &= 0xffffff; v &= 0xff;
    if (a < 0x100000) { ram[a] = v; return; }
    if (a >= 0xfc0000) {                        /* ignored, as on the board */
        if (!rom_writes++) fprintf(stderr, "\n*** write to ROM 0x%06x at %.3fs, PC=0x%06x (ignored)\n", a, now, m68k_get_reg(NULL, M68K_REG_PPC));
        return;
    }
    if (IS_X(a)) { if (xfile) { x_write(a - 0xf80060, v); return; } m68k_pulse_bus_error(); }
    if (a >= 0xf80000 && a & 1) { if ((a >> 1 & 31) < NREG) mfp_write(a >> 1 & 31, v); return; }
    die("write to undecoded address", a);
}
unsigned m68k_read_memory_8(unsigned a) { return rd8(a); }
unsigned m68k_read_memory_16(unsigned a)
{
    if ((a & 0xfc0000) == 0xf80000) return 0xff00 | rd8(a + 1);
    return rd8(a) << 8 | rd8(a + 1);
}
unsigned m68k_read_memory_32(unsigned a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
void m68k_write_memory_8(unsigned a, unsigned v) { wr8(a, v); }
void m68k_write_memory_16(unsigned a, unsigned v)
{
    if ((a & 0xfc0000) != 0xf80000) wr8(a, v >> 8);
    wr8(a + 1, v);
}
void m68k_write_memory_32(unsigned a, unsigned v) { m68k_write_memory_16(a, v >> 16); m68k_write_memory_16(a + 2, v); }
unsigned m68k_read_disassembler_8(unsigned a) { return ram[a & 0xfffff]; }
unsigned m68k_read_disassembler_16(unsigned a) { return m68k_read_memory_16(a); }
unsigned m68k_read_disassembler_32(unsigned a) { return m68k_read_memory_32(a); }

static char *unescape(char *s)
{
    char *r = s, *w = s;
    for (; *r; r++)
        if (*r == '\\' && (r[1] == 'r' || r[1] == 'e')) *w++ = *++r == 'r' ? '\r' : 27;
        else if (*r == '\\' && r[1] == 'x' && r[2] && r[3]) { char h[3] = { r[2], r[3], 0 }; *w++ = strtol(h, NULL, 16); r += 3; }
        else *w++ = *r;
    *w = 0; return s;
}
int main(int c, char **v)
{
    double limit = 120, end = 0, dend = 0; int i = 1; FILE *f;
    for (; i < c && v[i][0] == '-'; i++) {
        if (v[i][1] == 'v') verbose = 1;
        else if (v[i][1] == 'p') pico = 1;
        else if (v[i][1] == 'r') pico = pico_ro = 1;
        else if (v[i][1] == 'b') pico = pico_busy = 1;
        else if (v[i][1] == 'x') { xfile = v[++i]; x_init(); }
        else if (v[i][1] == 't') limit = atof(v[++i]);
        else if (v[i][1] == 'o') out = fopen(v[++i], "wb");
    }
    if (c < i + 2) { fprintf(stderr, "usage: see the top of r1sim.c\n"); return 1; }
    for (size_t k = 0; k < sizeof ram; k++) ram[k] = rand() >> 8;       /* RAM powers up with junk */
    if (!(f = fopen(v[i++], "rb"))) { perror("program"); return 1; }
    if (!fread(ram + 0x40000, 1, 0xc0000, f)) return 1;
    fclose(f);
    if (!(card = fopen(v[i++], "r+b"))) { perror("card"); return 1; }
    fseek(card, 0, SEEK_END); card_sectors = ftell(card) / 512;

    /* As the firmware leaves things: heartbeat running and interrupted */
    m[DDR] = 0xdf; m[GPDR] = 0x06; m[VR] = 0x48; m[TCDR] = 184; m[TDDR] = 3; m[TCDCR] = 0x71;
    m[UCR] = 0x88; m[TSR] = 5; m[RSR] = 1; m[IERB] = m[IMRB] = m[ISRB] = 0x20;

    m68k_init(); m68k_set_cpu_type(M68K_CPU_TYPE_68010); m68k_set_int_ack_callback(iack);
    ram[0] = 0; ram[1] = 0x10; ram[2] = ram[3] = 0; ram[4] = 0; ram[5] = 4; ram[6] = ram[7] = 0;
    m68k_pulse_reset();
    while (now < limit) {
        now += m68k_execute(60) / CPU_HZ;
        mfp_run();
        if (i < c) {
            if (!strcmp(v[i], "-s")) { if (!*rx) { rx = unescape(v[i + 1]); i += 2; rx_next = now + .05; } }
            else if (!strcmp(v[i], "-X")) { x_save(v[i + 1]); i += 2; }
            else if (!strcmp(v[i], "-r")) { fflush(card); if (system(v[i + 1])) fprintf(stderr, "\n*** -r failed: %s\n", v[i + 1]); fflush(card); i += 2; }
            else if (!strcmp(v[i], "-d")) { if (!*rx) { if (!dend) dend = now + atof(v[i + 1]); if (now > dend) { dend = 0; i += 2; } } }
            else { char *p; obuf[olen] = 0; if ((p = strstr(obuf + opos, v[i + 1]))) { opos = p - obuf + strlen(v[i + 1]); i += 2; } }
        } else if (!*rx) { if (!end) end = now + 2; if (now > end) break; }
    }
    if (xfile) x_save(xfile);
    if (xfile && xblits) fprintf(stderr, "\n--- Xosera: %lu blits\n", xblits);
    fprintf(stderr, "\n--- %.1fs simulated, PC=0x%06x, SD: %lu commands, %lu reads, %lu writes, %lu refused as busy; UART overruns: %d, ROM writes: %lu\n",
            now, m68k_get_reg(NULL, M68K_REG_PC), sd.cmds, sd.reads, sd.writes, sd.busy_refusals, overruns, rom_writes);
    if (i < c) { fprintf(stderr, "*** FAILED: still waiting at \"%s\"\n", v[i + 1]); return 1; }
    return 0;
}
