	section	.text

	include <exec/types.i>
	include "raster/raster_structs.i"

; The software span renderers maggie_softspan.c's wrappers call when there is no Maggie: raster/raster_soft_scan.inc
; once per mapping, output format, depth mode and intensity source.

; The stack frame raster_soft_scan.inc keeps its row state in.
SFr_rows		EQU	0
SFr_edge		EQU	4
SFr_pix			EQU	8
SFr_zRow		EQU	12
SFr_pixStep		EQU	16
SFr_zStep		EQU	20
SFr_sx0			EQU	24
SFr_sx1			EQU	28
SFr_len			EQU	32
SFr_tmp			EQU	36
SFr_dLight		EQU	40
SFr_soft		EQU	44
SFr_level		EQU	48
SFr_Size		EQU	52

	xref	_SoftRecip			; 1 / len for the tail run, in maggie_softspan.c

;------------------------------------------------------------------------------

_SoftScan32Asm:
.bpp = 4
.doZ = 0
.persp = 1
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32Asm

;------------------------------------------------------------------------------

_SoftScan32PolyAsm:
.bpp = 4
.doZ = 0
.persp = 1
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32PolyAsm

;------------------------------------------------------------------------------

_SoftScan32ConstAsm:
.bpp = 4
.doZ = 0
.persp = 1
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ConstAsm

;------------------------------------------------------------------------------

_SoftScan32ZAsm:
.bpp = 4
.doZ = 1
.persp = 1
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZAsm

;------------------------------------------------------------------------------

_SoftScan32ZPolyAsm:
.bpp = 4
.doZ = 1
.persp = 1
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZPolyAsm

;------------------------------------------------------------------------------

_SoftScan32ZConstAsm:
.bpp = 4
.doZ = 1
.persp = 1
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZConstAsm

;------------------------------------------------------------------------------

_SoftScan32ZMAsm:
.bpp = 4
.doZ = 2
.persp = 1
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZMAsm

;------------------------------------------------------------------------------

_SoftScan32ZMPolyAsm:
.bpp = 4
.doZ = 2
.persp = 1
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZMPolyAsm

;------------------------------------------------------------------------------

_SoftScan32ZMConstAsm:
.bpp = 4
.doZ = 2
.persp = 1
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZMConstAsm

;------------------------------------------------------------------------------

_SoftScan16Asm:
.bpp = 2
.doZ = 0
.persp = 1
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16Asm

;------------------------------------------------------------------------------

_SoftScan16PolyAsm:
.bpp = 2
.doZ = 0
.persp = 1
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16PolyAsm

;------------------------------------------------------------------------------

_SoftScan16ConstAsm:
.bpp = 2
.doZ = 0
.persp = 1
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ConstAsm

;------------------------------------------------------------------------------

_SoftScan16ZAsm:
.bpp = 2
.doZ = 1
.persp = 1
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZAsm

;------------------------------------------------------------------------------

_SoftScan16ZPolyAsm:
.bpp = 2
.doZ = 1
.persp = 1
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZPolyAsm

;------------------------------------------------------------------------------

_SoftScan16ZConstAsm:
.bpp = 2
.doZ = 1
.persp = 1
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZConstAsm

;------------------------------------------------------------------------------

_SoftScan16ZMAsm:
.bpp = 2
.doZ = 2
.persp = 1
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZMAsm

;------------------------------------------------------------------------------

_SoftScan16ZMPolyAsm:
.bpp = 2
.doZ = 2
.persp = 1
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZMPolyAsm

;------------------------------------------------------------------------------

_SoftScan16ZMConstAsm:
.bpp = 2
.doZ = 2
.persp = 1
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZMConstAsm

;------------------------------------------------------------------------------

_SoftScan32AffineAsm:
.bpp = 4
.doZ = 0
.persp = 0
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32AffineAsm

;------------------------------------------------------------------------------

_SoftScan32AffinePolyAsm:
.bpp = 4
.doZ = 0
.persp = 0
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32AffinePolyAsm

;------------------------------------------------------------------------------

_SoftScan32AffineConstAsm:
.bpp = 4
.doZ = 0
.persp = 0
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan32AffineConstAsm

;------------------------------------------------------------------------------

_SoftScan32ZAffineAsm:
.bpp = 4
.doZ = 1
.persp = 0
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZAffineAsm

;------------------------------------------------------------------------------

_SoftScan32ZAffinePolyAsm:
.bpp = 4
.doZ = 1
.persp = 0
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZAffinePolyAsm

;------------------------------------------------------------------------------

_SoftScan32ZAffineConstAsm:
.bpp = 4
.doZ = 1
.persp = 0
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZAffineConstAsm

;------------------------------------------------------------------------------

_SoftScan32ZMAffineAsm:
.bpp = 4
.doZ = 2
.persp = 0
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZMAffineAsm

;------------------------------------------------------------------------------

_SoftScan32ZMAffinePolyAsm:
.bpp = 4
.doZ = 2
.persp = 0
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZMAffinePolyAsm

;------------------------------------------------------------------------------

_SoftScan32ZMAffineConstAsm:
.bpp = 4
.doZ = 2
.persp = 0
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan32ZMAffineConstAsm

;------------------------------------------------------------------------------

_SoftScan16AffineAsm:
.bpp = 2
.doZ = 0
.persp = 0
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16AffineAsm

;------------------------------------------------------------------------------

_SoftScan16AffinePolyAsm:
.bpp = 2
.doZ = 0
.persp = 0
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16AffinePolyAsm

;------------------------------------------------------------------------------

_SoftScan16AffineConstAsm:
.bpp = 2
.doZ = 0
.persp = 0
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan16AffineConstAsm

;------------------------------------------------------------------------------

_SoftScan16ZAffineAsm:
.bpp = 2
.doZ = 1
.persp = 0
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZAffineAsm

;------------------------------------------------------------------------------

_SoftScan16ZAffinePolyAsm:
.bpp = 2
.doZ = 1
.persp = 0
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZAffinePolyAsm

;------------------------------------------------------------------------------

_SoftScan16ZAffineConstAsm:
.bpp = 2
.doZ = 1
.persp = 0
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZAffineConstAsm

;------------------------------------------------------------------------------

_SoftScan16ZMAffineAsm:
.bpp = 2
.doZ = 2
.persp = 0
.poly = 0
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZMAffineAsm

;------------------------------------------------------------------------------

_SoftScan16ZMAffinePolyAsm:
.bpp = 2
.doZ = 2
.persp = 0
.poly = 1
.constLight = 0
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZMAffinePolyAsm

;------------------------------------------------------------------------------

_SoftScan16ZMAffineConstAsm:
.bpp = 2
.doZ = 2
.persp = 0
.poly = 0
.constLight = 1
	include "raster/raster_soft_scan.inc"
	public _SoftScan16ZMAffineConstAsm
