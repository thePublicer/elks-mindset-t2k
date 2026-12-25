/*
 * Joysticks of the Mindset, with BIOS function INT EEh AH=1Fh
 *
 * This takes little time: the keyboard controller reports changes with an interrupt, and
 * the BIOS only returns what it noted then. It also returns and clears the movement of a
 * mouse in either port, so a program that uses both has to read them together.
 *
 * A mouse sends its movement on the lines of the directions. At rest that looks like all
 * of them pressed, which a joystick can't do, so ignore the directions of such a port.
 */
#include "mglib.h"

#define UPDOWN      (MG_UP | MG_DOWN)
#define LEFTRIGHT   (MG_LEFT | MG_RIGHT)

static unsigned char mouse[2];

int mg_joystick(int port)
{
    unsigned int ax = 0x1F00;
    int bx = 0, cx = 0, dx = 0, si = 0;
    int i, on, result = 0;

    __asm__ volatile (
        "push %%ds\n\t"
        "push %%es\n\t"
        "push %%bp\n\t"
        "int $0xEE\n\t"
        "pop %%bp\n\t"
        "pop %%es\n\t"
        "pop %%ds"
        : "+a" (ax), "+b" (bx), "+c" (cx), "+d" (dx), "+S" (si)
        : : "di", "cc", "memory");
    ax = ~ax;                   /* closed switches are 0 */
    for (i = 0; i < 2; i++, ax >>= 8) {
        on = ax & 0x3F;
        if ((on & UPDOWN) == UPDOWN || (on & LEFTRIGHT) == LEFTRIGHT)
            mouse[i] = 1;
        if (mouse[i])
            on &= MG_BUTTON1 | MG_BUTTON2;
        if (i == port)
            result = on;
    }
    return result;
}
