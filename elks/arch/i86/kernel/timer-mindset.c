/*
 * Mindset timer tick
 *
 * Port-specific companion to the dual-use irq-8018x.c.
 *
 * The BIOS runs Timer0 on interrupt type 8 at the PC's 18.2 Hz. Timer0 counts
 * the output of Timer2, which also paces the DMA channel 0 DRAM refresh and so
 * must not be touched: it divides CLKOUT/4 = 1.5 MHz by 23, to 65.2 kHz.
 *
 * Only the Timer0 maximum count is changed here, for HZ interrupts a second.
 * _irqit then calls the BIOS handler each time bios_tick_count Timer0 clocks
 * have gone by, which keeps the BIOS time of day count correct.
 *
 * Types 18 and 19 (Timer1/Timer2) are the BIOS's INT 12h/13h entry points, so
 * those two timers can't be used for interrupts.
 */

#include <linuxmt/config.h>
#include <arch/80186.h>
#include <arch/io.h>
#include <arch/irq.h>
#include <arch/param.h>

#define TIMER_CLOCK     (CONFIG_8018X_FCPU * 1000000UL / 4)

unsigned int timer_count = 0;       /* Timer0 clocks per kernel tick */
unsigned int bios_tick_count = 0;   /* Timer0 clocks per BIOS tick */
unsigned int bios_tick_left;        /* Timer0 clocks until next BIOS tick */

void enable_timer_tick(void)
{
    flag_t flags;

    save_flags(flags);
    clr_irq();
    if (!bios_tick_count) {
        bios_tick_count = bios_tick_left = inw(PCB_T0CMPA);
        timer_count = (TIMER_CLOCK / inw(PCB_T2CMPA) + HZ/2) / HZ;
    }
    outw(0, PCB_T0CNT);             /* count may be past the new maximum */
    outw(timer_count, PCB_T0CMPA);
    restore_flags(flags);
}

void disable_timer_tick(void)
{
    flag_t flags;

    if (!bios_tick_count)           /* BIOS rate not changed yet */
        return;
    save_flags(flags);
    clr_irq();
    outw(0, PCB_T0CNT);
    outw(bios_tick_count, PCB_T0CMPA);
    restore_flags(flags);
}
