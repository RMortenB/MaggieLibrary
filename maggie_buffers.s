	section .text

	include <exec/types.i>
	include "raster/raster_structs.i"
;	void magFastClear(void *buffer __asm("a0"), ULONG nBytes__asm("d0"), ULONG data __asm("d1"));

_magFastClear:
	lsr.l	#4,d0
	beq.s	.clearDone		; under 16 bytes: nothing to clear, not 2^32 passes
	ifd	V128_CLEAR
	; Cores from 12969 on no longer fuse move.l pairs, so the long goes into V0 and out 16 bytes per store. Uses V0.
	dc.w	$fe01,$8001		; splatl d1,V0
	move.l	d0,d1
	lsr.l	#2,d0
	beq.s	.tail
.loop:
	dc.w	$0ec0,$5418		; move16 V0,(a0)+
	dc.w	$0ec0,$5418
	dc.w	$0ec0,$5418
	dc.w	$0ec0,$5418
	subq.l	#1,d0
	bne.s	.loop
.tail:
	and.l	#3,d1
	beq.s	.clearDone
.tailLoop:
	dc.w	$0ec0,$5418
	subq.l	#1,d1
	bne.s	.tailLoop
	else
.loop:
	move.l	d1,(a0)+
	move.l	d1,(a0)+
	move.l	d1,(a0)+
	move.l	d1,(a0)+
	subq.l	#1,d0
	bne.s	.loop
	endif
.clearDone:
	rts

	public _magFastClear

; void LoadMatrix(mat4 *mat __asm("a0"));
_LoadMatrix:
	fmove.s	(a0)+,e0
	fmove.s	(a0)+,e1
	fmove.s	(a0)+,e2
	fmove.s	(a0)+,e3
	fmove.s	(a0)+,e4
	fmove.s	(a0)+,e5
	fmove.s	(a0)+,e6
	fmove.s	(a0)+,e7
	fmove.s	(a0)+,e8
	fmove.s	(a0)+,e9
	fmove.s	(a0)+,e10
	fmove.s	(a0)+,e11
	fmove.s	(a0)+,e12
	fmove.s	(a0)+,e13
	fmove.s	(a0)+,e14
	fmove.s	(a0)+,e15
	rts
	public _LoadMatrix

; void TransformH(vec4 *dst __asm("a0"), vec3 *src __asm("a1"), mat4 *mat __asm("a0"));
_TransformH:
	fmovem	fp2/fp3,-(a7)
	fmove.s	(a1)+,e16
	fmove.s	(a1)+,e17
	fmove.s	(a1)+,e18

	fmul	e0,e16,fp0
	fmul	e1,e16,fp1
	fmul	e2,e16,fp2
	fmul	e3,e16,fp3
	fmul	e4,e17,e20
	fmul	e5,e17,e21
	fmul	e6,e17,e22
	fmul	e7,e17,e23
	fadd	e20,fp0
	fadd	e21,fp1
	fadd	e22,fp2
	fadd	e23,fp3
	fmul	e8,e18,e20
	fmul	e9,e18,e21
	fmul	e10,e18,e22
	fmul	e11,e18,e23
	fadd	e20,fp0
	fadd	e21,fp1
	fadd	e22,fp2
	fadd	e23,fp3
	fadd	e12,fp0
	fadd	e13,fp1
	fadd	e14,fp2
	fadd	e15,fp3
	fmove.s	fp0,(a0)+
	fmove.s	fp1,(a0)+
	fmove.s	fp2,(a0)+
	fmove.s	fp3,(a0)+
	fmovem	(a7)+,fp2/fp3
	rts
	public _TransformH

;------------------------------------------------------------------------------
; ULONG TransformClipProject(struct MaggieTransVertex *clipDst __asm("a0"),
;                            struct MaggieTransVertex *screenDst __asm("a1"),
;                            const vec3 *src __asm("a2"),
;                            UBYTE *clipCodes __asm("a3"),
;                            const mat4 *mvp __asm("a4"),
;                            int nVerts __asm("d0"),
;                            float scaleX __asm("fp0"),
;                            float scaleY __asm("fp1"));
;
; Transforms to clip space, writes the clip code, and projects into screenDst every vertex with no near/far bit (so w > 0).
; Returns the OR of all codes in bits 0-7 and the AND in bits 8-15.
; Same maths and association as vec3_tformh + ClipCode + NormaliseClippedVertexBuffer, to within a few ulps (Tests/TransformProbe).
;
; REGISTERS
;   e0-e15     mvp, e(4*row + col)
;   e16-e18    x,y,z -> Wx,Wy,Wz; e16 then W
;   e19-e21    X,Y,Z
;   e17        -W, then oow
;   e22,e23,fp2-fp5  product temps
;   d2         clip code, d3 OR, d4 AND
;------------------------------------------------------------------------------

_TransformClipProject:
	movem.l	d2-d4/a2-a3,-(sp)
	fmovem	fp2-fp5,-(sp)

	moveq	#0,d3
	moveq	#-1,d4

	tst.l	d0
	beq.w	.done

	fmove.s	(a4)+,e0
	fmove.s	(a4)+,e1
	fmove.s	(a4)+,e2
	fmove.s	(a4)+,e3
	fmove.s	(a4)+,e4
	fmove.s	(a4)+,e5
	fmove.s	(a4)+,e6
	fmove.s	(a4)+,e7
	fmove.s	(a4)+,e8
	fmove.s	(a4)+,e9
	fmove.s	(a4)+,e10
	fmove.s	(a4)+,e11
	fmove.s	(a4)+,e12
	fmove.s	(a4)+,e13
	fmove.s	(a4)+,e14
	fmove.s	(a4)+,e15
	lea	-64(a4),a4

.loop:
	fmove.s	(a2)+,e16		; x
	fmove.s	(a2)+,e17		; y
	fmove.s	(a2)+,e18		; z

	fsmul	e0,e16,e19		; Xx
	fsmul	e1,e16,e20		; Yx
	fsmul	e2,e16,e21		; Zx
	fsmul	e3,e16			; Wx
	fsmul	e4,e17,e22		; Xy
	fsmul	e5,e17,e23		; Yy
	fsmul	e6,e17,fp2		; Zy
	fsmul	e7,e17			; Wy
	fsmul	e8,e18,fp3		; Xz
	fsmul	e9,e18,fp4		; Yz
	fsmul	e10,e18,fp5		; Zz
	fsmul	e11,e18			; Wz

	fsadd	e22,e19			; ((x + y) + z) + translation, the C association
	fsadd	e23,e20
	fsadd	fp2,e21
	fsadd	e17,e16
	fsadd	fp3,e19
	fsadd	fp4,e20
	fsadd	fp5,e21
	fsadd	e18,e16
	fsadd	e12,e19
	fsadd	e13,e20
	fsadd	e14,e21
	fsadd	e15,e16

	fmove.s	e19,TransVtx_PosX(a0)
	fmove.s	e20,TransVtx_PosY(a0)
	fmove.s	e21,TransVtx_PosZ(a0)
	fmove.s	e16,TransVtx_PosW(a0)
	lea	TransVtx_Size(a0),a0

;--- clip code, as ClipCode() in maggie_draw.c; nothing may sit between an fcmp/ftst and its fscc ---

	fneg	e16,e17			; -W
	moveq	#0,d2

	fcmp	e17,e19			; -w >= x
	fsle	d1
	and.b	#$01,d1
	or.b	d1,d2

	fcmp	e16,e19			; w <= x
	fsge	d1
	and.b	#$02,d1
	or.b	d1,d2

	fcmp	e17,e20			; -w >= y
	fsle	d1
	and.b	#$04,d1
	or.b	d1,d2

	fcmp	e16,e20			; w <= y
	fsge	d1
	and.b	#$08,d1
	or.b	d1,d2

	ftst	e21			; 0 >= z
	fsle	d1
	and.b	#$10,d1
	or.b	d1,d2

	fcmp	e16,e21			; w <= z
	fsge	d1
	and.b	#$20,d1
	or.b	d1,d2

	move.b	d2,(a3)+
	and.b	d2,d4
	or.b	d2,d3

	moveq	#$30,d1			; CLIP_NEARFAR: w is not known positive, so no projection
	and.b	d2,d1
	bne.s	.noProject

;--- projection, as NormaliseClippedVertexBuffer() --------------------------------

	fmove.w	#1,e17
	fsdiv	e16,e17			; oow = 1 / w
	fsmul	e17,e19			; x * oow
	fsmul	e17,e20
	fsmul	e17,e21
	fsadd.w	#1,e19			; + 1
	fsadd.w	#1,e20
	fsmul.s	#$4f7fff00,e21		; * 65536 * 65535
	fsmul	fp0,e19			; * offsetScaleX
	fsmul	fp1,e20

	fmove.s	e19,TransVtx_PosX(a1)
	fmove.s	e20,TransVtx_PosY(a1)
	fmove.s	e21,TransVtx_PosZ(a1)
	fmove.s	e17,TransVtx_PosW(a1)
.noProject:
	lea	TransVtx_Size(a1),a1

	subq.l	#1,d0
	bne.w	.loop

.done:
	moveq	#0,d0
	move.b	d4,d0
	lsl.w	#8,d0
	move.b	d3,d0

	fmovem	(sp)+,fp2-fp5
	movem.l	(sp)+,d2-d4/a2-a3
	rts
	public _TransformClipProject

_GetClocks:
	movec.l	ccc,d0
	rts
	public _GetClocks

; The scanline-edge DDAs live in maggie_edgewalk.s, generated per column side and draw mode from raster/edge_walk.inc.

_setRoundingModeRZ:
	fmove.l	fpcr,d0
	and.l	#$ffffffcf,d0
	or.l	#$00000010,d0
	fmove.l	d0,fpcr
	rts

	public _setRoundingModeRZ
