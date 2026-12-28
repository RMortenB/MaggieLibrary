#include "maggie_internal.h"
#include "maggie_vertex.h"
#include "maggie_debug.h"

/*****************************************************************************/

APTR GetScreen(MaggieBase *lib __asm("a6"))
{
	return lib->screen;
}

/*****************************************************************************/

UWORD *GetDepthBuffer(MaggieBase *lib __asm("a6"))
{
	return lib->depthBuffer;
}

/*****************************************************************************/

int GetXRes(MaggieBase *lib __asm("a6"))
{
	return lib->xres;
}

/*****************************************************************************/

APTR GetEdges(MaggieBase *lib __asm("a6"))
{
	return &lib->magEdge[0];
}

/*****************************************************************************/

ScissorRect *GetScissor(MaggieBase *lib __asm("a6"))
{
	return &lib->scissor;
}

/*****************************************************************************/

void DrawSpansHW32ZBuffer(int ymin, int ymax, MaggieBase *lib);
void DrawSpansHW16ZBuffer(int ymin, int ymax, MaggieBase *lib);
void DrawSpansHW32(int ymin, int ymax, MaggieBase *lib);
void DrawSpansHW16(int ymin, int ymax, MaggieBase *lib);

/*****************************************************************************/
void DrawSpansSW32ZBuffer(int ymin, int ymax, MaggieBase *lib);
void DrawSpansSW16ZBuffer(int ymin, int ymax, MaggieBase *lib);
void DrawSpansSW32(int ymin, int ymax, MaggieBase *lib);
void DrawSpansSW16(int ymin, int ymax, MaggieBase *lib);

/*****************************************************************************/

void DrawScanlines32ZAffine(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32ZAffinePoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32Affine(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32AffinePoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

void DrawScanlines16ZAffine(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16ZAffinePoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16Affine(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16AffinePoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

void DrawScanlines32IZ(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32IZPoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32Poly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

void DrawScanlines16IZ(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16IZPoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16Poly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

void DrawScanlines32HWIZ(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HWIZPoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HW(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HWPoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

void DrawScanlines16HWIZ(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HWIZPoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HW(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HWPoly(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

/*****************************************************************************/

// The same renderers for cores with the new FPU, from v12/ (see fpu12.py).
#define SCAN(name) (lib->newFPU ? name##V12 : name)
void DrawScanlines32ZAffineV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32ZAffinePolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32AffineV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32AffinePolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16ZAffineV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16ZAffinePolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16AffineV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16AffinePolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32IZV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32IZPolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32V12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32PolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16IZV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16IZPolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16V12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16PolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HWIZV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HWIZPolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HWV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines32HWPolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HWIZV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HWIZPolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HWV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));
void DrawScanlines16HWPolyV12(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

/*****************************************************************************/

void DrawScanlinesNIZ(int ymin __asm("d0"), int ymax __asm("d1"), int pixelSize __asm("d2"), MaggieBase *lib __asm("a6"));

/*****************************************************************************/

// Resolves both intensity variants of the span renderer for the current drawMode, once per batch from BeginDrawBatch(); the per-primitive path then just picks one of the two pointers.

void SelectScanFunctions(MaggieBase *lib)
{
	UWORD mode = lib->drawMode;

	if(!lib->hasMaggie)
	{
		SelectSoftScanFunctions(lib);
	}
	else if(mode & MAG_DRAWMODE_AFFINE_MAPPING)
	{
		if(mode & MAG_DRAWMODE_DEPTHBUFFER)
		{
			if(mode & MAG_DRAWMODE_32BIT)
			{
				lib->scanFuncFlat = SCAN(DrawScanlines32ZAffine);
				lib->scanFuncPoly = SCAN(DrawScanlines32ZAffinePoly);
			}
			else
			{
				lib->scanFuncFlat = SCAN(DrawScanlines16ZAffine);
				lib->scanFuncPoly = SCAN(DrawScanlines16ZAffinePoly);
			}
		}
		else
		{
			if(mode & MAG_DRAWMODE_32BIT)
			{
				lib->scanFuncFlat = SCAN(DrawScanlines32Affine);
				lib->scanFuncPoly = SCAN(DrawScanlines32AffinePoly);
			}
			else
			{
				lib->scanFuncFlat = SCAN(DrawScanlines16Affine);
				lib->scanFuncPoly = SCAN(DrawScanlines16AffinePoly);
			}
		}
	}
	else if(lib->hasDivCore && !(mode & MAG_DRAWMODE_AFFINE_MAPPING))	// NORMAL too; cores before the divide core take the 16-pixel branch below
	{
		// The divide core divides per pixel, so these renderers issue one run per
		// scanline instead of re-dividing every 16 pixels. Affine wins if both bits are set.
		if(mode & MAG_DRAWMODE_DEPTHBUFFER)
		{
			if(mode & MAG_DRAWMODE_32BIT)
			{
				lib->scanFuncFlat = SCAN(DrawScanlines32HWIZ);
				lib->scanFuncPoly = SCAN(DrawScanlines32HWIZPoly);
			}
			else
			{
				lib->scanFuncFlat = SCAN(DrawScanlines16HWIZ);
				lib->scanFuncPoly = SCAN(DrawScanlines16HWIZPoly);
			}
		}
		else
		{
			if(mode & MAG_DRAWMODE_32BIT)
			{
				lib->scanFuncFlat = SCAN(DrawScanlines32HW);
				lib->scanFuncPoly = SCAN(DrawScanlines32HWPoly);
			}
			else
			{
				lib->scanFuncFlat = SCAN(DrawScanlines16HW);
				lib->scanFuncPoly = SCAN(DrawScanlines16HWPoly);
			}
		}
	}
	else
	{
		if(mode & MAG_DRAWMODE_DEPTHBUFFER)
		{
			if(mode & MAG_DRAWMODE_32BIT)
			{
				lib->scanFuncFlat = SCAN(DrawScanlines32IZ);
				lib->scanFuncPoly = SCAN(DrawScanlines32IZPoly);
			}
			else
			{
				lib->scanFuncFlat = SCAN(DrawScanlines16IZ);
				lib->scanFuncPoly = SCAN(DrawScanlines16IZPoly);
			}
		}
		else
		{
			if(mode & MAG_DRAWMODE_32BIT)
			{
				lib->scanFuncFlat = SCAN(DrawScanlines32);
				lib->scanFuncPoly = SCAN(DrawScanlines32Poly);
			}
			else
			{
				lib->scanFuncFlat = SCAN(DrawScanlines16);
				lib->scanFuncPoly = SCAN(DrawScanlines16Poly);
			}
		}
	}

	lib->scanFunc = lib->scanFuncFlat;
	if(lib->hasMaggie)
		lib->scanFuncConst = lib->scanFuncFlat;

	// Only magDrawIndexedPolygons can produce non-planar intensity; collapsing the two pointers here saves the source test per primitive.
	if(!lib->sourceIsPoly)
		lib->scanFuncPoly = lib->scanFuncFlat;
}

/*****************************************************************************/

// The "can this batch draw at all" test (Maggie present, texture bound) lives in BeginDrawBatch(), not here.

void DrawSpans(int miny, int maxy, MaggieBase *lib)
{
	if(miny < lib->scissor.y0)
		miny = lib->scissor.y0;
	if(maxy > lib->scissor.y1)
		maxy = lib->scissor.y1;
	if(miny >= maxy)
		return;
#if PROFILE
	lib->profile.prims++;
	ULONG spansStart = GetClocks();
#endif
	lib->scanFunc(miny, maxy, lib);
#if PROFILE
	lib->profile.spans += GetClocks() - spansStart;
#endif
}
