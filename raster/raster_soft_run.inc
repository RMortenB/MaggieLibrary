; One software run: what SoftPixels in maggie_softspan.c does, in AMMX. The includer sets .bpp (2 or 4) and .doZ.
; void SoftRunXX(SoftRun *r __asm("a0"), int len __asm("d0"), const SoftState *s __asm("a1"))
; Point sample, alpha-zero skip, depth test, ((t * l) >> 8) * (lightC + 1) >> 8 as two pmul88, store. Advances r as the chipset advances its registers.
; Uses only E0-E3 of the E bank; saves every D/A register it touches.

	tst.l	d0
	ble.w	.none

	movem.l	d2-d7/a2-a6,-(a7)
	move.l	a0,-(a7)				; r, written back at the end

	lea		.zero(pc),a6
	load	(a6),e0					; through An: the pc-relative load read code, not .zero
	load	SSt_lightVec(a1),e1		; lightC + 1 per word: R, G, B, 1
	moveq	#0,d5
	move.w	SSt_texSize(a1),d5
	move.l	SSt_texture(a1),a6

	move.l	SRun_dst(a0),a1
	move.l	SRun_zDst(a0),a2
	move.l	SRun_u(a0),d1
	move.l	SRun_v(a0),d2
	move.l	SRun_du(a0),a4
	move.l	SRun_dv(a0),a5
	move.l	SRun_z(a0),d3
	move.l	SRun_dz(a0),a3
	moveq	#0,d4
	move.w	SRun_light(a0),d4
	move.w	SRun_dLight(a0),a0		; sign-extended; added back as a word

.pixel:
	bfextu	d2{8:d5},d6				; ty
	lsl.l	d5,d6
	bfextu	d1{8:d5},d7				; tx
	or.l	d7,d6
	move.l	(a6,d6.l*4),d6			; texel, $RRGGBBAA
	tst.b	d6
	beq.s	.skip					; alpha 0: no colour, no depth

	ifne	.doZ
	move.l	d3,d7
	swap	d7
	cmp.w	(a2),d7
	bcc.s	.skip					; z16 >= buffer fails
	move.w	d7,(a2)
	endc

	move.w	d4,d7
	lsr.w	#8,d7
	addq.w	#1,d7					; l = (light >> 8) + 1
	vperm	#$67676767,d7,d7,e2		; l in all four words
	vperm	#$0C0D0E0F,e0,d6,e3		; texel bytes to words
	pmul88	e2,e3,e3				; (t * l) >> 8
	pmul88	e1,e3,e3				; * (lightC + 1) >> 8
	vperm	#$000009BD,e0,e3,d7		; $00RRGGBB in the low long

	ifeq	.bpp-4
	move.l	d7,(a1)
	else
	pack3216	d7,d7,d7			; RGB565 in the low word
	move.w	d7,(a1)
	endc

.skip:
	addq.l	#.bpp,a1
	ifne	.doZ
	addq.l	#2,a2
	add.l	a3,d3
	endc
	add.l	a4,d1
	add.l	a5,d2
	add.w	a0,d4
	subq.l	#1,d0
	bne.s	.pixel

	move.l	(a7)+,a0
	move.l	a1,SRun_dst(a0)
	move.l	a2,SRun_zDst(a0)
	move.l	d1,SRun_u(a0)
	move.l	d2,SRun_v(a0)
	move.l	d3,SRun_z(a0)
	move.w	d4,SRun_light(a0)

	movem.l	(a7)+,d2-d7/a2-a6
.none:
	rts

	cnop	0,8
.zero:
	dc.l	0,0
