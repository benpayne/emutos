/*
 * xosera_v027.c - console on a Xosera video card with v0.27 gateware
 *
 * This is for the rosco_m68k revision 1.x, with the card's registers at even
 * addresses.  The main registers were renumbered after v0.27: for newer
 * gateware see xosera.c & conout_xosera.c.
 *
 * The card is used in the video mode that the rosco_m68k firmware has set, as
 * a screen of 8x16 characters using the font in the card's tile memory.  Each
 * character is a word of VRAM: background (4 bits), foreground (4), code (8).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include "emutos.h"

#if CONF_WITH_XOSERA_V027

#include "conout.h"
#include "lineavars.h"
#include "vectors.h"
#include "xosera_v027.h"

#define XOSERA_BASE     0xf80060L

/* Main registers: byte offsets, the low byte being at offset+2 */
#define XM_XR_ADDR      0x00    /* address for XM_XR_DATA, incremented by writes */
#define XM_XR_DATA      0x04
#define XM_RD_INCR      0x08
#define XM_RD_ADDR      0x0c
#define XM_WR_INCR      0x10
#define XM_WR_ADDR      0x14
#define XM_DATA         0x18    /* followed by XM_DATA_2, for longword access */
#define XM_SYS_CTRL     0x20
#define XM_RW_INCR      0x30
#define XM_RW_ADDR      0x34
#define XM_RW_DATA      0x38

/* Extended registers */
#define XR_VID_CTRL     0x00
#define XR_COPP_CTRL    0x01
#define XR_VID_LEFT     0x06
#define XR_VID_RIGHT    0x07
#define XR_VID_HSIZE    0x0d
#define XR_VID_VSIZE    0x0e
#define XR_PA_GFX_CTRL  0x10
#define XR_PA_TILE_CTRL 0x11
#define XR_PA_DISP_ADDR 0x12
#define XR_PA_LINE_LEN  0x13
#define XR_PA_HV_SCROLL 0x14
#define XR_PA_HV_FSCALE 0x16
#define XR_PB_GFX_CTRL  0x18
#define XR_COLOR_ADDR   0x8000

#define GFX_BLANK       0x0080
#define CHAR_WIDTH      8
#define CHAR_HEIGHT     16
#define MAX_COLS        128

BOOL has_xosera;
UWORD xosera_cols, xosera_rows;

/* The default palette, as in screen.h: EmuTOS colour 0 is white, 15 is black */
static const UWORD palette[16] = {
    0x0fff, 0x0f00, 0x00f0, 0x0ff0, 0x000f, 0x0f0f, 0x00ff, 0x0555,
    0x0333, 0x0f33, 0x03f3, 0x0ff3, 0x033f, 0x0f3f, 0x03ff, 0x0000
};

/*
 * Register access.  MOVEP transfers all the bytes in one instruction, so an
 * interrupt can't come between the two halves of a register.
 */
#define xm_set(reg, value) \
    __asm__ volatile ("movep.w %0,%c1(%2)" \
        : : "d"((UWORD)(value)), "i"(reg), "a"(XOSERA_BASE) : "memory")

#define xm_get(reg) __extension__ \
({ \
    UWORD _value; \
    __asm__ volatile ("movep.w %c1(%2),%0" \
        : "=d"(_value) : "i"(reg), "a"(XOSERA_BASE) : "memory"); \
    _value; \
})

static void xr_set(UWORD reg, UWORD value)
{
    xm_set(XM_XR_ADDR, reg);
    xm_set(XM_XR_DATA, value);
}

static UWORD xr_get(UWORD reg)
{
    xm_set(XM_XR_ADDR, reg);
    return xm_get(XM_XR_DATA);
}

/* Set 'count' words of VRAM */
static void fill(UWORD addr, UWORD value, UWORD count)
{
    xm_set(XM_WR_ADDR, addr);
    while (count--)
        xm_set(XM_DATA, value);
}

/* Copy 'count' words of VRAM upwards in memory order */
static void copy(UWORD dest, UWORD src, UWORD count)
{
    UWORD pairs = count / 2;
    ULONG temp;

    xm_set(XM_RD_ADDR, src);
    xm_set(XM_WR_ADDR, dest);
    if (pairs) {
        __asm__ volatile (
            "subq.w  #1,%0\n"
            "1:\n\t"
            "movep.l %c3(%2),%1\n\t"
            "movep.l %1,%c3(%2)\n\t"
            "dbra    %0,1b\n\t"
            : "+d"(pairs), "=&d"(temp)
            : "a"(XOSERA_BASE), "i"(XM_DATA)
            : "cc", "memory");
    }
    if (count & 1)
        xm_set(XM_DATA, xm_get(XM_DATA));
}

/*
 * Look for the card and set up its screen
 */
void detect_xosera(void)
{
    UWORD incr, test, width, height;
    int i;

    has_xosera = FALSE;

    if (!check_read_byte(XOSERA_BASE))
        return;

    /* newer gateware has its timer here, so this also tells it apart */
    incr = xm_get(XM_RD_INCR);
    test = incr ^ 0xf5fa;
    xm_set(XM_RD_INCR, test);
    if (xm_get(XM_RD_INCR) != test)
        return;

    width = xr_get(XR_VID_HSIZE);
    height = xr_get(XR_VID_VSIZE);
    if ((width < 640) || (width > MAX_COLS * CHAR_WIDTH)
     || (height < 400) || (height > 1024))
        return;

    xosera_cols = width / CHAR_WIDTH;
    xosera_rows = height / CHAR_HEIGHT;

    xm_set(XM_SYS_CTRL, 0x000f);        /* interrupts off, all nibbles writable */
    xm_set(XM_RD_INCR, 1);
    xm_set(XM_WR_INCR, 1);
    xm_set(XM_RW_INCR, 0);

    /* playfield A is the screen: 1 bit per pixel tiles of 8x16, font at tile
     * memory 0, characters at VRAM 0.  playfield B is off.
     */
    xr_set(XR_PA_GFX_CTRL, GFX_BLANK);
    xr_set(XR_PB_GFX_CTRL, GFX_BLANK);
    xr_set(XR_COPP_CTRL, 0);
    xr_set(XR_VID_CTRL, 0);
    xr_set(XR_VID_LEFT, 0);
    xr_set(XR_VID_RIGHT, width);
    xr_set(XR_PA_TILE_CTRL, CHAR_HEIGHT - 1);
    xr_set(XR_PA_DISP_ADDR, 0);
    xr_set(XR_PA_LINE_LEN, xosera_cols);
    xr_set(XR_PA_HV_SCROLL, 0);
    xr_set(XR_PA_HV_FSCALE, 0);

    xm_set(XM_XR_ADDR, XR_COLOR_ADDR);
    for (i = 0; i < ARRAY_SIZE(palette); i++)
        xm_set(XM_XR_DATA, palette[i]);

    fill(0, 0x0f00 | ' ', xosera_cols * (xosera_rows + 1));
    xr_set(XR_PA_GFX_CTRL, 0);

    has_xosera = TRUE;
}

/*
 * The lowlevel console functions, see conout.c
 *
 * Without the card nothing is displayed: the console is the serial port.
 * The cursor position must be maintained all the same.
 */

static UWORD cell_addr(UWORD x, UWORD y)
{
    return (v_cel_mx + 1) * y + x;
}

/*
 * invert_cell - swap the foreground & background of a cell
 *
 * This is also called by the cursor blink interrupt.  It has its own address
 * and data registers, so as not to disturb the others.
 */
void invert_cell(int x, int y)
{
    UWORD cell;

    if (!has_xosera)
        return;

    xm_set(XM_RW_ADDR, cell_addr(x, y));
    cell = xm_get(XM_RW_DATA);
    xm_set(XM_RW_DATA, ((cell & 0x0f00) << 4) | ((cell & 0xf000) >> 4) | (cell & 0x00ff));
}

void move_cursor(int x, int y)
{
    /* clamp x,y to valid ranges */
    if (x < 0)
        x = 0;
    else if (x > v_cel_mx)
        x = v_cel_mx;

    if (y < 0)
        y = 0;
    else if (y > v_cel_my)
        y = v_cel_my;

    /* not visible: just set the new position */
    if (!(v_stat_0 & M_CVIS)) {
        v_cur_cx = x;
        v_cur_cy = y;
        return;
    }

    v_stat_0 &= ~M_CVIS;                /* start of critical section */

    /* erase the old cursor, unless it's flashing and currently off */
    if (!(v_stat_0 & M_CFLASH) || (v_stat_0 & M_CSTATE))
        invert_cell(v_cur_cx, v_cur_cy);

    v_cur_cx = x;
    v_cur_cy = y;
    invert_cell(x, y);                  /* always show it when it moves */
    v_stat_0 |= M_CSTATE;
    v_cur_tim = v_period;               /* reset the timer */

    v_stat_0 |= M_CVIS;                 /* end of critical section */
}

/*
 * blank_out - fill a region of cells (inclusive) with the background colour
 */
void blank_out(int topx, int topy, int botx, int boty)
{
    UWORD blank = (v_col_bg << 12) | ((v_col_fg & 0x0f) << 8) | ' ';

    if (!has_xosera)
        return;

    for ( ; topy <= boty; topy++)
        fill(cell_addr(topx, topy), blank, botx - topx + 1);
}

/*
 * scroll_up - delete a line, the lines below it move up
 */
void scroll_up(UWORD top_line)
{
    if (has_xosera)
        copy(cell_addr(0, top_line), cell_addr(0, top_line + 1),
             (v_cel_my - top_line) * (v_cel_mx + 1));

    blank_out(0, v_cel_my, v_cel_mx, v_cel_my);
}

/*
 * scroll_down - insert a line, the lines from there on move down
 */
void scroll_down(UWORD start_line)
{
    int y;

    if (has_xosera)
        for (y = v_cel_my; y > (int)start_line; y--)
            copy(cell_addr(0, y), cell_addr(0, y - 1), v_cel_mx + 1);

    blank_out(0, start_line, v_cel_mx, start_line);
}

void ascii_out(int ch)
{
    BOOL visible = v_stat_0 & M_CVIS;
    UWORD colour;

    v_stat_0 &= ~M_CVIS;                /* start of critical section */

    /* this covers the cursor */
    if (has_xosera) {
        if (v_stat_0 & M_REVID)
            colour = (v_col_fg << 12) | ((v_col_bg & 0x0f) << 8);
        else
            colour = (v_col_bg << 12) | ((v_col_fg & 0x0f) << 8);
        xm_set(XM_WR_ADDR, cell_addr(v_cur_cx, v_cur_cy));
        xm_set(XM_DATA, colour | (ch & 0xff));
    }

    if (v_cur_cx < v_cel_mx)
        v_cur_cx++;
    else if (v_stat_0 & M_CEOL) {       /* wrap at end of line */
        v_cur_cx = 0;
        if (v_cur_cy < v_cel_my)
            v_cur_cy++;
        else
            scroll_up(0);
    }

    if (visible) {
        invert_cell(v_cur_cx, v_cur_cy);
        v_stat_0 |= M_CSTATE;
        v_cur_tim = v_period;
        v_stat_0 |= M_CVIS;             /* end of critical section */
    }
}

#endif /* CONF_WITH_XOSERA_V027 */
