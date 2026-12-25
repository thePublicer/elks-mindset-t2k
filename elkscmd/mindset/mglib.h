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

struct mg_regs {
    unsigned int ax, bx, cx, dx, si, di, es;
};

/* palette entry: monitor colour (0-15, IRGB) and TV colour (3 bits each) */
#define MG_RGB(irgb, r, g, b)   (((unsigned)(irgb) << 12) | ((b) << 6) | ((g) << 3) | (r))

/* transfer modes, + MG_TRANSPARENT to skip source pixels of colour 0 */
#define MG_COPY         0
#define MG_AND          1
#define MG_OR           2
#define MG_XOR          3
#define MG_TRANSPARENT  0x100

extern struct mg_info mg;       /* current mode */

int mg_open(int mode);          /* 0, or -1 if the screen isn't available */
void mg_close(void);            /* back to text */

void mg_palette(int border, int first, int n, unsigned int *colors);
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

void mg_int(struct mg_regs *r); /* any other BIOS call */

#endif
