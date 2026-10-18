// Software span renderers for cores without Maggie, chosen by SelectScanFunctions when !hasMaggie.
// They walk the same edge table and gradients as raster/raster_*.inc and emulate, run by run, the registers those files write.

#include "maggie_internal.h"

/*****************************************************************************/

#ifndef SOFT_C_ONLY
// raster/raster_soft_run.inc reaches both structs at fixed offsets (SRun / SSt in raster/raster_structs.i).
_Static_assert(__builtin_offsetof(SoftRun, dz) == 28, "SRun_dz is stale");
_Static_assert(__builtin_offsetof(SoftRun, light) == 32, "SRun_light is stale");
_Static_assert(__builtin_offsetof(SoftRun, dLight) == 34, "SRun_dLight is stale");
_Static_assert(__builtin_offsetof(SoftState, texSize) == 4, "SSt_texSize is stale");
_Static_assert(__builtin_offsetof(SoftState, lightVec) == 12, "SSt_lightVec is stale");

// The AMMX runs in raster/maggie_softraster.s; the C loop below stays as their reference and the clamp path.
void SoftRun32(SoftRun *r __asm("a0"), int len __asm("d0"), const SoftState *s __asm("a1"));
void SoftRun32Z(SoftRun *r __asm("a0"), int len __asm("d0"), const SoftState *s __asm("a1"));
void SoftRun16(SoftRun *r __asm("a0"), int len __asm("d0"), const SoftState *s __asm("a1"));
void SoftRun16Z(SoftRun *r __asm("a0"), int len __asm("d0"), const SoftState *s __asm("a1"));
#endif

/*****************************************************************************/

// The asm's float-to-register conversion for z: fsub 2^31, fmove.l, add 2^31 back, so the full unsigned range survives.
static inline ULONG SoftRegZ(float z)
{
	return (ULONG)(LONG)(z - 2147483648.0f) + 0x80000000u;
}

/*****************************************************************************/

// Clamp mode reads the 8:24 coordinate as signed: below 0 is the first texel, a repeat or more is the last.
static inline ULONG SoftClampCoord(ULONG c, int shift, ULONG mask)
{
	LONG s = (LONG)c;

	if(s < 0)
		return 0;
	s >>= shift;
	return ((ULONG)s > mask) ? mask : (ULONG)s;
}

/*****************************************************************************/

// Point sample, 1-bit alpha skip, depth test, intensity x lightRGBA modulate, store. Advances r exactly as the chipset advances its registers.
static inline __attribute__((always_inline)) void SoftPixels(SoftRun *r, int len, MaggieBase *lib, const int bpp32, const int doZ)
{
#ifndef SOFT_C_ONLY
	if(!lib->soft.clamp)
	{
		if(bpp32)
			(doZ ? SoftRun32Z : SoftRun32)(r, len, &lib->soft);
		else
			(doZ ? SoftRun16Z : SoftRun16)(r, len, &lib->soft);
		return;
	}
#endif

	const UBYTE *tex = lib->soft.texture;
	int size = lib->soft.texSize;
	int shift = 24 - size;
	ULONG mask = (1UL << size) - 1;
	int clamp = lib->soft.clamp;
	ULONG lightR = ((lib->soft.lightRGBA >> 16) & 0xff) + 1;
	ULONG lightG = ((lib->soft.lightRGBA >> 8) & 0xff) + 1;
	ULONG lightB = (lib->soft.lightRGBA & 0xff) + 1;

	for(int i = 0; i < len; ++i)
	{
		ULONG tx, ty;

		if(clamp)
		{
			tx = SoftClampCoord(r->u, shift, mask);
			ty = SoftClampCoord(r->v, shift, mask);
		}
		else
		{
			tx = (r->u >> shift) & mask;
			ty = (r->v >> shift) & mask;
		}

		const UBYTE *texel = tex + (((ty << size) + tx) << 2);
		int draw = texel[3] != 0;

		if(doZ && draw)
		{
			UWORD z16 = (UWORD)(r->z >> 16);

			if(z16 < *r->zDst)
				*r->zDst = z16;
			else
				draw = 0;
		}

		if(draw)
		{
			ULONG l = (r->light >> 8) + 1;
			ULONG cr = (((texel[0] * l) >> 8) * lightR) >> 8;
			ULONG cg = (((texel[1] * l) >> 8) * lightG) >> 8;
			ULONG cb = (((texel[2] * l) >> 8) * lightB) >> 8;

			if(bpp32)
				*(ULONG *)r->dst = (cr << 16) | (cg << 8) | cb;
			else
				*(UWORD *)r->dst = (UWORD)(((cr & 0xf8) << 8) | ((cg & 0xfc) << 3) | (cb >> 3));
		}

		r->dst += bpp32 ? 4 : 2;
		if(doZ)
		{
			r->zDst++;
			r->z += r->dz;
		}
		r->u += r->du;
		r->v += r->dv;
		r->light += r->dLight;
	}
}

/*****************************************************************************/

// Row walk of raster_affine{,_depth}.inc and raster_perspective16{,_depth}.inc, in the same arithmetic order; the perspective one divides every PIXEL_RUN pixels.
static inline __attribute__((always_inline)) void SoftScanlines(int ymin, int ymax, MaggieBase *lib, const int persp, const int bpp32, const int doZ, const int poly)
{
	int yLen = ymax - ymin;

	if(yLen <= 0)
		return;

	const int bpp = bpp32 ? 4 : 2;
	const magEdgePos *edge = &lib->magEdge[0];
	const magGradients *grad = &lib->gradients;
	int xres = lib->xres;
	UBYTE *pixels = (UBYTE *)lib->screen + ymin * xres * bpp;
	UWORD *zBuffer = lib->depthBuffer + ymin * xres;
	int scissorX0 = lib->scissor.x0;
	int scissorX1 = lib->scissor.x1;
	SoftRun r;

	// Affine hoists its deltas; the polygon path takes intensity's from the middle scanline.
	float affineIDDA = grad->iDDA;
	if(!persp)
	{
		if(poly)
		{
			const magEdgePos *mid = &edge[yLen >> 1];
			affineIDDA = (mid->iRight - mid->iLeft) * (1.0f / (mid->xPosRight - mid->xPosLeft));
		}
		r.du = (LONG)grad->uowDDA;
		r.dv = (LONG)grad->vowDDA;
		r.dz = (LONG)grad->zDDA;
		r.dLight = (WORD)(LONG)affineIDDA;
	}

	for(int y = 0; y < yLen; ++y, ++edge, pixels += xres * bpp, zBuffer += xres)
	{
		int xStart = (int)edge->xPosLeft;
		int xEnd = (int)edge->xPosRight;

		if(xStart < scissorX0)
			xStart = scissorX0;
		if(xEnd > scissorX1)
			xEnd = scissorX1;

		int len = xEnd - xStart;

		if(len <= 0)
			continue;

		float preStep = 1.0f + xStart - edge->xPosLeft;

		r.dst = pixels + xStart * bpp;
		r.zDst = zBuffer + xStart;

		if(!persp)
		{
			r.light = (UWORD)(LONG)(edge->iLeft + preStep * affineIDDA);
			r.u = (ULONG)(LONG)(edge->uLeft + preStep * grad->uowDDA);
			r.v = (ULONG)(LONG)(edge->vLeft + preStep * grad->vowDDA);
			if(doZ)
				r.z = SoftRegZ(edge->zLeft + preStep * grad->zDDA);
			SoftPixels(&r, len, lib, bpp32, doZ);
			continue;
		}

		float iDDA = grad->iDDA;
		if(poly)
			iDDA = (edge->iRight - edge->iLeft) * (1.0f / (edge->xPosRight - edge->xPosLeft));

		float wDDA = grad->oowDDA;
		float uDDA = grad->uowDDA;
		float vDDA = grad->vowDDA;
		float wPos = edge->oowLeft + preStep * wDDA;
		float uPos = edge->uLeft + preStep * uDDA;
		float vPos = edge->vLeft + preStep * vDDA;
		float u0 = uPos / wPos;
		float v0 = vPos / wPos;

		r.light = (UWORD)(LONG)(edge->iLeft + preStep * iDDA);
		r.dLight = (WORD)(LONG)iDDA;
		if(doZ)
		{
			r.z = SoftRegZ(edge->zLeft + preStep * grad->zDDA);
			r.dz = (LONG)grad->zDDA;
		}
		r.u = (ULONG)(LONG)u0;
		r.v = (ULONG)(LONG)v0;

		while(len >= PIXEL_RUN)
		{
			wPos += wDDA * PIXEL_RUN;
			uPos += uDDA * PIXEL_RUN;
			vPos += vDDA * PIXEL_RUN;

			float u1 = uPos / wPos;
			float v1 = vPos / wPos;

			r.du = (LONG)((u1 - u0) * (1.0f / PIXEL_RUN));
			r.dv = (LONG)((v1 - v0) * (1.0f / PIXEL_RUN));
			u0 = u1;
			v0 = v1;
			SoftPixels(&r, PIXEL_RUN, lib, bpp32, doZ);
			len -= PIXEL_RUN;
		}

		if(len)
		{
			float ooLen = 1.0f / len;

			wPos += wDDA * len;
			uPos += uDDA * len;
			vPos += vDDA * len;

			r.du = (LONG)((uPos / wPos - u0) * ooLen);
			r.dv = (LONG)((vPos / wPos - v0) * ooLen);
			SoftPixels(&r, len, lib, bpp32, doZ);
		}
	}
}

/*****************************************************************************/

#define SOFT_SCAN(name, persp, bpp32, doZ, poly) \
	static void name(REG(d0, int ymin), REG(d1, int ymax), REG(a6, MaggieBase *lib)) \
	{ \
		SoftScanlines(ymin, ymax, lib, persp, bpp32, doZ, poly); \
	}

SOFT_SCAN(SoftScan32,              1, 1, 0, 0)
SOFT_SCAN(SoftScan32Poly,          1, 1, 0, 1)
SOFT_SCAN(SoftScan32Z,             1, 1, 1, 0)
SOFT_SCAN(SoftScan32ZPoly,         1, 1, 1, 1)
SOFT_SCAN(SoftScan32Affine,        0, 1, 0, 0)
SOFT_SCAN(SoftScan32AffinePoly,    0, 1, 0, 1)
SOFT_SCAN(SoftScan32ZAffine,       0, 1, 1, 0)
SOFT_SCAN(SoftScan32ZAffinePoly,   0, 1, 1, 1)
SOFT_SCAN(SoftScan16,              1, 0, 0, 0)
SOFT_SCAN(SoftScan16Poly,          1, 0, 0, 1)
SOFT_SCAN(SoftScan16Z,             1, 0, 1, 0)
SOFT_SCAN(SoftScan16ZPoly,         1, 0, 1, 1)
SOFT_SCAN(SoftScan16Affine,        0, 0, 0, 0)
SOFT_SCAN(SoftScan16AffinePoly,    0, 0, 0, 1)
SOFT_SCAN(SoftScan16ZAffine,       0, 0, 1, 0)
SOFT_SCAN(SoftScan16ZAffinePoly,   0, 0, 1, 1)

// Indexed by affine (4) | depth (2) | 32-bit (1); each entry is the flat and poly pair.
static const magScanFunc softScanFuncs[8][2] =
{
	{ SoftScan16,          SoftScan16Poly },
	{ SoftScan32,          SoftScan32Poly },
	{ SoftScan16Z,         SoftScan16ZPoly },
	{ SoftScan32Z,         SoftScan32ZPoly },
	{ SoftScan16Affine,    SoftScan16AffinePoly },
	{ SoftScan32Affine,    SoftScan32AffinePoly },
	{ SoftScan16ZAffine,   SoftScan16ZAffinePoly },
	{ SoftScan32ZAffine,   SoftScan32ZAffinePoly },
};

/*****************************************************************************/

// The per-pixel mapping has no divide core to run on, so it takes the perspective entries and divides every PIXEL_RUN pixels.
void SelectSoftScanFunctions(MaggieBase *lib)
{
	UWORD mode = lib->drawMode;
	int index = ((mode & MAG_DRAWMODE_AFFINE_MAPPING) ? 4 : 0)
	          | ((mode & MAG_DRAWMODE_DEPTHBUFFER) ? 2 : 0)
	          | ((mode & MAG_DRAWMODE_32BIT) ? 1 : 0);

	lib->scanFuncFlat = softScanFuncs[index][0];
	lib->scanFuncPoly = softScanFuncs[index][1];
}
