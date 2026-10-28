; A software span renderer: SoftScanlines in maggie_softspan.c in asm, in the same arithmetic order. The includer sets .bpp (2 or 4), .doZ (0 none, 1 test and write, 2 test only), .persp,
; .poly and .constLight (a flat-lit primitive: the edge table holds no intensity, the colour is SoftState.flatVec).
; void SoftScanXX(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"), const SoftState *s __asm("a1"))
; Two-operand FPU forms only, so it runs on V2 cores; float state in e4-e22, e0-e3 belong to the run loop, e23 is left alone.
; Integers reach the FPU through SFr_tmp: an integer data register as FPU source does nothing on the V2.

	sub.l	d0,d1
	ble.w	.allDone

	movem.l	d2-d7/a2-a6,-(a7)
	lea		-SFr_Size(a7),a7
	move.l	d1,SFr_rows(a7)
	move.l	a1,SFr_soft(a7)

	moveq	#0,d2
	move.w	100(a6),d2				; xres
	move.l	d0,d3
	mulu.l	d2,d3					; ymin * xres
	GetScreenPtr a2
	lea		(a2,d3.l*.bpp),a2
	move.l	a2,SFr_pix(a7)
	GetDepthPtr a2
	lea		(a2,d3.l*2),a2
	move.l	a2,SFr_zRow(a7)
	move.l	d2,d3
	mulu.l	#.bpp,d3
	move.l	d3,SFr_pixStep(a7)
	add.l	d2,d2
	move.l	d2,SFr_zStep(a7)
	GetScissorPtr a2
	move.l	Scsr_x0(a2),SFr_sx0(a7)
	move.l	Scsr_x1(a2),SFr_sx1(a7)
	GetEdgesPtr a0
	move.l	a0,SFr_edge(a7)

	GetGradientsPtr a2
	fmove.s	Grad_oowDDA(a2),e5		; wDDA
	fmove.s	Grad_uowDDA(a2),e6		; uDDA
	fmove.s	Grad_vowDDA(a2),e7		; vDDA
	fmove.s	Grad_zDDA(a2),e8		; zDDA
	fmove.s	Grad_iDDA(a2),e9		; iDDA
	fmove	e5,e10
	fmul.s	#$41800000,e10			; wDDA * 16
	fmove	e6,e11
	fmul.s	#$41800000,e11
	fmove	e7,e12
	fmul.s	#$41800000,e12

	fmove	e8,e19
	fintrz	e19,e19
	fmove.l	e19,d6
	move.l	d6,a3					; dz, the same for every row

	ifeq	.persp
	ifne	.poly
	; Affine polygons take intensity's DDA from the middle scanline, once.
	move.l	SFr_rows(a7),d2
	lsr.l	#1,d2
	lsl.l	#5,d2					; * EPos_Size
	lea		(a0,d2.l),a2
	fmove.s	EPos_xPosRight(a2),e19
	fsub.s	EPos_xPosLeft(a2),e19
	fmove.s	#$3f800000,e20
	fdiv	e19,e20					; 1 / xDiff
	fmove.s	EPos_iRight(a2),e9
	fsub.s	EPos_iLeft(a2),e9
	fmul	e20,e9					; iDDA
	endc
	fmove	e6,e19
	fintrz	e19,e19
	fmove.l	e19,d6
	move.l	d6,a4					; du
	fmove	e7,e19
	fintrz	e19,e19
	fmove.l	e19,d6
	move.l	d6,a5					; dv
	ifeq	.constLight
	fmove	e9,e19
	fintrz	e19,e19
	fmove.l	e19,d6
	move.w	d6,SFr_dLight(a7)
	endc
	endc

	lea		.zero(pc),a2
	load	(a2),e0					; through An: pc-relative AMMX operands read 2 bytes early
	ifne	.constLight
	load	SSt_flatVec(a1),e1		; intensity and colour combined, per word
	else
	load	SSt_lightVec(a1),e1		; lightC + 1 per word: R, G, B, 1
	endc

.row:
	moveq	#-1,d6
	move.l	d6,SFr_level(a7)		; the row's first run picks the mip level
	move.l	SFr_edge(a7),a0
	fmove.s	EPos_xPosLeft(a0),e19
	fmove	e19,e20
	fintrz	e20,e20
	fmove.l	e20,d6					; xStart = (int)xLeft
	fmove.s	EPos_xPosRight(a0),e20
	fintrz	e20,e20
	fmove.l	e20,d7					; xEnd = (int)xRight

	cmp.l	SFr_sx0(a7),d6
	bge.s	.noClipX0
	move.l	SFr_sx0(a7),d6
.noClipX0:
	cmp.l	SFr_sx1(a7),d7
	ble.s	.noClipX1
	move.l	SFr_sx1(a7),d7
.noClipX1:
	sub.l	d6,d7					; len
	ble.w	.next
	move.l	d7,d0

	move.l	d6,SFr_tmp(a7)
	fmove.l	SFr_tmp(a7),e13
	fadd.s	#$3f800000,e13
	fsub	e19,e13					; preStep = 1 + xStart - xLeft

	move.l	SFr_pix(a7),a1
	lea		(a1,d6.l*.bpp),a1
	ifne	.doZ
	move.l	SFr_zRow(a7),a2
	lea		(a2,d6.l*2),a2
	endc

	ifne	.doZ
	fmove	e13,e19
	fmul	e8,e19
	fadd.s	EPos_zLeft(a0),e19
	fsub.s	#$4f000000,e19
	fintrz	e19,e19
	fmove.l	e19,d3
	add.l	#$80000000,d3			; z, the asm's unsigned conversion
	endc

	ifeq	.persp
	;---- affine: one run per row ----
	ifeq	.constLight
	fmove	e13,e19
	fmul	e9,e19
	fadd.s	EPos_iLeft(a0),e19
	fintrz	e19,e19
	fmove.l	e19,d4					; light
	and.l	#$0000ffff,d4			; the 16-bit register: the pixel loop's move.l/lsr.l relies on a clear upper word
	endc
	fmove	e13,e19
	fmul	e6,e19
	fadd.s	EPos_uLeft(a0),e19
	fintrz	e19,e19
	fmove.l	e19,d1					; u
	fmove	e13,e19
	fmul	e7,e19
	fadd.s	EPos_vLeft(a0),e19
	fintrz	e19,e19
	fmove.l	e19,d2					; v
	ifeq	.constLight
	move.w	SFr_dLight(a7),a0
	endc
	bsr.w	.run
	bra.w	.next

	else
	;---- perspective: divide every 16 pixels ----
	ifeq	.constLight
	ifne	.poly
	fmove.s	EPos_xPosRight(a0),e20
	fsub.s	EPos_xPosLeft(a0),e20
	fmove.s	#$3f800000,e22
	fdiv	e20,e22					; 1 / xDiff
	fmove.s	EPos_iRight(a0),e20
	fsub.s	EPos_iLeft(a0),e20
	fmul	e20,e22					; iDDA for this row
	else
	fmove	e9,e22
	endc
	endc

	fmove	e13,e14
	fmul	e5,e14
	fadd.s	EPos_oowLeft(a0),e14	; wPos
	fmove	e13,e15
	fmul	e6,e15
	fadd.s	EPos_uLeft(a0),e15		; uPos
	fmove	e13,e16
	fmul	e7,e16
	fadd.s	EPos_vLeft(a0),e16		; vPos
	fmove	e15,e17
	fdiv	e14,e17					; u0
	fmove	e16,e18
	fdiv	e14,e18					; v0

	ifeq	.constLight
	fmove	e13,e19
	fmul	e22,e19
	fadd.s	EPos_iLeft(a0),e19
	fintrz	e19,e19
	fmove.l	e19,d4					; light
	and.l	#$0000ffff,d4			; the 16-bit register: the pixel loop's move.l/lsr.l relies on a clear upper word
	fmove	e22,e19
	fintrz	e19,e19
	fmove.l	e19,d6
	move.w	d6,a0					; dLight
	endc
	fmove	e17,e19
	fintrz	e19,e19
	fmove.l	e19,d1					; u
	fmove	e18,e19
	fintrz	e19,e19
	fmove.l	e19,d2					; v

.runs:
	cmp.l	#16,d0
	blt.w	.tail
	move.l	d0,SFr_len(a7)
	fadd	e10,e14
	fadd	e11,e15
	fadd	e12,e16
	fmove	e15,e19
	fdiv	e14,e19					; u1
	fmove	e16,e20
	fdiv	e14,e20					; v1
	fmove	e19,e21
	fsub	e17,e21
	fmul.s	#$3d800000,e21			; / 16
	fintrz	e21,e21
	fmove.l	e21,d6
	move.l	d6,a4					; du
	fmove	e20,e21
	fsub	e18,e21
	fmul.s	#$3d800000,e21
	fintrz	e21,e21
	fmove.l	e21,d6
	move.l	d6,a5					; dv
	fmove	e19,e17
	fmove	e20,e18
	moveq	#16,d0
	bsr.w	.run
	move.l	SFr_len(a7),d0
	sub.l	#16,d0
	bne.w	.runs
	bra.w	.next

.tail:
	move.l	d0,SFr_tmp(a7)
	fmove.l	SFr_tmp(a7),e19			; len
	lea		_SoftRecip,a4			; free until du lands in it
	fmove.s	(a4,d0.l*4),e20			; ooLen, from the table rather than a divide
	fmove	e5,e21
	fmul	e19,e21
	fadd	e21,e14
	fmove	e6,e21
	fmul	e19,e21
	fadd	e21,e15
	fmove	e7,e21
	fmul	e19,e21
	fadd	e21,e16
	fmove	e15,e21
	fdiv	e14,e21
	fsub	e17,e21
	fmul	e20,e21
	fintrz	e21,e21
	fmove.l	e21,d6
	move.l	d6,a4					; du
	fmove	e16,e21
	fdiv	e14,e21
	fsub	e18,e21
	fmul	e20,e21
	fintrz	e21,e21
	fmove.l	e21,d6
	move.l	d6,a5					; dv
	bsr.w	.run
	endc

.next:
	add.l	#EPos_Size,SFr_edge(a7)
	move.l	SFr_pixStep(a7),d6
	add.l	d6,SFr_pix(a7)
	move.l	SFr_zStep(a7),d6
	add.l	d6,SFr_zRow(a7)
	subq.l	#1,SFr_rows(a7)
	bne.w	.row

	lea		SFr_Size(a7),a7
	movem.l	(a7)+,d2-d7/a2-a6
.allDone:
	rts

	; The row's mip level, from its first run's larger texel step: size + 7 - leading zeros, clamped to the uploaded chain
	; (SoftMipLevel in C). Reached by bsr, so the frame sits 4 bytes further up.
.run:
	move.l	SFr_soft+4(a7),a6
	move.l	SFr_level+4(a7),d6
	bpl.s	.mipDone				; already picked for this row
	moveq	#0,d6					; level
	tst.w	SSt_mipMax(a6)
	beq.s	.mipStore
	move.l	a4,d6
	bpl.s	.duPos
	neg.l	d6
.duPos:
	move.l	a5,d7
	bpl.s	.dvPos
	neg.l	d7
.dvPos:
	cmp.l	d7,d6
	bcc.s	.stepMax
	move.l	d7,d6
.stepMax:
	bfffo	d6{0:32},d7				; leading zeros, 32 for a zero step
	moveq	#7,d6
	add.w	SSt_texSize(a6),d6
	sub.l	d7,d6					; size + 7 - leading zeros
	bpl.s	.notNeg
	moveq	#0,d6
.notNeg:
	moveq	#0,d7
	move.w	SSt_mipMax(a6),d7
	cmp.l	d7,d6
	ble.s	.mipStore
	move.l	d7,d6
.mipStore:
	move.l	d6,SFr_level+4(a7)
.mipDone:
	moveq	#0,d5
	move.w	SSt_texSize(a6),d5
	sub.l	d6,d5					; the level's log2 size
	move.l	SSt_mip(a6,d6.l*4),a6
	include	"raster/raster_soft_run.inc"
	rts

	cnop	0,8
.zero:
	dc.l	0,0
