#ifndef MGLIB_H
#define MGLIB_H
/*
 * Small library for the Mindset's own graphics modes. The graphics BIOS (INT EFh)
 * sets the mode, the palette and the buffers, all drawing is done directly with the
 * graphics coprocessor.
 *
 * Coordinates are in pixels from the top left. Colours are palette entries. What is
 * outside of the clipping rectangle is not drawn, but keep coordinates and sizes of
 * lines, polygons and circles below 8000. mg_open() and mg_flip() reset the rectangle
 * to the whole screen.
 *
 * Calls can return before the drawing is finished: call mg_wait() before touching the
 * frame buffer. Arrays passed to them are not used any more after the call.
 *
 * Sprites are drawn with colour 0 transparent. Their pixels are kept in the format of the
 * current mode, so make them after mg_open(). To move them, draw everything again and
 * mg_flip(), or in the other modes mg_grab() what is below, and put it back with
 * mg_image(). mg_detect() chooses which pixels on the screen sprites collide with, and
 * mg_hit() tells if a pixel of the last sprite, not only its rectangle, was drawn on one.
 *
 * mg_transfer() is only for the library. When drawing with the BIOS through mg_int(),
 * call mg_wait() first, and set its transfer mode with function 02h.
 */

/* modes: width, height, colours. The first three can flip between two buffers */
#define MG_320x200x2    0
#define MG_320x200x4    1
#define MG_320x200x16   2
#define MG_640x200x2    3
#define MG_640x200x4    4
#define MG_320x400x4    5       /* interlaced */
#define MG_640x400x2    6       /* interlaced */
#define MG_MODES        7

struct mg_info {
    int width;
    int height;
    int colors;
    int bpp;                    /* bits per pixel */
    int buffers;                /* 2 if mg_flip() works */
};

struct mg_point {
    int x, y;
};

struct mg_box {
    unsigned int pattern;       /* 16 bits of pixels, see mg_fill() */
    int x, y;
    int width, height;
};

struct mg_sprite {
    int width, height;
    unsigned int pitch;         /* bytes in a row */
    unsigned char *bits;        /* from malloc() */
};

struct mg_regs {
    unsigned int ax, bx, cx, dx, si, di, es;
};

/* palette entry: monitor colour (0-15, IRGB) and TV colour (3 bits each) */
#define MG_RGB(irgb, r, g, b)   (((unsigned)(irgb) << 12) | ((b) << 6) | ((g) << 3) | (r))
#define MG_OPAQUE       0x0200  /* + this: covers the external video, see mg_genlock() */

/* transfer modes, + MG_TRANSPARENT to skip source pixels of colour 0 */
#define MG_COPY         0
#define MG_AND          1
#define MG_OR           2
#define MG_XOR          3
#define MG_TRANSPARENT  0x100

/* what sprites collide with */
#define MG_NOTHING      0
#define MG_COLOR        1       /* pixels of a colour */
#define MG_NOT_COLOR    2       /* pixels of all other colours */

extern struct mg_info mg;       /* current mode */

int mg_open(int mode);          /* 0, or -1 if the screen isn't available */
void mg_close(void);            /* back to text */

void mg_palette(int border, int first, int n, unsigned int *colors);
/*
 * Show external video through all colours without MG_OPAQUE, so set the palette first.
 * Only with a video source, as the display takes its timing from it. mg_close() ends it.
 */
void mg_genlock(int on);
void mg_transfer(int mode);
void mg_clip(int left, int right, int top, int bottom);
void mg_clear(int color);
void mg_wait(void);
void mg_flip(void);             /* show what was drawn, draw in the other buffer */

unsigned int mg_fill(int color);        /* pattern of a single colour */
void mg_boxes(int n, struct mg_box *b);
void mg_box(int x, int y, int width, int height, int color);
void mg_points(int n, struct mg_point *p, int color);
void mg_lines(int n, struct mg_point *p, int color);    /* connected */
void mg_polygon(int n, struct mg_point *p, int color);
void mg_disc(int x, int y, int rx, int ry, int color);
void mg_circle(int x, int y, int rx, int ry, int color);
void mg_text(int x, int y, char *s, int color);

/* 0, or -1 without memory. Rows are strings of hex digits, others are transparent */
int mg_new_sprite(struct mg_sprite *s, int width, int height);
int mg_make_sprite(struct mg_sprite *s, int height, char **rows);
void mg_free_sprite(struct mg_sprite *s);
void mg_sprite(int x, int y, struct mg_sprite *s);
void mg_image(int x, int y, struct mg_sprite *s);       /* with colour 0 */
void mg_grab(int x, int y, struct mg_sprite *s);        /* copy from the screen */
void mg_detect(int what, int color);
int mg_hit(void);

/* bits of mg_joystick() */
#define MG_UP           0x01
#define MG_DOWN         0x02
#define MG_LEFT         0x04
#define MG_RIGHT        0x08
#define MG_BUTTON1      0x10
#define MG_BUTTON2      0x20

/*
 * What is pressed on the joystick in port A (0) or B (1), 0 without one. Of a mouse, only
 * the buttons. Works without mg_open(), too.
 */
int mg_joystick(int port);

void mg_int(struct mg_regs *r); /* any other BIOS call */

#endif
