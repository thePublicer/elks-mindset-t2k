/*
 * msound - play a tune or a sound effect on the Mindset's sound processor
 *
 * Usage: msound                a tune with four voices, or six with the stereo module
 *        msound effect...      shot, boom, siren, jump or engine
 */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linuxmt/snd.h>

#define T   14                  /* ticks of an eighth */

/* in Hz, from C4 */
enum { R, C4, D4, E4, F4, G4, A4, B4, C5, D5, E5, F5, G5, C3, F3, G3, A3 };
static unsigned short hz[] = {
    0, 262, 294, 330, 349, 392, 440, 494, 523, 587, 659, 698, 784, 131, 175, 196, 220
};

/* Ode to Joy: note, eighths */
static unsigned char melody[] = {
    E5,2, E5,2, F5,2, G5,2, G5,2, F5,2, E5,2, D5,2, C5,2, C5,2, D5,2, E5,2, E5,3, D5,1, D5,4,
    E5,2, E5,2, F5,2, G5,2, G5,2, F5,2, E5,2, D5,2, C5,2, C5,2, D5,2, E5,2, D5,3, C5,1, C5,4
};
static unsigned char bass[] = {
    C3,4, C3,4, G3,4, G3,4, C3,4, A3,4, G3,4, G3,4,
    C3,4, C3,4, G3,4, G3,4, C3,4, A3,4, G3,4, C3,4
};
static unsigned char middle[] = {
    G4,8, B4,8, G4,8, B4,8, G4,8, B4,8, G4,8, B4,4, G4,4
};
static unsigned char upper[] = {
    C5,8, D5,8, C5,8, D5,8, C5,8, D5,8, C5,8, D5,4, C5,4
};

#define NONE    255

static struct part {
    unsigned char *notes;
    int count;
    unsigned char volume, decay;
    unsigned char mono, stereo;     /* voice, NONE if not used */
    int pos;
} parts[] = {
    { melody, sizeof(melody), 255, 2, 0, 0 },
    { bass,   sizeof(bass),   200, 2, 1, 1 },
    { middle, sizeof(middle), 90,  1, 2, 2 },
    { upper,  sizeof(upper),  90,  1, 3, 6 },
    { melody, sizeof(melody), 255, 2, NONE, 4 },
    { bass,   sizeof(bass),   200, 2, NONE, 5 }
};
#define NPARTS  (sizeof(parts) / sizeof(parts[0]))

static struct effect {
    char *name;
    struct snd_note note;
} effects[] = {
    /* freq, ticks, ramp, voice, flags, volume, attack, decay, noise, wave */
    { "shot",   { SND_EHZ(1800), 25, -160, 0, SND_NOW, 255, 0, 5, 0, 0 } },
    { "boom",   { SND_EHZ(120), 90, 0, 1, SND_NOW, 255, 0, 1, 0x3F, 0 } },
    { "siren",  { SND_EHZ(700), 150, 40, 0, SND_NOW | SND_VIBRATO, 200, 0, 0, 0, 0 } },
    { "jump",   { SND_EHZ(250), 30, 60, 0, SND_NOW, 200, 0, 3, 0, 0 } },
    { "engine", { SND_EHZ(60), 150, 0, 1, SND_NOW, 180, 0, 0, 0x03, 0xC0 } }
};
#define NEFFECTS    (sizeof(effects) / sizeof(effects[0]))

static int fd;

/* the voices don't wait for each other, so give each of them only what fits */
static void tune(int stereo)
{
    struct part *p;
    struct snd_note n;
    int i, v, left;

    do {
        left = 0;
        for (i = 0; i < NPARTS; i++) {
            p = &parts[i];
            v = stereo ? p->stereo : p->mono;
            if (v == NONE)
                continue;
            while (p->pos < p->count) {
                memset(&n, 0, sizeof(n));
                n.voice = v;
                n.freq = SND_HZ(hz[p->notes[p->pos]]);
                n.ticks = p->notes[p->pos + 1] * T;
                n.volume = p->volume;
                n.decay = p->decay;
                if (write(fd, &n, sizeof(n)) != sizeof(n))
                    break;
                p->pos += 2;
            }
            left |= p->pos < p->count;
        }
        if (left)
            usleep(200000L);
    } while (left);
}

int main(int argc, char **argv)
{
    int i, e;

    for (i = 1; i < argc; i++) {
        for (e = 0; e < NEFFECTS && strcmp(argv[i], effects[e].name); e++)
            ;
        if (e == NEFFECTS) {
            fprintf(stderr, "usage: msound [shot | boom | siren | jump | engine]...\n");
            return 1;
        }
    }
    fd = open("/dev/snd", O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        perror("/dev/snd");
        return 1;
    }
    if (argc == 1)
        tune(ioctl(fd, SNDSETMODE, SND_MUSIC | SND_STEREO) == 0);
    else {
        ioctl(fd, SNDSETMODE, SND_EFFECTS);
        for (i = 1; i < argc; i++) {
            for (e = 0; strcmp(argv[i], effects[e].name); e++)
                ;
            write(fd, &effects[e].note, sizeof(struct snd_note));
            ioctl(fd, SNDSYNC, 0);
        }
    }
    ioctl(fd, SNDSYNC, 0);
    return 0;
}
