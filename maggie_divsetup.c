// Per-primitive register scales for MAG_DRAWMODE_PERPIXEL_MAPPING: the two decisions the
// divide core cannot make for itself. Kept out of maggie_setuptri.s / maggie_setuppoly.s
// deliberately - those are scheduled around a full e0-e23 allocation, and this runs only in
// the new draw mode, so it pays for itself nowhere else.

#include "maggie_internal.h"
#include "maggie_vertex.h"

/*****************************************************************************/

// oow must reach full scale at the primitive's NEAREST point: accuracy falls off with the
// value left in the register, so a primitive that never reaches the top gets the worst of it.
// Per primitive, not per mesh - a triangle clipped nearer than the mesh minimum would wrap.
// Short of 2^32 by 2^19: the edge walk accumulates oowLeft per scanline, so float drift can
// carry it past oowMax, and the raster's fmove.l wraps rather than saturates.
// Diagnostic divisor: >1 runs oow below full scale, which moves every pixel to a lower ROM index without changing the coordinate, since uow and the biases scale with it.
#ifndef OOW_SCALE_DIV
#define OOW_SCALE_DIV	1
#endif

#define OOW_FULL		(4294443008.0f / OOW_SCALE_DIV)		// 2^32 - 2^19

// The core's coordinate is normalised - it never sees the texture size - and its accumulator
// format is uow = u_norm * 2^20 * oow / 2^24. The library already carries u pre-scaled by
// 2^24 (magUploadVertices and the texgen modes), and the edge table holds that over w, so
// the scale from an edge-table u to uow is oowScale * 2^-28.
#define UOW_FROM_EDGE	(1.0f / 268435456.0f)	// 2^-28

// One whole texture repeat added to u_norm is oow/16 added to uow, from the format above.
#define UOW_PER_REPEAT	0.0625f

// The vertex carries u/w and 1/w, not u, so recovering u_norm costs the reciprocal.
#define OO_UV_SCALE		(1.0f / 16777216.0f)	// 2^-24

// The mip level the chipset should use where oow is at full scale, in $dff248. Along one scanline
// the texels stepped per pixel are exactly K / oow^2 for a K that does not vary across the span
// (the numerator of the quotient rule cancels its x terms), so log2 of the rate splits into a
// per-span part the raster computes and 2*log2(oow), which the chipset takes off the ROM index.
// Everything constant over the primitive is folded into mipLevelT here.
//
// The raster reads a float's bit pattern as 2^23 * (log2(x) + 127), so (bits >> 24) comes out as
// floor(log2(sqrt(x)) + 63.5). 63.5 backs that out and 0.5 rounds to nearest. Nothing else: the
// chipset's L comes from a ROM table we generate, and that table is the rounded truth, so it is
// already centred and there is no mean to take out. Pair this constant only with that table -
// Tests/MipCompare fails if the two drift apart, which is how the mismatch was caught.
// The raster turns the result into the chipset's size code; see MipSelect_FPGA.txt.
#define MIP_BITS_OFFSET	63.0f			// 63.5 - 0.5

/*****************************************************************************/

// floorf without libm. The FPU runs in round-to-zero (maggieInit), so the cast truncates
// toward zero and only a negative non-integer needs the step down.

static inline float FloorF(float v)
{
	float t = (float)(int)v;
	return (t > v) ? t - 1.0f : t;
}

// log2f without libm, to about 0.006 of a level. The exponent comes straight off the bit pattern
// and a minimax quadratic covers the mantissa.

static inline float Log2F(float v)
{
	union { float f; ULONG u; } bits;

	bits.f = v;

	int e = (int)((bits.u >> 23) & 0xff) - 127;

	bits.u = (bits.u & 0x007fffff) | 0x3f800000;	// the mantissa alone, in [1,2)

	float m = bits.f;

	return (float)e + ((-0.344845f * m + 2.024658f) * m - 1.674873f);
}

/*****************************************************************************/

// uow is read unsigned, so a negative value arrives as a huge positive one.
// Subtracting floor(min u_norm) fixes that and does more: it makes the 16-repeat window
// local to the primitive, so what has to fit is the u SPAN across one primitive rather than
// the absolute coordinate. An integer offset is invisible downstream - it lands entirely in
// the repeat field, which wraps - so neighbouring primitives choosing different offsets
// still sample the same texel.

typedef struct
{
	float oowMax;
	float uMin;
	float vMin;
} divRange;

static inline void RangeInit(divRange *r, const struct MaggieTransVertex *v)
{
	float w = 1.0f / v->pos.w;

	r->oowMax = v->pos.w;
	r->uMin = v->tex[0].u * w;
	r->vMin = v->tex[0].v * w;
}

static inline void RangeAdd(divRange *r, const struct MaggieTransVertex *v)
{
	float w = 1.0f / v->pos.w;
	float u = v->tex[0].u * w;
	float vv = v->tex[0].v * w;

	if(v->pos.w > r->oowMax)
		r->oowMax = v->pos.w;
	if(u < r->uMin)
		r->uMin = u;
	if(vv < r->vMin)
		r->vMin = vv;
}

/*****************************************************************************/

static void StoreScales(const divRange *r, MaggieBase *lib)
{
	magGradients *g = &lib->gradients;

	// Clipping keeps w positive, so oow is positive too and this only guards a caller that
	// has driven the pipeline into a state the clipper should have rejected.
	float oowScale = (r->oowMax > 0.0f) ? OOW_FULL / r->oowMax : 0.0f;

	g->oowScale = oowScale;
	g->uowScale = oowScale * UOW_FROM_EDGE;

	// The bias is applied to 1/w, not to u/w: adding a constant to u_norm scales with oow.
	g->uowBias = -FloorF(r->uMin * OO_UV_SCALE) * oowScale * UOW_PER_REPEAT;
	g->vowBias = -FloorF(r->vMin * OO_UV_SCALE) * oowScale * UOW_PER_REPEAT;

	if(!lib->mipPerPixel)
		return;

	// The rate is texSize * sqrt(Cu^2 + Cv^2) / (2^24 * oow^2) with Cu/Cv the per-span constants
	// the raster forms, so at full scale - oow = oowMax, the primitive's nearest point - the level
	// is 0.5*log2(Cu^2 + Cv^2) plus this.
	float kp = (float)GetTexSizeIndex(lib->textures[lib->txtrIndex]) - 24.0f
			- 2.0f * Log2F(r->oowMax) - MIP_BITS_OFFSET;

	lib->mipLevelT = (LONG)(kp * 16777216.0f);
}

/*****************************************************************************/

void MaggieSetupDivideTri(const struct MaggieTransVertex *v0,
				const struct MaggieTransVertex *v1,
				const struct MaggieTransVertex *v2,
				MaggieBase *lib)
{
	divRange r;

	RangeInit(&r, v0);
	RangeAdd(&r, v1);
	RangeAdd(&r, v2);

	StoreScales(&r, lib);
}

/*****************************************************************************/

void MaggieSetupDividePoly(const struct MaggieTransVertex *vtx,
				const UWORD *indx, int n, MaggieBase *lib)
{
	divRange r;

	if(indx)
	{
		RangeInit(&r, &vtx[indx[0]]);
		for(int i = 1; i < n; ++i)
			RangeAdd(&r, &vtx[indx[i]]);
	}
	else
	{
		RangeInit(&r, &vtx[0]);
		for(int i = 1; i < n; ++i)
			RangeAdd(&r, &vtx[i]);
	}

	StoreScales(&r, lib);
}
