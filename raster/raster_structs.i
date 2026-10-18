	include "exec/types.i"

	STRUCTURE TransVtx,0
		FLOAT TransVtx_PosX
		FLOAT TransVtx_PosY
		FLOAT TransVtx_PosZ
		FLOAT TransVtx_PosW
		FLOAT TransVtx_U
		FLOAT TransVtx_V
		FLOAT TransVtx_W
		FLOAT TransVtx_I
		LONG TransVtx_Size

; One scanline of the edge table: 32 bytes, one layout for every draw mode. Mirrored by magEdgePos in maggie_internal.h, offsets pinned by _Static_assert in maggie_draw.c.
; Field order is the order the span renderers read them, so every variant reads a prefix of the row plus, at most, iRight:
;
;   affine                  0..16          affine + depth        0..20
;   perspective             0..16, 24      perspective + depth    0..24
;   ...Poly variants add iRight at 28.
	STRUCTURE EPos,0
		FLOAT EPos_xPosLeft		; 0  | every variant
		FLOAT EPos_xPosRight	; 4  | every variant
		FLOAT EPos_iLeft		; 8  | every variant
		FLOAT EPos_uLeft		; 12 | every variant (u, or u/w if perspective)
		FLOAT EPos_vLeft		; 16 | every variant
		FLOAT EPos_zLeft		; 20 | MAG_DRAWMODE_DEPTHBUFFER only
		FLOAT EPos_oowLeft		; 24 | perspective only
		FLOAT EPos_iRight		; 28 | ...Poly variants only
		LONG EPos_Size			; 32

; One software run and the per-batch software state, for raster/raster_soft_run.inc. Mirrored by SoftRun / SoftState in maggie_internal.h, pinned by _Static_assert in maggie_softspan.c.
	STRUCTURE SRun,0
		APTR SRun_dst
		APTR SRun_zDst
		ULONG SRun_u
		ULONG SRun_v
		LONG SRun_du
		LONG SRun_dv
		ULONG SRun_z
		LONG SRun_dz
		UWORD SRun_light
		WORD SRun_dLight
		LONG SRun_Size

	STRUCTURE SSt,0
		APTR SSt_texture
		UWORD SSt_texSize
		UWORD SSt_clamp
		ULONG SSt_lightRGBA
		STRUCT SSt_lightVec,8
		LONG SSt_Size

	STRUCTURE Scsr,0
		LONG Scsr_x0
		LONG Scsr_y0
		LONG Scsr_x1
		LONG Scsr_y1
		LONG Scsr_Size

	STRUCTURE Grad,0
		FLOAT Grad_oowDDA
		FLOAT Grad_uowDDA
		FLOAT Grad_vowDDA
		FLOAT Grad_zDDA
		FLOAT Grad_iDDA
		FLOAT Grad_oowScale		; MAG_DRAWMODE_PERPIXEL_MAPPING only, from MaggieSetupDivide
		FLOAT Grad_uowScale
		FLOAT Grad_uowBias
		FLOAT Grad_vowBias
		LONG Grad_Size

	STRUCTURE MaggieRegs,0
		APTR	Maggie_texture				;			/*  0 | 32bit texture source */
		APTR	Maggie_pixDest				;			/*  4 | 32bit Destination Screen Addr */
		APTR 	Maggie_depthDest			;			/*  8 | 32bit ZBuffer Addr */
		UWORD	Maggie_unused0				;			/* 12 */
		UWORD	Maggie_startLength			;			/* 14 | 16bit LEN and START */
		UWORD	Maggie_texSize				;			/* 16 | 16bit MIP texture size (10=1024/9=512/8=256/7=128/6=64) */
		UWORD	Maggie_mode				;			/* 18 | 16bit MODE (Bit0=Bilienar) (Bit1=Zbuffer) (Bit2=16bit output) */
		UWORD	Maggie_unused1				;			/* 20 */
		UWORD	Maggie_modulo				;			/* 22 | 16bit Destination Step */
		ULONG	Maggie_uDeltaDelta			;			/* 24 */
		ULONG	Maggie_vDeltaDelta			;			/* 28 */
		ULONG	Maggie_uCoord				;			/* 32 | 32bit U (8:24 normalised) */
		ULONG	Maggie_vCoord				;			/* 36 | 32bit V (8:24 normalised) */
		LONG	Maggie_uDelta				;			/* 40 | 32bit dU (8:24 normalised) */
		LONG	Maggie_vDelta				;			/* 44 | 32bit dV (8:24 normalised) */
		UWORD	Maggie_light				;			/* 48 | 16bit Light Ll (8:8) */
		WORD	Maggie_lightDelta			;			/* 50 | 16bit Light dLl (8:8) */
		ULONG	Maggie_lightRGBA			;			/* 52 | 32bit Light color (ARGB) */
		ULONG	Maggie_depthStart			;			/* 56 | 32bit Z (16:16) */
		LONG	Maggie_depthDelta			;			/* 58 | 32bit Delta (16:16) */
		LONG	Maggie_Size

; The divide core's accumulators live below the block above - $dff240/$dff244 against the
; $dff250 base every renderer loads - so they are reached by negative displacement off the
; same a0. Mirrored by MaggieDivRegs in maggie_internal.h.
Maggie_oow		EQU	-16
Maggie_oowDelta	EQU	-12

GetScreenPtr MACRO 
	move.l	104(a6),\1
ENDM
GetDepthPtr MACRO 
	move.l	108(a6),\1
ENDM
GetXRes MACRO
	moveq	#0,\1
	move.w	100(a6),\1
ENDM
GetEdgesPtr MACRO
	lea		472(a6),\1
ENDM
GetScissorPtr MACRO
	lea		456(a6),\1
ENDM
GetGradientsPtr MACRO
	lea		MB_gradients(a6),\1
ENDM

; MaggieBase fields the asm reaches directly, each guarded by a _Static_assert in maggie_draw.c. All sit ahead of the struct's #if PROFILE block, so these offsets hold for both builds.
MB_gradients	EQU	35032
MB_scissorY0	EQU	460
MB_scissorY1	EQU	468
MB_cullSign	EQU	158330
MB_primMinY	EQU	158334
MB_primMaxY	EQU	158338
