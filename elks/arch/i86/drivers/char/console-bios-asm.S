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
// void draw_text (word_t page, int blink_on)
// Draw the characters of a text page that differ from the BIOS's copy of the text,
// and blinking ones each time. All of these are in one segment:

#define VIDEO_SEG 0xB800
#define FONT	0x2000		/* first line of all characters, then the second ... */
#define COPY	0x2800		/* characters and attributes in the picture */
#define PICTURE	0x3E80		/* 80 bytes per line */
#define COLS	80
#define ROWS	25

.macro	glyph	inverse		// character BX to DI
	line = 0
	.rept	8
	mov    FONT+line*256(%bx),%al
	.if	\inverse
	not    %al
	.endif
	mov    %al,line*COLS(%di)
	line = line + 1
	.endr
.endm

	.global draw_text
draw_text:
	mov    %sp,%bx
	mov    2(%bx),%dx	// DX = page - COPY
	sub    $COPY,%dx
	mov    4(%bx),%bx
	push   %si
	push   %di
	push   %bp
	push   %ds
	push   %es
	mov    $VIDEO_SEG,%ax
	mov    %ax,%ds
	mov    %ax,%es
	push   %bx		// blink_on
	cld
	mov    $COPY,%di
	mov    $PICTURE+COLS-1,%bp // last column of the row in the picture
1:	mov    $COLS,%cx
	mov    %di,%si
	add    %dx,%si
3:	repe
	cmpsw
	je     5f		// rest of the row is the same
	mov    -2(%si),%ax
	mov    %ax,-2(%di)
	push   %di
	test   %ah,%ah
	js     9f
2:	mov    %bp,%di
	sub    %cx,%di
	mov    %al,%bl
	xor    %bh,%bh
	test   $0x70,%ah	// inverse is black on another color
	jz     6f
	test   $0x07,%ah
	jnz    6f
	glyph  1
	jmp    7f
6:	cmp    $0x20,%bl
	je     10f
	glyph  0
7:	pop    %di
	jcxz   5f
	jmp    3b
5:	add    $COLS*8,%bp
	cmp    $COPY+ROWS*COLS*2,%di
	jae    8f
	jmp    1b
8:	pop    %bx
	pop    %es
	pop    %ds
	pop    %bp
	pop    %di
	pop    %si
	ret

10:	xor    %al,%al		// space
	line = 0
	.rept	8
	mov    %al,line*COLS(%di)
	line = line + 1
	.endr
	jmp    7b

9:	notw   -2(%di)		// blinking, draw it the next time, too
	mov    %sp,%bx
	cmpw   $0,%ss:2(%bx)	// blink_on
	jne    2b
	mov    $0x20,%al
	jmp    2b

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
