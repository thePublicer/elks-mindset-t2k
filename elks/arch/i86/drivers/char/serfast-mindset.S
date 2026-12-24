// Mindset INT0 handler: RS-232 module, floppy controller and I/O trap
//
// Like serfast.S, runs on any stack with interrupts disabled and only queues
// the received bytes, serial_bh does the rest. INT0 is level triggered, so
// another source that is active at the same time interrupts again after the EOI.
// When the UART isn't interrupting, the interrupt is passed on to the BIOS.
//
#include <linuxmt/config.h>
        .code16
        .text

        .global asm_mindset_com1

        .extern com1_io                 // serial-mindset.c
        .extern com1_tty
        .extern com1_intrchar
        .extern bios_int0

// called by CALLF within dynamic handler, whose segment is the kernel's DS
asm_mindset_com1:
        push    %ax
        push    %bx
        push    %dx
        push    %ds
        mov     %sp,%bx
        mov     %ss:10(%bx),%ds

        mov     com1_io,%dx
        add     $4,%dx                  // interrupt ID register
        in      (%dx),%al
        test    $1,%al                  // UART interrupting?
        jnz     bios

        push    %si
        push    %di
        mov     com1_tty,%si            // si = q = &tty->inq
0:      add     $6,%dx                  // line status register
        in      (%dx),%al
        test    $1,%al                  // data ready?
        jz      3f
        sub     $10,%dx                 // receive buffer
        in      (%dx),%al
        cmp     $3,%al                  // ^C, assumes VINTR and byte queued anyways
        jne     1f
        movw    $3,com1_intrchar
1:      mov     (%si),%bx               // q->len
        cmp     2(%si),%bx              // q->size
        jge     2f                      // full, drop it
        mov     4(%si),%bx              // q->head
        mov     8(%si),%di              // q->base
        mov     %al,(%bx,%di)
        inc     %bx
        cmp     2(%si),%bx
        jl      4f
        xor     %bx,%bx
4:      mov     %bx,4(%si)
        incw    (%si)
2:      add     $4,%dx
        jmp     0b

3:      pop     %di
        pop     %si
        mov     $0x0c,%ax               // specific EOI for INT0
        mov     $0xff22,%dx
        out     %ax,(%dx)
        pop     %ds
        pop     %dx
        pop     %bx
        pop     %ax
        add     $4,%sp                  // skip the trampoline DS:*irq
        iret

// return to the BIOS handler instead of the trampoline
bios:   mov     bios_int0,%ax
        mov     %ax,%ss:8(%bx)
        mov     bios_int0+2,%ax
        mov     %ax,%ss:10(%bx)
        pop     %ds
        pop     %dx
        pop     %bx
        pop     %ax
        lret
