// One steeply receding floor quad, no divisor games, to see whether the divide core's
// sel-dependent output mux fires in normal operation.
//
// oowScale is per primitive and normalises oow to full scale at the quad's nearest edge, so the
// ROM index runs 255 at w=6 down to 38 at w=40 and crosses the sel 3->2 boundary (idx 72) at
// w=21.25. If the ee output window is hardwired to the sel=3 slice, the texture scale jumps by
// exactly 4x along that one iso-depth line, at screen y ~292 of 480. A correct core is smooth.
//
// A cube face can never show this: per-face normalisation keeps every face's depth ratio near 1,
// well inside sel=3. Only a primitive with R > 3.54 reaches the boundary. This quad has R = 6.67.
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

// w == z here: the view matrix is identity, so the quad spans w 6..40 exactly.
// 4x4 tiling keeps texel detail at both ends; uMin/vMin are 0 so the repeat bias is 0.

static struct MaggieVertex FloorVerts[4] =
{
	{ {-6.0f, 1.0f,  6.0f}, {0.0f, -1.0f, 0.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ { 6.0f, 1.0f,  6.0f}, {0.0f, -1.0f, 0.0f}, { { 4.0f, 0.0f } }, 0x00ffffff },
	{ { 6.0f, 1.0f, 40.0f}, {0.0f, -1.0f, 0.0f}, { { 4.0f, 4.0f } }, 0x00ffffff },
	{ {-6.0f, 1.0f, 40.0f}, {0.0f, -1.0f, 0.0f}, { { 0.0f, 4.0f } }, 0x00ffffff },
};

// Both windings, so whichever one the cull rejects the other still draws.
static UWORD FloorIndices[9] = { 0, 1, 2, 3, 0xffff, 3, 2, 1, 0 };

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

	vBuffer = magAllocateVertexBuffer(4);
	iBuffer = magAllocateIndexBuffer(9);
	magUploadVertexBuffer(vBuffer, FloorVerts, 0, 4);
	magUploadIndexBuffer(iBuffer, FloorIndices, 0, 9);

	struct Window *win = OpenWindowTags(NULL,
										WA_InnerWidth, 1280,
										WA_InnerHeight, 480,
										WA_Activate, TRUE,
										WA_SimpleRefresh, TRUE,
										WA_DragBar, TRUE,
										WA_CloseGadget, TRUE,
										WA_DepthGadget, TRUE,
										WA_RMBTrap, TRUE,
										WA_PubScreen, (ULONG)NULL,
										WA_Title, (ULONG)"sel probe: floor w 6..40, idx 255..38, sel 3->2 at screen y ~292",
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

		// No lighting: the texture shows flat, so nothing depends on the vertex normals.
		magSetDrawMode(MAG_DRAWMODE_32BIT | MAG_DRAWMODE_BILINEAR | MAG_DRAWMODE_PERPIXEL_MAPPING);

		magSetScreenMemory(scrPixels, width, height);

		magClear(MAG_CLEAR_COLOUR);

		magSetWorldMatrix((float *)&worldMatrix);
		magSetViewMatrix((float *)&viewMatrix);
		magSetPerspectiveMatrix((float *)&perspective);

		magSetTexture(0, txtr);
		magSetVertexBuffer(vBuffer);
		magSetIndexBuffer(iBuffer);

		magDrawIndexedPolygons(0, 4, 0, 9);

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
