/* ui: the loading screen and the error screen, on the ULA.
 *
 * The ULA shows its shadow screen in bank 7 (NextReg 0x69 bit 6), page 14,
 * because bank 5's screen at 0x4000 holds the tables (wolf.h). The text is
 * in the ROM's font, copied to main memory at start-up so it can be drawn
 * while MMU0 holds other pages. Each drawing maps page 14 in MMU7 and puts
 * the old page back, so code in any bank, and sp_file_map_load's progress
 * callback, can call these functions.
 *
 * The screen: the game's name, the step in progress, a bar of 28
 * attribute cells for the progress of that step.
 *
 * Links in main memory.
 */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>

#include "wolf.h"

#define UI_PAGE         14              /* bank 7, first half: the shadow screen */
#define SCR             ((uint8_t *)0xE000)
#define ATTR            ((uint8_t *)0xF800)
#define BAR_ROW         12
#define BAR_COL         2
#define BAR_CELLS       28
#define ATTR_TEXT       0x47            /* bright white on black */
#define ATTR_EMPTY      0x48            /* bright, blue paper */
#define ATTR_FULL       0x70            /* bright, yellow paper */

uint8_t ui_font[768];
static uint8_t bar_cells;

static const char *const step_name[] = {
    "Reading VSWAP.WL1",
    "Reading GAMEMAPS.WL1",
    "Building tables",
    "Reading VGAGRAPH.WL1",
    "Unpacking graphics",
    "Unpacking title",
    "Converting music",
};

static uint8_t old7;

static void map_on(void)
{
    old7 = ZXN_READ_REG(0x57);
    ZXN_WRITE_MMU7(UI_PAGE);
}

static void map_off(void)
{
    ZXN_NEXTREGA(0x57, old7);
}

/* At most n characters of s at a character row and column, page 14 in
   MMU7. */
static void text_n(uint8_t row, uint8_t col, const char *s, uint8_t n)
{
    uint8_t *scr, i;
    const uint8_t *glyph;

    for (; n && *s && col < 32; --n, ++s, ++col) {
        scr = SCR + ((row & 0x18) << 8) + ((row & 7) << 5) + col;
        glyph = ui_font + (uint16_t)(*s - 32) * 8;
        for (i = 0; i < 8; ++i, scr += 256)
            *scr = glyph[i];
    }
}

static void text_at(uint8_t row, uint8_t col, const char *s)
{
    text_n(row, col, s, 255);
}

static void clear_rows(uint8_t first, uint8_t n)
{
    uint8_t r, i;

    for (r = first; r < first + n; ++r) {
        for (i = 0; i < 8; ++i)
            memset(SCR + ((r & 0x18) << 8) + ((r & 7) << 5) + i * 256, 0, 32);
        memset(ATTR + r * 32, ATTR_TEXT, 32);
    }
}

/* Copies the ROM's font; the ROM must be in MMU0 (it is at start-up). */
void ui_init(void)
{
    memcpy(ui_font, (const void *)0x3D00, sizeof ui_font);
}

void ui_show(void)
{
    map_on();
    memset(SCR, 0, 6144);
    memset(ATTR, ATTR_TEXT, 768);
    text_at(3, 9, "WOLFENSTEIN 3D");
    text_at(5, 6, "for ZX Spectrum Next");
    map_off();
    ZXN_WRITE_REG(0x4A, 0);
    ZXN_WRITE_REG(0x69, 0x40);          /* Layer 2 off, the shadow screen */
    ZXN_WRITE_REG(0x68, 0);             /* ULA on */
}

/* Layer 2 instead of the ULA. */
void ui_hide(void)
{
    ZXN_WRITE_REG(0x68, 0x80);          /* ULA off */
    ZXN_WRITE_REG(0x69, 0x80);          /* Layer 2 on, normal screen */
}

void ui_step(uint8_t step)
{
    uint8_t i;

    bar_cells = 0;
    map_on();
    clear_rows(10, 1);
    text_at(10, 2, step_name[step]);
    for (i = 0; i < BAR_CELLS; ++i)
        ATTR[BAR_ROW * 32 + BAR_COL + i] = ATTR_EMPTY;
    map_off();
}

void ui_progress(uint16_t done, uint16_t total)
{
    uint8_t part, cells;

    if (!total)
        return;
    part = done >= total ? 255 : (uint8_t)(((uint32_t)done * 255) / total);
    cells = (uint8_t)(((uint16_t)part * BAR_CELLS) / 255);
    if (cells == bar_cells)
        return;
    map_on();
    while (bar_cells < cells)
        ATTR[BAR_ROW * 32 + BAR_COL + bar_cells++] = ATTR_FULL;
    while (bar_cells > cells)           /* a new part of the step starts at 0 */
        ATTR[BAR_ROW * 32 + BAR_COL + --bar_cells] = ATTR_EMPTY;
    map_off();
}

/* sp_file_map_load's progress: file sectors mapped of the total. */
void ui_map_progress(uint32_t done, uint32_t total)
{
    ui_progress((uint16_t)(done >> 4), (uint16_t)(total >> 4));
}

/* A load failed: wl_status says how, wl_err_file which file. */
static const char *const file_name[6] = {
    "VSWAP.WL1", "MAPHEAD.WL1", "GAMEMAPS.WL1", "VGADICT.WL1", "VGAHEAD.WL1", "VGAGRAPH.WL1"
};

/* The message starts at row 10, column 0, and wraps between words at
   the screen edge: with the longest file name some messages are wider
   than the 32 columns. */
#define SAY_ROW         10

static uint8_t say_row, say_col;

static void say(const char *s)
{
    uint8_t n;

    while (*s) {
        if (*s == ' ') {
            if (say_col)
                ++say_col;
            ++s;
            continue;
        }
        for (n = 0; s[n] && s[n] != ' '; ++n) {
        }
        if (say_col + n > 32 && say_col) {
            ++say_row;
            say_col = 0;
        }
        text_n(say_row, say_col, s, n);
        say_col += n;
        s += n;
    }
}

/* v in decimal, with no leading zeros. */
static void say_num(uint8_t v)
{
    char num[4];
    char *p = num + 3;

    *p = 0;
    do {
        *--p = '0' + v % 10;
        v /= 10;
    } while (v);
    say(p);
}

void ui_error(void)
{
    const char *name = file_name[wl_err_file < 6 ? wl_err_file : 0];

    ui_show();
    map_on();
    clear_rows(10, 8);
    say_row = SAY_ROW;
    say_col = 0;
    switch (wl_status) {
    case WL_ST_ERR_RAM:
        say("2MB RAM needed");
        break;
    case WL_ST_ERR_DEFRAG:
        say("Run .DEFRAG on ");
        say(name);
        break;
    case WL_ST_ERR_OPEN:
        if (wl_errno == ESX_ENOENT) {
            say(name);
            say(" not found");
        } else {
            say("Error ");
            say_num(wl_errno);
            say(" opening ");
            say(name);
        }
        break;
    case WL_ST_ERR_MAP:
        say(name);
        say(" is not on the SD card");
        break;
    case WL_ST_ERR_LEVEL:
    case WL_ST_ERR_DATA:
        say(name);
        say(" is the wrong version");
        break;
    default:
        say("Error ");
        say_num(wl_errno);
        say(" reading ");
        say(name);
        break;
    }
    map_off();
}
