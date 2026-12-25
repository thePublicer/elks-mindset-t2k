// void mg_int (struct mg_regs *r)
// call the Mindset graphics BIOS

	.arch	i8086, nojumps
	.code16
	.text

	.global mg_int
mg_int:
	push	%bp
	mov	%sp,%bp
	push	%si
	push	%di
	push	%ds
	push	%es
	push	4(%bp)			// r, needed again after the call
	mov	4(%bp),%bx
	mov	(%bx),%ax
	mov	4(%bx),%cx
	mov	6(%bx),%dx
	mov	8(%bx),%si
	mov	10(%bx),%di
	mov	12(%bx),%es
	mov	2(%bx),%bx
	int	$0xEF
	push	%bp
	mov	%sp,%bp
	push	%ds
	push	%ss			// small model, DS = SS
	pop	%ds
	push	%bx
	mov	2(%bp),%bx
	mov	%ax,(%bx)
	mov	%cx,4(%bx)
	mov	%dx,6(%bx)
	mov	%si,8(%bx)
	mov	%di,10(%bx)
	mov	%es,12(%bx)
	pop	%ax
	mov	%ax,2(%bx)
	pop	%ds
	pop	%bp
	pop	%bx
	pop	%es
	pop	%ds
	pop	%di
	pop	%si
	pop	%bp
	ret

// void mg_blit (int x, int y, int width, int height)
// Wait for the graphics coprocessor, then start it on this rectangle, not empty and
// inside of the buffer. The other words of its command are already set.

	.global mg_blit
mg_blit:
	push	%bp
	mov	%sp,%bp
	push	%si
	push	%di
	push	%es
	push	%ds
	mov	8(%bp),%ax		// width in bits
	mov	mg_shift,%cl
	shl	%cl,%ax
	xchg	%al,%ah
	mov	%ax,%si
	mov	6(%bp),%ax
	mulw	mg_pitch
	add	mg_base,%ax
	mov	%ax,%bx
	mov	4(%bp),%ax
	shl	%cl,%ax
	mov	%ax,%dx
	mov	$3,%cl
	shr	%cl,%ax
	and	$0xFFFE,%ax
	add	%ax,%bx			// address of the word with the first pixel
	xchg	%bl,%bh
	not	%dx			// its first bit, from the right
	and	$15,%dx
	xchg	%dl,%dh
	mov	10(%bp),%ax
	xchg	%al,%ah
	les	mg_cmd,%di
	mov	$0xB800,%cx
	mov	%cx,%ds
1:	testw	$0x0200,0x7D74		// poll first, WAIT can delay interrupts
	jz	1b
	.byte	0x9B			// WAIT
	mov	%bx,%es:6(%di)
	mov	%dx,%es:8(%di)
	mov	%si,%es:10(%di)
	mov	%ax,%es:12(%di)
	mov	$0x8300,%dx
	cli
	movw	$0,0x7D74
	sti
	out	%ax,%dx
	pop	%ds
	pop	%es
	pop	%di
	pop	%si
	pop	%bp
	ret
