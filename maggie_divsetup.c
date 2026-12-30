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

/*****************************************************************************/

// floorf without libm. The FPU runs in round-to-zero (maggieInit), so the cast truncates
// toward zero and only a negative non-integer needs the step down.

static inline float FloorF(float v)
{
	float t = (float)(int)v;
	return (t > v) ? t - 1.0f : t;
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

	// With clamp the chipset reads u and v as signed and compares them with 0 and 1, so an
	// offset of whole repeats is not invisible. No bias then, and a signed conversion.
	if(lib->drawMode & MAG_DRAWMODE_CLAMP)
	{
		g->uowBias = 0.0f;
		g->vowBias = 0.0f;
		g->uvConvBias = 0.0f;
		g->uvConvFix = 0;
		return;
	}

	g->uvConvBias = 2147483648.0f;
	g->uvConvFix = 0x80000000;

	// The bias is applied to 1/w, not to u/w: adding a constant to u_norm scales with oow.
	g->uowBias = -FloorF(r->uMin * OO_UV_SCALE) * oowScale * UOW_PER_REPEAT;
	g->vowBias = -FloorF(r->vMin * OO_UV_SCALE) * oowScale * UOW_PER_REPEAT;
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
