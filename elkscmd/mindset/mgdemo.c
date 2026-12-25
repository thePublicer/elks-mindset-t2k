/*
 * mgdemo - show the Mindset's own graphics modes
 *
 * Usage: mgdemo [mode]         modes 0-6, default all of them
 *        mgdemo -a [mode]      bouncing ball, in a mode with two buffers
 *        mgdemo -v ...         over external video (genlock)
 *
 * Space or Enter goes on, q or ^C ends.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <termios.h>
#include <sys/time.h>
#include "mglib.h"

static struct termios saved;
static volatile int stop;
static int video;

static unsigned int colors16[16] = {
    MG_RGB( 0, 0, 0, 0), MG_RGB( 1, 0, 0, 5), MG_RGB( 2, 0, 5, 0), MG_RGB( 3, 0, 5, 5),
    MG_RGB( 4, 5, 0, 0), MG_RGB( 5, 5, 0, 5), MG_RGB( 6, 5, 3, 0), MG_RGB( 7, 5, 5, 5),
    MG_RGB( 8, 2, 2, 2), MG_RGB( 9, 2, 2, 7), MG_RGB(10, 2, 7, 2), MG_RGB(11, 2, 7, 7),
    MG_RGB(12, 7, 2, 2), MG_RGB(13, 7, 2, 7), MG_RGB(14, 7, 7, 2), MG_RGB(15, 7, 7, 7)
};
static unsigned int colors4[4] = {
    MG_RGB(1, 0, 0, 4), MG_RGB(11, 2, 7, 7), MG_RGB(12, 7, 2, 2), MG_RGB(15, 7, 7, 7)
};
static unsigned int colors2[2] = {
    MG_RGB(1, 0, 0, 4), MG_RGB(15, 7, 7, 7)
};

static void sig(int s)
{
    signal(s, sig);
    stop = 1;
}

static void tty_raw(void)
{
    struct termios t;

    tcgetattr(0, &saved);
    t = saved;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
}

static void key(void)
{
    char c;

    if (read(0, &c, 1) != 1 || c == 'q')
        stop = 1;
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

static int start(int mode)
{
    unsigned int *colors;
    int i;

    if (mg_open(mode) < 0)
        return -1;
    colors = mg.colors == 16 ? colors16 : mg.colors == 4 ? colors4 : colors2;
    if (video)
        for (i = 1; i < mg.colors; i++)         /* 0, the background, shows it */
            colors[i] |= MG_OPAQUE;
    mg_palette(0, 0, mg.colors, colors);
    if (video)
        mg_genlock(1);
    return 0;
}

static void picture(int mode)
{
    static struct mg_point p[33];
    static struct mg_box bars[16];
    char title[32];
    int i;
    int w = mg.width, h = mg.height;
    int top = mg.colors - 1;
    int c1 = mg.colors > 4 ? 14 : 1;
    int c2 = mg.colors > 4 ? 12 : mg.colors > 2 ? 2 : 1;

    mg_clear(0);

    /* frame */
    p[0].x = p[0].y = p[1].y = p[3].x = p[4].x = p[4].y = 0;
    p[1].x = p[2].x = w - 1;
    p[2].y = p[3].y = h - 1;
    mg_lines(5, p, top);
    mg_wait();

    sprintf(title, "Mode %d: %dx%d, %d colors", mode, w, h, mg.colors);
    mg_text(8, 6, title, top);

    /* all colours */
    for (i = 0; i < mg.colors; i++) {
        bars[i].pattern = mg_fill(i);
        bars[i].x = 8 + i * ((w - 16) / mg.colors);
        bars[i].y = h / 10;
        bars[i].width = (w - 16) / mg.colors;
        bars[i].height = h / 8;
    }
    mg_boxes(mg.colors, bars);
    mg_wait();

    /* fan of lines */
    for (i = 0; i < 32; i += 2) {
        p[i].x = w / 32;
        p[i].y = h - h / 20;
        p[i + 1].x = w / 32 + (w / 4 / 15) * (i / 2);
        p[i + 1].y = h * 3 / 10 + (h / 60) * (i / 2);
    }
    mg_lines(32, p, c1);
    mg_wait();

    /* ellipses */
    mg_disc(w / 2, h * 6 / 10, w / 8, h * 5 / 24, c2);
    mg_circle(w / 2, h * 6 / 10, w / 7, h * 5 / 21, top);

    /* polygon and points */
    p[0].x = w * 13 / 16;   p[0].y = h * 3 / 10;
    p[1].x = w * 15 / 16;   p[1].y = h * 6 / 10;
    p[2].x = w * 13 / 16;   p[2].y = h * 9 / 10;
    p[3].x = w * 11 / 16;   p[3].y = h * 6 / 10;
    mg_polygon(4, p, c1);
    mg_wait();
    for (i = 0; i < 32; i++) {
        p[i].x = w * 13 / 16 + (i & 7) * 4 - 14;
        p[i].y = h * 6 / 10 + (i >> 3) * 4 - 6;
    }
    mg_points(32, p, 0);
    mg_flip();
}

static void ball(void)
{
    int w = mg.width, h = mg.height;
    int rx = w / 16, ry = h * 5 / 48;
    int x = w / 3, y = h / 3;
    int dx = w / 80, dy = 3;

    while (!stop && !keypressed()) {
        mg_clear(0);
        mg_text(8, 6, "Two buffers, any key ends", mg.colors - 1);
        mg_box(0, h - 4, w, 4, 1);
        mg_disc(x, y, rx, ry, mg.colors > 2 ? 2 : 1);
        mg_flip();
        x += dx;
        y += dy;
        if (x + dx < rx || x + dx > w - rx)
            dx = -dx;
        if (y + dy < ry || y + dy > h - 4 - ry)
            dy = -dy;
    }
    if (!stop)
        key();
}

int main(int argc, char **argv)
{
    int animate = 0, mode = -1, i;

    for (; argc > 1 && argv[1][0] == '-'; argc--, argv++) {
        if (!strcmp(argv[1], "-a"))
            animate = 1;
        else if (!strcmp(argv[1], "-v"))
            video = 1;
        else
            break;
    }
    if (argc > 1) {
        mode = atoi(argv[1]);
        if (argc > 2 || argv[1][0] < '0' || argv[1][0] > '6' || argv[1][1]) {
            fprintf(stderr, "usage: mgdemo [-a] [-v] [mode 0-6]\n");
            return 1;
        }
    }
    if (animate && mode < 0)
        mode = MG_320x200x4;
    if (start(mode < 0 ? 0 : mode) < 0) {
        fprintf(stderr, "mgdemo: needs the Mindset's screen\n");
        return 1;
    }
    signal(SIGINT, sig);
    signal(SIGTERM, sig);
    tty_raw();
    if (animate && mg.buffers == 2)
        ball();
    else if (mode >= 0) {
        picture(mode);
        key();
    } else {
        for (i = 0; i < MG_MODES && !stop; i++) {
            if (i)
                start(i);
            picture(i);
            key();
        }
    }
    mg_close();
    tcsetattr(0, TCSANOW, &saved);
    return 0;
}
