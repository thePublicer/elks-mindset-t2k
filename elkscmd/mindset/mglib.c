/*
 * Small library for the Mindset's own graphics modes
 *
 * Modes, buffers and the palette are set by the graphics BIOS, described in the
 * Mindset Software Developer's Guide. All drawing is done here with the graphics
 * coprocessor (GCP). The shapes have the same pixels as those of the BIOS.
 *
 * The GCP reads a mailbox in the frame buffer: status, global mode and the address of a
 * command of 14 words, and starts with a write to port 8300h. It takes words high byte
 * first. The command that the BIOS made when it set the mode is filled in here, in the
 * way the BIOS does it, so that both can be used in turn.
 */
#include <string.h>
#include <sys/ioctl.h>
#include <linuxmt/ntty.h>       /* for DCGET_GRAPH/DCREL_GRAPH */
#include "mglib.h"

#define SYSFLAGS_ON_DISPLAY2    0x0400  /* second buffer is on display */
#define FIRSTCH     32                  /* characters in font */
#define NCHARS      96
#define MAXROWS     400

#define MAILBOX     ((FARWORD)0xB8007D74)
#define GCP_DONE    0x0200              /* in the status word */
#define GCP_START   0x8300

/* words of the command, addresses are of whole words and shifts count from the right */
#define C_PATTERN   (-1)                /* word before the command, only for the BIOS and here */
#define C_MODE      0
#define C_SRCADDR   1
#define C_SRCSHIFT  2
#define C_DSTADDR   3
#define C_DSTSHIFT  4
#define C_WIDTH     5                   /* in bits */
#define C_HEIGHT    6
#define C_SRCPITCH  7
#define C_DSTPITCH  8
#define C_READMASK  9
#define C_SRCSEG    10
#define C_DSTSEG    11

/* bits of C_MODE, as the CPU sees them */
#define MODE_SRCINC 0x0001              /* advance in the source, not set for a pattern */
#define MODE_WORDS  0x0002              /* fill C_WIDTH bytes in a row with the source word */
#define MODE_BPP    0x0018              /* set by the BIOS */

typedef volatile unsigned int __far *FARWORD;

/* mgint.S */
extern void mg_blit(int x, int y, int width, int height);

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

/* characters of the ROM font with as many bits per pixel as the screen, 8 rows of words */
static unsigned int fontbits[NCHARS * 8 / 2 * 4];
static unsigned int glyphrow;           /* bytes in a row of a character */

/* used by mg_blit, too */
FARWORD mg_cmd;
unsigned int mg_base;                   /* offset of the buffer being drawn in */
unsigned int mg_pitch;                  /* bytes in a row */
unsigned char mg_shift;                 /* log2 of bits per pixel */

static unsigned int cmdseg, cmdoff;     /* as the GCP wants them */
static unsigned int cmdmode;            /* bits per pixel and transfer mode */
static int clipleft, clipright, cliptop, clipbottom;    /* last ones are inside */

/* first and last pixel of each row of a filled shape */
static int rowmin[MAXROWS], rowmax[MAXROWS];

static inline __attribute__((always_inline)) unsigned int swap(unsigned int v)
{
    __asm__ ("xchg %%al,%%ah" : "+a" (v));
    return v;
}

static unsigned int dseg(void)
{
    unsigned int ds;

    __asm__ volatile ("mov %%ds,%0" : "=r" (ds));
    return ds;
}

/*
 * Wait until the GCP is done, before changing the command. Interrupts are taken
 * meanwhile, which WAIT (for the GCP's BUSY pin) could delay, so that comes last.
 */
static void gcp_wait(void)
{
    __asm__ volatile (
        "push %%es\n\t"
        "mov %0,%%es\n\t"
        "jmp 2f\n"
        "1:\n\t"
        "mov $6,%%cx\n"                  /* reading takes memory cycles from the GCP */
        "3:\n\t"
        "loop 3b\n"
        "2:\n\t"
        "testw %1,%%es:(%%bx)\n\t"
        "jz 1b\n\t"
        ".byte 0x9B\n\t"                /* WAIT */
        "pop %%es"
        : : "a" (0xB800), "i" (GCP_DONE), "b" (0x7D74) : "cx", "cc", "memory");
}

static void gcp_start(void)
{
    __asm__ volatile (
        "push %%es\n\t"
        "mov %%ax,%%es\n\t"
        "cli\n\t"
        "movw $0,%%es:(%%bx)\n\t"
        "sti\n\t"
        "out %%ax,%%dx\n\t"
        "pop %%es"
        : : "a" (0xB800), "b" (0x7D74), "d" (GCP_START) : "cc", "memory");
}

static void set_drawbuf(int n)
{
    struct mg_regs r;

    memset(&r, 0, sizeof(r));
    r.ax = 0x0400;
    r.cx = mg_pitch;
    r.dx = mg.height;
    r.es = bufseg[n];
    mg_int(&r);                 /* fills in C_DSTSEG and C_DSTPITCH */
    drawbuf = n;
    mg_base = 0;
    clipleft = cliptop = 0;     /* the BIOS resets its own, too */
    clipright = mg.width - 1;
    clipbottom = mg.height - 1;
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
    unsigned char *to = (unsigned char *)fontbits;
    unsigned int bits, pixels;
    int n, i, bit;

    memset(&r, 0, sizeof(r));
    r.ax = 0x2500;              /* get address of 8x8 ROM font */
    mg_int(&r);
    rom = (unsigned char __far *)(((unsigned long)r.es << 16) | r.si) + FIRSTCH * 8;
    glyphrow = mg.bpp == 4 ? 4 : 2;
    for (n = NCHARS * 8; n > 0; n--) {
        bits = *rom++;
        for (i = 0; i < mg.bpp; i++) {
            pixels = 0;
            for (bit = 0; bit < 8; bit += mg.bpp) {
                pixels <<= mg.bpp;
                if (bits & 0x80)
                    pixels |= mg.colors - 1;
                bits <<= 1;
            }
            *to++ = pixels;
        }
        if (mg.bpp == 1)
            to++;
    }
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
    } else
        gcp_wait();
    mg = modes[mode];
    mg_shift = mg.bpp >> 1;
    mg_pitch = mg.width / 8 * mg.bpp;
    memset(&r, 0, sizeof(r));
    r.ax = mode;
    mg_int(&r);
    memset(&r, 0, sizeof(r));
    r.ax = 0x0E00;              /* get buffer info */
    mg_int(&r);
    bufseg[0] = r.bx;
    bufseg[1] = r.dx;
    cmdoff = MAILBOX[2];
    cmdseg = MAILBOX[3];
    mg_cmd = (FARWORD)(((unsigned long)swap(cmdseg) << 16) | swap(cmdoff));
    cmdmode = mg_cmd[C_MODE] & MODE_BPP;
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
    gcp_wait();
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
    cmdmode = (cmdmode & MODE_BPP) | ((mode & 7) << 10);
    if (mode & MG_TRANSPARENT)
        cmdmode |= 0x4000;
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
    mg_int(&r);                 /* for other BIOS calls */
    clipleft = left < 0 ? 0 : left;
    cliptop = top < 0 ? 0 : top;
    clipright = (unsigned)right > mg.width - 1 ? mg.width - 1 : right;
    clipbottom = (unsigned)bottom > mg.height - 1 ? mg.height - 1 : bottom;
}

unsigned int mg_fill(int color)
{
    unsigned int pattern = 0;
    int i;

    for (i = 0; i < 16; i += mg.bpp)
        pattern = (pattern << mg.bpp) | (color & (mg.colors - 1));
    return pattern;
}

/* the same for all fills until the next copy, also waits for the last command */
static void set_pattern(unsigned int pattern)
{
    gcp_wait();
    mg_cmd[C_PATTERN] = pattern;
    mg_cmd[C_MODE] = cmdmode;
    mg_cmd[C_SRCADDR] = swap(swap(cmdoff) - 2);
    mg_cmd[C_SRCSHIFT] = swap(15);
    mg_cmd[C_SRCPITCH] = swap(2);
    mg_cmd[C_READMASK] = 0xFFFF;
    mg_cmd[C_SRCSEG] = cmdseg;
}

/* fill columns x to x2 of rows y to y2 with the pattern, starting at the left */
static void fill(int x, int y, int x2, int y2)
{
    if (x < clipleft)
        x = clipleft;
    if (y < cliptop)
        y = cliptop;
    if (x2 > clipright)
        x2 = clipright;
    if (y2 > clipbottom)
        y2 = clipbottom;
    if (x <= x2 && y <= y2)
        mg_blit(x, y, x2 - x + 1, y2 - y + 1);
}

/* the whole buffer, whatever the clipping rectangle and transfer mode are */
void mg_clear(int color)
{
    set_pattern(mg_fill(color));
    mg_cmd[C_MODE] = (cmdmode & MODE_BPP) | MODE_WORDS;
    mg_cmd[C_DSTADDR] = swap(mg_base);
    mg_cmd[C_DSTSHIFT] = swap(15);
    mg_cmd[C_WIDTH] = swap(mg_pitch * mg.height);
    gcp_start();
    gcp_wait();
    mg_cmd[C_MODE] = cmdmode;      /* the BIOS expects it to stay */
}

void mg_boxes(int n, struct mg_box *b)
{
    for (; n > 0; n--, b++) {
        if (b->width <= 0 || b->height <= 0)
            continue;
        set_pattern(b->pattern);
        fill(b->x, b->y, b->x + b->width - 1, b->y + b->height - 1);
    }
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
}

void mg_points(int n, struct mg_point *p, int color)
{
    set_pattern(mg_fill(color));
    for (; n > 0; n--, p++)
        fill(p->x, p->y, p->x, p->y);
}

/* add columns x to x2 to a row of a filled shape */
static void add_row(int y, int x, int x2)
{
    if (y < cliptop || y > clipbottom)
        return;
    if (x < rowmin[y])
        rowmin[y] = x;
    if (x2 > rowmax[y])
        rowmax[y] = x2;
}

/* start a filled shape of rows y to y2 */
static void begin_rows(int y, int y2)
{
    if (y < cliptop)
        y = cliptop;
    for (; y <= y2 && y <= clipbottom; y++) {
        rowmin[y] = 32767;
        rowmax[y] = -32767;
    }
}

static void fill_rows(int y, int y2)
{
    int first;

    if (y < cliptop)
        y = cliptop;
    if (y2 > clipbottom)
        y2 = clipbottom;
    while (y <= y2) {
        first = y;              /* as many equal rows as possible at once */
        do {
            y++;
        } while (y <= y2 && rowmin[y] == rowmin[first] && rowmax[y] == rowmax[first]);
        fill(rowmin[first], first, rowmax[first], y - 1);
    }
}

/* n * a / b, rounded */
static int scale(int n, int a, int b)
{
    int q, r;

    __asm__ ("imulw %3\n\tidivw %4"
        : "=a" (q), "=&d" (r) : "0" (n), "r" (a), "r" (b) : "cc");
    if (r) {
        a = ((r ^ b) < 0) ? -1 : 1;
        if (r < 0)
            r = -r;
        if (b < 0)
            b = -b;
        if (r >= b - r)
            q += a;
    }
    return q;
}

/* a line in pieces along its longer side, each filled at once or added to a shape */
static void line(int x, int y, int x2, int y2, void (*piece)(int, int, int, int))
{
    int dx, dy, step, d, t;

    if (y > y2) {               /* always down */
        t = x, x = x2, x2 = t;
        t = y, y = y2, y2 = t;
    }
    dx = x2 - x;
    dy = y2 - y;
    step = 1;
    if (dx < 0) {
        dx = -dx;
        step = -1;
    }
    if (dx == 0 || dy == 0)
        piece(step > 0 ? x : x2, y, dx + 1, dy + 1);
    else if (dy <= dx) {
        dy <<= 1;
        d = dy - dx;
        dx <<= 1;
        for (t = x; x != x2; ) {
            x += step;
            if (d >= 0) {
                if (step > 0)
                    piece(t, y, x - t, 1);
                else
                    piece(x + 1, y, t - x, 1);
                t = x;
                y++;
                d -= dx;
            }
            d += dy;
        }
        if (step > 0)
            piece(t, y, x - t + 1, 1);
        else
            piece(x, y, t - x + 1, 1);
    } else {
        dx <<= 1;
        d = dx - dy;
        dy <<= 1;
        for (t = y; y != y2; ) {
            y++;
            if (d >= 0) {
                piece(x, t, 1, y - t);
                t = y;
                x += step;
                d -= dy;
            }
            d += dx;
        }
        piece(x, t, 1, y - t + 1);
    }
}

static int outside(int x, int y)
{
    return (x < clipleft ? 1 : x > clipright ? 2 : 0) |
        (y < cliptop ? 4 : y > clipbottom ? 8 : 0);
}

/* move the ends to the edge of the clipping rectangle, as the BIOS does it */
static void clipped_line(int x, int y, int x2, int y2)
{
    int out, out2, t;

    if (y > y2) {
        t = x, x = x2, x2 = t;
        t = y, y = y2, y2 = t;
    }
    while (out = outside(x, y), out2 = outside(x2, y2), out | out2) {
        if (out & out2)
            return;
        if (!out) {
            t = x, x = x2, x2 = t;
            t = y, y = y2, y2 = t;
            out = out2;
        }
        if (out & 12) {
            t = (out & 4) ? cliptop : clipbottom;
            x += scale(x2 - x, t - y, y2 - y);
            y = t;
        } else {
            t = (out & 1) ? clipleft : clipright;
            y += scale(y2 - y, t - x, x2 - x);
            x = t;
        }
    }
    line(x, y, x2, y2, mg_blit);
}

void mg_lines(int n, struct mg_point *p, int color)
{
    set_pattern(mg_fill(color));
    if (n == 1)
        clipped_line(p->x, p->y, p->x, p->y);
    for (; n > 1; n--, p++)
        clipped_line(p[0].x, p[0].y, p[1].x, p[1].y);
}

static void add_piece(int x, int y, int width, int height)
{
    for (; height > 0; height--, y++)
        add_row(y, x, x + width - 1);
}

void mg_polygon(int n, struct mg_point *p, int color)
{
    int i, top, bottom;

    if (n <= 0)
        return;
    top = bottom = p[0].y;
    for (i = 1; i < n; i++) {
        if (p[i].y < top)
            top = p[i].y;
        if (p[i].y > bottom)
            bottom = p[i].y;
    }
    set_pattern(mg_fill(color));
    begin_rows(top, bottom);
    for (i = 0; i < n; i++)
        line(p[i].x, p[i].y, p[i + 1 < n ? i + 1 : 0].x, p[i + 1 < n ? i + 1 : 0].y, add_piece);
    fill_rows(top, bottom);
}

/* a circle of the larger radius, with the other direction made smaller */
static void ellipse(int cx, int cy, int rx, int ry, int color, int filled)
{
    int r, d, x, y, i, dx, dy;

    if (rx < 0)
        rx = -rx;
    if (ry < 0)
        ry = -ry;
    r = rx > ry ? rx : ry;
    set_pattern(mg_fill(color));
    if (filled)
        begin_rows(cy - ry, cy + ry);
    d = 3 - 2 * r;
    for (x = 0, y = r; x <= y; x++) {
        for (i = 0; i < 2; i++) {
            dx = i ? y : x;
            dy = i ? x : y;
            if (rx < r)
                dx = scale(dx, rx, r);
            if (ry < r)
                dy = scale(dy, ry, r);
            if (filled) {
                add_row(cy - dy, cx - dx, cx + dx);
                add_row(cy + dy, cx - dx, cx + dx);
            } else {
                fill(cx - dx, cy - dy, cx - dx, cy - dy);
                fill(cx + dx, cy - dy, cx + dx, cy - dy);
                fill(cx - dx, cy + dy, cx - dx, cy + dy);
                fill(cx + dx, cy + dy, cx + dx, cy + dy);
            }
        }
        if (d >= 0) {
            d += 4 * (x - y) + 10;
            y--;
        } else
            d += 4 * x + 6;
    }
    if (filled)
        fill_rows(cy - ry, cy + ry);
}

void mg_disc(int x, int y, int rx, int ry, int color)
{
    ellipse(x, y, rx, ry, color, 1);
}

void mg_circle(int x, int y, int rx, int ry, int color)
{
    ellipse(x, y, rx, ry, color, 0);
}

void mg_text(int x, int y, char *s, int color)
{
    int c, left, top, right, bottom;

    top = y < cliptop ? cliptop : y;
    bottom = y + 7 > clipbottom ? clipbottom : y + 7;
    if (top > bottom)
        return;
    gcp_wait();
    mg_cmd[C_MODE] = cmdmode | MODE_SRCINC;
    mg_cmd[C_SRCPITCH] = swap(glyphrow);
    mg_cmd[C_READMASK] = mg_fill(color);
    mg_cmd[C_SRCSEG] = swap(dseg());
    for (; (c = (unsigned char)*s) != 0; s++, x += 8) {
        left = x < clipleft ? clipleft : x;
        right = x + 7 > clipright ? clipright : x + 7;
        c -= FIRSTCH;
        if ((unsigned)c >= NCHARS || left > right)
            continue;
        c = (unsigned int)fontbits + (c * 8 + top - y) * glyphrow;
        left -= x;
        gcp_wait();
        mg_cmd[C_SRCADDR] = swap(c + (((left << mg_shift) >> 3) & ~1));
        mg_cmd[C_SRCSHIFT] = swap(15 - ((left << mg_shift) & 15));
        left += x;
        mg_blit(left, top, right - left + 1, bottom - top + 1);
    }
}
