// API to BIOS for BIOS Console
//
#include <linuxmt/config.h>

	.arch	i8086, nojumps
	.code16
	.text

	.global bios_setpage
	.global bios_setcursor
	.global bios_getcursor
	.global bios_writecharattr
	.global bios_scroll

// void bios_setpage (byte_t page)
// compiler pushes byte as word

bios_setpage:
	mov    %sp,%bx
	mov    2(%bx),%al
	mov    $5,%ah		// select active display page
	push   %bp		// some BIOS may destroy BP
	int    $0x10
	pop    %bp
	ret

#ifdef CONFIG_HW_MINDSET
// void bios_textmode (void)
// leave the graphics mode of a program

	.global bios_textmode
bios_textmode:
	push   %si
	push   %di
	push   %bp
	push   %es
	xor    %bx,%bx
	mov    %bx,%es
	mov    $0x1600,%ax	// wait for GCP, no collision/clip/done routine
	int    $0xEF
	xor    %bx,%bx
	mov    %bx,%es
	mov    $0x0F00,%ax	// no display interrupt routine
	int    $0xEF
	mov    $0x0003,%ax	// 80x25 text
	int    $0x10
	pop    %es
	pop    %bp
	pop    %di
	pop    %si
	ret
#endif

// void bios_setcursor (byte_t x, byte_t y, byte_t page)
// compiler pushes byte as word

bios_setcursor:
	mov    %sp,%bx
	mov    2(%bx),%dl
	mov    4(%bx),%dh
	mov    6(%bx),%bh
	mov    $2,%ah		// set cursor position
	push   %bp		// some BIOS may destroy BP
	int    $0x10
	pop    %bp
	ret

// void bios_getcursor (byte_t * x, byte_t * y)

bios_getcursor:
	xor    %bh,%bh		// page 0
	mov    $3,%ah		// get cursor position
	push   %bp		// some BIOS may destroy BP
	int    $0x10
	pop    %bp
	mov    %sp,%bx
	mov    2(%bx),%bx
	mov    %dl,(%bx)
	mov    %sp,%bx
	mov    4(%bx),%bx
	mov    %dh,(%bx)
	ret

// void bios_writecharattr (byte_t c, byte_t attr, byte_t page)
// compiler pushes byte as word

bios_writecharattr:
	mov    %sp,%bx
	mov    2(%bx),%al
	mov    4(%bx),%cl
	mov    6(%bx),%bh
	mov    %cl,%bl
	mov    $1,%cx
	mov    $9,%ah		// write char and attribute
	push   %bp		// some BIOS may destroy BP
	int    $0x10
	pop    %bp
	ret

// void bios_scroll (byte_t attr, byte_t n, byte_t x, byte_t y, byte_t xx, byte_t yy)
// compiler pushes byte as word

bios_scroll:
	mov    %sp,%bx
	mov    6(%bx),%cl
	mov    8(%bx),%ch
	mov    10(%bx),%dl
	mov    12(%bx),%dh
	mov    4(%bx),%al
	mov    2(%bx),%bh
	mov    $6,%ah		// scroll active page up
	cmp    $0,%al
	jge    scroll_next
	inc    %ah		// scroll active page down
	neg    %al

scroll_next:
	push   %bp		// early IBM BIOS destroys BP
	int    $0x10
	pop    %bp
	ret
