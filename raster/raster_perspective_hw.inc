; Perspective span renderer for MAG_DRAWMODE_PERPIXEL_MAPPING: the chipset divides per pixel,
; so there is nothing to subdivide. One run per scanline, no fdiv.
;
; What the core takes is numerators, not coordinates:
;
;	oow = oowScale * (1/w)
;	uow = uowScale * (u/w) + uowBias * (1/w)		same scale for v, own bias
;
; with the scales fixed per primitive by MaggieSetupDivide (maggie_divsetup.c). All three
; deltas are therefore constant down the whole primitive and are handed over once, ahead of
; the row loop, exactly as the affine renderers hoist theirs.
;
; The includer sets .bpp, .polyIntensity and:
;
;	.doZ	emit the depth registers (MAG_DRAWMODE_DEPTHBUFFER)
;
; One file for both depth variants rather than the two the affine and 16-pixel renderers use:
; the bodies differed only in the z registers, and edge_walk.inc already carries that idiom.
;
; REGISTERS, held across the row loop
;	e4	1.0		e5	oowScale	e6	uowScale
;	e9	uowBias		e23	vowBias
;	e11	zDDA (.doZ)	e13	iDDA (flat only)
;	e15	oowDDA		e18	uowDDA		e21	vowDDA
;
; With MAG_DRAWMODE_MIPMAP the row also writes $dff248, the chipset's mip size code at oow full
; scale. That borrows e2/e3/e16/e22 and d0/d1, between the coordinate arithmetic and its stores.

	sub.l	d0,d1; yLen
	ble.w	.allDone

	movem.l	d2-d6/a2-a6,-(a7)

	move.l	d1,d5

	GetEdgesPtr a2
	GetXRes d2
	mulu.w	d2,d0

	GetScreenPtr a3
	ifne	.doZ
	GetDepthPtr a4
	endc
	GetScissorPtr a5

	lea		(a3,d0.l*.bpp),a3		;pixels
	ifne	.doZ
	lea		(a4,d0.l*2),a4			;zbuffer
	endc

	fmove.w	#1,e4
	lea		$dff250,a0

	; Per-primitive fan-sum gradients, plus the divide core's register scales.
	GetGradientsPtr a1
	fmove.s	Grad_oowDDA(a1),e15		; oowDDA
	fmove.s	Grad_uowDDA(a1),e18		; uowDDA
	fmove.s	Grad_vowDDA(a1),e21		; vowDDA
	fmove.s	Grad_oowScale(a1),e5
	fmove.s	Grad_uowScale(a1),e6
	fmove.s	Grad_uowBias(a1),e9
	fmove.s	Grad_vowBias(a1),e23
	ifne	.doZ
	fmove.s	Grad_zDDA(a1),e11		; zDDA
	endc
	ifeq	.polyIntensity
	; triangle path: intensity is planar, so its gradient is hoisted with the rest and a1 is
	; not needed again. The polygon path rebuilds iDDA per scanline from the edge table.
	fmove.s	Grad_iDDA(a1),e13		; iDDA
	fmoverz.l	e13,d3
	move.w	d3,Maggie_lightDelta(a0)
	endc

	; The numerator deltas are constant over the primitive: one write each, before the rows.
	; Plain fmove.l, which is the two's complement the delta registers want.
	fmul	e5,e15,e7				; oowDelta = oowScale * oowDDA
	fmul	e6,e18,e8				; uowScale * uowDDA
	fmul	e9,e15,e16				; uowBias  * oowDDA
	fmul	e6,e21,e19				; uowScale * vowDDA
	fmul	e23,e15,e22				; vowBias  * oowDDA
	fadd	e16,e8					; uowDelta
	fadd	e22,e19					; vowDelta

	fmove.l	e7,Maggie_oowDelta(a0)
	fmove.l	e8,Maggie_uDelta(a0)
	fmove.l	e19,Maggie_vDelta(a0)
	ifne	.doZ
	fmove.l	e11,Maggie_depthDelta(a0)
	endc
.vLoop:
	fmove.s	(a2)+,e0				;xLeft  (0)
	fmove.s	(a2)+,e1				;xRight (4)

	fmove.l	e0,d3					;xStart = (int)xLeft;
	fmove.l	e1,d4					;xEnd = (int)xRight;

	cmp.l	(a5),d3					;if(scissorLeft > x0)
	bge		.noClipX0

	move.l	(a5),d3					;xStart = scissorLeft
.noClipX0:
	cmp.l	Scsr_x1(a5),d4 			;if(scissorRight < x1)
	ble		.noClipX1

	move.l	Scsr_x1(a5),d4			;xEnd = scissorRight
.noClipX1:
	sub.l	d3,d4					;len = x1 - x0
	ble		.noPixels

	fadd.l	d3,e4,e2				; xStart + 1

	lea		(a3,d3.l*.bpp),a1		;dstColPtr = pixels + xStart
	move.l	a1,Maggie_pixDest(a0)
	ifne	.doZ
	lea		(a4,d3.l*2),a1			;dstDepthPtr = zbuffer + xStart
	move.l	a1,Maggie_depthDest(a0)
	endc

	fsub	e0,e2,e2				; preStep = 1 + xStart - xPosLeft

	; The row, walked forward with post-increment: with depth that is a contiguous 0..24, and
	; without it zLeft (20) is skipped, so oowLeft is reached by displacement instead.
	fmove.s	(a2)+,e12				; iLeft   (8)
	fmove.s	(a2)+,e17				; uowLeft (12)
	fmove.s	(a2)+,e20				; vowLeft (16)
	ifne	.doZ
	fmove.s	(a2)+,e10				; zLeft   (20)
	fmove.s	(a2)+,e14				; oowLeft (24)
	else
	fmove.s	4(a2),e14				; oowLeft (24), a2 is at zLeft (20)
	endc

	ifne	.polyIntensity
	; polygon path: intensity is non-planar across >3 verts - interpolate edge to edge per
	; scanline. The iRight read also settles what the row walk owes a2.
	fsub	e0,e1,e3				; xDiff = xRight - xLeft
	fdiv	e3,e4,e3				; ooXLength = 1.0f / xDiff
	ifne	.doZ
	fmove.s	(a2)+,e13				; iRight (28)
	else
	fmove.s	8(a2),e13				; iRight (28), a2 is at zLeft (20)
	endc
	fsub	e12,e13					; iDiff = iRight - iowLeft
	fmul	e3,e13					; iDDA = iDiff * ooXLength
	else
	ifne	.doZ
	addq.l	#4,a2					; skip iRight (28)
	endc
	endc

	fmul	e2,e13,e8				; preStepI = preStep * iDDA
	fmul	e2,e15,e16				; preStepW = preStep * oowDDA
	fmul	e2,e18,e19				; preStepU = preStep * uowDDA
	fmul	e2,e21,e22				; preStepV = preStep * vowDDA
	ifne	.doZ
	fmul	e2,e11,e7				; preStepZ = preStep * zDDA
	endc
	fadd	e8,e12					; light = iLeft + preStepI
	fadd	e16,e14					; wPos = oowLeft + preStepW
	fadd	e19,e17					; uPos = uowLeft + preStepU
	fadd	e22,e20					; vPos = vowLeft + preStepV
	ifne	.doZ
	fadd	e7,e10					; depthStart = zLeft + preStepZ
	endc

	; The bias term rides on 1/w, not on u/w: an integer number of texture repeats added to
	; u scales with oow. It lands in the coordinate's repeat field, which wraps away.
	fmul	e5,e14,e7				; oow
	fmul	e6,e17,e8				; uowScale * uPos
	fmul	e9,e14,e16				; uowBias  * wPos
	fmul	e6,e20,e19				; uowScale * vPos
	fmul	e23,e14,e22				; vowBias  * wPos
	fadd	e16,e8					; uow
	fadd	e22,e19					; vow

	; MAG_DRAWMODE_MIPMAP: the chipset walks the level down the span itself, off the top bits of
	; oow, but it needs where to start - the level this span takes where oow is at full scale. Cu
	; and Cv are the quotient-rule numerators, which the algebra leaves constant across the span,
	; so the texel rate is sqrt(Cu*Cu + Cv*Cv) times a per-primitive constant, and a float's bit
	; pattern is its own log: one add and one shift. mipLevelT comes from maggie_divsetup.c, the
	; register contract is in MipSelect_FPGA.txt. Borrows e2/e3/e16/e22, all dead by here.
	tst.w	MB_mipPerPixel(a6)
	beq.b	.noMip

	fmul	e18,e14,e2				; uowDDA * wPos
	fmul	e15,e17,e3				; oowDDA * uPos
	fmul	e21,e14,e16				; vowDDA * wPos
	fmul	e15,e20,e22				; oowDDA * vPos
	fsub	e3,e2					; Cu
	fsub	e22,e16					; Cv
	fmul	e2,e2
	fmul	e16,e16
	fadd	e16,e2					; the rate squared, bar the per-primitive scale

	fmove.s	e2,d0					; the bit pattern reads as 2^23 * (log2 + 127)
	add.l	MB_mipLevelT(a6),d0
	bfexts	d0{0:8},d1				; >> 24: the mip LEVEL at oow full scale, signed

	; The chipset's mip field is a size code counting up - 0 is 32x32, 5 is 1024x1024 - so what
	; goes in the register is the texture's own code less the level, and it runs the other way.
	; It needs headroom above that code, not below: a surface magnified where it is nearest asks
	; for a level finer than 0, and the chipset clamps that back down per pixel. Clamping it here
	; instead would leave the chipset's own half-octave term piling onto a value already coarse.
	moveq	#0,d0
	move.w	MB_mipSizeCode(a6),d0
	sub.l	d1,d0
	bpl.b	.mipNotLow

	moveq	#0,d0					; minified past the coarsest level the texture has
	bra.b	.mipWrite
.mipNotLow:
	moveq	#15,d1
	cmp.l	d1,d0
	ble.b	.mipWrite

	move.l	d1,d0					; 4 bits; the chipset clamps to the texture anyway
.mipWrite:
	move.w	d0,Maggie_mipTop(a0)
.noMip:

	; All three accumulators are unsigned and reach past 2^31 - oow by construction, u and v
	; from 8 repeats up - and fmove.l is signed, so each converts biased and is corrected on
	; the integer side. Same trick the depth register has always used.
	; The bias makes the truncation asymmetric: exact at or above 2^31, one count high below
	; it, because fmove.l rounds toward zero on what is then a negative value. Far below the
	; bits the chipset acts on, so it costs nothing.
	fsub.s	#$4f000000,e7
	fsub.s	#$4f000000,e8
	fsub.s	#$4f000000,e19

	fmove.l	e7,d0
	fmove.l	e8,d1
	fmove.l	e19,d6

	add.l	#-2147483648,d0
	add.l	#-2147483648,d1
	add.l	#-2147483648,d6

	move.l	d0,Maggie_oow(a0)
	move.l	d1,Maggie_uCoord(a0)
	move.l	d6,Maggie_vCoord(a0)

	ifne	.doZ
	fsub.s	#$4f000000,e10
	fmove.l	e10,d0
	add.l	#-2147483648,d0
	move.l	d0,Maggie_depthStart(a0)
	endc

	fmoverz.l	e12,d1
	move.w	d1,Maggie_light(a0)

	ifne	.polyIntensity
	; iDDA is rebuilt per scanline here, so its register goes with it. The triangle path wrote
	; the delta once ahead of the rows.
	fmoverz.l	e13,d3
	move.w	d3,Maggie_lightDelta(a0)
	endc

	move.w	d4,Maggie_startLength(a0)

	; Drawn-row tail: with depth the walk consumed all 32 bytes, so a2 already sits on the
	; next row. Duplicated rather than shared with .noPixels, which owes a2 24 bytes.
.rowDone:
	ifeq	.doZ
	lea		12(a2),a2				; zLeft (20) -> next row
	endc
	lea		(a3,d2.l*.bpp),a3		;pixels += modulo
	ifne	.doZ
	lea		(a4,d2.l*2),a4			;zbuffer += modulo
	endc

	subq.l	#1,d5 ; ylen
	bne.w	.vLoop

	movem.l	(a7)+,d2-d6/a2-a6
	rts

	; Empty-span tail: only xPosLeft/xPosRight were consumed, so 24 bytes remain.
.noPixels:
	lea		24(a2),a2
	lea		(a3,d2.l*.bpp),a3		;pixels += modulo
	ifne	.doZ
	lea		(a4,d2.l*2),a4			;zbuffer += modulo
	endc

	subq.l	#1,d5 ; ylen
	bne.w	.vLoop

	movem.l	(a7)+,d2-d6/a2-a6
.allDone:
	rts
