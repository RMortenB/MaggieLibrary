	section	.text

	include <exec/types.i>
	include "raster/raster_structs.i"

; The software runs maggie_softspan.c calls when there is no Maggie, one per output format and depth mode.

;------------------------------------------------------------------------------

_SoftRun32:
.bpp = 4
.doZ = 0
	include "raster/raster_soft_run.inc"
	public _SoftRun32

;------------------------------------------------------------------------------

_SoftRun32Z:
.bpp = 4
.doZ = 1
	include "raster/raster_soft_run.inc"
	public _SoftRun32Z

;------------------------------------------------------------------------------

_SoftRun16:
.bpp = 2
.doZ = 0
	include "raster/raster_soft_run.inc"
	public _SoftRun16

;------------------------------------------------------------------------------

_SoftRun16Z:
.bpp = 2
.doZ = 1
	include "raster/raster_soft_run.inc"
	public _SoftRun16Z
