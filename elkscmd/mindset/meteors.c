/*
 * meteors - small game for the Mindset, shows the use of mglib and /dev/snd
 *
 * Usage: meteors [-d]          -d plays by itself
 *
 * Left and right arrow, or j and l, move the ship, down or k stops it. Space shoots,
 * q or ^C ends. Or use a joystick in either port, holding its button keeps shooting.
 *
 * The graphics chip draws the sprites and finds the collisions: shots and the ship are
 * drawn after the meteors, and hit if a pixel lands on the meteors' colour.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <time.h>
#include <sys/time.h>
#include <sys/ioctl.h>
#include <linuxmt/snd.h>
#include "mglib.h"

#define NMETEORS    6
#define NSHOTS      3
#define NSTARS      24
#define SHIPY       172
#define BLAST       12          /* frames an explosion is shown */
#define REPEAT      8           /* frames between shots while the button is held */

/* colours */
#define SHIP        1
#define ROCK        2
#define LIGHT       3

static unsigned int colors[4] = {
    MG_RGB(0, 0, 0, 0), MG_RGB(11, 2, 7, 7), MG_RGB(6, 5, 3, 0), MG_RGB(15, 7, 7, 7)
};

static char *ship_rows[] = {
    ".......33.......",
    ".......11.......",
    "......1111......",
    "......1331......",
    ".....113311.....",
    ".....111111.....",
    "1...11111111...1",
    "1..1111111111..1",
    "1.111111111111.1",
    "1111111111111111",
    "111..111111..111",
    "1......33......1"
};
static char *big_rows[] = {
    ".......22222........",
    "....2222222222......",
    "...2222222222222....",
    "..222222222222222...",
    ".22222222222222222..",
    ".222222222222222222.",
    "2222222222222222222.",
    "22222222222222222222",
    "22222222222222222222",
    "22222222222222222222",
    ".2222222222222222222",
    ".222222222222222222.",
    "..22222222222222222.",
    "...222222222222222..",
    "....2222222222222...",
    "......22222222......"
};
static char *small_rows[] = {
    "...2222...",
    ".22222222.",
    "2222222222",
    "2222222222",
    "2222222222",
    ".222222222",
    "..222222..",
    "....22...."
};
static char *shot_rows[] = {
    "33",
    "33",
    "33",
    "11",
    "11"
};
static char *blast_rows[] = {
    "3...3....3...3..",
    ".3...3..3...3...",
    "..3..333...3....",
    "...3333333.....3",
    ".3..33333333.33.",
    "..33333.333333..",
    "33.333...333....",
    "..3333...3333.33",
    ".33.333.3333....",
    "3..33333333.3...",
    "...3.33333...3..",
    "..3...3.3.3...3.",
    ".3...3...3......"
};

static struct mg_sprite ship, big, small, shot, blast;

static struct meteor {
    struct mg_sprite *s;        /* NULL if unused */
    int x, y;                   /* in 1/8 pixels */
    int dx, dy;
    int blast;                  /* frames left of its explosion */
} meteors[NMETEORS];

static struct {
    int x, y;                   /* y is 0 if unused */
} shots[NSHOTS];

static struct mg_point stars[NSTARS];

static int snd = -1;
static struct termios saved;
static volatile int stop;
static int demo;

/* freq, ticks, ramp, voice, flags, volume, attack, decay, noise, wave */
static struct snd_note shot_note = {
    SND_EHZ(1600), 20, -170, 0, SND_NOW, 200, 0, 5, 0, 0
};
static struct snd_note boom_note = {
    SND_EHZ(150), 60, 0, 1, SND_NOW, 255, 0, 2, 0x3F, 0
};
static struct snd_note crash_note = {
    SND_EHZ(400), 150, -12, 1, SND_NOW, 255, 0, 1, 0x7F, 0
};

static void sig(int s)
{
    signal(s, sig);
    stop = 1;
}

static void play(struct snd_note *n)
{
    if (snd >= 0)
        write(snd, n, sizeof(*n));
}

/* a slow bass, some notes ahead */
static void music(void)
{
    static unsigned char tune[] = { 55, 55, 65, 55, 82, 73, 65, 62 };
    static unsigned int pos;
    static struct snd_note n;

    if (snd < 0)
        return;
    n.freq = SND_EHZ(tune[pos] * 2);
    n.ticks = 22;
    n.voice = 2;
    n.volume = 150;
    n.decay = 3;
    while (write(snd, &n, sizeof(n)) == sizeof(n)) {
        pos = (pos + 1) & 7;
        n.freq = SND_EHZ(tune[pos] * 2);
    }
}

static int keypressed(void)
{
    fd_set fds;
    struct timeval tv;

    FD_ZERO(&fds);
    FD_SET(0, &fds);
    tv.tv_sec = tv.tv_usec = 0;
    return select(1, &fds, NULL, NULL, &tv) > 0;
}

/* a key as a letter, or 0 */
static int key(void)
{
    static int esc;             /* read of an arrow key's sequence */
    char c;

    while (keypressed()) {
        if (read(0, &c, 1) != 1)
            return 'q';
        if (c == 27)
            esc = 1;
        else if (esc == 1 && (c == '[' || c == 'O'))
            esc = 2;
        else if (esc == 2) {
            esc = 0;
            return c == 'D' ? 'j' : c == 'C' ? 'l' : c == 'B' ? 'k' : 0;
        } else {
            esc = 0;
            return c;
        }
    }
    return 0;
}

/* both joysticks */
static int joystick(void)
{
    return mg_joystick(0) | mg_joystick(1);
}

static void new_meteor(struct meteor *m, int level)
{
    m->s = (rand() & 3) ? &big : &small;
    m->x = (rand() % (mg.width - 20)) << 3;
    m->y = -(m->s->height << 3);
    m->dx = rand() % 17 - 8;
    m->dy = 8 + rand() % (8 + level);
    m->blast = 0;
}

static void fire(int x)
{
    int i;

    for (i = 0; i < NSHOTS; i++)
        if (!shots[i].y) {
            shots[i].x = x + ship.width / 2 - 1;
            shots[i].y = SHIPY - shot.height;
            play(&shot_note);
            return;
        }
}

/* the chip only tells that a shot hit, find the closest meteor */
static struct meteor *hit_meteor(int x, int y)
{
    struct meteor *m, *best = NULL;
    int d, dist = 32767;

    for (m = meteors; m < &meteors[NMETEORS]; m++) {
        if (!m->s || m->blast)
            continue;
        d = abs((m->x >> 3) + m->s->width / 2 - x) + abs((m->y >> 3) + m->s->height / 2 - y);
        if (d < dist) {
            dist = d;
            best = m;
        }
    }
    return best;
}

/* returns the score, or -1 if ended by the user */
static int game(void)
{
    struct meteor *m;
    int x = (mg.width - ship.width) / 2, dir = 0;
    int score = 0, lives = 3, safe = 60, i, c;
    int joy, lastjoy = 0, wait = REPEAT;        /* the button may still be held */
    char text[32];

    memset(meteors, 0, sizeof(meteors));
    memset(shots, 0, sizeof(shots));
    while (!stop) {
        while ((c = key()) != 0) {
            if (c == 'q')
                return -1;
            else if (c == 'j')
                dir = -4;
            else if (c == 'l')
                dir = 4;
            else if (c == 'k')
                dir = 0;
            else if (c == ' ')
                fire(x);
        }
        joy = joystick();
        if (joy & MG_LEFT)
            dir = -4;
        else if (joy & MG_RIGHT)
            dir = 4;
        else if (lastjoy & (MG_LEFT | MG_RIGHT))
            dir = 0;            /* let go */
        lastjoy = joy;
        if (wait)
            wait--;
        if (!(joy & (MG_BUTTON1 | MG_BUTTON2)))
            wait = 0;
        else if (!wait) {
            fire(x);
            wait = REPEAT;
        }
        if (demo) {
            m = hit_meteor(x + ship.width / 2, SHIPY);
            dir = 0;
            if (m) {
                i = (m->x >> 3) + m->s->width / 2 - (x + ship.width / 2);
                dir = i > 4 ? 4 : i < -4 ? -4 : 0;
                if (!dir && (rand() & 7) == 0)
                    fire(x);
            }
        }
        x += dir;
        if (x < 0)
            x = 0;
        if (x > mg.width - ship.width)
            x = mg.width - ship.width;
        music();

        mg_clear(0);
        mg_points(NSTARS, stars, SHIP);
        for (m = meteors; m < &meteors[NMETEORS]; m++) {
            if (!m->s) {
                if ((rand() & 31) == 0)
                    new_meteor(m, score / 50);
                continue;
            }
            m->x += m->dx;
            m->y += m->dy;
            if (m->blast) {
                if (--m->blast == 0)
                    m->s = NULL;
            } else if ((m->y >> 3) >= mg.height)
                m->s = NULL;
            else
                mg_sprite(m->x >> 3, m->y >> 3, m->s);
        }

        mg_detect(MG_COLOR, ROCK);
        for (i = 0; i < NSHOTS; i++) {
            if (!shots[i].y)
                continue;
            shots[i].y -= 6;
            if (shots[i].y < 10) {
                shots[i].y = 0;
                continue;
            }
            mg_sprite(shots[i].x, shots[i].y, &shot);
            if (mg_hit()) {
                m = hit_meteor(shots[i].x, shots[i].y);
                if (m) {
                    m->blast = BLAST;
                    score += m->s == &small ? 20 : 10;
                }
                shots[i].y = 0;
                play(&boom_note);
            }
        }
        if (!safe || (safe & 4))
            mg_sprite(x, SHIPY, &ship);
        if (safe)
            safe--;
        else if (mg_hit()) {
            m = hit_meteor(x + ship.width / 2, SHIPY + ship.height / 2);
            if (m)
                m->blast = BLAST;
            play(&crash_note);
            safe = 60;
            lives--;
        }
        mg_detect(MG_NOTHING, 0);

        for (m = meteors; m < &meteors[NMETEORS]; m++)
            if (m->blast)
                mg_sprite((m->x >> 3) + (m->s->width - blast.width) / 2,
                    (m->y >> 3) + (m->s->height - blast.height) / 2, &blast);
        sprintf(text, "Score %d", score);
        mg_text(4, 2, text, LIGHT);
        for (i = 0; i < lives; i++)
            mg_sprite(mg.width - 20 * (i + 1), 0, &ship);
        mg_flip();
        if (!lives)
            return score;
    }
    return -1;
}

int main(int argc, char **argv)
{
    struct termios t;
    int score = -1, i, c, held;
    char text[32];

    if (argc == 2 && !strcmp(argv[1], "-d"))
        demo = 1;
    else if (argc > 1) {
        fprintf(stderr, "usage: meteors [-d]\n");
        return 1;
    }
    if (mg_open(MG_320x200x4) < 0) {
        fprintf(stderr, "meteors: needs the Mindset's screen\n");
        return 1;
    }
    signal(SIGINT, sig);
    signal(SIGTERM, sig);
    tcgetattr(0, &saved);
    t = saved;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
    mg_palette(0, 0, 4, colors);

    /* without sound if something else uses it. Set after mg_open, which changes it */
    snd = open("/dev/snd", O_WRONLY | O_NONBLOCK);
    if (snd >= 0)
        ioctl(snd, SNDSETMODE, SND_EFFECTS);

    if (mg_make_sprite(&ship, sizeof(ship_rows) / sizeof(char *), ship_rows) < 0 ||
        mg_make_sprite(&big, sizeof(big_rows) / sizeof(char *), big_rows) < 0 ||
        mg_make_sprite(&small, sizeof(small_rows) / sizeof(char *), small_rows) < 0 ||
        mg_make_sprite(&shot, sizeof(shot_rows) / sizeof(char *), shot_rows) < 0 ||
        mg_make_sprite(&blast, sizeof(blast_rows) / sizeof(char *), blast_rows) < 0)
        stop = 1;

    srand((unsigned int)time(NULL));
    for (i = 0; i < NSTARS; i++) {
        stars[i].x = rand() % mg.width;
        stars[i].y = 10 + rand() % (SHIPY - 14);
    }

    while (!stop && (score = game()) >= 0) {
        ioctl(snd, SNDSTOP, 0);
        play(&crash_note);
        mg_clear(0);
        sprintf(text, "Game over, score %d", score);
        mg_text(16, 80, text, LIGHT);
        mg_text(16, 100, "Space or button plays again, q ends", SHIP);
        mg_flip();
        held = 1;               /* wait until the button is let go first */
        do {
            if (!keypressed())
                usleep(50000L);
            c = key();
            if (!(joystick() & (MG_BUTTON1 | MG_BUTTON2)))
                held = 0;
            else if (!held)
                c = ' ';
        } while (c != ' ' && c != 'q' && !stop);
        if (c == 'q')
            break;
    }
    if (snd >= 0)
        close(snd);
    mg_close();
    tcsetattr(0, TCSANOW, &saved);
    return 0;
}
