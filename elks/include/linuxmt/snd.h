#ifndef __LINUXMT_SND_H
#define __LINUXMT_SND_H

/*
 * /dev/snd, notes for the sound processor of the Mindset (sound-mindset.c)
 *
 * Open it, choose a mode with SNDSETMODE, and write any number of struct snd_note.
 * Each voice has a queue and plays its notes one after the other, in the background.
 * write() waits for room in the queue, with O_NONBLOCK it returns what fitted or
 * EAGAIN. One program can have it open. close() and exit() stop the sound.
 *
 * With the stereo module, notes are heard on both sides. For separate sides add
 * SND_STEREO to the mode, which gives ENODEV without the module. Then voices 0-3 are on
 * the left and 4-7 on the right, or 0-2 and 4-6 in SND_EFFECTS.
 *
 * Setting the graphics mode (mg_open) puts the chip back into SND_MUSIC, so set
 * the sound mode afterwards.
 */
#include <linuxmt/types.h>

#define SND_VOICES      8       /* 4-7 with SND_STEREO */
#define SND_QLEN        16      /* notes waiting in each voice */
#define SND_TICKS       100     /* per second */

struct snd_note {
    unsigned short freq;        /* SND_HZ or SND_EHZ, 0 is a rest */
    unsigned short ticks;       /* length, 0 plays on until the next note */
    short ramp;                 /* voices 0-1, 4-5: added to freq every 3.2 ms, or SND_VIBRATO */
    unsigned char voice;
    unsigned char flags;
    unsigned char volume;       /* at the start */
    unsigned char attack;       /* added to volume every 3.2 ms, up to 255. Then it fades */
    unsigned char decay;        /* taken off every 3.2 ms, down to 0. With attack at least 1 */
    unsigned char noise;        /* SND_EFFECTS, voices as ramp: pitch bits made random, or 0 */
    unsigned char wave;         /* SND_EFFECTS, voices as ramp: bits left out of the sine, or 0 */
    unsigned char unused;
};

/* flags */
#define SND_NOW         0x01    /* drop what the voice plays and has queued */
#define SND_VIBRATO     0x02    /* ramp is the speed of a vibrato, in 1.22 Hz, up to 127 */

/* modes */
#define SND_MUSIC       1       /* four voices */
#define SND_EFFECTS     2       /* three voices, with noise and other waves */
#define SND_STEREO      0x10    /* added to one of them */

/* freq in SND_MUSIC (up to 4999 Hz) and SND_EFFECTS (up to 4081 Hz) */
#define SND_HZ(hz)      ((unsigned short)((hz) * 65536L / 10000))
#define SND_EHZ(hz)     ((unsigned short)((hz) * 80282L / 10000))

/* ioctl */
#define __SND_MAJ       ('S'<<8)
#define SNDSETMODE      (__SND_MAJ + 1)     /* arg is the mode, also stops the sound */
#define SNDSTOP         (__SND_MAJ + 2)     /* drop all notes */
#define SNDSYNC         (__SND_MAJ + 3)     /* wait until all notes with a length ended */

#endif
