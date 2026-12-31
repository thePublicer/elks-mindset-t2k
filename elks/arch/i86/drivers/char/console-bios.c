/*
 * Bios display driver
 * Saku Airila 1996
 * Color originally written by Mbit and Davey
 * Re-wrote for new ntty iface
 * Al Riddoch  1999
 *
 * Rewritten by Greg Haerr <greg@censoft.com> July 1999
 * added reverse video, cleaned up code, reduced size
 * added enough ansi escape sequences for visual editing
 */

#include <linuxmt/config.h>
#include <linuxmt/mm.h>
#include <linuxmt/sched.h>
#include <linuxmt/string.h>
#include <linuxmt/errno.h>
#include <linuxmt/chqueue.h>
#include <linuxmt/ntty.h>
#include <linuxmt/kd.h>
#include <arch/io.h>
#include <arch/irq.h>
#include "console.h"
#include "console-bios.h"

/* Assumes ASCII values. */
#define isalpha(c) (((unsigned char)(((c) | 0x20) - 'a')) < 26)

#define A_DEFAULT       0x07
#define A_BOLD          0x08
#define A_UNDERLINE     0x07    /* only works on MDA, normal video on EGA */
#define A_BLINK         0x80
#define A_REVERSE       0x70
#define A_BLANK         0x00

/* character definitions*/
#define BS              '\b'
#define NL              '\n'
#define CR              '\r'
#define TAB             '\t'
#define ESC             '\x1B'
#define BEL             '\x07'

#define MAXPARMS        28

#define MAX_DISPLAYS    1

struct console;
typedef struct console Console;

struct console {
    int Width, Height;
    int cx, cy;                 /* cursor position */
    unsigned char display;
    unsigned char attr;         /* current attribute */
    unsigned char XN;           /* delayed newline on column 80 */
    unsigned char color;        /* fg/bg attr */
    void (*fsm)(Console *, int);
    int pageno;                 /* video ram page # */
    int savex, savey;           /* saved cursor position */
    unsigned char *parmptr;     /* ptr to params */
    unsigned char params[MAXPARMS];     /* ANSI params */
};

static Console *glock;
static struct wait_queue glock_wait;
static Console *Visible[MAX_DISPLAYS];
static Console Con[MAX_CONSOLES];
static int NumConsoles = MAX_CONSOLES;
static int kraw;
static int Current_VCminor;

static void std_char(Console *, int);

#ifdef CONFIG_HW_MINDSET
#define TEXT_SEG        0xB800  /* the BIOS keeps the text here */
#define TEXT_PAGESZ     0x1000  /* offset between text pages */

/*
 * The BIOS can draw the text in its vertical blank interrupt, but that is slow. 30 times
 * a second it compares the whole page with a copy to find what changed, which takes a
 * third of the CPU time, and it needs 0.26 ms for each character.
 *
 * A bit in the BIOS data area turns this off. The timer's bottom half then draws the
 * text when it has changed, and the cursor. It keeps the BIOS's copy up to date, so that
 * the BIOS can take over at any time. This needs a BIOS with a known memory layout.
 *
 * Scrolling moves only the text, line by line. The picture and the copy follow before
 * drawing, for all lines at once, so that just the new lines need to be drawn. It
 * doesn't matter if the text has changed in other ways, too: the copy always tells what
 * the picture shows.
 */
#define BDA_SEG         0x40
#define VID_FLAGS       0x15    /* in BDA_SEG */
#define VID_REFRESH     0x01    /* BIOS draws the text and sets the display up */
#define VID_TEXT        0x04    /* text mode */
#define VID_PENDING     0x12    /* in BDA_SEG */
#define VID_SETUP       0x0F    /* palette, sync and mode to be set up */
#define COPY_SEG        0xBA80  /* BIOS's copy of the text */
#define PIC_SEG         0xBBE8  /* the picture, 80 bytes per line, and BIOS data */
#define CURSOR_SHAPE    0x3E80  /* in PIC_SEG, first byte of a word for each line */
#define GCP_STATUS      0x3EF4  /* graphics coprocessor, the BIOS uses it to scroll */
#define GCP_DONE        0x0200
#define CURSOR_WANTED   0x3FB3  /* row and column, from bios_setcursor */
#define CURSOR_DRAWN    0x3FB5
#define VBL_VECTOR      (14*4)  /* vertical blank interrupt */

#define TEXT_COLS       80
#define TEXT_ROWS       25
#define CHAR_LINES      8

#define DRAW_TICKS      8       /* left for programs while text changes */
#define BLINK_TICKS     25      /* between cursor on and off */

static unsigned char bios_known;
static unsigned char text_changed;      /* since it was drawn */
static unsigned char text_scrolled;     /* lines since then */
static unsigned char text_hold;         /* BIOS is changing the page */
static unsigned char cursor_shown;

/* have a character drawn again */
static void copy_redraw(int row, int col)
{
    unsigned int off = (row * TEXT_COLS + col) * 2;

    pokew(off, COPY_SEG,
        ~peekw(Visible[0]->pageno * TEXT_PAGESZ + off, TEXT_SEG));
}

static void show_cursor(void)
{
    unsigned int cursor = peekw(CURSOR_WANTED, PIC_SEG);
    int row = cursor >> 8;
    int col = cursor & 0xFF;
    unsigned int off;
    int i;

    if (row >= TEXT_ROWS || col >= TEXT_COLS)
        return;
    off = row * (TEXT_COLS * CHAR_LINES) + col;
    for (i = 0; i < CHAR_LINES; i++) {
        pokeb(off, PIC_SEG, peekb(off, PIC_SEG) ^ peekb(CURSOR_SHAPE + i * 2, PIC_SEG));
        off += TEXT_COLS;
    }
    pokew(CURSOR_DRAWN, PIC_SEG, cursor);       /* the BIOS uses it to scroll */
    cursor_shown = 1;
}

/* Called by the timer's bottom half, can take 0.1 seconds for a full screen */
void console_draw(void)
{
    static unsigned int draw_time, blink_time;
    static unsigned char blink_on;
    unsigned int now = (unsigned int)jiffies;
    unsigned int flags, cursor;
    int row, col, lines, words;
    int blink = now - blink_time >= BLINK_TICKS;

    if (!bios_known || (!blink && (!text_changed || now - draw_time < DRAW_TICKS)))
        return;
    if (glock || text_hold)
        return;
    flags = peekw(VID_FLAGS, BDA_SEG);
    if (!(flags & VID_TEXT) || !(peekw(GCP_STATUS, PIC_SEG) & GCP_DONE))
        return;
    if (peekb(VID_PENDING, BDA_SEG) & VID_SETUP) {
        /* the BIOS does this in its scan line interrupt, only with VID_REFRESH */
        pokew(VID_FLAGS, BDA_SEG, flags | VID_REFRESH);
        return;
    }
    if (flags & VID_REFRESH) {
        /* back from the BIOS, which may be drawing just now */
        pokew(VID_FLAGS, BDA_SEG, flags & ~VID_REFRESH);
        return;
    }
    if (blink) {
        blink_time = now;
        blink_on ^= 1;
    }
    text_changed = 0;
    lines = text_scrolled;
    text_scrolled = 0;
    if (lines >= TEXT_ROWS)             /* nothing left of the old text */
        lines = 0;
    if (lines) {
        words = (TEXT_ROWS - lines) * TEXT_COLS;
        fmemcpyw(0, COPY_SEG, (void *)(lines * TEXT_COLS * 2), COPY_SEG, words);
        fmemcpyw(0, PIC_SEG, (void *)(lines * TEXT_COLS * CHAR_LINES), PIC_SEG,
            words * (CHAR_LINES / 2));
    }
    if (cursor_shown) {
        cursor_shown = 0;
        cursor = peekw(CURSOR_DRAWN, PIC_SEG);
        row = cursor >> 8;
        col = cursor & 0xFF;
        copy_redraw(row, col);
        if (lines && row >= lines)      /* it has moved, too */
            copy_redraw(row - lines, col);
    }
    draw_text(Visible[0]->pageno * TEXT_PAGESZ, blink_on);
    if (blink_on)
        show_cursor();
    draw_time = (unsigned int)jiffies;
}

static void INITPROC console_draw_init(void)
{
    unsigned long vec = peekl(VBL_VECTOR, 0);

    /* M1001 and M1500 (Mindset II) */
    bios_known = vec == 0xF80054D5UL || vec == 0xF0005B28UL;
}

static void set_page(int page)
{
    text_hold++;
    bios_setpage(page);
    text_scrolled = 0;
    text_hold--;
    text_changed = 1;
}
#else
#define set_page(page)  bios_setpage(page)
#endif

static void PositionCursor(Console * C)
{
    int x, y, p;

#ifdef CONFIG_HW_MINDSET
    if (glock)                  /* BIOS is in graphics mode */
        return;
#endif
    x = C->cx;
    y = C->cy;
    p = C->pageno;

    bios_setcursor (x, y, p);
#ifdef CONFIG_HW_MINDSET
    text_changed = 1;
#endif
}

static void PositionCursorGet(int * x, int * y)
{
        byte_t col, row;

        bios_getcursor (&col, &row);
        *x = col;
        *y = row;
}

static void DisplayCursor(Console * C, int onoff)
{
}

#ifdef CONFIG_HW_MINDSET
/* Writing the text directly saves two slow BIOS calls for each character */
static void VideoWrite(Console * C, char c)
{
    pokew(C->pageno * TEXT_PAGESZ + (C->cy * C->Width + C->cx) * 2, TEXT_SEG,
        (C->attr << 8) | (unsigned char)c);
    text_changed = 1;
}
#else
static void VideoWrite(Console * C, char c)
{
    int a, p;

    a = C->attr;
    p = C->pageno;
    bios_writecharattr (c, a, p);
}
#endif

static void scroll(Console * C, int n, int x, int y, int xx, int yy)
{
    int a;

    a = C->attr;
#ifdef CONFIG_HW_MINDSET
    if (bios_known && n == 1 && !y) {    /* always the whole width */
        unsigned int page = C->pageno * TEXT_PAGESZ;
        unsigned int last = (TEXT_ROWS - 1) * TEXT_COLS;

        fmemcpyw((void *)page, TEXT_SEG, (void *)(page + TEXT_COLS * 2), TEXT_SEG, last);
        fmemsetw((void *)(page + last * 2), TEXT_SEG, (a << 8) | ' ', TEXT_COLS);
        if (C == Visible[0]) {
            if (text_scrolled < TEXT_ROWS)
                text_scrolled++;
            text_changed = 1;
        }
        return;
    }
    text_hold++;                        /* on the M1500 the BIOS draws, too */
#endif
    if (C != Visible[C->display]) {
        set_page(C->pageno);
    }

    bios_scroll (a, n, x, y, xx, yy);

    if (C != Visible[C->display]) {
        set_page(Visible[C->display]->pageno);
    }
#ifdef CONFIG_HW_MINDSET
    text_hold--;
    text_changed = 1;
#endif
}

static void ClearRange(Console * C, int x, int y, int xx, int yy)
{
    scroll(C, 26, x, y, xx, yy);
}

static void ScrollUp(Console * C, int y)
{
    scroll(C, 1, 0, y, C->Width - 1, C->Height - 1);
}

static void ScrollDown(Console * C, int y)
{
    scroll(C, -1, 0, y, C->Width - 1, C->Height - 1);
}

#ifdef CONFIG_HW_MINDSET
/*
 * Mindset graphics modes. A program locks the console with DCGET_GRAPH, then
 * sets the mode and draws by calling BIOS INT EFh itself. All modes use the
 * memory of the text pages, so these are saved here. DCREL_GRAPH or the exit
 * of the program sets text mode again and restores the pages.
 */
static segment_s *save_page[MAX_CONSOLES];
static pid_t glock_pid;         /* process holding glock */

#define DISP_DATA       0x8320
#define DISP_CTRL       0x8322
#define DISP_SYNC       0x55    /* read and write register 5 */
#define GENLOCK         0x0200  /* there, and in the BIOS's copy at 40:15 */

/* text isn't readable over external video, which programs can show */
static void genlock_off(void)
{
    unsigned int ctrl;
    flag_t flags;

    save_flags(flags);
    clr_irq();                  /* the BIOS's display interrupt uses these, too */
    pokew(0x15, 0x40, peekw(0x15, 0x40) & ~GENLOCK);
    ctrl = inw(DISP_CTRL);
    outw((ctrl & 0xEF88) | DISP_SYNC, DISP_CTRL);
    outw(inw(DISP_DATA) & ~GENLOCK, DISP_DATA);
    outw(ctrl, DISP_CTRL);
    restore_flags(flags);
}

static void graph_acquire(void)
{
    int i;
    int words = Con[0].Width * Con[0].Height;

    for (i = 0; i < NumConsoles; i++) {
        /* without memory for it the page is blank afterwards */
        save_page[i] = seg_alloc((words * 2 + 15) >> 4, SEG_FLAG_VIDBUF);
        if (save_page[i])
            fmemcpyw(0, save_page[i]->base, (void *)(i * TEXT_PAGESZ), TEXT_SEG, words);
    }
    glock_pid = current->pid;
    if (bios_known)              /* as the BIOS expects it */
        pokew(VID_FLAGS, BDA_SEG, peekw(VID_FLAGS, BDA_SEG) | VID_REFRESH);
}

static void graph_release(void)
{
    int i;
    int words = Con[0].Width * Con[0].Height;

    genlock_off();
    bios_textmode();
    for (i = 0; i < NumConsoles; i++) {
        if (save_page[i]) {
            fmemcpyw((void *)(i * TEXT_PAGESZ), TEXT_SEG, 0, save_page[i]->base, words);
            seg_free(save_page[i]);
            save_page[i] = NULL;
        }
    }
    set_page(Visible[0]->pageno);
    cursor_shown = 0;
    glock = NULL;
    glock_pid = 0;
    kraw = 0;
    PositionCursor(Visible[0]);
}
#endif

/* shared console routines*/
#include "console.c"

#ifdef CONFIG_HW_MINDSET
/* called on process exit, a killed program can't release the console itself */
void console_exit(pid_t pid)
{
    if (glock && glock_pid == pid) {
        graph_release();
        wake_up(&glock_wait);
        spin_graph = 0;
    }
}
#endif

/* This also tells the keyboard driver which tty to direct it's output to...
 * CAUTION: It *WILL* break if the console driver doesn't get tty0-X.
 */

void Console_set_vc(int N)
{
    Console *C = &Con[N];
    if ((N >= NumConsoles) || (Visible[C->display] == C) || glock)
        return;
    Visible[C->display] = C;

    set_page(N);
    PositionCursor(Visible[C->display]);
    Current_VCminor = N;
}

#ifdef CONFIG_HW_MINDSET
/*
 * Write to the console without its output queue, which takes several function calls
 * for each character. Only used while the queue is empty.
 */
#define WRITE_CHUNK     64      /* on the kernel stack */

void console_write_user(struct tty *tty, char *data, size_t len)
{
    Console *C = &Con[tty->minor];
    int oflag = (int)tty->termios.c_oflag;
    unsigned char buf[WRITE_CHUNK];
    unsigned char *p, *end;
    unsigned short __far *cell;
    unsigned int attr;
    int c, n;

    while (len) {
        n = len > WRITE_CHUNK? WRITE_CHUNK: len;
        memcpy_fromfs(buf, data, n);
        data += n;
        len -= n;
        end = buf + n;
        for (p = buf; p < end; ) {
            while (glock) {
                if (glock == C)         /* drop output for tty w/lock */
                    return;
                sleep_on(&glock_wait);  /* otherwise wait for text mode */
            }
            /* run of characters before the last column */
            n = C->Width - 1 - C->cx;
            if (C->fsm == std_char && *p >= ' ' && !C->XN && n > 0) {
                cell = _MK_FP(TEXT_SEG,
                    C->pageno * TEXT_PAGESZ + (C->cy * C->Width + C->cx) * 2);
                attr = C->attr << 8;
                c = n;
                do {
                    *cell++ = attr | *p++;
                } while (--n && p < end && *p >= ' ');
                C->cx += c - n;
                text_changed = 1;
                continue;
            }
            c = *p++;
            if (oflag & OPOST) {
                if (c == '\n' && (oflag & ONLCR))
                    C->fsm(C, '\r');
                else if (c == '\t' && (oflag & TABDLY) == XTABS) {
                    for (n = TAB_SPACES; --n; )
                        C->fsm(C, ' ');
                    c = ' ';
                }
            }
            C->fsm(C, c);
        }
        if (len)
            schedule();
    }
    if (C == Visible[C->display])
        PositionCursor(C);
}
#endif

struct tty_ops bioscon_ops = {
    Console_open,
    Console_release,
    Console_write,
    NULL,
    Console_ioctl,
    Console_conout
};

void INITPROC console_init(void)
{
    Console *C = &Con[0];
    int i;

    if (peekb(0x49, 0x40) == 7)  /* BIOS data segment */
        NumConsoles = 1;

    for (i = 0; i < NumConsoles; i++) {
        C->Width = SETUP_VID_COLS;
        C->Height = SETUP_VID_LINES;
        C->display = 0;
        C->cx = C->cy = 0;
        if (!i) {
            Visible[C->display] = C;
            // Get current cursor position
            // to write after boot messages
            PositionCursorGet (&C->cx, &C->cy);
        }
        C->fsm = std_char;
        C->pageno = i;
        C->attr = A_DEFAULT;
        C->color = A_DEFAULT;
        C->savex = C->savey = 0;

        /* Do not erase early printk() */
        /* ClearRange(C, 0, C->cy, C->MaxCol, C->MaxRow); */

        C++;
    }

#ifdef CONFIG_HW_MINDSET
    console_draw_init();
#endif
    kbd_init();

    printk("BIOS console %ux%u (%d virtual ANSI consoles)\n",
           Con[0].Width, Con[0].Height, NumConsoles);
}
