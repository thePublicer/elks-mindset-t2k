/*
 * Sprites for the Mindset's graphics modes, drawn by the graphics coprocessor
 *
 * It moves the pixels to any position in a word, skips those of colour 0 and finds
 * collisions, all while copying. See mglib.c for the rest.
 */
#include <stdlib.h>
#include <string.h>
#include "mglib.h"
#include "mgcp.h"

static unsigned int hitmode, hitcolor;

int mg_new_sprite(struct mg_sprite *s, int width, int height)
{
    s->width = width;
    s->height = height;
    s->pitch = (((width << mg_shift) + 15) >> 4) << 1;
    s->bits = calloc(height, s->pitch);
    return s->bits ? 0 : -1;
}

void mg_free_sprite(struct mg_sprite *s)
{
    mg_gcp_wait();                 /* may still be drawn */
    free(s->bits);
    s->bits = NULL;
}

int mg_make_sprite(struct mg_sprite *s, int height, char **rows)
{
    int x, y, c;
    unsigned char *to;

    if (mg_new_sprite(s, strlen(rows[0]), height) < 0)
        return -1;
    to = s->bits;
    for (y = 0; y < height; y++, to += s->pitch) {
        for (x = 0; x < s->width && (c = rows[y][x]) != 0; x++) {
            if (c >= '0' && c <= '9')
                c -= '0';
            else if (c >= 'a' && c <= 'f')
                c -= 'a' - 10;
            else
                continue;
            to[(x << mg_shift) >> 3] |=
                (c & (mg.colors - 1)) << (8 - mg.bpp - ((x << mg_shift) & 7));
        }
    }
    return 0;
}

void mg_detect(int what, int color)
{
    hitmode = what == MG_NOTHING ? 0 :
        what == MG_COLOR ? MODE_DETECT : MODE_DETECT | MODE_NOTHIT;
    hitcolor = (color << 8) | (mg.colors - 1);
}

/* also waits, so that the sprite is finished */
int mg_hit(void)
{
    mg_gcp_wait();
    return (*MAILBOX & GCP_HIT) != 0;
}

/* the visible part of a sprite */
static int visible(int x, int y, struct mg_sprite *s, int *left, int *top, int *w, int *h)
{
    int right = x + s->width - 1, bottom = y + s->height - 1;

    *left = x < mg_left ? mg_left : x;
    *top = y < mg_top ? mg_top : y;
    *w = (right > mg_right ? mg_right : right) - *left + 1;
    *h = (bottom > mg_bottom ? mg_bottom : bottom) - *top + 1;
    return *w > 0 && *h > 0;
}

/* copy from here, bit counts from the start of the row. Waits for the last command */
static void set_source(unsigned int seg, unsigned int row, int bit, unsigned int pitch,
    unsigned int mode)
{
    mg_gcp_wait();
    mg_cmd[C_MODE] = mode | MODE_SRCINC;
    mg_cmd[C_SRCADDR] = swap(row + ((bit >> 3) & ~1));
    mg_cmd[C_SRCSHIFT] = swap(15 - (bit & 15));
    mg_cmd[C_SRCPITCH] = swap(pitch);
    mg_cmd[C_SRCSEG] = seg;
    mg_cmd[C_READMASK] = 0xFFFF;
}

static void draw_sprite(int x, int y, struct mg_sprite *s, unsigned int mode)
{
    int left, top, w, h;

    if (!visible(x, y, s, &left, &top, &w, &h)) {
        mg_gcp_wait();
        *MAILBOX = GCP_DONE;    /* nothing drawn, no collision */
        return;
    }
    set_source(swap(dseg()), (unsigned int)s->bits + (top - y) * s->pitch,
        (left - x) << mg_shift, s->pitch, mode);
    mg_cmd[C_HIT] = hitcolor;
    mg_blit(left, top, w, h);
}

void mg_sprite(int x, int y, struct mg_sprite *s)
{
    draw_sprite(x, y, s, mg_mode | MODE_CLEAR0 | hitmode);
}

void mg_image(int x, int y, struct mg_sprite *s)
{
    draw_sprite(x, y, s, mg_mode);
}

/* parts outside of the clipping rectangle stay as they are */
void mg_grab(int x, int y, struct mg_sprite *s)
{
    int left, top, w, h, bit;

    if (!visible(x, y, s, &left, &top, &w, &h))
        return;
    set_source(mg_dstseg, mg_base + top * mg_pitch, left << mg_shift, mg_pitch,
        mg_mode & MODE_BPP);
    bit = (left - x) << mg_shift;
    mg_cmd[C_DSTADDR] = swap((unsigned int)s->bits + (top - y) * s->pitch +
        ((bit >> 3) & ~1));
    mg_cmd[C_DSTSHIFT] = swap(15 - (bit & 15));
    mg_cmd[C_DSTPITCH] = swap(s->pitch);
    mg_cmd[C_DSTSEG] = swap(dseg());
    mg_cmd[C_WIDTH] = swap(w << mg_shift);
    mg_cmd[C_HEIGHT] = swap(h);
    mg_gcp_start();
    mg_gcp_wait();
    mg_cmd[C_DSTPITCH] = swap(mg_pitch);        /* only set with the buffer */
    mg_cmd[C_DSTSEG] = mg_dstseg;
}
