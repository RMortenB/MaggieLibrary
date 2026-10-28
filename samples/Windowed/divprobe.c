// Divide-core transfer-function probe. Renders three frames in one run and writes a register
// log plus the framebuffer for each, so one core swap answers three questions:
//
// The texture data is garbage on this core, but the garbage is STATIC in texture space, so it
// works as a high-frequency test pattern. Frame 1 captures it through the affine path on a
// face-on quad at ~1.8 px per texel, where the mapping is known; frames 2 and 3 are then
// measured against that recovered pattern rather than against the .dds.
//
//   probe1  face-on quad, AFFINE   - recovers whatever the hardware is actually reading
//   probe2  face-on quad, PERPIXEL - flat case, oow pinned at full scale, ROM index 255
//   probe3  receding floor, PERPIXEL - accuracy across depth, oow constant along each row
//
// Frames come in PAIRS on identical geometry - the default CPU-divided perspective path, which
// is known good, then MAG_DRAWMODE_PERPIXEL_MAPPING. Measuring the pair and taking the ratio
// divides out the analysis bias, which absolute measurement cannot: fitting a coordinate against
// a minified texture biases low, and the bias tracks pixels-per-texel.
//
//   probe1 / probe2   face-on quad at distance 5, 222 px wide, 0.87 px per texel
//   probe3 / probe4   face-on quad at distance 3, 444 px wide, 1.73 px per texel
//
// The control is AFFINE, not the default CPU-divided path: on the per-pixel core the 16-pixel
// runs that path emits only draw their first run, so it renders a 16 px strip. Affine writes one
// full-length run per row exactly as the per-pixel path does, and on a face-on quad at constant
// w it is the same map, so it is a valid reference for u.
//
// No system takeover: Maggie renders into an AllocMem buffer which is blitted under the live
// OS display, the pattern samples/Windowed uses. Reads no input - there is no input device.

#include <stdio.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>

#include <cybergraphx/cybergraphics.h>

#include <proto/Maggie_static.h>
#include <maggie_vec.h>
#include <maggie_vertex.h>
#include <maggie_flags.h>

/*****************************************************************************/

struct Library *CyberGfxBase = NULL;
struct Library *MaggieBase = NULL;

// Requested inner size. The screen is 1280x720, so this leaves room for the borders; the
// actual inner size is read back from the window and used for everything, since Intuition may
// clamp it. Maggie renders into an AllocMem buffer, so the capture is whole either way - but a
// window taller than the screen means nobody can see the whole object.
#define REQ_WIDTH  672
#define REQ_HEIGHT 672

static int gWidth = REQ_WIDTH;
static int gHeight = REQ_HEIGHT;

/*****************************************************************************/

// Same winding and the same flipped uv as the cube's front face, so probe1 reproduces the
// baseline measurement exactly rather than approximately.

static struct MaggieVertex FaceVerts[4] =
{
	{ {-1.0f, -1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ {-1.0f,  1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f, -1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },
};

// A horizontal plane, so lines of constant depth are screen-horizontal and oowDelta is zero
// along every row. x is kept inside the frustum at the near edge so no span is scissor-clamped.
static struct MaggieVertex FloorVerts[4] =
{
	{ {-1.5f, 1.0f,  3.1f}, {0.0f, -1.0f, 0.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ { 1.5f, 1.0f,  3.1f}, {0.0f, -1.0f, 0.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ { 1.5f, 1.0f, 20.0f}, {0.0f, -1.0f, 0.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ {-1.5f, 1.0f, 20.0f}, {0.0f, -1.0f, 0.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },
};

// Both windings of each quad, so whichever the cull rejects the other still draws. A culled
// primitive never reaches the raster and so contributes nothing to the log.
static UWORD FaceIndices[9]  = { 0, 1, 2, 3, 0xffff, 3, 2, 1, 0 };
static UWORD FloorIndices[9] = { 0, 1, 2, 3, 0xffff, 3, 2, 1, 0 };

/*****************************************************************************/

// Reads the .dds header rather than assuming what is in the file: allocates for the size the
// header declares and uploads every mip level the file actually carries. Rejects anything that
// is not square DXT1, or whose size the library cannot hold.
//
// The header is 128 bytes: magic at 0, height at 12, width at 16, mipMapCount at 28, and the
// pixel format's four-character code at 84 (ddspf sits at 72 within the 124-byte header, which
// begins at 4). Every field is little-endian, so a straight read on the 68k would be wrong.

static ULONG DDSLong(const UBYTE *p)
{
	return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

// DXT1 is 8 bytes per 4x4 block, and a level smaller than one block still occupies one.
static ULONG DXT1LevelBytes(ULONG dim)
{
	ULONG blocks = (dim < 4) ? 1 : (dim / 4) * (dim / 4);

	return blocks * 8;
}

static UWORD LoadTexture(const char *filename)
{
	UBYTE header[128];
	UBYTE *data;
	FILE *fp;
	ULONG width, height, mips, payload, off;
	int texSize, lvl, lowest, uploaded;
	UWORD txtr;
	long size;

	fp = fopen(filename, "rb");

	if(!fp)
	{
		printf("%s: cannot open\n", filename);
		return 0xffff;
	}

	fseek(fp, 0, SEEK_END);
	size = ftell(fp);
	fseek(fp, 0, SEEK_SET);

	if(size < 128 || fread(header, 1, 128, fp) != 128)
	{
		printf("%s: shorter than a .dds header\n", filename);
		fclose(fp);
		return 0xffff;
	}

	// Compare the four-character codes as bytes, which needs no endian swap.
	if(header[0] != 'D' || header[1] != 'D' || header[2] != 'S' || header[3] != ' ')
	{
		printf("%s: not a .dds\n", filename);
		fclose(fp);
		return 0xffff;
	}

	if(header[84] != 'D' || header[85] != 'X' || header[86] != 'T' || header[87] != '1')
	{
		printf("%s: fourCC is %c%c%c%c, only DXT1 is supported\n", filename,
				header[84], header[85], header[86], header[87]);
		fclose(fp);
		return 0xffff;
	}

	height = DDSLong(header + 12);
	width = DDSLong(header + 16);
	mips = DDSLong(header + 28);

	if(width != height)
	{
		printf("%s: %ldx%ld is not square\n", filename, (long)width, (long)height);
		fclose(fp);
		return 0xffff;
	}

	// magAllocateTexture and magUploadTexture both take log2 of the dimension, and the library
	// holds 32x32 up to 1024x1024 - see GetTextureSize.
	for(texSize = 5; texSize <= 10; ++texSize)
	{
		if(width == (1UL << texSize))
			break;
	}

	if(texSize > 10)
	{
		printf("%s: %ld is not a power of two between 32 and 1024\n", filename, (long)width);
		fclose(fp);
		return 0xffff;
	}

	if(mips < 1)
		mips = 1;

	payload = (ULONG)size - 128;
	data = AllocMem(payload, MEMF_ANY);

	if(!data)
	{
		printf("%s: cannot allocate %ld bytes\n", filename, (long)payload);
		fclose(fp);
		return 0xffff;
	}

	fread(data, 1, payload, fp);
	fclose(fp);

	txtr = magAllocateTexture(texSize);

	if(txtr == 0xffff)
	{
		printf("%s: magAllocateTexture(%ld) failed\n", filename, (long)texSize);
		FreeMem(data, payload);
		return 0xffff;
	}

	// The library reserves texSize down to level 5 and refuses anything below it, so stop at
	// whichever of that floor and the file's own chain comes first.
	lowest = texSize - (int)mips + 1;

	if(lowest < 5)
		lowest = 5;

	off = 0;
	uploaded = 0;

	for(lvl = texSize; lvl >= lowest; --lvl)
	{
		ULONG bytes = DXT1LevelBytes(1UL << lvl);

		if(off + bytes > payload)
			break;

		magUploadTexture(txtr, lvl, data + off, MAG_TEXFMT_DXT1);
		off += bytes;
		uploaded++;
	}

	FreeMem(data, payload);

	printf("%s: %ldx%ld DXT1, %ld levels in file, uploaded %d (%ld..%d)\n", filename,
			(long)width, (long)height, (long)mips, uploaded, (long)texSize, lvl + 1);

	// Levels the library reserved but the file did not supply stay as the allocator left them,
	// which in DXT1 decodes to black - so say so rather than let it look like a mapping fault.
	if(lvl + 1 > 5)
		printf("%s: levels %d..5 are unfilled and will render black if selected\n",
				filename, lvl);

	return txtr;
}

/*****************************************************************************/

static void SaveFrame(const char *name, ULONG *pixels)
{
	int x, y;
	UBYTE *row;
	FILE *fp = fopen(name, "wb");

	if(!fp)
	{
		printf("Can't write %s\n", name);
		return;
	}

	row = AllocMem(gWidth * 3, MEMF_ANY);

	if(!row)
	{
		fclose(fp);
		return;
	}

	fprintf(fp, "P6\n%ld %ld\n255\n", (long)gWidth, (long)gHeight);

	for(y = 0; y < gHeight; ++y)
	{
		ULONG *src = pixels + y * gWidth;

		for(x = 0; x < gWidth; ++x)
		{
			row[x * 3 + 0] = (src[x] >> 16) & 0xff;
			row[x * 3 + 1] = (src[x] >> 8) & 0xff;
			row[x * 3 + 2] = src[x] & 0xff;
		}
		fwrite(row, 1, gWidth * 3, fp);
	}

	FreeMem(row, gWidth * 3);
	fclose(fp);
}

/*****************************************************************************/

int main(int argc, char *argv[])
{
	mat4 identity, viewMatrix, perspective;
	UWORD txtr;
	int vFace, vFloor, iFace, iFloor;
	int scene;
	APTR scrPixels;
	struct Window *win;

	SetSR(0x800, 0x800);

	MaggieBase = magCreateContext();

	if(!MaggieBase)
	{
		printf("Can't create maggie context\n");
		return 0;
	}

	CyberGfxBase = OpenLibrary((UBYTE *)"cybergraphics.library", 0);

	if(!CyberGfxBase)
	{
		printf("Can't open cybergraphics.library\n");
		magDeleteContext(MaggieBase);
		return 0;
	}

	txtr = LoadTexture("GridTex2.dds");

	if(txtr == 0xffff)
	{
		printf("Can't load GridTex2.dds\n");
		CloseLibrary(CyberGfxBase);
		magDeleteContext(MaggieBase);
		return 0;
	}

	vFace = magAllocateVertexBuffer(4);
	vFloor = magAllocateVertexBuffer(4);
	iFace = magAllocateIndexBuffer(9);
	iFloor = magAllocateIndexBuffer(9);

	magUploadVertexBuffer(vFace, FaceVerts, 0, 4);
	magUploadVertexBuffer(vFloor, FloorVerts, 0, 4);
	magUploadIndexBuffer(iFace, FaceIndices, 0, 9);
	magUploadIndexBuffer(iFloor, FloorIndices, 0, 9);

	win = OpenWindowTags(NULL,
						WA_InnerWidth, REQ_WIDTH,
						WA_InnerHeight, REQ_HEIGHT,
						WA_Activate, TRUE,
						WA_SimpleRefresh, TRUE,
						WA_DragBar, TRUE,
						WA_CloseGadget, TRUE,
						WA_RMBTrap, TRUE,
						WA_PubScreen, (ULONG)NULL,
						WA_Title, (ULONG)"divide core probe",
						TAG_DONE);

	if(!win)
	{
		printf("Can't open window\n");
		CloseLibrary(CyberGfxBase);
		magDeleteContext(MaggieBase);
		return 0;
	}

	gWidth = win->Width - (win->BorderLeft + win->BorderRight);
	gHeight = win->Height - (win->BorderTop + win->BorderBottom);
	printf("window: inner %dx%d (requested %dx%d)\n", gWidth, gHeight, REQ_WIDTH, REQ_HEIGHT);

	scrPixels = AllocMem(gWidth * gHeight * 4, MEMF_ANY);

	if(!scrPixels)
	{
		printf("Can't allocate the screen buffer\n");
		CloseWindow(win);
		CloseLibrary(CyberGfxBase);
		magDeleteContext(MaggieBase);
		return 0;
	}

	mat4_identity(&identity);
	mat4_perspective(&perspective, 60.0f, gHeight / (float)gWidth, 0.1f, 50.0f);

	for(scene = 1; scene <= 7; ++scene)
	{
		// Literal names: this build's sprintf formats %d as a 16-bit word, so "probe%d" came
		// out "probe0" for every scene and all three frames landed in one file.
		static const char *ppmNames[7] =
			{ "probe1.ppm", "probe2.ppm", "probe3.ppm", "probe4.ppm", "probe5.ppm",
			  "probe6.ppm", "probe7.ppm" };
		// Odd scenes are the control, even scenes the per-pixel core, on identical geometry.
		// Scenes 4 and 5 chase "flat plane is inaccurate, non-zero delta oow is fine", which the
		// single-primitive scene 2 does not reproduce:
		//   4  the same flat face with BILINEAR on. Scene 2 point samples, so it measures which
		//      texel is fetched and says nothing about the sub-texel fraction the blend uses.
		//   5  the receding floor drawn FIRST, then the same flat face, in one scene. If the core
		//      only recomputes the reciprocal when oow moves, a constant-oow primitive inherits
		//      whatever the previous varying-oow one left latched - and a lone flat quad after a
		//      clear would never show it.
		//   6/7 the same flat face BILINEAR at ~1.5 px per texel, affine then per-pixel. At
		//      constant w the two mappings are identical, so the frames must be too - any
		//      difference is the per-pixel path's sub-texel fraction, measured with no model of
		//      the filter at all. Slight magnification is where it shows.
		UWORD mode = MAG_DRAWMODE_32BIT
					| (((scene == 1) || (scene == 6)) ? MAG_DRAWMODE_AFFINE_MAPPING
													  : MAG_DRAWMODE_PERPIXEL_MAPPING)
					| (((scene == 4) || (scene >= 6)) ? MAG_DRAWMODE_BILINEAR : 0);
		const char *ppmName = ppmNames[scene - 1];

		// The face-on scenes sit at distance 5, so w is 4 at every vertex and oow reaches full
		// scale on ROM index 255. The floor is drawn with an identity view, so w == z.
		// Two distances, so the same measurement is made at two sampling resolutions and the
		// analysis bias can be told apart from a real gain.
		// 2.9 puts the face at ~467 px for 256 texels, so every texel spans about 1.8 pixels
		// and the pattern can be recovered without aliasing. The floor uses an identity view.
		if(scene == 3)
			mat4_identity(&viewMatrix);
		else if(scene >= 6)
			mat4_translate(&viewMatrix, 0.0f, 0.0f, 7.07f);	// w = 6.07 -> ~192 px, 1.5 px/texel
		else
			mat4_translate(&viewMatrix, 0.0f, 0.0f, 2.9f);

		magBeginScene();


		magSetDrawMode(mode);
		magSetScreenMemory(scrPixels, gWidth, gHeight);
		magClear(MAG_CLEAR_COLOUR);

		magSetWorldMatrix((float *)&identity);
		magSetViewMatrix((float *)&viewMatrix);
		magSetPerspectiveMatrix((float *)&perspective);

		magSetTexture(0, txtr);

		// Scene 5 rasterises the floor first purely to leave core state behind; the face is
		// drawn over it and is what gets measured. No depth buffer, so last write wins.
		if(scene == 5)
		{
			magSetVertexBuffer(vFloor);
			magSetIndexBuffer(iFloor);
			magDrawIndexedPolygons(0, 4, 0, 9);
		}

		magSetVertexBuffer(scene == 3 ? vFloor : vFace);
		magSetIndexBuffer(scene == 3 ? iFloor : iFace);

		magDrawIndexedPolygons(0, 4, 0, 9);

		magEndScene();

		WritePixelArray(scrPixels, 0, 0, gWidth * 4, win->RPort,
						win->BorderLeft, win->BorderTop, gWidth, gHeight, RECTFMT_ARGB);

		SaveFrame(ppmName, (ULONG *)scrPixels);
	}

	printf("done\n");

	CloseWindow(win);
	FreeMem(scrPixels, gWidth * gHeight * 4);

	magFreeTexture(txtr);
	magFreeVertexBuffer(vFace);
	magFreeVertexBuffer(vFloor);
	magFreeIndexBuffer(iFace);
	magFreeIndexBuffer(iFloor);

	CloseLibrary(CyberGfxBase);
	magDeleteContext(MaggieBase);

	return 0;
}
