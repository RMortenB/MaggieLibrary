; The per-pixel loop of one software run, included once by each variant of raster/raster_soft_scan.inc. The includer sets .bpp (2 or 4) and .doZ (0 none, 1 test and write, 2 test only).
; In: d0 count (> 0), d1 u, d2 v, d3 z, d4 light (not with .constLight), d5 log2 texture size, a0 dLight, a1 dst, a2 zDst, a3 dz, a4 du, a5 dv, a6 texture, e0 zero, e1 lightC + 1 per word.
; Out: d1-d4, a1, a2 advanced as the chipset advances its registers. Clobbers d0, d6, d7, e2, e3.
; Point sample, alpha-zero skip, depth test, ((t * l) >> 8) * (lightC + 1) >> 8 as two pmul88, store: what SoftPixels in maggie_softspan.c does.

.pixel:
	bfextu	d2{8:d5},d6				; ty
	add.l	a5,d2					; v for the next pixel, paired
	lsl.l	d5,d6
	bfextu	d1{8:d5},d7				; tx
	add.l	a4,d1					; u for the next pixel
	or.l	d7,d6
	move.l	(a6,d6.l*4),d6			; texel, $RRGGBBAA

	; The texel load's shadow: the depth compare, or without depth the light. move.l + lsr.l fuse on the V2;
	; d4's upper word is kept clear by the row walk, so this is (light >> 8) + 1 on the 16-bit light.
	; .constLight (flat-lit) has no light at all: e1 already holds intensity times colour.
	ifne	.doZ
	move.l	d3,d7
	swap	d7
	cmp.w	(a2),d7
	bcc.s	.skip					; z16 >= buffer fails
	tst.b	d6
	beq.s	.skip					; alpha 0: no colour, no depth
	ifeq	.doZ-1
	move.w	d7,(a2)+
	else
	addq.l	#2,a2					; .doZ 2 is MAG_DRAWMODE_DEPTH_MASK: test only
	endc
	ifeq	.constLight
	move.l	d4,d7
	lsr.l	#8,d7
	addq.w	#1,d7					; l = (light >> 8) + 1
	endc
	else
	ifeq	.constLight
	move.l	d4,d7
	lsr.l	#8,d7
	addq.w	#1,d7					; l = (light >> 8) + 1
	endc
	tst.b	d6
	beq.s	.skip					; alpha 0: no colour
	endc

	; An independent integer op beside each AMMX op runs in pipe 2 for free (measured on both cores).
	vperm	#$0C0D0E0F,e0,d6,e3		; texel bytes to words
	ifeq	.constLight
	add.w	a0,d4					; light for the next pixel
	vperm	#$67676767,d7,d7,e2		; l in all four words
	endc
	ifne	.doZ
	add.l	a3,d3
	endc
	ifeq	.constLight
	pmul88	e2,e3,e3				; (t * l) >> 8
	endc
	pmul88	e1,e3,e3				; * (lightC + 1) >> 8, or * flatVec
	vperm	#$000009BD,e0,e3,d7		; $00RRGGBB in the low long
	ifeq	.bpp-4
	move.l	d7,(a1)+
	else
	pack3216	d7,d7,d7			; RGB565 in the low word
	move.w	d7,(a1)+
	endc
	subq.l	#1,d0
	bne.s	.pixel
	bra.s	.runDone

.skip:
	ifeq	.constLight
	add.w	a0,d4
	endc
	addq.l	#.bpp,a1
	ifne	.doZ
	addq.l	#2,a2
	add.l	a3,d3
	endc
	subq.l	#1,d0
	bne.s	.pixel
.runDone:
