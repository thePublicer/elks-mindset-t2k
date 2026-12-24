/*
 * Mindset serial driver, for the RS-232 module (INS8250, no FIFO)
 *
 * The BIOS finds the module and keeps its I/O address where a PC BIOS has COM1.
 * The registers are the PC's, but on even addresses. The UART is clocked with
 * 1.5 MHz by Timer 1, and interrupts through INT0, which it shares with the
 * floppy controller and the I/O trap. See serfast-mindset.S for the handler.
 */
#include <linuxmt/config.h>
#include <linuxmt/sched.h>
#include <linuxmt/errno.h>
#include <linuxmt/mm.h>
#include <linuxmt/ntty.h>
#include <linuxmt/kdev_t.h>
#include <linuxmt/termios.h>
#include <linuxmt/debug.h>
#include <arch/80186.h>
#include <arch/io.h>
#include <arch/irq.h>
#include <arch/ports.h>
#include <arch/segment.h>
#include <arch/serial-8250.h>

#define REG(r)          (com1_io + ((r) << 1))

#define DEFAULT_MCR     (UART_MCR_DTR | UART_MCR_RTS)   /* as the BIOS */

/* RTS flow control: hold off the sender between these input queue lengths */
#define RTS_OFF         (3 * RSINQ_SIZE / 4)
#define RTS_ON          (    RSINQ_SIZE / 4)

/* the following are used in serfast-mindset.S */
unsigned int com1_io;               /* 0 = no module */
struct tty *com1_tty;
int com1_intrchar;                  /* ^C SIGINT processing */
unsigned long bios_int0;            /* BIOS INT0 handler */

extern void asm_mindset_com1(int irq, struct pt_regs *regs);

/* 1.5 MHz / 16 / baud. 4800, 9600 and 19200 are 2.3% slow, faster rates are impossible */
static unsigned int divisors[] = {
    0,                          /*  0 = B0      */
    1875,                       /*  1 = B50     */
    1250,                       /*  2 = B75     */
    852,                        /*  3 = B110    */
    697,                        /*  4 = B134    */
    625,                        /*  5 = B150    */
    469,                        /*  6 = B200    */
    312,                        /*  7 = B300    */
    156,                        /*  8 = B600    */
    78,                         /*  9 = B1200   */
    52,                         /* 10 = B1800   */
    39,                         /* 11 = B2400   */
    20,                         /* 12 = B4800   */
    10,                         /* 13 = B9600   */
    5,                          /* 14 = B19200  */
};

/* set speed and format from termios, an unsupported speed leaves it unchanged */
static void update_port(void)
{
    static unsigned int divisor;
    static unsigned char lcr;
    unsigned int cflags = com1_tty->termios.c_cflag;
    unsigned int baud = cflags & (CBAUD | CBAUDEX);
    unsigned int newdiv = divisor;
    unsigned char newlcr;
    flag_t flags;

    if (baud < sizeof(divisors)/sizeof(divisors[0]) && divisors[baud])
        newdiv = divisors[baud];
    newlcr = (cflags & CSIZE) >> 4;
    if (cflags & CSTOPB)
        newlcr |= UART_LCR_STOP;
    if (cflags & PARENB)
        newlcr |= UART_LCR_PARITY | ((cflags & PARODD) ? 0 : UART_LCR_EPAR);

    if (newdiv != divisor || newlcr != lcr) {
        divisor = newdiv;
        lcr = newlcr;
        save_flags(flags);
        clr_irq();
        outb(lcr | UART_LCR_DLAB, REG(UART_LCR));
        outb((unsigned char)divisor, REG(UART_DLL));
        outb((unsigned char)(divisor >> 8), REG(UART_DLM));
        outb(lcr, REG(UART_LCR));
        restore_flags(flags);
    }
}

/* look for the module, may be called more than once */
static int INITPROC rs_probe(void)
{
    if (!com1_io) {
        com1_io = peekw(0, 0x40);
        if (!com1_io)
            return 0;
        com1_tty = ttys + NR_CONSOLES;

        /* baud rate generator clock: Timer 1 continuous, no interrupt, CLKOUT/4 */
        outw(1, PCB_T1CMPA);
        outw(0xC001, PCB_T1CON);

        outb(0, REG(UART_IER));
        outb(DEFAULT_MCR, REG(UART_MCR));
        update_port();
    }
    return 1;
}

static void putch(int c)
{
    while (!(inb(REG(UART_LSR)) & UART_LSR_THRE))
        continue;
    outb(c, REG(UART_TX));
}

/* printk console out */
void rs_conout(dev_t dev, int c)
{
    if (com1_io)
        putch(c);
}

/* serial write - busy loops until transmit buffer available */
static int rs_write(struct tty *tty)
{
    int i = 0;

    while (tty->outq.len > 0) {
        putch(tty_outproc(tty));
        i++;
    }
    return i;
}

/* called every timer tick - flow control, check for SIGINT and wakeup waiting processes */
void serial_bh(void)
{
    static unsigned char rts_off;
    struct ch_queue *q;

    if (!com1_tty || !com1_tty->usecount)
        return;
    q = &com1_tty->inq;
    if (!rts_off && q->len >= RTS_OFF) {
        rts_off = 1;
        outb(DEFAULT_MCR & ~UART_MCR_RTS, REG(UART_MCR));
    } else if (rts_off && q->len <= RTS_ON) {
        rts_off = 0;
        outb(DEFAULT_MCR, REG(UART_MCR));
    }
    if (q->len) {
        if (com1_intrchar) {
            tty_intcheck(com1_tty, com1_intrchar);
            com1_intrchar = 0;
        }
        if (q->len == 1 && tty_intcheck(com1_tty, chq_peekch(q))) {
            (void)chq_getch(q);     /* discard received character */
            return;
        }
        wake_up(&q->wait);
    }
}

static void rs_release(struct tty *tty)
{
    debug_tty("SERIAL close %P\n");
    if (--tty->usecount == 0) {
        outb(0, REG(UART_IER));     /* the interrupt handler stays, for the BIOS */
        tty_freeq(tty);
    }
}

static int rs_open(struct tty *tty)
{
    int err;

    debug_tty("SERIAL open %P\n");
    if (!com1_io)
        return -ENXIO;

    /* increment use count, don't init if already open*/
    if (tty->usecount++)
        return 0;

    err = tty_allocq(tty, RSINQ_SIZE, RSOUTQ_SIZE);
    if (err) {
        --tty->usecount;
        return err;
    }
    com1_intrchar = 0;
    update_port();

    /* clear errors and old input, then enable receive interrupts */
    inb(REG(UART_LSR));
    inb(REG(UART_RX));
    inb(REG(UART_MSR));
    outb(UART_IER_RDI, REG(UART_IER));
    return 0;
}

static int rs_ioctl(struct tty *tty, int cmd, char *arg)
{
    switch (cmd) {
    case TCSETS:
    case TCSETSW:
    case TCSETSF:
        update_port();
        return 0;
    }
    return -EINVAL;
}

void INITPROC serial_init(void)
{
    if (!rs_probe())
        return;
    bios_int0 = *(unsigned long __far *)_MK_FP(0, CPU_VEC_INT0 << 2);
    if (request_irq(COM1_IRQ, asm_mindset_com1, INT_SPECIFIC)) {
        com1_io = 0;
        return;
    }
    printk("ttyS0 at %x, INT0, 8250\n", com1_io);
}

#ifdef CONFIG_BOOTOPTS
/* note: this function may be called prior to serial_init if serial console set */
void INITPROC rs_setbaud(dev_t dev, unsigned long baud)
{
    unsigned int b;

    if (baud == 19200) b = B19200;
    else if (baud == 9600) b = B9600;
    else if (baud == 4800) b = B4800;
    else if (baud == 2400) b = B2400;
    else if (baud == 1200) b = B1200;
    else if (baud == 300) b = B300;
    else return;

    if (rs_probe()) {
        com1_tty->termios.c_cflag = b | CS8;
        update_port();
    }
}
#endif

struct tty_ops rs_ops = {
    rs_open,
    rs_release,
    rs_write,
    NULL,
    rs_ioctl,
    rs_conout
};
