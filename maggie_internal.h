#ifndef MAGGIE_INTERNAL_H_INCLUDED
#define MAGGIE_INTERNAL_H_INCLUDED

/*****************************************************************************/
#include <stdint.h>
#include <exec/types.h>
#include <proto/exec.h>
#include <exec/semaphores.h>
#include <graphics/gfxbase.h>

#include "maggie_vertex.h"
#include "maggie_vec.h"
#include "maggie_flags.h"

/*****************************************************************************/

#define MAGGIE_MAX_XRES	1920
#define MAGGIE_MAX_YRES	1080

#define SWIZZLE_BOTTOM_BIT 0

// Boundary the texture data - not the magTexture header - is aligned to. The pointer the
// chipset is given is GetTextureData(), so this is the alignment that actually reaches it.
// Was effectively 32, which left every base at 32 mod 256.
//   make static TEXTURE_DATA_ALIGN=64      sweep it without editing the header
#ifndef TEXTURE_DATA_ALIGN
#define TEXTURE_DATA_ALIGN 256
#endif

_Static_assert(TEXTURE_DATA_ALIGN >= 32, "texture data alignment must be at least 32");
_Static_assert((TEXTURE_DATA_ALIGN & (TEXTURE_DATA_ALIGN - 1)) == 0,
				"texture data alignment must be a power of two");

/*****************************************************************************/

#define PIXEL_RUN 16
#define PIXEL_RUNSHIFT 4

#ifndef PROFILE
# define PROFILE 0
#endif

// PROFILE=1 is the coarse split: Frame / Clear / Spans (raster) / Setup (magDraw* minus the raster) with its Trans/TexGen/Light components, plus per-primitive averages.
// PROFILE=2 adds the per-edge timer, which nearly doubles DrawEdge - keep it off when you care about the raster-vs-setup split.
#define PROFILE_EDGES (PROFILE >= 2)

/*****************************************************************************/

#define REG(a,v) v __asm(#a)

/*****************************************************************************/

#define MAX_VERTEX_BUFFERS 10240
#define MAX_INDEX_BUFFERS 10240
#define MAX_TEXTURES 10240

/*****************************************************************************/

#define IMM_MODE_MAGGIE_VERTS 1023

/*****************************************************************************/

// One scanline of the edge table: one 32-byte layout for every draw mode, the optional fields (z, oow, iRight) at the tail in the order the span renderers read them.
// Mirrored by STRUCTURE EPos in raster/raster_structs.i, which a _Static_assert in maggie_draw.c pins to this layout.

typedef struct
{
	float xPosLeft;
	float xPosRight;
	float iLeft;
	float uLeft;			// u, or u/w in the perspective modes
	float vLeft;
	float zLeft;			// MAG_DRAWMODE_DEPTHBUFFER only
	float oowLeft;			// perspective only
	float iRight;			// the …Poly span renderers only
} magEdgePos;

/*****************************************************************************/

typedef struct
{
	float oowDDA;
	float uowDDA;
	float vowDDA;
	float zDDA;
	float iDDA;
	// MAG_DRAWMODE_PERPIXEL_MAPPING only, written per primitive by MaggieSetupDivide.
	// The divide core takes numerators and divides them per pixel, so what the raster
	// stores is oow = oowScale * (1/w) and uow = uowScale * (u/w) + uowBias * (1/w).
	float oowScale;
	float uowScale;			// the same scale serves v; only the bias differs
	float uowBias;
	float vowBias;
	float uvConvBias;		// 2^31: u and v are converted as unsigned; 0 with clamp: signed
	ULONG uvConvFix;		// the same value as an integer, added back after the conversion
} magGradients;

/*****************************************************************************/

// Maggie's own performance counters, a separate register block from MaggieRegs. Free-running memory-fetch counts, except pixels, which counts pixels STARTED - it includes pixels later killed by depth fail or alpha discard.
// Read-only to the library, and sampled once per frame by magBeginScene/magEndScene under PROFILE so the overlay can report fetches per pixel.

typedef struct
{
	ULONG texReads;			/* 0xdff300 | texture memory fetches */
	ULONG depthReads;		/* 0xdff304 | depth buffer memory fetches */
	ULONG screenReads;		/* 0xdff308 | screen dest memory fetches */
	ULONG pixels;			/* 0xdff30c | pixels started */
} MaggiePerfRegs;

#define maggiePerf (*(volatile MaggiePerfRegs *)0xdff300)

/*****************************************************************************/

typedef struct
{
	int type;
	vec3 pos;
	vec3 dir;
	ULONG colour;
	float attenuation;
	float phi;
} magLight;

/*****************************************************************************/

typedef struct
{
	int x0;
	int y0;
	int x1;
	int y1;
} ScissorRect;

/*****************************************************************************/

struct MaggieBase;
typedef struct MaggieBase MaggieBase;

/*****************************************************************************/

// The register state of one software run: start values, per-pixel deltas, and the destinations the chipset advances.
typedef struct
{
	UBYTE *dst;
	UWORD *zDst;
	ULONG u, v;
	LONG du, dv;
	ULONG z;
	LONG dz;
	UWORD light;
	WORD dLight;
} SoftRun;

// No Maggie: the per-batch state SetupHW keeps instead of writing registers. Mirrored by SSt in raster/raster_structs.i.
typedef struct
{
	const UBYTE *texture;			// RGBA8888, top level
	UWORD texSize;					// log2 of the texture width
	UWORD clamp;
	ULONG lightRGBA;
	UWORD lightVec[4];				// lightRGBA's R, G, B plus one, then 1: the second pmul88 in raster/raster_soft_run.inc
	UWORD mipMax;					// levels below the top that a run may pick, 0 without MAG_DRAWMODE_MIPMAP
	UWORD mipSize;					// the texSize mip[] was built for, so SetupSoft can tell when to rebuild it
	const UBYTE *mip[6];			// each level's texels, mip[0] being the top
	UWORD flatVec[4];				// a flat-lit primitive's ((intensity >> 8) + 1) * (lightC + 1) >> 8 per channel: the one pmul88 of the …Const spans
} SoftState;

/*****************************************************************************/

// Per-batch bound rasterizer entry points, resolved once per magDraw* call from drawMode.

typedef void (*magDrawLineFunc)(void *edge __asm("a0"),
				const struct MaggieTransVertex *v0 __asm("a1"),
				const struct MaggieTransVertex *v1 __asm("a2"),
				float corrFactor __asm("fp0"),
				float preStep0 __asm("fp1"),
				int lineLen __asm("d0"));

typedef void (*magScanFunc)(int ymin __asm("d0"), int ymax __asm("d1"), MaggieBase *lib __asm("a6"));

/*****************************************************************************/

typedef struct
{
	WORD x, y, z; // 8:8 fixed point
} MaggieNormal;

/*****************************************************************************/

typedef struct
{
	UWORD nVerts;
	ULONG memSize;
	vec3 *positions;
	MaggieNormal *normals;
	struct MaggieTexCoord *uvs;
	ULONG *colours;
	UBYTE *clipCodes;
	struct MaggieTransVertex *transVerts;	// clip space, the clipper's input
	struct MaggieTransVertex *screenVerts;	// projected, valid where the clip code has no CLIP_NEARFAR bit
} VertexBufferMemory;

/*****************************************************************************/

typedef struct
{
	ULONG texSize;
	ULONG memSize;
	UWORD mipMaps;					// bit n set once the 2^n level is uploaded
	UWORD format;
	UBYTE *allocPtr;
	UBYTE alignmentPadding[32 - (sizeof(ULONG) * 3 + sizeof(UWORD) * 2)];
	UBYTE data[];
} magTexture;

/*****************************************************************************/

struct MaggieBase
{
	struct Library lib;
	struct ExecBase *sysBase;
	int segList;
	int initialised;
	int hasMaggie;

	/*******************/

	struct GfxBase *gfxBase;

	/*******************/

	struct SignalSemaphore lock;

	/*******************/

	UWORD xres;
	UWORD yres;
	APTR screen;
	UWORD *depthBuffer;

	/*******************/

	ULONG clearColour;
	UWORD clearDepth;

	/*******************/

	// The bound texture's size code, as the chipset counts it: 0 = 32x32 up to 5 = 1024x1024.
	UWORD mipSizeCode;
	// MAG_DRAWMODE_MIPMAP with the divide core: the per-primitive constant the raster adds to a span's float bit pattern to get the mip level at oow full scale. Reuses a dead APTR, so no hardcoded MB_ offset moves.
	LONG mipLevelT;

	/*******************/

	UWORD drawMode;
	UWORD mipPerPixel;			// nonzero when the span renderer has to write $dff248; reuses a dead UWORD

	/*******************/

	ULONG colour;

	/*******************/

	mat4 worldMatrix;
	mat4 viewMatrix;
	mat4 perspectiveMatrix;

	mat4 modelViewProj;
	mat4 modelView;
	int dirtyMatrix;

	/*******************/

	ScissorRect scissor;
	magEdgePos magEdge[MAGGIE_MAX_YRES];

	// Per-polygon fan-sum gradients, read by the rasterizers via GetGradientsPtr. Kept right after magEdge so the hardcoded asm offsets ahead of it stay put; guarded by _Static_assert in maggie_draw.c.
	magGradients gradients;

	/*******************/

	int vBuffer;
	int iBuffer;
	int txtrIndex;

	/*******************/

	int nIModeVtx;
	UWORD immModeVtx;
	struct MaggieVertex ImmVtx;

	UWORD upVertexBuffer;
	UWORD upIndexBuffer;

	/*******************/

	VertexBufferMemory *vertexBuffers[MAX_VERTEX_BUFFERS];
	ULONG *indexBuffers[MAX_INDEX_BUFFERS];
	magTexture *textures[MAX_TEXTURES];

	/*******************/

	magLight lights[MAG_MAX_LIGHTS];

	/*******************/

	// Per-primitive scratch shared with MaggieSetupTri/MaggieSetupPoly, whose MB_* offsets in raster/raster_structs.i must stay in lockstep (guarded by _Static_assert in maggie_draw.c).
	// These sit AHEAD of the PROFILE block deliberately: everything below it moves when PROFILE is defined.
	float cullSign;					// -1.0f for MAG_DRAWMODE_CULL_CCW, else 1.0f
	int primMinY;					// screen-y span of the primitive in flight
	int primMaxY;

	/*******************/

#if PROFILE
	struct
	{
		ULONG nLinePixels;		// PROFILE_EDGES only
		ULONG lines;			// PROFILE_EDGES only
		ULONG spans;			// the raster itself
		ULONG trans;
		ULONG frame;
		ULONG clear;
		ULONG light;
		ULONG draw;				// the whole magDraw* window: setup AND spans
		ULONG texgen;
		ULONG prims;			// primitives that reached the raster

		ULONG clipOut;
		ULONG clipIn;
		ULONG clipPartial;

		// Per-primitive, unlike the three batch counters above. clipPrims went to ClipPolygon; guardPrims had a clip code but the guard band absorbed it, so clipPrims + guardPrims is what a build without the band would have clipped.
		ULONG clipPrims;
		ULONG guardPrims;

		// The software path's work, counted from the edge table before each span call: pixels covered and rows that had any.
		ULONG softPixels;
		ULONG softRows;

		// Setup's per-primitive parts: the setup asm (culled primitives included) and the edge walks.
		ULONG primSetup;
		ULONG primEdges;

		// Per magDraw* call: how many reached BeginDrawBatch, the time spent in it, and the *UP calls' copies into scratch buffers.
		ULONG drawCalls;
		ULONG batchSetup;
		ULONG upCopy;

		// Maggie's hardware counters: magStart is the frame-start snapshot, magDelta what the chipset did during the frame. Deltas are formed with unsigned
		// subtraction, so a free-running counter that wraps mid-frame still reads correctly. All zero means the counters are not wired up in this core.
		MaggiePerfRegs magStart;
		MaggiePerfRegs magDelta;

		ULONG count;
	} profile;
#endif
	APTR dummyTextureData;

	// The primitive in flight came from magDrawIndexedPolygons: >3 verts means non-planar intensity, which the fan-sum gradient can't represent, so it needs the …Poly rasterizer. Everything else is planar -> flat path.
	int sourceIsPoly;

	/*******************/

	// Per-batch draw state, resolved once per magDraw* call by BeginDrawBatch(). Kept at the end of the struct: the asm hardcodes MaggieBase offsets up to and including gradients, so nothing may be inserted ahead of it.
	// An edge's direction picks its walker, and the cull winding decides which column that is (see BeginDrawBatch): the left walker writes the left column's attributes, the right one only xPosRight (plus iRight for a polygon source). Both start at magEdge itself.
	magDrawLineFunc edgeFuncDown;	// used when vtx0.y <= vtx1.y
	magDrawLineFunc edgeFuncUp;		// used when vtx0.y >  vtx1.y
	magScanFunc scanFunc;			// span renderer for the primitive in flight
	magScanFunc scanFuncFlat;		// planar-intensity span renderer
	magScanFunc scanFuncPoly;		// per-scanline-intensity span renderer
	int perPixelMapping;			// the divide core is in use, so each primitive also needs MaggieSetupDivide

	// No Maggie: what SetupHW would have written to the registers, for the span renderers in maggie_softspan.c.
	SoftState soft;
	magScanFunc scanFuncConst;		// flat-lit primitives: no intensity in the edge walk, the row setup or the pixel loop (the software path only)
	magDrawLineFunc edgeFuncDownLit, edgeFuncUpLit;		// the batch's walker pair, and the one without intensity, swapped into edgeFuncDown/Up per primitive
	magDrawLineFunc edgeFuncDownFlat, edgeFuncUpFlat;
	int twoOperandFPU;				// V2 core: run the …V2 asm, assembled from the same source by fpu2op.awk
	int hasDivCore;					// Maggie with the per-pixel divide core (core release DIVCORE_MIN_RELEASE or later)
	int newFPU;						// core release NEWFPU_MIN_RELEASE or later: run the …V12 asm, re-encoded from the same source by fpu12.py
};

/*****************************************************************************/

typedef struct
{
	APTR	texture;			/*  0 | 32bit texture source */
	APTR	pixDest;			/*  4 | 32bit Destination Screen Addr */
	APTR 	depthDest;			/*  8 | 32bit ZBuffer Addr */
	UWORD	unused0;			/* 12 */
	UWORD	startLength;		/* 14 | 16bit LEN and START */
	UWORD	texSize;			/* 16 | 16bit MIP texture size (10=1024/9=512/8=256/7=128/6=64) */
	UWORD	mode;				/* 18 | 16bit MODE (Bit0=Bilienar) (Bit1=Zbuffer) (Bit2=16bit output) */
	UWORD	unused1;			/* 20 */
	UWORD	modulo;				/* 22 | 16bit Destination Step */
	// Second-order per-pixel delta registers (Maggie_uDeltaDelta/Maggie_vDeltaDelta in raster/raster_structs.i). The library has never written these, so they held
	// whatever was last in them; if the chipset adds them per pixel then the effective dU/dV drift across every span away from the values the raster wrote.
	ULONG	uDeltaDelta;		/* 24 */
	ULONG	vDeltaDelta;		/* 28 */
	ULONG	uCoord;				/* 32 | 32bit U (8:24 normalised) */
	ULONG	vCoord;				/* 36 | 32bit V (8:24 normalised) */
	LONG	uDelta;				/* 40 | 32bit dU (8:24 normalised) */
	LONG	vDelta;				/* 44 | 32bit dV (8:24 normalised) */
	UWORD	light;				/* 48 | 16bit Light Ll (8:8) */
	WORD	lightDelta;			/* 50 | 16bit Light dLl (8:8) */
	ULONG	lightRGBA;			/* 52 | 32bit Light color (ARGB) */
	ULONG	depthStart;			/* 56 | 32bit Z (16:16) */
	LONG	depthDelta;			/* 58 | 32bit Delta (16:16) */
} __attribute__((packed)) MaggieRegs;

/*****************************************************************************/

// Bits in the chipset's own mode register (MaggieRegs.mode, $dff262) and in texSize.
//
// These are NOT the library's MAG_DRAWMODE_* flags and are assigned independently of them:
// depthbuffer and bilinear are swapped between the two words, and PERPIXEL happens to hold the
// same value as MAG_DRAWMODE_PERPIXEL_MAPPING by coincidence. So never pass a draw mode straight
// through to the register - SetupHW translates, bit by bit, and is the only place that should.
//
// Named after what the register layout above documents where it does (bilinear, zbuffer, 16-bit
// output) and after the driving draw-mode flag where nothing in the tree records the effect
// (DEPTH_MASK, whose bit is written but documented nowhere).

#define MAGGIE_MODE_BILINEAR		0x0001		// bit 0
#define MAGGIE_MODE_ZBUFFER			0x0002		// bit 1
#define MAGGIE_MODE_16BIT			0x0004		// bit 2, 16-bit output
#define MAGGIE_MODE_DEPTH_MASK		0x0008		// bit 3
#define MAGGIE_MODE_BLEND_ADD		0x0040		// bit 6
#define MAGGIE_MODE_BLEND_MUL		0x0080		// bit 7
#define MAGGIE_MODE_CLAMP			0x0100		// bit 8, clamps both u and v
#define MAGGIE_MODE_PERPIXEL		0x0400		// bit 10, the divide core

#define MAGGIE_TEXSIZE_MIPMAP		0x0010		// bit 4 of texSize: chipset picks the level

/*****************************************************************************/

// The divide core's three extra registers sit BELOW the block above, at $dff240,
// $dff244 and $dff248 against its $dff250 base, so the raster reaches them as
// Maggie_oow(a0) / Maggie_oowDelta(a0) / Maggie_mipTop(a0) with negative
// displacements (raster/raster_structs.i).
// In MAG_DRAWMODE_PERPIXEL_MAPPING uCoord/vCoord/uDelta/vDelta stop being texture
// coordinates and carry the u/w and v/w numerators instead; the core divides them by
// oow per pixel and produces the coordinate itself.

typedef struct
{
	ULONG	oow;				/* $dff240 | 32bit 1/w, full scale at the primitive's nearest point */
	LONG	oowDelta;			/* $dff244 | 32bit d(1/w), two's complement */
	UWORD	mipTop;				/* $dff248 | 4bit mip SIZE CODE where oow is at full scale, per span */
} __attribute__((packed)) MaggieDivRegs;

extern volatile MaggieDivRegs maggieDivRegs;

/*****************************************************************************/

extern volatile MaggieRegs maggieRegs;

/*****************************************************************************/
/* This is the "public section". Internal prototypes that'll go into headers */
/*****************************************************************************/

// These are reset on EndDraw.
void magSetScreenMemory(REG(a0, APTR *pixels), REG(d0, UWORD xres), REG(d1, UWORD yres), REG(a6, MaggieBase *lib));
void magSetTexture(REG(d0, UWORD unit), REG(d1, UWORD txtr), REG(a6, MaggieBase *lib));
void magSetDrawMode(REG(d0, UWORD mode), REG(a6, MaggieBase *lib));
void magSetRGB(REG(d0, ULONG rgb), REG(a6, MaggieBase *lib));

/*****************************************************************************/

UWORD *magGetDepthBuffer(REG(a6, MaggieBase *lib)); // This is the live depth buffer!

/*****************************************************************************/
/*****************************************************************************/

// These are reset on EndDraw.
void magSetWorldMatrix(REG(a0, float *matrix), REG(a6, MaggieBase *lib));
void magSetViewMatrix(REG(a0, float *matrix), REG(a6, MaggieBase *lib));
void magSetPerspectiveMatrix(REG(a0, float *matrix), REG(a6, MaggieBase *lib));
void magScissor(REG(d0, UWORD x0), REG(d1, UWORD y0), REG(d2, UWORD x1), REG(d3, UWORD x2), REG(a6, MaggieBase *lib));

/*****************************************************************************/

// Calls OwnBlitter/DisownBlitter
void magDrawTrianglesUP(REG(a0, struct MaggieVertex *vtx), REG(d0, UWORD nVerts), REG(a6, MaggieBase *lib));
void magDrawIndexedTrianglesUP(REG(a0, struct MaggieVertex *vtx), REG(d0, UWORD nVerts), REG(a1, UWORD *indx), REG(d1, UWORD nIndx), REG(a6, MaggieBase *lib));
void magDrawIndexedPolygonsUP(REG(a0, struct MaggieVertex *vtx), REG(d0, UWORD nVerts), REG(a1, UWORD *indx), REG(d1, UWORD nIndx), REG(a6, MaggieBase *lib));
// TODO : Clipped / screenspace path

/*****************************************************************************/

void magSetVertexBuffer(REG(d0, WORD vBuffer), REG(a6, MaggieBase *lib));
void magSetIndexBuffer(REG(d0, WORD iBuffer), REG(a6, MaggieBase *lib));

/*****************************************************************************/

// Calls OwnBlitter/DisownBlitter
void magDrawTriangles(REG(d0, UWORD startVtx), REG(d1, UWORD nVerts), REG(a6, MaggieBase *lib));
void magDrawIndexedTriangles(REG(d0, UWORD firstVtx), REG(d1, UWORD nVerts), REG(d2, UWORD startIndx), REG(d3, UWORD nIndx), REG(a6, MaggieBase *lib));
void magDrawIndexedPolygons(REG(d0, UWORD firstVtx), REG(d1, UWORD nVerts), REG(d2, UWORD startIndx), REG(d3, UWORD nIndx), REG(a6, MaggieBase *lib));
// TODO : fast partial draw path.

/*****************************************************************************/

void magDrawLinearSpan(REG(a0, struct SpanPosition *start), REG(a1, struct SpanPosition *end), REG(a6, MaggieBase *lib));
void magDrawSpan(REG(a0, struct MaggieClippedVertex *start), REG(a1, struct MaggieClippedVertex *end), REG(a6, MaggieBase *lib));

/*****************************************************************************/

void magDrawSprites(REG(d0, UWORD startVtx), REG(d1, UWORD nSprites), REG(fp0, float spriteSize), REG(a6, MaggieBase *lib));
void magDrawSpritesUP(REG(a0, struct MaggieSpriteVertex *vtx), REG(d0, UWORD nSprites), REG(fp0, float spriteSize), REG(a6, MaggieBase *lib));

/*****************************************************************************/
// All Buffers/textures are GLOBAL, and must be freed at exit.
/*****************************************************************************/
// vertex buffers.

UWORD magAllocateVertexBuffer(REG(d0, UWORD nVerts), REG(a6, MaggieBase *lib));
void magUploadVertexBuffer(REG(d0, UWORD vBuffer), REG(a0, struct MaggieVertex *vtx), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));
void magFreeVertexBuffer(REG(d0, UWORD vBuffer), REG(a6, MaggieBase *lib));

/*****************************************************************************/
// Upload individual vertex attributes. The start and counts are in vertices.
void magUploadVertexPositions(REG(d0, UWORD vBuffer), REG(a0, vec3 *vtx), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));
void magUploadVertexNormals(REG(d0, UWORD vBuffer), REG(a0, vec3 *normals), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));
void magUploadVertexNormalsPacked(REG(d0, UWORD vBuffer), REG(a0, signed char *vtx), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));
void magUploadVertexTexCoords2(REG(d0, UWORD vBuffer), REG(a0, vec2 *texCoords), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));
void magUploadVertexTexCoords3(REG(d0, UWORD vBuffer), REG(a0, vec3 *texCoords), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));
void magUploadVertexColours(REG(d0, UWORD vBuffer), REG(a0, ULONG *vtx), REG(d1, UWORD startVtx), REG(d2, UWORD nVerts), REG(a6, MaggieBase *lib));

/*****************************************************************************/
// index buffers

UWORD magAllocateIndexBuffer(REG(d0, UWORD nIndx), REG(a6, MaggieBase *lib));
void magUploadIndexBuffer(REG(d0, UWORD iBuffer), REG(a0, UWORD *indx), REG(d1, UWORD startIndx), REG(d2, UWORD nIndx), REG(a6, MaggieBase *lib));
void magFreeIndexBuffer(REG(d0, UWORD iBuffer), REG(a6, MaggieBase *lib));

/*****************************************************************************/

// Allocate texture
UWORD magAllocateTexture(REG(d0, UWORD size), REG(a6, MaggieBase *lib));
void magUploadTexture(REG(d0, UWORD txtr), REG(d1, UWORD mipmap), REG(a0, APTR data), REG(d2, UWORD format), REG(a6, MaggieBase *lib));
void magFreeTexture(REG(d0, UWORD txtr), REG(a6, MaggieBase *lib));

/*****************************************************************************/

// Library semaphore Lock. May reset _all_ state.
void magBeginScene(REG(a6, MaggieBase *lib));
void magEndScene(REG(a6, MaggieBase *lib));

/*****************************************************************************/

// Immediate mode, or "slow mode"..
// Calls OwnBlitter/DisownBlitter.
void magBegin(REG(a6, MaggieBase *lib));
void magEnd(REG(a6, MaggieBase *lib));

void magVertex(REG(fp0, float x), REG(fp1, float y), REG(fp2, float z), REG(a6, MaggieBase *lib));
void magNormal(REG(fp0, float x), REG(fp1, float y), REG(fp2, float z), REG(a6, MaggieBase *lib));
void magTexCoord(REG(d0, UWORD texReg), REG(fp0, float u), REG(fp1, float v), REG(a6, MaggieBase *lib));
void magTexCoord3(REG(d0, UWORD texReg), REG(fp0, float u), REG(fp1, float v), REG(fp2, float w), REG(a6, MaggieBase *lib));
void magColour(REG(d0, ULONG col), REG(a6, MaggieBase *lib));

/*****************************************************************************/

void magClear(REG(d0, UWORD buffers), REG(a6, MaggieBase *lib));
void magClearColour(REG(d0, ULONG colour), REG(a6, MaggieBase *lib));
void magClearDepth(REG(d0, UWORD depth), REG(a6, MaggieBase *lib));

/*****************************************************************************/

void magSetLightType(REG(d0, UWORD light), REG(d1, UWORD type), REG(a6, MaggieBase *lib));
void magSetLightPosition(REG(d0, UWORD light), REG(fp0, float x), REG(fp1, float y), REG(fp2, float z), REG(a6, MaggieBase *lib));
void magSetLightDirection(REG(d0, UWORD light), REG(fp0, float x), REG(fp1, float y), REG(fp2, float z), REG(a6, MaggieBase *lib));
void magSetLightCone(REG(d0, UWORD light), REG(fp0, float phi), REG(a6, MaggieBase *lib));
void magSetLightAttenuation(REG(d0, UWORD light), REG(fp0, float attenuation), REG(a6, MaggieBase *lib));
void magSetLightColour(REG(d0, UWORD light), REG(d1, ULONG colour), REG(a6, MaggieBase *lib));

/*****************************************************************************/

// Private functions

ULONG GetTextureMipMapSize(UWORD format, UWORD texSize);
ULONG GetTextureSize(UWORD format, UWORD texSize);
ULONG GetTexturePixelWidth(UWORD texSize);
ULONG GetTexturePixelHeight(UWORD texSize);
ULONG GetTextureMipMapOffset(UWORD format, UWORD topLevel, UWORD mipmap);

/*****************************************************************************/

void CompressRGB(UBYTE *dst, UBYTE *src, int width, int height, int pixelSize, int quality, MaggieBase *lib);
void DeCompressDXT1(UBYTE *dst, UBYTE *src, int width, int height, MaggieBase *lib);
void SwizzleDXT1Texture(APTR data, int xres, int yres);

/*****************************************************************************/

// Returns the OR of the batch's clip codes in bits 0-7 and the AND in bits 8-15.
ULONG TransformClipProjectBuffer(VertexBufferMemory *vbMem, int startVtx, int nVerts, MaggieBase *lib);
ULONG TransformClipProject(struct MaggieTransVertex *clipDst __asm("a0"),
				struct MaggieTransVertex *screenDst __asm("a1"),
				const vec3 *src __asm("a2"),
				UBYTE *clipCodes __asm("a3"),
				const mat4 *mvp __asm("a4"),
				int nVerts __asm("d0"),
				float scaleX __asm("fp0"),
				float scaleY __asm("fp1"));
ULONG TransformClipProjectV2(struct MaggieTransVertex *clipDst __asm("a0"),
				struct MaggieTransVertex *screenDst __asm("a1"),
				const vec3 *src __asm("a2"),
				UBYTE *clipCodes __asm("a3"),
				const mat4 *mvp __asm("a4"),
				int nVerts __asm("d0"),
				float scaleX __asm("fp0"),
				float scaleY __asm("fp1"));
ULONG TransformClipProjectV12(struct MaggieTransVertex *clipDst __asm("a0"),
				struct MaggieTransVertex *screenDst __asm("a1"),
				const vec3 *src __asm("a2"),
				UBYTE *clipCodes __asm("a3"),
				const mat4 *mvp __asm("a4"),
				int nVerts __asm("d0"),
				float scaleX __asm("fp0"),
				float scaleY __asm("fp1"));
void TexGenBuffer(VertexBufferMemory *src, int startIndex, int nVerts, MaggieBase *lib);


/*****************************************************************************/
// For UP stuff..
void TransformVertexPositionsFromVertices(struct MaggieTransVertex * restrict dstVtx, struct MaggieVertex * restrict vtx, UWORD nVerts, MaggieBase *lib);

/*****************************************************************************/

void TransformToSpriteBuffer(struct MaggieSpriteVertex * restrict dstVtx, vec3 * restrict vtx, ULONG * restrict colours, UWORD nVerts, MaggieBase *lib);
void TransformSpriteBuffer(struct MaggieSpriteVertex * restrict dstVtx, struct MaggieSpriteVertex * restrict vtx, UWORD nVerts, MaggieBase *lib);

/*****************************************************************************/

// 0.299 R + 0.587 G + 0.114 B, truncated, in integers. n / 1000 is computed as ((n >> 3) * 33555) >> 22, which is exact for every n up to 255000 (all 2^24 colours checked),
// so the result is floor(n / 1000). The float version gave one less for the 3345 colours where n is an exact multiple of 1000 and the products round down
// (0x040056: 10 instead of 11); measured on a V4SA, core 12846.
static inline ULONG RGBToGrayScale(ULONG rgb)
{
	ULONG n = ((rgb >> 16) & 0xff) * 299 + ((rgb >> 8) & 0xff) * 587 + (rgb & 0xff) * 114;

	return ((n >> 3) * 33555) >> 22;
}

/*****************************************************************************/

UWORD GetIBNumIndices(ULONG *mem);
UWORD *GetIBIndices(ULONG *mem);

/*****************************************************************************/

void DrawEdge(struct MaggieTransVertex *vtx0, struct MaggieTransVertex *vtx1, int miny, MaggieBase *lib);

/*****************************************************************************/

void DrawSpans(int miny, int maxy, MaggieBase *lib);

/*****************************************************************************/

void FlushImmediateMode(MaggieBase *lib);

/*****************************************************************************/

int ClipPolygon(struct MaggieTransVertex *verts, int nVerts, int planes);

/*****************************************************************************/

void LightBuffer(VertexBufferMemory *src, int startIndex, int nVerts, MaggieBase *lib);

/*****************************************************************************/
// Asm functions

void magFastClear(void *buffer __asm("a0"), ULONG nBytes __asm("d0"), ULONG data __asm("d1"));
void magFastClearV12(void *buffer __asm("a0"), ULONG nBytes __asm("d0"), ULONG data __asm("d1"));	// 128-bit stores, cores from 12969 on

/*****************************************************************************/

static APTR GetTextureData(magTexture *txtr)
{
	return txtr->data;
}

/*****************************************************************************/

static int GetTexSizeIndex(magTexture *txtr)
{
	return txtr->texSize;
}

/*****************************************************************************/

#if PROFILE
ULONG GetClocks();
#endif

/*****************************************************************************/

UWORD GetUserVertexBuffer(MaggieBase *lib);
UWORD GetUserIndexBuffer(MaggieBase *lib);

/*****************************************************************************/

// Resolves lib->scanFuncFlat / lib->scanFuncPoly from drawMode. Once per batch.
void SelectScanFunctions(MaggieBase *lib);
// The !hasMaggie half of SelectScanFunctions, in maggie_softspan.c.
void SelectSoftScanFunctions(MaggieBase *lib);

// The Apollo board ID, 0 off a 68080. Boards 1, 2 and 6 are V2 cores: no Maggie, and no three-operand FPU forms. Called once at init.
int ApolloBoard(struct ExecBase *SysBase);
int IsV2Board(int board);
#define CORE_RELEASE ((volatile UWORD *)0xdff3ea)	// core release number, in decimal
#define DIVCORE_MIN_RELEASE 12857				// first core with the per-pixel divide
#define NEWFPU_MIN_RELEASE 12901				// from here the old FPU no longer reaches e0-e23 or takes three operands
// The asm routine for this core: name, nameV2 or nameV12.
#define ASM_FUNC(lib, name) ((lib)->newFPU ? name##V12 : (lib)->twoOperandFPU ? name##V2 : name)

/*****************************************************************************/

// Per-triangle setup in maggie_setuptri.s: backface cull, screen-y span and the five attribute gradients.
// Returns 0 to skip the triangle (backfacing, zero scanlines tall, or wholly outside the scissor), else nonzero with lib->gradients and the scissor-clamped primMinY / primMaxY set.
ULONG MaggieSetupTri(struct MaggieTransVertex *v0 __asm("a0"),
				struct MaggieTransVertex *v1 __asm("a1"),
				struct MaggieTransVertex *v2 __asm("a2"),
				MaggieBase *lib __asm("a6"));

// Per-polygon setup in maggie_setuppoly.s: the same job for an n-gon fan. indx may be NULL for a contiguous fan; n must be >= 3, which the callers check.
ULONG MaggieSetupPoly(struct MaggieTransVertex *vtx __asm("a0"),
				const UWORD *indx __asm("a1"),
				int n __asm("d0"),
				MaggieBase *lib __asm("a6"));

// The same two for V2 cores, from v2/ (see fpu2op.awk).
ULONG MaggieSetupTriV2(struct MaggieTransVertex *v0 __asm("a0"),
				struct MaggieTransVertex *v1 __asm("a1"),
				struct MaggieTransVertex *v2 __asm("a2"),
				MaggieBase *lib __asm("a6"));
ULONG MaggieSetupPolyV2(struct MaggieTransVertex *vtx __asm("a0"),
				const UWORD *indx __asm("a1"),
				int n __asm("d0"),
				MaggieBase *lib __asm("a6"));
// And for cores with the new FPU, from v12/ (see fpu12.py).
ULONG MaggieSetupTriV12(struct MaggieTransVertex *v0 __asm("a0"),
				struct MaggieTransVertex *v1 __asm("a1"),
				struct MaggieTransVertex *v2 __asm("a2"),
				MaggieBase *lib __asm("a6"));
ULONG MaggieSetupPolyV12(struct MaggieTransVertex *vtx __asm("a0"),
				const UWORD *indx __asm("a1"),
				int n __asm("d0"),
				MaggieBase *lib __asm("a6"));

/*****************************************************************************/

// The extra per-primitive scales MAG_DRAWMODE_PERPIXEL_MAPPING needs, in maggie_divsetup.c.
// Run after MaggieSetupTri / MaggieSetupPoly has accepted the primitive and only in that draw
// mode; fills the second half of lib->gradients and leaves the DDAs alone.
void MaggieSetupDivideTri(const struct MaggieTransVertex *v0,
				const struct MaggieTransVertex *v1,
				const struct MaggieTransVertex *v2,
				MaggieBase *lib);
void MaggieSetupDividePoly(const struct MaggieTransVertex *vtx,
				const UWORD *indx, int n, MaggieBase *lib);

/*****************************************************************************/

// Scanline edge DDAs, generated from raster/edge_walk.inc by maggie_edgewalk.s. One pair is bound to lib->edgeFuncDown / lib->edgeFuncUp per batch, so each edge stores exactly the columns its span renderer reads back:
//
//   Left …WZ  perspective + depth    x i u v z oow
//   Left …W   perspective            x i u v   oow
//   Left …Z   affine + depth         x i u v z
//   Left      affine                 x i u v
//   RightI    polygon source         x     iRight
//   Right     triangle source        x
#define EDGE_WALKER(name) \
	void name(void *edge __asm("a0"), \
				const struct MaggieTransVertex *v0 __asm("a1"), \
				const struct MaggieTransVertex *v1 __asm("a2"), \
				float corrFactor __asm("fp0"), \
				float preStep0 __asm("fp1"), \
				int lineLen __asm("d0"))

EDGE_WALKER(DrawEdgeLeftWZ);
EDGE_WALKER(DrawEdgeLeftW);
EDGE_WALKER(DrawEdgeLeftZ);
EDGE_WALKER(DrawEdgeLeft);
EDGE_WALKER(DrawEdgeRightI);
EDGE_WALKER(DrawEdgeRight);

// Left columns without intensity, for flat-lit primitives on the software path.
EDGE_WALKER(DrawEdgeLeftNWZ);
EDGE_WALKER(DrawEdgeLeftNW);
EDGE_WALKER(DrawEdgeLeftNZ);
EDGE_WALKER(DrawEdgeLeftN);

EDGE_WALKER(DrawEdgeLeftWZV2);
EDGE_WALKER(DrawEdgeLeftWV2);
EDGE_WALKER(DrawEdgeLeftZV2);
EDGE_WALKER(DrawEdgeLeftV2);
EDGE_WALKER(DrawEdgeRightIV2);
EDGE_WALKER(DrawEdgeRightV2);
EDGE_WALKER(DrawEdgeLeftNWZV2);
EDGE_WALKER(DrawEdgeLeftNWV2);
EDGE_WALKER(DrawEdgeLeftNZV2);
EDGE_WALKER(DrawEdgeLeftNV2);

EDGE_WALKER(DrawEdgeLeftWZV12);
EDGE_WALKER(DrawEdgeLeftWV12);
EDGE_WALKER(DrawEdgeLeftZV12);
EDGE_WALKER(DrawEdgeLeftV12);
EDGE_WALKER(DrawEdgeRightIV12);
EDGE_WALKER(DrawEdgeRightV12);
EDGE_WALKER(DrawEdgeLeftNWZV12);
EDGE_WALKER(DrawEdgeLeftNWV12);
EDGE_WALKER(DrawEdgeLeftNZV12);
EDGE_WALKER(DrawEdgeLeftNV12);

#endif // MAGGIE_INTERNAL_H_INCLUDED
