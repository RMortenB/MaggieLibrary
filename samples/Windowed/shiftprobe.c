// Two identical face-on quads, left AFFINE and right PERPIXEL, to measure the post-reciprocal
// shift differentially.
//
// Both quads sit at constant w, so:
//   - affine and perspective-correct mapping are the SAME map; the left quad is ground truth
//   - oowMax == oow, so oow_reg is OOW_FULL at every pixel: idx = 255, sel = 3, oowDelta = 0
//   - the reciprocal degenerates to one constant, so the sel mux, its timing, the Newton
//     step's bucket dependence and oow accumulation are all removed as variables
//
// Whatever offset remains between the two halves is the shift, and nothing about my model of
// the projection enters the measurement.
//
// uv spans 0.25 across 448 px, so 7 screen px per texel: a 4 texel shift is 28 px, 8 is 56 px.
// The span brackets the texture's black cross (u 127.5/256, v 127/256) so each quad carries a
// sharp feature in the middle for correlation.
//
// Self-driving: no input is read, because the perspective core has no keyboard or mouse.
// Lighting is off so the texture shows flat and vertex normals cannot confuse the result.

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

/*****************************************************************************/

#define QZ		10.0f		// constant depth: this is what pins idx at 255
#define QHALF	2.5247f		// projects to 448 px at 1024x512
#define QOFF	2.9f		// centre of each quad, left negative
#define UV0		0.375f		// brackets the black cross at 127/256
#define UV1		0.625f

/*****************************************************************************/

static UWORD LoadTexture(const char *filename)
{
	UBYTE *data = NULL;
	FILE *fp = fopen(filename, "rb");
	if(!fp)
		return 0xffff;

	fseek(fp, 0, SEEK_END);
	int size = ftell(fp);
	fseek(fp, 128, SEEK_SET);

	data = AllocMem(size - 128, MEMF_ANY);
	fread(data, 1, size - 128, fp);
	fclose(fp);

	UWORD txtr = magAllocateTexture(8);
	magUploadTexture(txtr, 8, data, 0);
	FreeMem(data, size - 128);

	return txtr;
}

/*****************************************************************************/

// 0..3 left quad, 4..7 right quad. Same size, same depth, same uv - only the draw mode differs.

static struct MaggieVertex QuadVerts[8] =
{
	{ {-QOFF - QHALF, -QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV0, UV0 } }, 0x00ffffff },
	{ {-QOFF + QHALF, -QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV1, UV0 } }, 0x00ffffff },
	{ {-QOFF + QHALF,  QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV1, UV1 } }, 0x00ffffff },
	{ {-QOFF - QHALF,  QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV0, UV1 } }, 0x00ffffff },

	{ { QOFF - QHALF, -QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV0, UV0 } }, 0x00ffffff },
	{ { QOFF + QHALF, -QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV1, UV0 } }, 0x00ffffff },
	{ { QOFF + QHALF,  QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV1, UV1 } }, 0x00ffffff },
	{ { QOFF - QHALF,  QHALF, QZ}, {0.0f, 0.0f, -1.0f}, { { UV0, UV1 } }, 0x00ffffff },
};

// Both windings per quad, so whichever the cull rejects the other still draws.
static UWORD QuadIndices[19] =
{
	0, 1, 2, 3, 0xffff, 3, 2, 1, 0, 0xffff,
	4, 5, 6, 7, 0xffff, 7, 6, 5, 4
};

/*****************************************************************************/

int main(int argc, char *argv[])
{
	mat4 worldMatrix, viewMatrix, perspective;
	UWORD txtr;
	int vBuffer, iBuffer;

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

	txtr = LoadTexture("TestTexture.dds");

	if(txtr == 0xffff)
	{
		printf("Can't load TestTexture.dds\n");
		CloseLibrary(CyberGfxBase);
		magDeleteContext(MaggieBase);
		return 0;
	}

	vBuffer = magAllocateVertexBuffer(8);
	iBuffer = magAllocateIndexBuffer(19);
	magUploadVertexBuffer(vBuffer, QuadVerts, 0, 8);
	magUploadIndexBuffer(iBuffer, QuadIndices, 0, 19);

	struct Window *win = OpenWindowTags(NULL,
										WA_InnerWidth, 1024,
										WA_InnerHeight, 512,
										WA_Activate, TRUE,
										WA_SimpleRefresh, TRUE,
										WA_DragBar, TRUE,
										WA_CloseGadget, TRUE,
										WA_DepthGadget, TRUE,
										WA_RMBTrap, TRUE,
										WA_PubScreen, (ULONG)NULL,
										WA_Title, (ULONG)"shift probe: LEFT affine | RIGHT perpixel - same map, idx 255, 7px per texel",
										WA_IDCMP, IDCMP_CLOSEWINDOW,
										TAG_DONE);

	if(!win)
	{
		printf("Can't open window\n");
		CloseLibrary(CyberGfxBase);
		magDeleteContext(MaggieBase);
		return 0;
	}

	int borderWidth = win->BorderLeft + win->BorderRight;
	int borderHeight = win->BorderTop + win->BorderBottom;
	int width = win->Width - borderWidth;
	int height = win->Height - borderHeight;

	APTR scrPixels = AllocMem(width * height * 4, MEMF_ANY);

	if(!scrPixels)
	{
		printf("Can't allocate %d x %d screen buffer\n", width, height);
		CloseWindow(win);
		CloseLibrary(CyberGfxBase);
		magDeleteContext(MaggieBase);
		return 0;
	}

	mat4_identity(&worldMatrix);
	mat4_identity(&viewMatrix);
	mat4_perspective(&perspective, 60.0f, height / (float)width, 0.1f, 50.0f);

	int running = 1;

	while(running)
	{
		struct IntuiMessage *msg;
		while(msg = (struct IntuiMessage *)GetMsg(win->UserPort))
		{
			if(msg->Class & IDCMP_CLOSEWINDOW)
				running = 0;
			ReplyMsg((struct Message *)msg);
		}

		WaitTOF();

		magBeginScene();

		magSetScreenMemory(scrPixels, width, height);
		magClear(MAG_CLEAR_COLOUR);

		magSetWorldMatrix((float *)&worldMatrix);
		magSetViewMatrix((float *)&viewMatrix);
		magSetPerspectiveMatrix((float *)&perspective);

		magSetTexture(0, txtr);
		magSetVertexBuffer(vBuffer);
		magSetIndexBuffer(iBuffer);

		// Ground truth: at constant w this is the same map the divide should produce.
		magSetDrawMode(MAG_DRAWMODE_32BIT | MAG_DRAWMODE_BILINEAR | MAG_DRAWMODE_AFFINE_MAPPING);
		magDrawIndexedPolygons(0, 8, 0, 9);

		magSetDrawMode(MAG_DRAWMODE_32BIT | MAG_DRAWMODE_BILINEAR | MAG_DRAWMODE_PERPIXEL_MAPPING);
		magDrawIndexedPolygons(0, 8, 10, 9);

		magEndScene();

		WritePixelArray(scrPixels, 0, 0, width * 4, win->RPort,
						win->BorderLeft, win->BorderTop, width, height, RECTFMT_ARGB);
	}

	CloseWindow(win);
	FreeMem(scrPixels, width * height * 4);

	magFreeTexture(txtr);
	magFreeVertexBuffer(vBuffer);
	magFreeIndexBuffer(iBuffer);

	CloseLibrary(CyberGfxBase);
	magDeleteContext(MaggieBase);

	return 0;
}
