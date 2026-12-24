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
