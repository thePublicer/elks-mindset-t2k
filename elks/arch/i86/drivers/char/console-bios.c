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
/*
 * The BIOS keeps the text here and its vertical blank interrupt draws what changed.
 * Writing it directly saves two slow BIOS calls for each character.
 */
#define TEXT_SEG        0xB800
#define TEXT_PAGESZ     0x1000  /* offset between text pages */

static void VideoWrite(Console * C, char c)
{
    pokew(C->pageno * TEXT_PAGESZ + (C->cy * C->Width + C->cx) * 2, TEXT_SEG,
        (C->attr << 8) | (unsigned char)c);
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
    if (C != Visible[C->display]) {
        bios_setpage(C->pageno);
    }

    bios_scroll (a, n, x, y, xx, yy);

    if (C != Visible[C->display]) {
        bios_setpage(Visible[C->display]->pageno);
    }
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
    bios_setpage(Visible[0]->pageno);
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

    bios_setpage(N);
    PositionCursor(Visible[C->display]);
    Current_VCminor = N;
}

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

    kbd_init();

    printk("BIOS console %ux%u (%d virtual ANSI consoles)\n",
           Con[0].Width, Con[0].Height, NumConsoles);
}
