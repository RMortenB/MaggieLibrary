// Software span renderers for cores without Maggie, chosen by SelectScanFunctions when !hasMaggie.
// They walk the same edge table and gradients as raster/raster_*.inc and emulate, run by run, the registers those files write.

#include "maggie_internal.h"

/*****************************************************************************/

#ifndef SOFT_C_ONLY
// raster/raster_soft_scan.inc reaches SoftState at fixed offsets (SSt in raster/raster_structs.i).
_Static_assert(__builtin_offsetof(SoftState, texSize) == 4, "SSt_texSize is stale");
_Static_assert(__builtin_offsetof(SoftState, lightVec) == 12, "SSt_lightVec is stale");
_Static_assert(__builtin_offsetof(SoftState, mipMax) == 20, "SSt_mipMax is stale");
_Static_assert(__builtin_offsetof(SoftState, mip) == 24, "SSt_mip is stale");
_Static_assert(__builtin_offsetof(SoftState, flatVec) == 48, "SSt_flatVec is stale");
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

// 1 / len for the tail run, so neither renderer divides for it; the asm reads this table too.
const float SoftRecip[PIXEL_RUN] =
{
	0.0f, 1.0f / 1, 1.0f / 2, 1.0f / 3, 1.0f / 4, 1.0f / 5, 1.0f / 6, 1.0f / 7,
	1.0f / 8, 1.0f / 9, 1.0f / 10, 1.0f / 11, 1.0f / 12, 1.0f / 13, 1.0f / 14, 1.0f / 15,
};

/*****************************************************************************/

// The run's mip level: floor(log2(texels per pixel)) of its larger step, as raster/raster_soft_scan.inc computes it. u and v are
// normalised (a repeat is 2^24), so a step of s is s * 2^size / 2^24 texels, whose log2 is size + 7 - leading zeros of s.
static inline int SoftMipLevel(const SoftRun *r, MaggieBase *lib)
{
	if(!lib->soft.mipMax)
		return 0;

	ULONG du = (r->du < 0) ? -(ULONG)r->du : (ULONG)r->du;
	ULONG dv = (r->dv < 0) ? -(ULONG)r->dv : (ULONG)r->dv;
	ULONG step = (du > dv) ? du : dv;
	int lz = step ? __builtin_clz(step) : 32;
	int level = lib->soft.texSize + 7 - lz;

	if(level < 0)
		level = 0;
	if(level > lib->soft.mipMax)
		level = lib->soft.mipMax;
	return level;
}

/*****************************************************************************/

// doZ: 0 no depth, 1 test and write, 2 test only (MAG_DRAWMODE_DEPTH_MASK). Point sample, 1-bit alpha skip, depth test, intensity x lightRGBA modulate, store. Advances r exactly as the chipset advances its registers.
static inline __attribute__((always_inline)) void SoftPixels(SoftRun *r, int len, MaggieBase *lib, int *rowLevel, const int bpp32, const int doZ, const int constLight)
{
	// The row's first run picks the mip level for the whole row.
	if(*rowLevel < 0)
		*rowLevel = SoftMipLevel(r, lib);
	int level = *rowLevel;
	const UBYTE *tex = lib->soft.mip[level];
	int size = lib->soft.texSize - level;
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

			if(z16 >= *r->zDst)
				draw = 0;
			else if(doZ == 1)
				*r->zDst = z16;
		}

		if(draw)
		{
			ULONG cr, cg, cb;
			if(constLight)
			{
				// A flat-lit primitive: intensity and colour combined once into flatVec, one multiply per channel.
				cr = (texel[0] * lib->soft.flatVec[0]) >> 8;
				cg = (texel[1] * lib->soft.flatVec[1]) >> 8;
				cb = (texel[2] * lib->soft.flatVec[2]) >> 8;
			}
			else
			{
				ULONG l = (r->light >> 8) + 1;
				cr = (((texel[0] * l) >> 8) * lightR) >> 8;
				cg = (((texel[1] * l) >> 8) * lightG) >> 8;
				cb = (((texel[2] * l) >> 8) * lightB) >> 8;
			}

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

	// poly: 0 the gradient's intensity, 1 interpolated per row (polygons), 2 constant (flat-lit: the edge table holds no intensity).
	// Affine hoists its deltas; the polygon path takes intensity's from the middle scanline.
	float affineIDDA = grad->iDDA;
	if(!persp)
	{
		if(poly == 1)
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
		int rowLevel = -1;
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
			if(poly != 2)
				r.light = (UWORD)(LONG)(edge->iLeft + preStep * affineIDDA);
			r.u = (ULONG)(LONG)(edge->uLeft + preStep * grad->uowDDA);
			r.v = (ULONG)(LONG)(edge->vLeft + preStep * grad->vowDDA);
			if(doZ)
				r.z = SoftRegZ(edge->zLeft + preStep * grad->zDDA);
			SoftPixels(&r, len, lib, &rowLevel, bpp32, doZ, poly == 2);
			continue;
		}

		float iDDA = grad->iDDA;
		if(poly == 1)
			iDDA = (edge->iRight - edge->iLeft) * (1.0f / (edge->xPosRight - edge->xPosLeft));

		float wDDA = grad->oowDDA;
		float uDDA = grad->uowDDA;
		float vDDA = grad->vowDDA;
		float wPos = edge->oowLeft + preStep * wDDA;
		float uPos = edge->uLeft + preStep * uDDA;
		float vPos = edge->vLeft + preStep * vDDA;
		float u0 = uPos / wPos;
		float v0 = vPos / wPos;

		if(poly != 2)
		{
			r.light = (UWORD)(LONG)(edge->iLeft + preStep * iDDA);
			r.dLight = (WORD)(LONG)iDDA;
		}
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
			SoftPixels(&r, PIXEL_RUN, lib, &rowLevel, bpp32, doZ, poly == 2);
			len -= PIXEL_RUN;
		}

		if(len)
		{
			float ooLen = SoftRecip[len];

			wPos += wDDA * len;
			uPos += uDDA * len;
			vPos += vDDA * len;

			r.du = (LONG)((uPos / wPos - u0) * ooLen);
			r.dv = (LONG)((vPos / wPos - v0) * ooLen);
			SoftPixels(&r, len, lib, &rowLevel, bpp32, doZ, poly == 2);
		}
	}
}

/*****************************************************************************/

#if PROFILE
// Pixels and rows the span call will cover, by the same truncation and scissor as the walk: overdraw and span length for the overlay.
static void SoftCountSpans(int ymin, int ymax, MaggieBase *lib)
{
	const magEdgePos *edge = &lib->magEdge[0];

	for(int y = ymin; y < ymax; ++y, ++edge)
	{
		int xStart = (int)edge->xPosLeft;
		int xEnd = (int)edge->xPosRight;

		if(xStart < lib->scissor.x0)
			xStart = lib->scissor.x0;
		if(xEnd > lib->scissor.x1)
			xEnd = lib->scissor.x1;
		if(xEnd > xStart)
		{
			lib->profile.softPixels += xEnd - xStart;
			lib->profile.softRows++;
		}
	}
}
#define SOFT_COUNT(ymin, ymax, lib) SoftCountSpans(ymin, ymax, lib)
#else
#define SOFT_COUNT(ymin, ymax, lib)
#endif

// The asm versions in raster/maggie_softraster.s do the work; the C walk above is their reference, and the clamp path.
#ifdef SOFT_C_ONLY
#define SOFT_SCAN(name, persp, bpp32, doZ, poly) \
	static void name(REG(d0, int ymin), REG(d1, int ymax), REG(a6, MaggieBase *lib)) \
	{ \
		SOFT_COUNT(ymin, ymax, lib); \
		SoftScanlines(ymin, ymax, lib, persp, bpp32, doZ, poly); \
	}
#else
#define SOFT_SCAN(name, persp, bpp32, doZ, poly) \
	void name##Asm(REG(d0, int ymin), REG(d1, int ymax), REG(a6, MaggieBase *lib), REG(a1, const SoftState *s)); \
	static void name(REG(d0, int ymin), REG(d1, int ymax), REG(a6, MaggieBase *lib)) \
	{ \
		SOFT_COUNT(ymin, ymax, lib); \
		if(lib->soft.clamp) \
			SoftScanlines(ymin, ymax, lib, persp, bpp32, doZ, poly); \
		else \
			name##Asm(ymin, ymax, lib, &lib->soft); \
	}
#endif

SOFT_SCAN(SoftScan32,              1, 1, 0, 0)
SOFT_SCAN(SoftScan32Poly,          1, 1, 0, 1)
SOFT_SCAN(SoftScan32Z,             1, 1, 1, 0)
SOFT_SCAN(SoftScan32ZPoly,         1, 1, 1, 1)
SOFT_SCAN(SoftScan32ZM,            1, 1, 2, 0)
SOFT_SCAN(SoftScan32ZMPoly,        1, 1, 2, 1)
SOFT_SCAN(SoftScan32Affine,        0, 1, 0, 0)
SOFT_SCAN(SoftScan32AffinePoly,    0, 1, 0, 1)
SOFT_SCAN(SoftScan32ZAffine,       0, 1, 1, 0)
SOFT_SCAN(SoftScan32ZAffinePoly,   0, 1, 1, 1)
SOFT_SCAN(SoftScan32ZMAffine,      0, 1, 2, 0)
SOFT_SCAN(SoftScan32ZMAffinePoly,  0, 1, 2, 1)
SOFT_SCAN(SoftScan16,              1, 0, 0, 0)
SOFT_SCAN(SoftScan16Poly,          1, 0, 0, 1)
SOFT_SCAN(SoftScan16Z,             1, 0, 1, 0)
SOFT_SCAN(SoftScan16ZPoly,         1, 0, 1, 1)
SOFT_SCAN(SoftScan16ZM,            1, 0, 2, 0)
SOFT_SCAN(SoftScan16ZMPoly,        1, 0, 2, 1)
SOFT_SCAN(SoftScan16Affine,        0, 0, 0, 0)
SOFT_SCAN(SoftScan16AffinePoly,    0, 0, 0, 1)
SOFT_SCAN(SoftScan16ZAffine,       0, 0, 1, 0)
SOFT_SCAN(SoftScan16ZAffinePoly,   0, 0, 1, 1)
SOFT_SCAN(SoftScan16ZMAffine,      0, 0, 2, 0)
SOFT_SCAN(SoftScan16ZMAffinePoly,  0, 0, 2, 1)

// Flat-lit primitives: no intensity anywhere, colour from flatVec.
SOFT_SCAN(SoftScan32Const,         1, 1, 0, 2)
SOFT_SCAN(SoftScan32AffineConst,   0, 1, 0, 2)
SOFT_SCAN(SoftScan32ZConst,        1, 1, 1, 2)
SOFT_SCAN(SoftScan32ZAffineConst,  0, 1, 1, 2)
SOFT_SCAN(SoftScan32ZMConst,       1, 1, 2, 2)
SOFT_SCAN(SoftScan32ZMAffineConst, 0, 1, 2, 2)
SOFT_SCAN(SoftScan16Const,         1, 0, 0, 2)
SOFT_SCAN(SoftScan16AffineConst,   0, 0, 0, 2)
SOFT_SCAN(SoftScan16ZConst,        1, 0, 1, 2)
SOFT_SCAN(SoftScan16ZAffineConst,  0, 0, 1, 2)
SOFT_SCAN(SoftScan16ZMConst,       1, 0, 2, 2)
SOFT_SCAN(SoftScan16ZMAffineConst, 0, 0, 2, 2)

// Indexed by mapping (perspective, affine), depth (none, test and write, test only: MAG_DRAWMODE_DEPTH_MASK) and 16/32-bit; each entry is the flat and poly pair.
static const magScanFunc softScanFuncs[2][3][2][2] =
{
	{
		{ { SoftScan16,          SoftScan16Poly },         { SoftScan32,          SoftScan32Poly } },
		{ { SoftScan16Z,         SoftScan16ZPoly },        { SoftScan32Z,         SoftScan32ZPoly } },
		{ { SoftScan16ZM,        SoftScan16ZMPoly },       { SoftScan32ZM,        SoftScan32ZMPoly } },
	},
	{
		{ { SoftScan16Affine,    SoftScan16AffinePoly },   { SoftScan32Affine,    SoftScan32AffinePoly } },
		{ { SoftScan16ZAffine,   SoftScan16ZAffinePoly },  { SoftScan32ZAffine,   SoftScan32ZAffinePoly } },
		{ { SoftScan16ZMAffine,  SoftScan16ZMAffinePoly }, { SoftScan32ZMAffine,  SoftScan32ZMAffinePoly } },
	},
};

// The flat-lit variants, indexed as above.
static const magScanFunc softScanFuncsConst[2][3][2] =
{
	{ { SoftScan16Const,       SoftScan32Const },       { SoftScan16ZConst,       SoftScan32ZConst },       { SoftScan16ZMConst,       SoftScan32ZMConst } },
	{ { SoftScan16AffineConst, SoftScan32AffineConst }, { SoftScan16ZAffineConst, SoftScan32ZAffineConst }, { SoftScan16ZMAffineConst, SoftScan32ZMAffineConst } },
};

/*****************************************************************************/

// The per-pixel mapping has no divide core to run on, so it takes the perspective entries and divides every PIXEL_RUN pixels.
void SelectSoftScanFunctions(MaggieBase *lib)
{
	UWORD mode = lib->drawMode;
	int affine = (mode & MAG_DRAWMODE_AFFINE_MAPPING) ? 1 : 0;
	int depth = !(mode & MAG_DRAWMODE_DEPTHBUFFER) ? 0 : (mode & MAG_DRAWMODE_DEPTH_MASK) ? 2 : 1;
	int bpp32 = (mode & MAG_DRAWMODE_32BIT) ? 1 : 0;

	lib->scanFuncFlat = softScanFuncs[affine][depth][bpp32][0];
	lib->scanFuncPoly = softScanFuncs[affine][depth][bpp32][1];
	lib->scanFuncConst = softScanFuncsConst[affine][depth][bpp32];
}
