/*
 * Mindset sound driver, /dev/snd and the bell
 *
 * The custom sound processor (CSP) is a microcontroller with its own program. It is
 * controlled by writing to its memory: the address to the command port, then the value
 * to the data port. It makes the waveforms, envelopes and noise by itself, the timer
 * here only starts the notes. The addresses are those the BIOS uses for SET SOUND
 * REGISTERS (INT EEh AH=25h), see the Software Developer's Guide, section 5.
 *
 * The bell and the beeps of the BIOS use voice 0 in mode 1, which therefore has to be
 * set when done. The bell is silent while a program has /dev/snd open.
 */
#include <linuxmt/config.h>
#include <linuxmt/major.h>
#include <linuxmt/fs.h>
#include <linuxmt/kernel.h>
#include <linuxmt/sched.h>
#include <linuxmt/timer.h>
#include <linuxmt/mm.h>
#include <linuxmt/heap.h>
#include <linuxmt/errno.h>
#include <linuxmt/fcntl.h>
#include <linuxmt/init.h>
#include <linuxmt/snd.h>
#include <arch/io.h>
#include <arch/irq.h>
#include "console.h"

#define CSP_DATA        0x82A0
#define CSP_CMD         0x82A2          /* status when read */
#define CSP_FULL        0x02            /* last byte not taken yet */

/* addresses in the CSP */
#define R_VOLUME        0x1C            /* + voice */
#define R_ATTACK        0x30            /* + 2 * voice, voice 3 only in mode 1 */
#define R_DECAY         0x31
#define R_RAMPLO        0x38            /* + 2 * voice, or vibrato */
#define R_RAMPHI        0x39
#define R_NOISE         0x40            /* + 2 * voice, mode 2 */
#define R_WAVE          0x41
#define R_MODE          0x50
#define R_START         0x51            /* starts envelopes, cleared by the CSP */
#define R_MODULATE      0x52
#define START(v)        (1 << ((v) << 1))
#define VIBRATO(v)      (0x10 << (v))
#define RAMP(v)         (0x40 << (v))

/* what a voice does */
#define OFF             0
#define TIMED           1
#define HELD            2               /* until the next note */

struct voice {
    unsigned char head;                 /* next note to play */
    unsigned char count;                /* notes waiting */
    unsigned char on;
    unsigned int left;                  /* ticks until the note ends */
    struct snd_note note[SND_QLEN];
};

static unsigned char snd_inuse;
static unsigned char mode;
static unsigned char modulate;          /* value of R_MODULATE */
static unsigned char ticking;
static unsigned int lasttick;           /* low word of jiffies */
static struct voice *voices;
static struct wait_queue snd_wait;

static void snd_timer_fn(void *data);
static struct timer_list snd_timer = { NULL, 0, NULL, snd_timer_fn };

static const unsigned char freqreg[SND_VOICES][2] = {
    { 0x00, 0x01 }, { 0x02, 0x03 }, { 0x20, 0x22 }, { 0x24, 0x26 }
};

/* the CSP takes about 20 us for a byte */
static void FARPROC csp_out(unsigned int port, unsigned char value)
{
    unsigned int n = 1000;

    while ((inb(CSP_CMD) & CSP_FULL) && --n)
        ;
    outb(value, port);
}

static void FARPROC csp_set(unsigned char reg, unsigned char value)
{
    flag_t flags;

    save_flags(flags);
    clr_irq();                          /* the bell can ring in an interrupt */
    csp_out(CSP_CMD, reg);
    csp_out(CSP_DATA, value);
    restore_flags(flags);
}

static void FARPROC set_modulate(unsigned char value)
{
    if (modulate != value) {
        modulate = value;
        csp_set(R_MODULATE, value);
    }
}

static void FARPROC silence(int v)
{
    if (v < 2)
        set_modulate(modulate & ~(VIBRATO(v) | RAMP(v)));
    if (v < 3 || mode == SND_MUSIC) {   /* else other registers */
        csp_set(R_ATTACK + (v << 1), 0);
        csp_set(R_DECAY + (v << 1), 0);
    }
    csp_set(R_VOLUME + v, 0);
}

/*
 * Set how the volume of a voice goes, returns the bit to start its envelope or 0.
 *
 * The CSP adds the attack until the volume overflows, then takes off the decay plus 1
 * while there is enough left. The rest would stay on, so begin with a multiple.
 */
static unsigned char FARPROC set_volume(int v, unsigned char volume, unsigned char attack,
    unsigned char decay)
{
    if (!attack && decay) {
        volume -= volume % decay;
        if (volume)
            attack = 255;               /* overflows at once */
    }
    csp_set(R_ATTACK + (v << 1), attack);
    csp_set(R_DECAY + (v << 1), decay ? decay - 1 : 0);
    csp_set(R_VOLUME + v, volume);
    return attack ? START(v) : 0;
}

/* returns the bit to start its envelope */
static unsigned char FARPROC play(int v, struct snd_note *n)
{
    unsigned char bits, start;

    if (!n->freq) {
        silence(v);
        return 0;
    }
    if (v < 2) {
        bits = modulate & ~(VIBRATO(v) | RAMP(v));
        set_modulate(bits);
        if (mode == SND_EFFECTS) {
            csp_set(R_NOISE + (v << 1), n->noise);
            csp_set(R_WAVE + (v << 1), ~n->wave);
        }
    }
    csp_set(freqreg[v][0], n->freq);
    csp_set(freqreg[v][1], n->freq >> 8);
    start = set_volume(v, n->volume, n->attack, n->decay);
    if (v < 2 && n->ramp) {
        csp_set(R_RAMPLO + (v << 1), n->ramp);
        if (n->flags & SND_VIBRATO)
            bits |= VIBRATO(v);
        else {
            csp_set(R_RAMPHI + (v << 1), n->ramp >> 8);
            bits |= RAMP(v);
        }
        set_modulate(bits);
    }
    return start;
}

/* 100 times a second while there is something to do */
static void FARPROC snd_tick(void)
{
    struct voice *p = voices;
    struct snd_note *n;
    unsigned char start = 0, freed = 0;
    unsigned int passed = (unsigned int)jiffies - lasttick;     /* more if delayed */
    int v;

    lasttick += passed;
    ticking = 0;
    for (v = 0; v < SND_VOICES; v++, p++) {
        p->left = p->left > passed ? p->left - passed : 0;
        if (!p->left) {
            if (p->count) {
                n = &p->note[p->head];
                start |= play(v, n);
                p->left = n->ticks;
                p->on = p->left ? TIMED : HELD;
                p->head = (p->head + 1) & (SND_QLEN - 1);
                p->count--;
                freed = 1;
            } else if (p->on == TIMED) {
                p->on = OFF;
                silence(v);
            }
        }
        if (p->left || p->count)
            ticking = 1;
    }
    if (start)
        csp_set(R_START, start);        /* all at once, as it is not read immediately */
    if (ticking) {
        snd_timer.tl_expires = jiffies + 1;
        add_timer(&snd_timer);
    }
    if (freed || !ticking)
        wake_up(&snd_wait);
}

static void snd_timer_fn(void *data)
{
    snd_tick();
}

/* stop the timer and drop everything */
static void FARPROC snd_stop(void)
{
    int v;

    clr_irq();
    if (ticking)
        del_timer(&snd_timer);
    ticking = 0;
    set_irq();
    for (v = 0; v < SND_VOICES; v++) {
        voices[v].count = voices[v].on = voices[v].left = 0;
        silence(v);
    }
}

static void FARPROC set_mode(int m)
{
    snd_stop();
    mode = m;
    csp_set(R_MODE, m);
}

static size_t FARPROC do_write(struct file *file, char *buf, size_t count)
{
    struct snd_note n;
    struct voice *p;
    size_t done = 0;
    int err = 0;

    while (count - done >= sizeof(n)) {
        err = verified_memcpy_fromfs(&n, buf + done, sizeof(n));
        if (err)
            break;
        if (n.voice >= (mode == SND_MUSIC ? 4 : 3)) {
            err = -EINVAL;
            break;
        }
        p = &voices[n.voice];
        prepare_to_wait_interruptible(&snd_wait);
        while (p->count == SND_QLEN && !(n.flags & SND_NOW)) {
            if (file->f_flags & O_NONBLOCK)
                err = -EAGAIN;
            else {
                do_wait();
                if (current->signal)
                    err = -EINTR;
            }
            if (err)
                break;
            prepare_to_wait_interruptible(&snd_wait);
        }
        finish_wait(&snd_wait);
        if (err)
            break;
        clr_irq();
        if (n.flags & SND_NOW)
            p->count = p->left = 0;
        p->note[(p->head + p->count) & (SND_QLEN - 1)] = n;
        p->count++;
        if (!ticking) {
            ticking = 1;
            lasttick = jiffies;
            snd_timer.tl_expires = jiffies + 1;
            add_timer(&snd_timer);
        }
        set_irq();
        done += sizeof(n);
    }
    return done ? done : err ? err : -EINVAL;
}

static int FARPROC do_ioctl(int cmd, unsigned int arg)
{
    switch (cmd) {
    case SNDSETMODE:
        if (arg != SND_MUSIC && arg != SND_EFFECTS)
            return -EINVAL;
        set_mode(arg);
        return 0;
    case SNDSTOP:
        snd_stop();
        wake_up(&snd_wait);
        return 0;
    case SNDSYNC:
        for (;;) {
            prepare_to_wait_interruptible(&snd_wait);
            if (!ticking || current->signal)
                break;
            do_wait();
        }
        finish_wait(&snd_wait);
        return ticking ? -EINTR : 0;
    }
    return -EINVAL;
}

static int FARPROC do_open(void)
{
    if (snd_inuse)
        return -EBUSY;
    voices = heap_alloc(SND_VOICES * sizeof(struct voice), HEAP_TAG_DRVR|HEAP_TAG_CLEAR);
    if (!voices)
        return -ENOMEM;
    snd_inuse = 1;
    modulate = 0xFF;                    /* unknown */
    set_modulate(0);
    set_mode(SND_MUSIC);
    return 0;
}

static void FARPROC do_release(void)
{
    set_mode(SND_MUSIC);
    heap_free(voices);
    snd_inuse = 0;
}

/* on until it is changed, or with a decay until it ends */
static void FARPROC tone(unsigned int freq, unsigned char decay)
{
    if (snd_inuse)
        return;
    csp_set(R_MODE, SND_MUSIC);
    csp_set(freqreg[0][0], freq);
    csp_set(freqreg[0][1], freq >> 8);
    if (set_volume(0, freq ? 255 : 0, 0, decay))
        csp_set(R_START, START(0));
}

void soundp(unsigned period)
{
    unsigned long freq = 7819632UL / (period ? period : 1);     /* 1193182 * 6.5536 */

    tone(freq > 0x7FFF ? 0x7FFF : (unsigned int)freq, 0);
}

void nosound(void)
{
    tone(0, 0);
}

void bell(void)
{
    tone(SND_HZ(800), 5);               /* for 0.16 seconds */
}

static size_t snd_write(struct inode *inode, struct file *file, char *buf, size_t count)
{
    return do_write(file, buf, count);
}

static int snd_ioctl(struct inode *inode, struct file *file, int cmd, char *arg)
{
    return do_ioctl(cmd, (unsigned int)arg);
}

static int snd_open(struct inode *inode, struct file *file)
{
    return do_open();
}

static void snd_release(struct inode *inode, struct file *file)
{
    do_release();
}

static struct file_operations snd_fops = {
    NULL,                       /* lseek */
    NULL,                       /* read */
    snd_write,                  /* write */
    NULL,                       /* readdir */
    NULL,                       /* select */
    snd_ioctl,                  /* ioctl */
    snd_open,                   /* open */
    snd_release                 /* release */
};

void INITPROC snd_init(void)
{
    register_chrdev(SND_MAJOR, "snd", &snd_fops);
}
