/*
 * Small library for the Mindset's own graphics modes
 *
 * The calls are described in the Mindset Software Developer's Guide.
 */
#include <string.h>
#include <sys/ioctl.h>
#include <linuxmt/ntty.h>       /* for DCGET_GRAPH/DCREL_GRAPH */
#include "mglib.h"

#define SYSFLAGS_ON_DISPLAY2    0x0400  /* second buffer is on display */
#define FIRSTCH     32                  /* characters in font */
#define NCHARS      96

struct mg_info mg;

static const struct mg_info modes[MG_MODES] = {
    { 320, 200,  2, 1, 2 },
    { 320, 200,  4, 2, 2 },
    { 320, 200, 16, 4, 1 },
    { 640, 200,  2, 1, 2 },
    { 640, 200,  4, 2, 1 },
    { 320, 400,  4, 2, 1 },
    { 640, 400,  2, 1, 1 },
};

static int is_open;
static int drawbuf;             /* buffer being drawn in, 0 or 1 */
static unsigned int bufseg[2];

/*
 * The BIOS wants all characters in one bitmap, side by side, with as many
 * bits per pixel as the screen has.
 */
static unsigned int fontbits[NCHARS * 8 / 2 * 4];
static struct {
    unsigned char type, excess;
    unsigned int width, height, rowbytes;
    unsigned int off, seg;
    unsigned char first, last;
} font;

static unsigned int dseg(void)
{
    unsigned int ds;

    __asm__ volatile ("mov %%ds,%0" : "=r" (ds));
    return ds;
}

static void draw(int func, int n, int dx, void *p)
{
    struct mg_regs r;

    r.ax = func << 8;
    r.bx = (unsigned int)p;
    r.cx = n;
    r.dx = dx;
    r.si = r.di = 0;            /* origin */
    r.es = dseg();
    mg_int(&r);
}

static void set_drawbuf(int n)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x0400;
    r.cx = mg.width / 8 * mg.bpp;       /* in bytes */
    r.dx = mg.height;
    r.es = bufseg[n];
    mg_int(&r);
    drawbuf = n;
}

/* is the second buffer on display? */
static int displayed(void)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x0100;
    mg_int(&r);
    return (r.bx & SYSFLAGS_ON_DISPLAY2) != 0;
}

static void init_font(void)
{
    struct mg_regs r;
    unsigned char __far *rom;
    unsigned char *bits = (unsigned char *)fontbits;
    unsigned long pixels;
    int c, y, bit, b;

    memset(&r, 0, sizeof(r));
    r.ax = 0x2500;              /* get address of 8x8 ROM font */
    mg_int(&r);
    rom = (unsigned char __far *)(((unsigned long)r.es << 16) | r.si);
    for (c = 0; c < NCHARS; c++) {
        for (y = 0; y < 8; y++) {
            b = rom[(c + FIRSTCH) * 8 + y];
            pixels = 0;
            for (bit = 0x80; bit; bit >>= 1) {
                pixels <<= mg.bpp;
                if (b & bit)
                    pixels |= mg.colors - 1;
            }
            for (bit = mg.bpp - 1; bit >= 0; bit--) {
                bits[(y * NCHARS + c) * mg.bpp + bit] = pixels;
                pixels >>= 8;
            }
        }
    }

    font.width = font.height = 8;
    font.rowbytes = NCHARS * mg.bpp;
    font.off = (unsigned int)fontbits;
    font.seg = dseg();
    font.first = FIRSTCH;
    font.last = FIRSTCH + NCHARS - 1;
    draw(0x1F, 0, 0, &font);
}

int mg_open(int mode)
{
    struct mg_regs r;

    if (mode < 0 || mode >= MG_MODES)
        return -1;
    if (!is_open) {             /* else only change the mode */
        if (ioctl(0, DCGET_GRAPH, 0) < 0)
            return -1;          /* stdin isn't the screen, or it's in use */
        is_open = 1;
    }
    mg_wait();
    mg = modes[mode];
    memset(&r, 0, sizeof(r));
    r.ax = mode;
    mg_int(&r);
    memset(&r, 0, sizeof(r));
    r.ax = 0x0E00;              /* get buffer info */
    mg_int(&r);
    bufseg[0] = r.bx;
    bufseg[1] = r.dx;
    set_drawbuf(mg.buffers == 2 ? !displayed() : 0);
    init_font();
    return 0;
}

void mg_close(void)
{
    if (is_open) {
        ioctl(0, DCREL_GRAPH, 0);       /* kernel sets text mode */
        is_open = 0;
    }
}

void mg_wait(void)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x1800;
    mg_int(&r);
}

void mg_flip(void)
{
    struct mg_regs r;

    mg_wait();
    if (mg.buffers < 2)
        return;
    memset(&r, 0, sizeof(r));
    r.ax = 0x1100;
    mg_int(&r);                 /* done by the next vertical blank */
    while (displayed() != drawbuf)
        ;
    set_drawbuf(!drawbuf);
}

void mg_palette(int border, int first, int n, unsigned int *colors)
{
    struct mg_regs r;

    r.ax = 0x0A00 | border;
    r.bx = (unsigned int)colors;
    r.cx = n;
    r.dx = first;
    r.si = r.di = 0;
    r.es = dseg();
    mg_int(&r);
}

void mg_transfer(int mode)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x0200;
    r.bx = mode;
    mg_int(&r);
}

void mg_clip(int left, int right, int top, int bottom)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x1400;
    r.si = left;
    r.di = right;
    r.cx = top;
    r.dx = bottom;
    mg_int(&r);
}

unsigned int mg_fill(int color)
{
    unsigned int pattern = 0;
    int i;

    for (i = 0; i < 16; i += mg.bpp)
        pattern = (pattern << mg.bpp) | (color & (mg.colors - 1));
    return pattern;
}

void mg_clear(int color)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x1E00;
    r.bx = mg_fill(color);
    mg_int(&r);
}

void mg_boxes(int n, struct mg_box *b)
{
    draw(0x09, n, 0, b);
}

void mg_box(int x, int y, int width, int height, int color)
{
    struct mg_box b;

    b.pattern = mg_fill(color);
    b.x = x;
    b.y = y;
    b.width = width;
    b.height = height;
    mg_boxes(1, &b);
    mg_wait();
}

void mg_points(int n, struct mg_point *p, int color)
{
    draw(0x0C, n, color << 8, p);
}

void mg_lines(int n, struct mg_point *p, int color)
{
    draw(0x0D, n, color << 8, p);
}

void mg_polygon(int n, struct mg_point *p, int color)
{
    draw(0x19, n, (color << 8) | color, p);
}

static void ellipse(int func, int x, int y, int rx, int ry, int color)
{
    struct mg_ellipse e;

    memset(&e, 0, sizeof(e));
    e.x = x;
    e.y = y;
    e.rx = rx;
    e.ry = ry;
    draw(func, 1, (color << 8) | color, &e);
    mg_wait();
}

void mg_disc(int x, int y, int rx, int ry, int color)
{
    ellipse(0x1A, x, y, rx, ry, color);
}

void mg_circle(int x, int y, int rx, int ry, int color)
{
    ellipse(0x1B, x, y, rx, ry, color);
}

void mg_text(int x, int y, char *s, int color)
{
    struct mg_regs r;
    struct {
        int x, y, len;
        unsigned int off, seg;
    } t;

    t.x = x;
    t.y = y;
    t.len = strlen(s);
    t.off = (unsigned int)s;
    t.seg = dseg();
    r.ax = 0x2100;
    r.bx = (unsigned int)&t;
    r.cx = 1 << 8;              /* one string, skip no characters */
    r.dx = color;               /* left to right */
    r.si = r.di = 0;
    r.es = dseg();
    mg_int(&r);
    mg_wait();
}
