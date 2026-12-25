/*
 * The graphics coprocessor, only for mglib.c and mgsprite.c
 */
#define MAILBOX     ((FARWORD)0xB8007D74)
#define GCP_DONE    0x0200              /* in the status word */
#define GCP_HIT     0x0400              /* a pixel was drawn on one of C_HIT */
#define GCP_START   0x8300

/* words of the command, addresses are of whole words and shifts count from the right */
#define C_PATTERN   (-1)                /* word before the command, only for the BIOS and here */
#define C_MODE      0
#define C_SRCADDR   1
#define C_SRCSHIFT  2
#define C_DSTADDR   3
#define C_DSTSHIFT  4
#define C_WIDTH     5                   /* in bits */
#define C_HEIGHT    6
#define C_SRCPITCH  7
#define C_DSTPITCH  8
#define C_READMASK  9
#define C_SRCSEG    10
#define C_DSTSEG    11
#define C_HIT       13                  /* colour in the high byte, bits to compare in the low */

/* bits of C_MODE, as the CPU sees them */
#define MODE_SRCINC 0x0001              /* advance in the source, not set for a pattern */
#define MODE_WORDS  0x0002              /* fill C_WIDTH bytes in a row with the source word */
#define MODE_NOTHIT 0x0004              /* detect pixels that are not C_HIT */
#define MODE_CLEAR0 0x4000              /* don't draw source pixels of colour 0 */
#define MODE_DETECT 0x8000              /* set GCP_HIT */
#define MODE_BPP    0x0018              /* set by the BIOS */

typedef volatile unsigned int __far *FARWORD;

/* mglib.c */
extern FARWORD mg_cmd;
extern unsigned int mg_base, mg_pitch, mg_dstseg, mg_mode;
extern unsigned char mg_shift;
extern int mg_left, mg_right, mg_top, mg_bottom;

void mg_gcp_wait(void);
void mg_gcp_start(void);

/* mgint.S */
void mg_blit(int x, int y, int width, int height);

static inline __attribute__((always_inline)) unsigned int swap(unsigned int v)
{
    __asm__ ("xchg %%al,%%ah" : "+a" (v));
    return v;
}

/* data segment, read from SS as the compiler uses DS for far pointers, too */
static inline __attribute__((always_inline)) unsigned int dseg(void)
{
    unsigned int ds;

    __asm__ volatile ("mov %%ss,%0" : "=r" (ds));
    return ds;
}
