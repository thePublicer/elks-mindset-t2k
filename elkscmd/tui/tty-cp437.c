/* IBM PC cp437 display routines */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <sys/select.h>
#include <time.h>
#include "unikey.h"
#include "runes.h"

/* 16-color palette positions (not ANSI colors) */
#define BLACK         0
#define BLUE          1
#define GREEN         2
#define CYAN          3
#define RED           4
#define MAGENTA       5
#define BROWN         6
#define LIGHTGRAY     7
#define DARKGRAY      8
#define LIGHTBLUE     9
#define LIGHTGREEN   10
#define LIGHTCYAN    11
#define LIGHTRED     12
#define LIGHTMAGENTA 13
#define YELLOW       14
#define WHITE        15

/* Default 16-color fg, 8 color bg palette                         */
/*                                  0   1   2   3   4   5   6   7
                                   blk blu grn cyn red mag yel wht */
static const int ansi_colors[16] = {30, 34, 32, 36, 31, 35, 33, 37,
                                    90, 94, 92, 96, 91, 95, 93, 97 };

/* two 16-color palettes, fg_pal256 used on 256-color capable terminals */
static const int *fg_pal16 = ansi_colors;
static const int *fg_pal256;

/* Set non-standard 16-color fg palettes, for use on 16-color or 256-color terminals */
void tty_setfgpalette(const int *pal16, const int *pal256)
{
    fg_pal16 = pal16;
    fg_pal256 = pal256;
}

#if ELKS
static int elks_displayable(int c)
{
    /* switch kept as documentation;
     * bit tests below are smaller and faster
     */
#if 0
    switch (c) {
    case '\0':
    case '\007':
    case '\b':
    case '\t':
    case '\r':
    case '\n':
    case '\033':
        return 0;
    }
    return 1;
#else
    /* Not displayable:
     * \0    0x00  0001
     * \007  0x07  0080
     * \b    0x08  0100
     * \t    0x09  0200
     * \n    0x0a  0400
     * \r    0x0d  2000
     * \033  0x1d
     */
    if (c == '\033')
        return 0;
    if (c & 0xFFF0)
        return 1;
    return ~0x2781 & (1U << c);
#endif
}
#endif

/* true if the terminal shows no colors, it's faster not to send them */
#if MONO_CONSOLE
#define ismono()    iselksconsole
#else
#define ismono()    0
#endif

/* convert CP 437 byte to string + NUL, depending on platform */
int cp437tostr(char *s, int c)
{
    extern unsigned short kCp437[256];

#if ELKS
    if (iselksconsole) {
        if (!elks_displayable(c & 255))
            c = '?';
        s[0] = (char)c;
        s[1] = '\0';
        return 1;
    }
#endif
    return runetostr(s, kCp437[c & 255]);
}

static int COLS = 80;
static int LINES = 25;
static char *video_ram;
static unsigned char *shown;   /* what the terminal shows, as sent */

char *tty_allocate_screen(int cols, int lines)
{
    if (cols) COLS = cols;
    if (lines) LINES = lines;
    video_ram = calloc(COLS * LINES * 2, 1);
    shown = malloc(COLS * LINES * 2);   /* without it every cell is sent each time */
    if (shown)
        memset(shown, 0xFF, COLS * LINES * 2);
    return video_ram;
}

/* output number up to 255 without the slow printf */
static void putnum(int n)
{
    if (n >= 100)
        putc('0' + n / 100, stdout);
    if (n >= 10)
        putc('0' + n / 10 % 10, stdout);
    putc('0' + n % 10, stdout);
}

static void put_fg(const int *pal, int fg)
{
    fputs(pal == fg_pal256 ? "\033[38;5;" : "\033[", stdout);
    putnum(pal[fg]);
    putc('m', stdout);
}

static void put_bg(int bg)
{
    fputs("\033[", stdout);
    putnum(ansi_colors[bg] + 10);
    putc('m', stdout);
}

#define INVISIBLE   0x80

static unsigned char attr_shown[128];   /* attribute as sent, for each attribute */

static void init_attrs(const int *pal)
{
    int fg, bg, i, a;

    for (i=0; i<128; i++) {
        fg = i & 0x0F;                  /* 16 fg colors */
        bg = i >> 4;                    /*  8 bg colors */
        for (a=0; pal[a] != pal[fg]; a++)
            continue;                   /* first fg with the same color */
        a |= i & 0x70;
        if (ismono())
            a = 0;
        /* monochrome displays would show these characters, send spaces */
        if (fg_pal16[fg] == ansi_colors[bg])
            a |= INVISIBLE;
        attr_shown[i] = a;
    }
}

/* Send the cells that have changed since the last call */
void tty_output_screen(int flush)
{
    static const int *lastpal;
    int r, c;
    int curattr = -1;                       /* current colors */
    int next;                               /* column after last character sent */
    unsigned char ch, attr;
    unsigned char *cell = (unsigned char *)video_ram;
    unsigned char *old = shown;
    const int *pal = (fg_pal256 && !iselksconsole)? fg_pal256: fg_pal16;
    char buf[16];

    if (pal != lastpal) {
        init_attrs(pal);
        lastpal = pal;
    }
    if (ismono())
        curattr = 0;

    fputs("\033[?25l", stdout);             /* cursor off */
    for (r=0; r<LINES; r++) {
        next = -1;
        for (c=0; c<COLS; c++, cell+=2) {
            ch = cell[0];
            attr = attr_shown[cell[1] & 0x7F];
            if (ch == 0 || (attr & INVISIBLE))
                ch = ' ';
            if (ch == ' ')
                attr &= 0x70;               /* fg doesn't matter */
            if (old) {
                old += 2;
                if (old[-2] == ch && old[-1] == attr)
                    continue;
                old[-2] = ch;
                old[-1] = attr;
            }
            if (c != next) {
                fputs("\033[", stdout);
                putnum(r + 1);
                putc(';', stdout);
                putnum(c + 1);
                putc('H', stdout);
            }
            if (attr != curattr) {
                if (curattr == -1 || ((attr ^ curattr) & 0x70))
                    put_bg(attr >> 4);
                put_fg(pal, attr & 0x0F);
                curattr = attr;
            }
            if (cp437tostr(buf, ch))
                fputs(buf, stdout);
            next = c + 1;
        }
    }
    if (!ismono())
        fputs("\033[1;0;0m", stdout);       /* reset attrs, cursor left off */
    if (flush)
        fflush(stdout);
}
