#include "maggie_internal.h"
#include "maggie_debug.h"
#include <proto/graphics.h>
#include <float.h>

/*****************************************************************************/
void DrawPolygon1Pass(const magGradients *gradients, struct MaggieTransVertex *vtx, int nVerts, MaggieBase *lib);
float getBestDistance3(magGradients *res, const struct MaggieTransVertex *vtx);
float getBestDistance(magGradients *res, const struct MaggieTransVertex *vtx, int nVerts);

// The asm reaches into MaggieBase at hardcoded offsets (MB_* in raster/raster_structs.i), so a layout change must fail the build here rather than corrupt a field at runtime.
_Static_assert(__builtin_offsetof(MaggieBase, gradients) == 35032, "MB_gradients in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, scissor.y0) == 460, "MB_scissorY0 in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, scissor.y1) == 468, "MB_scissorY1 in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, cullSign) == 158338, "MB_cullSign in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, primMinY) == 158342, "MB_primMinY in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, primMaxY) == 158346, "MB_primMaxY in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, mipSizeCode) == 118, "MB_mipSizeCode in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, mipLevelT) == 120, "MB_mipLevelT in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(MaggieBase, mipPerPixel) == 126, "MB_mipPerPixel in raster/raster_structs.i is stale");

// The edge table's layout is equally hardcoded: STRUCTURE EPos in raster/raster_structs.i, written by the edge walkers and read by the span renderers.
_Static_assert(sizeof(magEdgePos) == 32, "EPos_Size in raster/raster_structs.i is stale");
_Static_assert(__builtin_offsetof(magEdgePos, xPosLeft) == 0, "EPos_xPosLeft is stale");
_Static_assert(__builtin_offsetof(magEdgePos, xPosRight) == 4, "EPos_xPosRight is stale");
_Static_assert(__builtin_offsetof(magEdgePos, iLeft) == 8, "EPos_iLeft is stale");
_Static_assert(__builtin_offsetof(magEdgePos, uLeft) == 12, "EPos_uLeft is stale");
_Static_assert(__builtin_offsetof(magEdgePos, vLeft) == 16, "EPos_vLeft is stale");
_Static_assert(__builtin_offsetof(magEdgePos, zLeft) == 20, "EPos_zLeft is stale");
_Static_assert(__builtin_offsetof(magEdgePos, oowLeft) == 24, "EPos_oowLeft is stale");
_Static_assert(__builtin_offsetof(magEdgePos, iRight) == 28, "EPos_iRight is stale");

// The second half of magGradients is reached from raster/raster_perspective_hw.inc.
_Static_assert(__builtin_offsetof(magGradients, oowScale) == 20, "Grad_oowScale is stale");
_Static_assert(__builtin_offsetof(magGradients, uowScale) == 24, "Grad_uowScale is stale");
_Static_assert(__builtin_offsetof(magGradients, uowBias) == 28, "Grad_uowBias is stale");
_Static_assert(__builtin_offsetof(magGradients, vowBias) == 32, "Grad_vowBias is stale");
_Static_assert(__builtin_offsetof(magGradients, uvConvBias) == 36, "Grad_uvConvBias is stale");
_Static_assert(__builtin_offsetof(magGradients, uvConvFix) == 40, "Grad_uvConvFix is stale");
/*****************************************************************************/

/*****************************************************************************/

// No chipset: keep what maggie_softspan.c needs instead of writing registers. Bilinear and the blend modes are not emulated yet.

static void SetupSoft(MaggieBase *lib)
{
	magTexture *texture = lib->textures[lib->txtrIndex];

	lib->soft.texture = GetTextureData(texture);
	lib->soft.texSize = GetTexSizeIndex(texture);
	lib->soft.clamp = (lib->drawMode & MAG_DRAWMODE_CLAMP) ? 1 : 0;
	lib->soft.lightRGBA = lib->colour;
	lib->soft.lightVec[0] = ((lib->colour >> 16) & 0xff) + 1;
	lib->soft.lightVec[1] = ((lib->colour >> 8) & 0xff) + 1;
	lib->soft.lightVec[2] = (lib->colour & 0xff) + 1;
	lib->soft.lightVec[3] = 1;

	// Each run picks its level from its texel step, as the chipset does; 32x32 has no chain, the same rule as SetupHW.
	// The chain stops at the first level that was never uploaded: an empty level is all alpha 0 and would drop the run.
	// The level pointers depend only on the texture and its mip range, so they are rebuilt only when one of those changes.
	UWORD size = lib->soft.texSize;
	UWORD mipMax = 0;
	if(lib->drawMode & MAG_DRAWMODE_MIPMAP)
		while(size - mipMax > 5 && (texture->mipMaps & (1 << (size - mipMax - 1))))
			++mipMax;
	if(lib->soft.mip[0] != lib->soft.texture || lib->soft.mipSize != size || lib->soft.mipMax != mipMax)
	{
		lib->soft.mipMax = mipMax;
		lib->soft.mipSize = size;
		for(int level = 0; level <= mipMax; ++level)
			lib->soft.mip[level] = lib->soft.texture + GetTextureMipMapOffset(MAG_TEXFMT_RGBA, size, size - level);
	}
}

/*****************************************************************************/

static void SetupHW(MaggieBase *lib)
{
	if(!lib->hasMaggie)
	{
		SetupSoft(lib);
		return;
	}

	UWORD mode = lib->drawMode;
	UWORD drawMode = 0;
	if(mode & MAG_DRAWMODE_BILINEAR)
	{
		drawMode |= MAGGIE_MODE_BILINEAR;
	}
	if(mode & MAG_DRAWMODE_DEPTHBUFFER)
	{
		drawMode |= MAGGIE_MODE_ZBUFFER;
	}
	if((mode & MAG_DRAWMODE_BLEND_MASK) == MAG_DRAWMODE_BLEND_ADD)
	{
		drawMode |= MAGGIE_MODE_BLEND_ADD;
	}
	if((mode & MAG_DRAWMODE_BLEND_MASK) == MAG_DRAWMODE_BLEND_MUL)
	{
		drawMode |= MAGGIE_MODE_BLEND_MUL;
	}
	if(mode & MAG_DRAWMODE_DEPTH_MASK)
	{
		drawMode |= MAGGIE_MODE_DEPTH_MASK;
	}
	if(mode & MAG_DRAWMODE_CLAMP)
	{
		drawMode |= MAGGIE_MODE_CLAMP;
	}
	UWORD modulo = 4;
	if(!(mode & MAG_DRAWMODE_32BIT))
	{
		drawMode |= MAGGIE_MODE_16BIT;
		modulo = 2;
	}
	// On the divide core every perspective mode, NORMAL included, hands it numerators; only AFFINE does not, matching SelectScanFunctions.
	if(lib->hasDivCore && !(mode & MAG_DRAWMODE_AFFINE_MAPPING))
	{
		drawMode |= MAGGIE_MODE_PERPIXEL;
	}
	maggieRegs.mode = drawMode;
	maggieRegs.modulo = modulo;

	// The divide core picks the mip level in every mode; a flat power-of-two oow reduces it to the affine rule.
	if(lib->hasDivCore && !(drawMode & MAGGIE_MODE_PERPIXEL))
	{
		maggieDivRegs.oow = 0x10000000;
		maggieDivRegs.oowDelta = 0;
	}

	// Zero the second-order deltas once per batch: registers hold their value, and the library has otherwise never set them. Left uninitialised they add a stale
	// per-pixel term to u and v, which would move the deltas the chipset actually uses away from the ones the raster wrote.
	maggieRegs.uDeltaDelta = 0;
	maggieRegs.vDeltaDelta = 0;
	maggieRegs.lightRGBA = lib->colour;

	APTR txtrData = GetTextureData(lib->textures[lib->txtrIndex]);
	UWORD txtrSize = GetTexSizeIndex(lib->textures[lib->txtrIndex]);

	maggieRegs.texture = txtrData;

	if(txtrSize <= 5) // NOTE: This handles the case where the mipmaps breaks 32x32 textures.
	{
		mode &= ~MAG_DRAWMODE_MIPMAP;
	}

	// The chipset picks the mip level per pixel from oow and the u/v steps, in every mapping mode.
	if(mode & MAG_DRAWMODE_MIPMAP)
	{
		maggieRegs.texSize = txtrSize | MAGGIE_TEXSIZE_MIPMAP;
	}
	else
	{
		maggieRegs.texSize = txtrSize;
	}
}

/*****************************************************************************/

// A batch with no bound texture, or a missing vertex or index buffer it reads, draws nothing, so reject it before transforming/lighting/clipping anything.

// Trims a start/count pair to what the buffer holds.
static UWORD ClampRange(UWORD start, UWORD count, UWORD size)
{
	if(start >= size)
		return 0;
	if(count > size - start)
		return size - start;
	return count;
}

/*****************************************************************************/

static int CanDraw(MaggieBase *lib, int needVB, int needIB)
{
	if((ULONG)lib->txtrIndex >= MAX_TEXTURES || !lib->textures[lib->txtrIndex])
		return 0;
	if(needVB && ((ULONG)lib->vBuffer >= MAX_VERTEX_BUFFERS || !lib->vertexBuffers[lib->vBuffer]))
		return 0;
	if(needIB && ((ULONG)lib->iBuffer >= MAX_INDEX_BUFFERS || !lib->indexBuffers[lib->iBuffer]))
		return 0;
	return 1;
}

/*****************************************************************************/

// Hoists everything that depends only on drawMode / the bound texture out of the per-primitive and per-edge path. Called once per magDraw* call.

static void BeginDrawBatch(MaggieBase *lib)
{
#if PROFILE
	ULONG batchStart = GetClocks();
	lib->profile.drawCalls++;
#endif
	SetupHW(lib);

	UWORD mode = lib->drawMode;

	// Pick the pair of edge walkers this batch needs: the left one drops oow when the mapping is affine and z when there is no depth buffer, and the right one carries iRight only for a polygon source, the only case where the …Poly span renderers are reachable.
	magDrawLineFunc left;
	magDrawLineFunc right;

	if(lib->newFPU)
	{
		if(mode & MAG_DRAWMODE_AFFINE_MAPPING)
			left = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftZV12 : DrawEdgeLeftV12;
		else
			left = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftWZV12 : DrawEdgeLeftWV12;
	}
	else if(lib->twoOperandFPU)
	{
		if(mode & MAG_DRAWMODE_AFFINE_MAPPING)
			left = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftZV2 : DrawEdgeLeftV2;
		else
			left = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftWZV2 : DrawEdgeLeftWV2;
	}
	else if(mode & MAG_DRAWMODE_AFFINE_MAPPING)
	{
		left = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftZ : DrawEdgeLeft;
	}
	else
	{
		left = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftWZ : DrawEdgeLeftW;
	}

	// Both perspective mappings want the same edge columns, so the choice above already covers
	// the divide core; what it adds is the per-primitive register scales.
	lib->perPixelMapping = lib->hasDivCore
	                    && !(mode & MAG_DRAWMODE_AFFINE_MAPPING);

	if(lib->newFPU)
		right = lib->sourceIsPoly ? DrawEdgeRightIV12 : DrawEdgeRightV12;
	else if(lib->twoOperandFPU)
		right = lib->sourceIsPoly ? DrawEdgeRightIV2 : DrawEdgeRightV2;
	else
		right = lib->sourceIsPoly ? DrawEdgeRightI : DrawEdgeRight;

	// The software path's flat-lit primitives walk no intensity on either side; the chipset interpolates it for free, so Maggie keeps one pair.
	magDrawLineFunc leftFlat = left;
	magDrawLineFunc rightFlat = right;
	if(!lib->hasMaggie)
	{
		if(lib->twoOperandFPU)
		{
			if(mode & MAG_DRAWMODE_AFFINE_MAPPING)
				leftFlat = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftNZV2 : DrawEdgeLeftNV2;
			else
				leftFlat = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftNWZV2 : DrawEdgeLeftNWV2;
			rightFlat = DrawEdgeRightV2;
		}
		else
		{
			if(mode & MAG_DRAWMODE_AFFINE_MAPPING)
				leftFlat = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftNZ : DrawEdgeLeftN;
			else
				leftFlat = (mode & MAG_DRAWMODE_DEPTHBUFFER) ? DrawEdgeLeftNWZ : DrawEdgeLeftNW;
			rightFlat = DrawEdgeRight;
		}
	}

	if(mode & MAG_DRAWMODE_CULL_CCW)
	{
		lib->edgeFuncDownLit = right;
		lib->edgeFuncUpLit = left;
		lib->edgeFuncDownFlat = rightFlat;
		lib->edgeFuncUpFlat = leftFlat;
		lib->cullSign = -1.0f;
	}
	else
	{
		lib->edgeFuncDownLit = left;
		lib->edgeFuncUpLit = right;
		lib->edgeFuncDownFlat = leftFlat;
		lib->edgeFuncUpFlat = rightFlat;
		lib->cullSign = 1.0f;
	}
	lib->edgeFuncDown = lib->edgeFuncDownLit;
	lib->edgeFuncUp = lib->edgeFuncUpLit;

	SelectScanFunctions(lib);
#if PROFILE
	lib->profile.batchSetup += GetClocks() - batchStart;
#endif
}

/*****************************************************************************/

#define CLIPPED_OUT		0
#define CLIPPED_IN		1
#define CLIPPED_PARTIAL 2

/*****************************************************************************/
/*****************************************************************************/

// The per-polygon gradient maths lives in asm: maggie_setuptri.s for triangles, maggie_setuppoly.s for n-gons, which also carry the sign and precision notes.

/*****************************************************************************/

// Each test is rewritten as "d <= 0" on an exact difference: x + w, w - x, y + w, w - y, z, w - z for bits 0-5, so the codes equal the compares in maggie_clip.c's
// ClipCode (signed zeros included; only a NaN or inf - inf can differ). The sum or difference of two floats keeps its sign and is zero only when exactly zero, whatever
// the rounding mode. As an integer, a float is <= 0 exactly when its bits i satisfy (ULONG)(i - 1) >= 0x7fffffff, which the add of 0x80000001 turns into the carry,
// and addx shifts it into the code. The five FPU operations are independent, so they issue back to back instead of six float compare-and-branches each waiting on
// the FPU: 27 instead of 95 cycles per vertex on the 68080 (V4SA, core 12846).
static inline UBYTE ClipCode(const vec4 *v)
{
	ULONG code, t0, t1, t2;

	__asm__ (
		"	fmove.s	12(%[v]),fp0\n"
		"	fmove.s	12(%[v]),fp1\n"
		"	fmove.s	12(%[v]),fp2\n"
		"	fmove.s	12(%[v]),fp3\n"
		"	fmove.s	12(%[v]),fp4\n"
		"	fsub.s	8(%[v]),fp0\n"		// w - z: bit 5
		"	fsub.s	4(%[v]),fp1\n"		// w - y: bit 3
		"	fadd.s	4(%[v]),fp2\n"		// y + w: bit 2
		"	fsub.s	(%[v]),fp3\n"		// w - x: bit 1
		"	fadd.s	(%[v]),fp4\n"		// x + w: bit 0
		"	moveq	#0,%[code]\n"
		"	move.l	8(%[v]),%[t1]\n"		// z: bit 4
		"	fmove.s	fp0,%[t0]\n"
		"	fmove.s	fp1,%[t2]\n"
		"	subq.l	#1,%[t0]\n"
		"	subq.l	#1,%[t1]\n"
		"	subq.l	#1,%[t2]\n"
		"	add.l	%[k],%[t0]\n"
		"	addx.l	%[code],%[code]\n"
		"	add.l	%[k],%[t1]\n"
		"	addx.l	%[code],%[code]\n"
		"	add.l	%[k],%[t2]\n"
		"	addx.l	%[code],%[code]\n"
		"	fmove.s	fp2,%[t0]\n"
		"	fmove.s	fp3,%[t1]\n"
		"	fmove.s	fp4,%[t2]\n"
		"	subq.l	#1,%[t0]\n"
		"	subq.l	#1,%[t1]\n"
		"	subq.l	#1,%[t2]\n"
		"	add.l	%[k],%[t0]\n"
		"	addx.l	%[code],%[code]\n"
		"	add.l	%[k],%[t1]\n"
		"	addx.l	%[code],%[code]\n"
		"	add.l	%[k],%[t2]\n"
		"	addx.l	%[code],%[code]\n"
		: [code] "=&d"(code), [t0] "=&d"(t0), [t1] "=&d"(t1), [t2] "=&d"(t2)
		: [v] "a"(v), [k] "d"(0x80000001), "m"(*v)
		: "fp0", "fp1", "fp2", "fp3", "fp4", "cc");

	return (UBYTE)code;
}

/*****************************************************************************/

// The two z bits of a clip code. Neither may be relaxed: NormaliseClippedVertexBuffer divides by w, which the near plane is what keeps positive, and a z past the far plane
// overflows the span renderers' fixed-point depth conversion (fsub.s #$4f000000 then fmove.l) rather than saturating.
#define CLIP_NEARFAR	0x30

// Guard band, in units of w. A primitive that leaves the frustum only sideways needs no geometric clip: the span renderers clamp each scanline's x to the scissor and
// pre-step the attributes from the clamped start, and the setup clamps the y span while DrawEdge walks only the rows that survive it. The band exists to bound how far out
// that may go - xPosLeft reaches the raster through fmove.l, and MaggieSetupTri's denom loses relative precision as the coordinates grow, worst on slivers.
#define GUARD_BAND	2.0f

// Valid only once CLIP_NEARFAR is clear for the whole primitive, which is what makes w positive. A w that is somehow still negative fails both compares and takes the clipper.
static int InsideGuardBand(const vec4 *v)
{
	float guard = GUARD_BAND * v->w;

	return (v->x >= -guard) && (v->x <= guard) && (v->y >= -guard) && (v->y <= guard);
}

/*****************************************************************************/

// Replaces "any clip code set -> clip it" with "any clip code the guard band cannot absorb -> clip it". Called only for primitives that already have a code set, so the
// extra compares stay off the path everything wholly inside takes.

static int NeedsClipping(const struct MaggieTransVertex *vtx, const UWORD *indx, int nVerts, int anyCode, MaggieBase *lib)
{
	int needed = 1;

	if(!(anyCode & CLIP_NEARFAR))
	{
		needed = 0;
		for(int i = 0; i < nVerts; ++i)
		{
			if(!InsideGuardBand(&vtx[indx ? indx[i] : i].pos))
			{
				needed = 1;
				break;
			}
		}
	}
#if PROFILE
	if(needed)
		lib->profile.clipPrims++;
	else
		lib->profile.guardPrims++;
#endif
	return needed;
}

/*****************************************************************************/

static int ComputeClipCodes(UBYTE *clipCodes, struct MaggieTransVertex *vtx, UWORD nVerts)
{
	UBYTE out = ~0;
	UBYTE in = 0;
	for(int i = 0; i < nVerts; ++i)
	{
		clipCodes[i] = ClipCode(&vtx[i].pos);
		out &= clipCodes[i];
		in |= clipCodes[i];
	}
	if(out)
	{
		return CLIPPED_OUT;
	}
	if(!in)
	{
		return CLIPPED_IN;
	}
	return CLIPPED_PARTIAL;
}

/*****************************************************************************/

static int ClassifyClipCodes(ULONG codes)
{
	if(codes & 0xff00)
		return CLIPPED_OUT;
	if(!(codes & 0xff))
		return CLIPPED_IN;
	return CLIPPED_PARTIAL;
}

/*****************************************************************************/

// The attribute half of NormaliseClippedVertexBuffer, for the vertices TransformClipProject projected; run after lighting and texgen have filled transVerts.

static void ProjectAttributes(struct MaggieTransVertex *screen, const struct MaggieTransVertex *trans, const UBYTE *clipCodes, int nVerts, MaggieBase *lib)
{
	if(lib->drawMode & MAG_DRAWMODE_AFFINE_MAPPING)
	{
		for(int i = 0; i < nVerts; ++i)
		{
			if(clipCodes[i] & CLIP_NEARFAR)
				continue;

			for(int j = 0; j < MAGGIE_MAX_TEXCOORDS; ++j)
				screen[i].tex[j] = trans[i].tex[j];
			screen[i].colour = trans[i].colour;
		}
	}
	else
	{
		for(int i = 0; i < nVerts; ++i)
		{
			if(clipCodes[i] & CLIP_NEARFAR)
				continue;

			float oow = screen[i].pos.w;
			for(int j = 0; j < MAGGIE_MAX_TEXCOORDS; ++j)
			{
				screen[i].tex[j].u = trans[i].tex[j].u * oow;
				screen[i].tex[j].v = trans[i].tex[j].v * oow;
				screen[i].tex[j].w = trans[i].tex[j].w;
			}
			screen[i].colour = trans[i].colour;
		}
	}
}

/*****************************************************************************/

static void NormaliseClippedVertexBuffer(struct MaggieTransVertex *vtx, int nVerts, MaggieBase *lib)
{
	float offsetScaleX = (lib->xres + 0.5f) * 0.5f;
	float offsetScaleY = (lib->yres + 0.5f) * 0.5f;

	if(lib->drawMode & MAG_DRAWMODE_AFFINE_MAPPING)
	{
		for(int i = 0; i < nVerts; ++i)
		{
			float oow = 1.0f / vtx[i].pos.w;

			vtx[i].pos.x = offsetScaleX * (vtx[i].pos.x * oow + 1.0f);
			vtx[i].pos.y = offsetScaleY * (vtx[i].pos.y * oow + 1.0f);
			vtx[i].pos.z = vtx[i].pos.z * oow * 4294901760.0f;	// 65536.0f * 65535.0f
			vtx[i].pos.w = oow;
		}
	}
	else
	{
		for(int i = 0; i < nVerts; ++i)
		{
			float oow = 1.0f / vtx[i].pos.w;

			vtx[i].pos.x = offsetScaleX * (vtx[i].pos.x * oow + 1.0f);
			vtx[i].pos.y = offsetScaleY * (vtx[i].pos.y * oow + 1.0f);
			vtx[i].pos.z = vtx[i].pos.z * oow * 4294901760.0f;	// 65536.0f * 65535.0f
			vtx[i].pos.w = oow;
			for(int j = 0; j < MAGGIE_MAX_TEXCOORDS; ++j)
			{
				vtx[i].tex[j].u = vtx[i].tex[j].u * oow;
				vtx[i].tex[j].v = vtx[i].tex[j].v * oow;
			}
		}
	}
}

/*****************************************************************************/

// Cull, screen-y span and the five attribute gradients all live in MaggieSetupTri (maggie_setuptri.s). 3 verts are always planar in intensity, so scanFunc stays scanFuncFlat.

// Software path only: a primitive whose vertices share one intensity takes the walkers without intensity and the …Const
// spans, with intensity and the light colour folded once into flatVec. Otherwise the batch's lit pair and span renderer.
static inline void SelectLighting(int flat, ULONG intensity, magScanFunc lit, MaggieBase *lib)
{
	if(flat && !lib->hasMaggie)
	{
		ULONG l = ((UWORD)intensity >> 8) + 1;
		lib->soft.flatVec[0] = (l * lib->soft.lightVec[0]) >> 8;
		lib->soft.flatVec[1] = (l * lib->soft.lightVec[1]) >> 8;
		lib->soft.flatVec[2] = (l * lib->soft.lightVec[2]) >> 8;
		lib->soft.flatVec[3] = 0;
		lib->edgeFuncDown = lib->edgeFuncDownFlat;
		lib->edgeFuncUp = lib->edgeFuncUpFlat;
		lib->scanFunc = lib->scanFuncConst;
	}
	else
	{
		lib->edgeFuncDown = lib->edgeFuncDownLit;
		lib->edgeFuncUp = lib->edgeFuncUpLit;
		lib->scanFunc = lit;
	}
}

/*****************************************************************************/

// Per-primitive split of Setup for the overlay: the setup call (culled primitives included) and the edge walks.
#if PROFILE
#define PROF_START(t)		ULONG t = GetClocks()
#define PROF_ADD(field, t)	lib->profile.field += GetClocks() - (t)
#else
#define PROF_START(t)
#define PROF_ADD(field, t)
#endif

static void DrawTriangle(struct MaggieTransVertex *vtx0, struct MaggieTransVertex *vtx1, struct MaggieTransVertex *vtx2, MaggieBase *lib)
{
	PROF_START(setupStart);
	ULONG accepted = ASM_FUNC(lib, MaggieSetupTri)(vtx0, vtx1, vtx2, lib);
	PROF_ADD(primSetup, setupStart);
	if(!accepted)
		return;

	if(lib->perPixelMapping)
		MaggieSetupDivideTri(vtx0, vtx1, vtx2, lib);

	SelectLighting(vtx0->colour == vtx1->colour && vtx1->colour == vtx2->colour, vtx0->colour, lib->scanFuncFlat, lib);

	int miny = lib->primMinY;

	PROF_START(edgeStart);
	DrawEdge(vtx0, vtx1, miny, lib);
	DrawEdge(vtx1, vtx2, miny, lib);
	DrawEdge(vtx2, vtx0, miny, lib);
	PROF_ADD(primEdges, edgeStart);
	DrawSpans(miny, lib->primMaxY, lib);
}
/*****************************************************************************/

// Cull, screen-y span and the five attribute gradients all live in MaggieSetupPoly (maggie_setuppoly.s).

static void DrawPolygon(struct MaggieTransVertex *vtx, int nVerts, MaggieBase *lib)
{
	if(nVerts < 3)
		return;

	PROF_START(setupStart);
	ULONG accepted = ASM_FUNC(lib, MaggieSetupPoly)(vtx, NULL, nVerts, lib);
	PROF_ADD(primSetup, setupStart);
	if(!accepted)
		return;

	if(lib->perPixelMapping)
		MaggieSetupDividePoly(vtx, NULL, nVerts, lib);

	int flat = 1;
	for(int i = 1; i < nVerts; ++i)
		flat &= (vtx[i].colour == vtx[0].colour);
	SelectLighting(flat, vtx[0].colour, (nVerts > 3) ? lib->scanFuncPoly : lib->scanFuncFlat, lib);

	int miny = lib->primMinY;
	int prev = nVerts - 1;
	PROF_START(edgeStart);
	for(int i = 0; i < nVerts; ++i)
	{
		DrawEdge(&vtx[prev], &vtx[i], miny, lib);
		prev = i;
	}
	PROF_ADD(primEdges, edgeStart);
	DrawSpans(miny, lib->primMaxY, lib);
}

/*****************************************************************************/

static void DrawIndexedPolygon(struct MaggieTransVertex *vtx, UWORD *indx, int nIndx, MaggieBase *lib)
{
	if(nIndx < 3)
		return;

	PROF_START(setupStart);
	ULONG accepted = ASM_FUNC(lib, MaggieSetupPoly)(vtx, indx, nIndx, lib);
	PROF_ADD(primSetup, setupStart);
	if(!accepted)
		return;

	if(lib->perPixelMapping)
		MaggieSetupDividePoly(vtx, indx, nIndx, lib);

	int flat = 1;
	ULONG first = vtx[indx[0]].colour;
	for(int i = 1; i < nIndx; ++i)
		flat &= (vtx[indx[i]].colour == first);
	SelectLighting(flat, first, (nIndx > 3) ? lib->scanFuncPoly : lib->scanFuncFlat, lib);

	int miny = lib->primMinY;
	int prev = nIndx - 1;
	PROF_START(edgeStart);
	for(int i = 0; i < nIndx; ++i)
	{
		DrawEdge(&vtx[indx[prev]], &vtx[indx[i]], miny, lib);
		prev = i;
	}
	PROF_ADD(primEdges, edgeStart);
	DrawSpans(miny, lib->primMaxY, lib);
}

/*****************************************************************************/

static struct MaggieVertex vtxBufferUP[65536];
static struct MaggieSpriteVertex spriteBufferUP[65536];
static struct MaggieTransVertex transVtxBufferUP[65536];
static UBYTE transClipCodesUP[65536];
static struct MaggieTransVertex clippedPoly[MAG_MAX_POLYSIZE + 8];

/*****************************************************************************/

void magDrawTrianglesUP(REG(a0, struct MaggieVertex *vtx), REG(d0, UWORD nVerts), REG(a6, MaggieBase *lib))
{
	UWORD vBuffer = GetUserVertexBuffer(lib);

#if PROFILE
	ULONG copyStart = GetClocks();
#endif
	magUploadVertexBuffer(vBuffer, vtx, 0, nVerts, lib);
#if PROFILE
	lib->profile.upCopy += GetClocks() - copyStart;
#endif

	UWORD oldVBuffer = lib->vBuffer;

	magSetVertexBuffer(vBuffer, lib);

	magDrawTriangles(0, nVerts, lib);

	magSetVertexBuffer(oldVBuffer, lib);
}

/*****************************************************************************/

void magDrawIndexedTrianglesUP(REG(a0, struct MaggieVertex *vtx), REG(d0, UWORD nVerts), REG(a1, UWORD *indx), REG(d1, UWORD nIndx), REG(a6, MaggieBase *lib))
{
	UWORD vBuffer = GetUserVertexBuffer(lib);
	UWORD iBuffer = GetUserIndexBuffer(lib);

#if PROFILE
	ULONG copyStart = GetClocks();
#endif
	magUploadVertexBuffer(vBuffer, vtx, 0, nVerts, lib);
	magUploadIndexBuffer(iBuffer, indx, 0, nIndx, lib);
#if PROFILE
	lib->profile.upCopy += GetClocks() - copyStart;
#endif

	UWORD oldVBuffer = lib->vBuffer;
	UWORD oldIBuffer = lib->iBuffer;

	magSetVertexBuffer(vBuffer, lib);
	magSetIndexBuffer(iBuffer, lib);

	magDrawIndexedTriangles(0, nVerts, 0, nIndx, lib);

	magSetVertexBuffer(oldVBuffer, lib);
	magSetIndexBuffer(oldIBuffer, lib);
}

/*****************************************************************************/

void magDrawIndexedPolygonsUP(REG(a0, struct MaggieVertex *vtx), REG(d0, UWORD nVerts), REG(a1, UWORD *indx), REG(d1, UWORD nIndx), REG(a6, MaggieBase *lib))
{
	UWORD vBuffer = GetUserVertexBuffer(lib);
	UWORD iBuffer = GetUserIndexBuffer(lib);

#if PROFILE
	ULONG copyStart = GetClocks();
#endif
	magUploadVertexBuffer(vBuffer, vtx, 0, nVerts, lib);
	magUploadIndexBuffer(iBuffer, indx, 0, nIndx, lib);
#if PROFILE
	lib->profile.upCopy += GetClocks() - copyStart;
#endif

	UWORD oldVBuffer = lib->vBuffer;
	UWORD oldIBuffer = lib->iBuffer;

	magSetVertexBuffer(vBuffer, lib);
	magSetIndexBuffer(iBuffer, lib);

	magDrawIndexedPolygons(0, nVerts, 0, nIndx, lib);

	magSetVertexBuffer(oldVBuffer, lib);
	magSetIndexBuffer(oldIBuffer, lib);
}

/*****************************************************************************/

void FlushImmediateMode(MaggieBase *lib)
{
	if(lib->immModeVtx == 0xffff)
		return;
	if(lib->nIModeVtx >= 3)
	{
		UWORD oldVBuffer = lib->vBuffer;
		lib->vBuffer = lib->immModeVtx;

		magDrawTriangles(0, lib->nIModeVtx, lib);

		lib->vBuffer = oldVBuffer;
	}
	lib->nIModeVtx = 0;
}

/*****************************************************************************/

void magDrawTriangles(REG(d0, UWORD startVtx), REG(d1, UWORD nVerts), REG(a6, MaggieBase *lib))
{
#if PROFILE
	ULONG drawStart = GetClocks();
#endif
	if(!CanDraw(lib, 1, 0))
		return;

	lib->sourceIsPoly = 0;
	VertexBufferMemory *vbMem = lib->vertexBuffers[lib->vBuffer];

	nVerts = ClampRange(startVtx, nVerts, vbMem->nVerts);
	nVerts -= nVerts % 3;
	if(!nVerts)
		return;

	// Everything indexes from startVtx, matching LightBuffer and TexGenBuffer.
	struct MaggieTransVertex *transVerts = &vbMem->transVerts[startVtx];
	struct MaggieTransVertex *screenVerts = &vbMem->screenVerts[startVtx];
	UBYTE *clipCodes = &vbMem->clipCodes[startVtx];

	int clipRes = ClassifyClipCodes(TransformClipProjectBuffer(vbMem, startVtx, nVerts, lib));
#if PROFILE
	if(clipRes == CLIPPED_OUT)
		lib->profile.clipOut++;
	else if(clipRes == CLIPPED_IN)
		lib->profile.clipIn++;
	else if(clipRes == CLIPPED_PARTIAL)
		lib->profile.clipPartial++;
#endif
	if(clipRes == CLIPPED_OUT)
		return;

	if(lib->drawMode & MAG_DRAWMODE_LIGHTING)
	{
		LightBuffer(vbMem, startVtx, nVerts, lib);
	}

	TexGenBuffer(vbMem, startVtx, nVerts, lib);

	BeginDrawBatch(lib);

	ProjectAttributes(screenVerts, transVerts, clipCodes, nVerts, lib);

	if(clipRes == CLIPPED_IN)
	{
		for(int i = 0; i < nVerts; i += 3)
		{
			DrawTriangle(&screenVerts[i + 0], &screenVerts[i + 1], &screenVerts[i + 2], lib);
		}
	}
	else if(clipRes == CLIPPED_PARTIAL)
	{
		for(int i = 0; i < nVerts; i += 3)
		{
			if(clipCodes[i + 0] & clipCodes[i + 1] & clipCodes[i + 2])
				continue;

			int anyCode = clipCodes[i + 0] | clipCodes[i + 1] | clipCodes[i + 2];

			if(anyCode && NeedsClipping(&transVerts[i], NULL, 3, anyCode, lib))
			{
				clippedPoly[0] = transVerts[i + 0];
				clippedPoly[1] = transVerts[i + 1];
				clippedPoly[2] = transVerts[i + 2];
				int nClippedVerts = ClipPolygon(clippedPoly, 3, anyCode);
				if(nClippedVerts > 2)
				{
					NormaliseClippedVertexBuffer(clippedPoly, nClippedVerts, lib);
					DrawPolygon(clippedPoly, nClippedVerts, lib);
				}
			}
			else
			{
				// Also the guard band's path: no near/far bit, so all three were projected.
				DrawTriangle(&screenVerts[i + 0], &screenVerts[i + 1], &screenVerts[i + 2], lib);
			}
		}
	}
#if PROFILE
	lib->profile.draw += GetClocks() - drawStart;
#endif
}

/*****************************************************************************/
static struct MaggieTransVertex pass1vtx[1024];

/*****************************************************************************/

static void DrawSpan(float leftPos, float rightPos, float leftWW, float leftUU, float leftVV, float leftZZ, float leftII, const magGradients *gradients, MaggieBase *lib)
{

}

void magDrawIndexedTriangles(REG(d0, UWORD startVtx), REG(d1, UWORD nVerts), REG(d2, UWORD startIndx), REG(d3, UWORD nIndx), REG(a6, MaggieBase *lib))
{
	if(!CanDraw(lib, 1, 1))
		return;

	lib->sourceIsPoly = 0;
#if PROFILE
	ULONG drawStart = GetClocks();
#endif
	UWORD *indexBuffer = GetIBIndices(lib->indexBuffers[lib->iBuffer]) + startIndx;
	VertexBufferMemory *vbMem = lib->vertexBuffers[lib->vBuffer];

	nVerts = ClampRange(startVtx, nVerts, vbMem->nVerts);
	nIndx = ClampRange(startIndx, nIndx, GetIBNumIndices(lib->indexBuffers[lib->iBuffer]));
	nIndx -= nIndx % 3;
	if(!nVerts || !nIndx)
		return;

	int clipRes = ClassifyClipCodes(TransformClipProjectBuffer(vbMem, startVtx, nVerts, lib));
#if PROFILE
	if(clipRes == CLIPPED_OUT)
		lib->profile.clipOut++;
	else if(clipRes == CLIPPED_IN)
		lib->profile.clipIn++;
	else if(clipRes == CLIPPED_PARTIAL)
		lib->profile.clipPartial++;
#endif

	if(clipRes == CLIPPED_OUT)
	{
#if PROFILE
		lib->profile.draw += GetClocks() - drawStart;
#endif
		return;
	}

	// Lighting and texgen run after the clip test so a fully off-screen batch pays for neither.
	if(lib->drawMode & MAG_DRAWMODE_LIGHTING)
	{
		LightBuffer(vbMem, startVtx, nVerts, lib);
	}

	TexGenBuffer(vbMem, startVtx, nVerts, lib);

	BeginDrawBatch(lib);

	// Hoisted: DrawTriangle takes lib, so the compiler assumes the call may have rewritten vbMem's pointers and reloads them every iteration.
	struct MaggieTransVertex *transVerts = vbMem->transVerts;
	struct MaggieTransVertex *screenVerts = vbMem->screenVerts;
	UBYTE *clipCodes = vbMem->clipCodes;

	ProjectAttributes(&screenVerts[startVtx], &transVerts[startVtx], &clipCodes[startVtx], nVerts, lib);

	if(clipRes == CLIPPED_IN)
	{
		for(int i = 0; i < nIndx; i += 3)
		{
			int i0 = indexBuffer[i + 0];
			int i1 = indexBuffer[i + 1];
			int i2 = indexBuffer[i + 2];
#if 1
# if PROFILE
//			ULONG distStart = GetClocks();
# endif
			DrawTriangle(&screenVerts[i0], &screenVerts[i1], &screenVerts[i2], lib);
# if PROFILE
//			lib->profile.draw += GetClocks() - distStart;
# endif
#else
			for(int j = 0; j < 3; ++j)
			{
				pass1vtx[j] = transVtx[indexBuffer[i + j]];
			}
# if PROFILE
			ULONG distStart = GetClocks();
# endif
			magGradients gradients;
			if(getBestDistance3(&gradients, pass1vtx) > 0.0f)
			{
				DrawPolygon1Pass(&gradients, pass1vtx, 3, lib);
			}
# if PROFILE
			lib->profile.draw += GetClocks() - distStart;
# endif
#endif
		}
	}
	if(clipRes == CLIPPED_PARTIAL)
	{
		for(int i = 0; i < nIndx; i += 3)
		{
			int i0 = indexBuffer[i + 0];
			int i1 = indexBuffer[i + 1];
			int i2 = indexBuffer[i + 2];

			if(!(clipCodes[i0] & clipCodes[i1] & clipCodes[i2]))
			{
				int anyCode = clipCodes[i0] | clipCodes[i1] | clipCodes[i2];
				if(anyCode && NeedsClipping(transVerts, &indexBuffer[i], 3, anyCode, lib))
				{
					clippedPoly[0] = transVerts[i0];
					clippedPoly[1] = transVerts[i1];
					clippedPoly[2] = transVerts[i2];
					int nClippedVerts = ClipPolygon(clippedPoly, 3, anyCode);
					if(nClippedVerts > 2)
					{
						NormaliseClippedVertexBuffer(clippedPoly, nClippedVerts, lib);
						DrawPolygon(clippedPoly, nClippedVerts, lib);
					}
				}
				else
				{
					// No near/far bit on any of the three, so all were projected.
					DrawTriangle(&screenVerts[i0], &screenVerts[i1], &screenVerts[i2], lib);
				}
			}
		}
	}
#if PROFILE
	lib->profile.draw += GetClocks() - drawStart;
#endif
}

/*****************************************************************************/

void magDrawIndexedPolygons(REG(d0, UWORD startVtx), REG(d1, UWORD nVerts), REG(d2, UWORD startIndx), REG(d3, UWORD nIndx), REG(a6, MaggieBase *lib))
{
	if(!CanDraw(lib, 1, 1))
		return;

	lib->sourceIsPoly = 1;
#if PROFILE
	ULONG drawStart = GetClocks();
#endif
	UWORD *indexBuffer = GetIBIndices(lib->indexBuffers[lib->iBuffer]) + startIndx;

	VertexBufferMemory *vbMem = lib->vertexBuffers[lib->vBuffer];

	nVerts = ClampRange(startVtx, nVerts, vbMem->nVerts);
	nIndx = ClampRange(startIndx, nIndx, GetIBNumIndices(lib->indexBuffers[lib->iBuffer]));
	if(!nVerts || !nIndx)
		return;

	struct MaggieTransVertex *transVtx = vbMem->transVerts;
	struct MaggieTransVertex *screenVtx = vbMem->screenVerts;
	UBYTE *clipCodes = vbMem->clipCodes;

	int clipRes = ClassifyClipCodes(TransformClipProjectBuffer(vbMem, startVtx, nVerts, lib));
#if PROFILE
	if(clipRes == CLIPPED_OUT)
		lib->profile.clipOut++;
	else if(clipRes == CLIPPED_IN)
		lib->profile.clipIn++;
	else if(clipRes == CLIPPED_PARTIAL)
		lib->profile.clipPartial++;
#endif

	if(clipRes == CLIPPED_OUT)
	{
#if PROFILE
		lib->profile.draw += GetClocks() - drawStart;
#endif
		return;
	}

	if(lib->drawMode & MAG_DRAWMODE_LIGHTING)
	{
		LightBuffer(vbMem, startVtx, nVerts, lib);
	}

	TexGenBuffer(vbMem, startVtx, nVerts, lib);

	BeginDrawBatch(lib);

	ProjectAttributes(&screenVtx[startVtx], &transVtx[startVtx], &clipCodes[startVtx], nVerts, lib);

	if(clipRes == CLIPPED_IN)
	{
		int indxPos = 0;
		while(indxPos < nIndx)
		{
			int nPolyVerts = 0;
			for(int i = indxPos; i < nIndx; ++i)
			{
				if(indexBuffer[i] == 0xffff)
					break;

				nPolyVerts++;
			}
			if(nPolyVerts >= 3)
			{
				DrawIndexedPolygon(screenVtx, &indexBuffer[indxPos], nPolyVerts, lib);
			}
			indxPos += nPolyVerts + 1;
		}
	}
	if(clipRes == CLIPPED_PARTIAL)
	{
		int indxPos = 0;

		while(indxPos < nIndx)
		{
			int clippedAll = ~0;
			int clippedAny = 0;
			int nPolyVerts = 0;
			for(int i = indxPos; i < nIndx; ++i)
			{
				if(indexBuffer[i] == 0xffff)
				{
					break;
				}
				nPolyVerts++;
				clippedAll &= clipCodes[indexBuffer[i]];
				clippedAny |= clipCodes[indexBuffer[i]];
			}
			if(clippedAll || (nPolyVerts < 3))
			{
				indxPos += nPolyVerts + 1;
				continue;
			}
			UWORD *polyIndx = &indexBuffer[indxPos];
			indxPos += nPolyVerts + 1;
			if(clippedAny && NeedsClipping(transVtx, polyIndx, nPolyVerts, clippedAny, lib))
			{
				for(int i = 0; i < nPolyVerts; ++i)
				{
					clippedPoly[i] = transVtx[polyIndx[i]];
				}
				nPolyVerts = ClipPolygon(clippedPoly, nPolyVerts, clippedAny);
				if(nPolyVerts > 2)
				{
					NormaliseClippedVertexBuffer(clippedPoly, nPolyVerts, lib);
					DrawPolygon(clippedPoly, nPolyVerts, lib);
				}
			}
			else
			{
				// Also the guard band's path: no near/far bit on any vertex, so all were projected.
				DrawIndexedPolygon(screenVtx, polyIndx, nPolyVerts, lib);
			}
		}
	}
#if PROFILE
	lib->profile.draw += GetClocks() - drawStart;
#endif
}

/*****************************************************************************/

void magDrawLinearSpan(REG(a0, struct SpanPosition *start), REG(a1, struct SpanPosition *end), REG(a6, MaggieBase *lib))
{
	if(CanDraw(lib, 0, 0))
		SetupHW(lib);
}

/*****************************************************************************/

void magDrawSpan(REG(a0, struct MaggieClippedVertex *start), REG(a1, struct MaggieClippedVertex *end), REG(a6, MaggieBase *lib))
{
	if(CanDraw(lib, 0, 0))
		SetupHW(lib);
}

/*****************************************************************************/

static void ExpandSpriteBuffer(struct MaggieTransVertex *dest, struct MaggieSpriteVertex *srcVtx, int nSprites, float spriteSize, MaggieBase *lib)
{
	for(int i = 0; i < nSprites; ++i)
	{
		vec3 p0 = srcVtx[i].pos; p0.x += spriteSize; p0.y += spriteSize;
		vec3 p1 = srcVtx[i].pos; p1.x += spriteSize; p1.y -= spriteSize;
		vec3 p2 = srcVtx[i].pos; p2.x -= spriteSize; p2.y -= spriteSize;
		vec3 p3 = srcVtx[i].pos; p3.x -= spriteSize; p3.y += spriteSize;
		vec3_tformh(&dest[i * 4 + 0].pos, &lib->perspectiveMatrix, &p0, 1.0f);
		dest[i * 4 + 0].tex[0].u = 0.0f * 256.0f * 65536.0f;
		dest[i * 4 + 0].tex[0].v = 0.0f * 256.0f * 65536.0f;
		dest[i * 4 + 0].tex[0].w = 1.0f;
		dest[i * 4 + 0].colour = srcVtx[i].colour;
		vec3_tformh(&dest[i * 4 + 1].pos, &lib->perspectiveMatrix, &p1, 1.0f);
		dest[i * 4 + 1].tex[0].u = 0.0f * 256.0f * 65536.0f;
		dest[i * 4 + 1].tex[0].v = 1.0f * 256.0f * 65536.0f;
		dest[i * 4 + 1].tex[0].w = 1.0f;
		dest[i * 4 + 1].colour = srcVtx[i].colour;
		vec3_tformh(&dest[i * 4 + 2].pos, &lib->perspectiveMatrix, &p2, 1.0f);
		dest[i * 4 + 2].tex[0].u = 1.0f * 256.0f * 65536.0f;
		dest[i * 4 + 2].tex[0].v = 1.0f * 256.0f * 65536.0f;
		dest[i * 4 + 2].tex[0].w = 1.0f;
		dest[i * 4 + 2].colour = srcVtx[i].colour;
		vec3_tformh(&dest[i * 4 + 3].pos, &lib->perspectiveMatrix, &p3, 1.0f);
		dest[i * 4 + 3].tex[0].u = 1.0f * 256.0f * 65536.0f;
		dest[i * 4 + 3].tex[0].v = 0.0f * 256.0f * 65536.0f;
		dest[i * 4 + 3].tex[0].w = 1.0f;
		dest[i * 4 + 3].colour = srcVtx[i].colour;
	}
}

/*****************************************************************************/

// ComputeClipCodes counts in a UWORD and the scratch buffers hold 65536 vertices.
#define SPRITE_BATCH 16383

static void DrawExpandedSprites(int nSprites, MaggieBase *lib)
{
	int clipRes = ComputeClipCodes(transClipCodesUP, transVtxBufferUP, nSprites * 4);
#if PROFILE
	if(clipRes == CLIPPED_OUT)
		lib->profile.clipOut++;
	else if(clipRes == CLIPPED_IN)
		lib->profile.clipIn++;
	else if(clipRes == CLIPPED_PARTIAL)
		lib->profile.clipPartial++;
#endif

	if(clipRes == CLIPPED_OUT)
	{
		return;
	}
	BeginDrawBatch(lib);

	if(clipRes == CLIPPED_IN)
	{
		NormaliseClippedVertexBuffer(transVtxBufferUP, nSprites * 4, lib);
		for(int i = 0; i < nSprites; ++i)
		{
			DrawPolygon(&transVtxBufferUP[i * 4], 4, lib);
		}
	}
	else
	{
		for(int i = 0; i < nSprites; ++i)
		{
			const UBYTE *codes = &transClipCodesUP[i * 4];
			if(codes[0] & codes[1] & codes[2] & codes[3])
				continue;
			clippedPoly[0] = transVtxBufferUP[i * 4 + 0];
			clippedPoly[1] = transVtxBufferUP[i * 4 + 1];
			clippedPoly[2] = transVtxBufferUP[i * 4 + 2];
			clippedPoly[3] = transVtxBufferUP[i * 4 + 3];
			int nClippedVerts = ClipPolygon(clippedPoly, 4, codes[0] | codes[1] | codes[2] | codes[3]);
			if(nClippedVerts > 2)
			{
				NormaliseClippedVertexBuffer(clippedPoly, nClippedVerts, lib);
				DrawPolygon(clippedPoly, nClippedVerts, lib);
			}
		}
	}
}

/*****************************************************************************/

void magDrawSprites(REG(d0, UWORD startVtx), REG(d1, UWORD nSprites), REG(fp0, float spriteSize), REG(a6, MaggieBase *lib))
{
	if(!CanDraw(lib, 1, 0))
		return;

#if PROFILE
	ULONG drawStart = GetClocks();
#endif
	lib->sourceIsPoly = 0;			// sprite quads: one intensity per sprite, always flat.
	VertexBufferMemory *vbMem = lib->vertexBuffers[lib->vBuffer];
	nSprites = ClampRange(startVtx, nSprites, vbMem->nVerts);
	for(int done = 0; done < nSprites; done += SPRITE_BATCH)
	{
		int batch = nSprites - done < SPRITE_BATCH ? nSprites - done : SPRITE_BATCH;
		TransformToSpriteBuffer(spriteBufferUP, &vbMem->positions[startVtx + done], &vbMem->colours[startVtx + done], batch, lib);
		ExpandSpriteBuffer(transVtxBufferUP, spriteBufferUP, batch, spriteSize * 0.5f, lib);
		DrawExpandedSprites(batch, lib);
	}
#if PROFILE
	lib->profile.draw += GetClocks() - drawStart;
#endif
}

/*****************************************************************************/

void magDrawSpritesUP(REG(a0, struct MaggieSpriteVertex *vtx), REG(d0, UWORD nSprites), REG(fp0, float spriteSize), REG(a6, MaggieBase *lib))
{
	if(!CanDraw(lib, 0, 0))
		return;

#if PROFILE
	ULONG drawStart = GetClocks();
#endif
	lib->sourceIsPoly = 0;			// sprite quads: always flat.
	for(int done = 0; done < nSprites; done += SPRITE_BATCH)
	{
		int batch = nSprites - done < SPRITE_BATCH ? nSprites - done : SPRITE_BATCH;
		TransformSpriteBuffer(spriteBufferUP, &vtx[done], batch, lib);
		ExpandSpriteBuffer(transVtxBufferUP, spriteBufferUP, batch, spriteSize * 0.5f, lib);
		DrawExpandedSprites(batch, lib);
	}
#if PROFILE
	lib->profile.draw += GetClocks() - drawStart;
#endif
}

/*****************************************************************************/
