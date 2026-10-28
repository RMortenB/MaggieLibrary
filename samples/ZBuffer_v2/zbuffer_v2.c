#include <stdio.h>
#include <string.h>

#include <proto/exec.h>
#include <proto/lowlevel.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/asl.h>

#include <proto/Maggie.h>
#include <maggie_vec.h>
#include <maggie_vertex.h>
#include <maggie_flags.h>

#include <libraries/asl.h>
#include <graphics/displayinfo.h>

/*****************************************************************************/

// The V2 sets its screen mode through an Intuition screen instead of SAGA_ScreenMode; the frames are still swapped through SAGA_ChunkyData.

#define XRES 320
#define YRES 200
#define BPP 2
#define NFRAMES 3

#define SCREENSIZE (XRES * YRES * BPP)

/*****************************************************************************/

struct Library *LowLevelBase;
struct Library *MaggieBase;
struct Library *AslBase;

/*****************************************************************************/

static volatile int vblPassed;

/*****************************************************************************/

static int VBLInterrupt()
{
	vblPassed = 1;
	return 0;
}

/*****************************************************************************/

void WaitVBLPassed()
{
	while(!vblPassed)
		;
	vblPassed = 0;
}

/*****************************************************************************/

UWORD LoadTexture(const char *filename)
{
	UBYTE *data = NULL;
	UWORD txtr;
	int size;
	FILE *fp = fopen(filename, "rb");
	if(!fp)
	{
		printf("No texture %s\n", filename);
		return 0xffff;
	}

	fseek(fp, 0, SEEK_END);
	size = ftell(fp);
	fseek(fp, 128, SEEK_SET);

	data = AllocMem(size - 128, MEMF_ANY);
	fread(data, 1, size - 128, fp);

	fclose(fp);

	txtr = magAllocateTexture(6);
	magUploadTexture(txtr, 6, data + 256 * 128 + 128 * 64, 0);
	FreeMem(data, size - 128);

	return txtr;
}

/*****************************************************************************/

static struct MaggieVertex CubeVertices[6 * 4] =
{
	{ {-1.0f, -1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ {-1.0f,  1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f, -1.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },

	{ {-1.0f, -1.0f,  1.0f}, {0.0f, 0.0f,  1.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },
	{ { 1.0f, -1.0f,  1.0f}, {0.0f, 0.0f,  1.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f,  1.0f}, {0.0f, 0.0f,  1.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ {-1.0f,  1.0f,  1.0f}, {0.0f, 0.0f,  1.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },

	{ {-1.0f, -1.0f, -1.0f}, {0.0f, -1.0f, 0.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },
	{ { 1.0f, -1.0f, -1.0f}, {0.0f, -1.0f, 0.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ { 1.0f, -1.0f,  1.0f}, {0.0f, -1.0f, 0.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ {-1.0f, -1.0f,  1.0f}, {0.0f, -1.0f, 0.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },

	{ {-1.0f,  1.0f, -1.0f}, {0.0f,  1.0f, 0.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ {-1.0f,  1.0f,  1.0f}, {0.0f,  1.0f, 0.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f,  1.0f}, {0.0f,  1.0f, 0.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f, -1.0f}, {0.0f,  1.0f, 0.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },

	{ {-1.0f, -1.0f, -1.0f}, {-1.0f, 0.0f, 0.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ {-1.0f, -1.0f,  1.0f}, {-1.0f, 0.0f, 0.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ {-1.0f,  1.0f,  1.0f}, {-1.0f, 0.0f, 0.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },
	{ {-1.0f,  1.0f, -1.0f}, {-1.0f, 0.0f, 0.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },

	{ { 1.0f, -1.0f, -1.0f}, { 1.0f, 0.0f, 0.0f}, { { 1.0f, 1.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f, -1.0f}, { 1.0f, 0.0f, 0.0f}, { { 1.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f,  1.0f,  1.0f}, { 1.0f, 0.0f, 0.0f}, { { 0.0f, 0.0f } }, 0x00ffffff },
	{ { 1.0f, -1.0f,  1.0f}, { 1.0f, 0.0f, 0.0f}, { { 0.0f, 1.0f } }, 0x00ffffff },
};

/*****************************************************************************/

UWORD CubeIndices[5 * 6 - 1] =
{
	 0,  1,  2,  3, 0xffff,
	 4,  5,  6,  7, 0xffff,
	 8,  9, 10, 11, 0xffff,
	12, 13, 14, 15, 0xffff,
	16, 17, 18, 19, 0xffff,
	20, 21, 22, 23
};

/*****************************************************************************/

// A 16-bit XRES x YRES mode by depth, as coreTech's GFX_Init does for 16-bit; the screen mode requester if there is none.
static ULONG FindDisplayID(void)
{
	for(ULONG modeId = NextDisplayInfo(INVALID_ID); modeId != INVALID_ID; modeId = NextDisplayInfo(modeId))
	{
		struct DisplayInfo dispInfo;
		struct DimensionInfo dimInfo;
		struct NameInfo nameInfo;
		DisplayInfoHandle handle = FindDisplayInfo(modeId);

		if(!GetDisplayInfoData(handle, (APTR)&dispInfo, sizeof(dispInfo), DTAG_DISP, INVALID_ID) || dispInfo.NotAvailable)
			continue;
		if(!GetDisplayInfoData(handle, (APTR)&dimInfo, sizeof(dimInfo), DTAG_DIMS, INVALID_ID))
			continue;
		GetDisplayInfoData(handle, (APTR)&nameInfo, sizeof(nameInfo), DTAG_NAME, INVALID_ID);

		int modeX = dimInfo.Nominal.MaxX - dimInfo.Nominal.MinX + 1;
		int modeY = dimInfo.Nominal.MaxY - dimInfo.Nominal.MinY + 1;
		if(modeX == XRES && modeY == YRES && dimInfo.MaxDepth == BPP * 8)
		{
			printf("Found mode : %s\n", nameInfo.Name);
			return modeId;
		}
	}

	ULONG displayId = INVALID_ID;
	AslBase = OpenLibrary((UBYTE *)"asl.library", 0);
	if(AslBase)
	{
		struct ScreenModeRequester *smr = AllocAslRequestTags(ASL_ScreenModeRequest, ASLSM_DoWidth, TRUE, ASLSM_DoHeight, TRUE, TAG_END);
		if(smr)
		{
			if(AslRequest(smr, NULL))
				displayId = smr->sm_DisplayID;
			FreeAslRequest(smr);
		}
		CloseLibrary(AslBase);
	}
	return displayId;
}

/*****************************************************************************/

int main(int argc, char *argv[])
{
	float xangle = 0.345f;
	float yangle = 0.123f;
	UWORD txtr;
	float targetRatio;
	mat4 worldMatrix, viewMatrix, perspective;
	volatile ULONG *SAGA_ChunkyDataRead = (ULONG *)0xdfe1ec;
	volatile ULONG *SAGA_ChunkyData = (ULONG *)0xdff1ec;
	ULONG oldScreen;
	UBYTE *screenMem;
	UBYTE *screenPixels[NFRAMES];
	int currentBufferNumber = 0;
	APTR vblHandle;
	int iBuffer, vBuffer;
	struct Screen *screen;
	struct Window *window;
	static UWORD __chip blankPointer[6];

	// The V2 core only saves the E registers across task switches with the apollo bit set.
	SetSR(0x800, 0x800);

	MaggieBase = OpenLibrary((UBYTE *)"libs/maggie.library", 0);

	if(!MaggieBase)
	{
		printf("Can't open maggie.library\n");
		return 0;
	}
	LowLevelBase = OpenLibrary((UBYTE *)"lowlevel.library", 0);
	if(!LowLevelBase)
	{
		CloseLibrary(MaggieBase);
		printf("Can't open lowlevel.library\n");
		return 0;
	}

	txtr = LoadTexture("TestTexture.dds");
	if(txtr == 0xffff)
	{
		printf("no Load %d\n", txtr);
		return 0;
	}

	ULONG displayId = FindDisplayID();
	if(displayId == INVALID_ID)
	{
		printf("No %dx%d %d-bit mode\n", XRES, YRES, BPP * 8);
		return 0;
	}

	screen = OpenScreenTags(NULL,
							SA_Width, XRES,
							SA_Height, YRES,
							SA_Depth, BPP * 8,
							SA_Type, CUSTOMSCREEN,
							SA_DisplayID, displayId,
							SA_ShowTitle, FALSE,
							SA_Quiet, TRUE,
							TAG_END);
	if(!screen)
	{
		printf("No screen for display ID %08x\n", (unsigned int)displayId);
		return 0;
	}

	window = OpenWindowTags(NULL,
							WA_CustomScreen, (ULONG)screen,
							WA_Width, XRES,
							WA_Height, YRES,
							WA_Backdrop, TRUE,
							WA_Borderless, TRUE,
							WA_Activate, TRUE,
							WA_SimpleRefresh, TRUE,
							TAG_END);
	if(!window)
	{
		printf("No window\n");
		CloseScreen(screen);
		return 0;
	}
	SetPointer(window, blankPointer, 1, 16, 0, 0);

	screenMem = AllocMem(SCREENSIZE * NFRAMES + 16, MEMF_ANY | MEMF_CLEAR);

	screenPixels[0] = (UBYTE *)((((ULONG)screenMem) + 15) & ~15);
	for(int i = 1; i < NFRAMES; ++i)
	{
		screenPixels[i] = screenPixels[i - 1] + SCREENSIZE;
	}

	oldScreen = *SAGA_ChunkyDataRead;

	targetRatio = (float)YRES / (float)XRES;

	mat4_perspective(&perspective, 60.0f, targetRatio, 0.5f, 100.0f);
	mat4_identity(&worldMatrix);
	mat4_translate(&viewMatrix, 0.0f, 0.0f, 20.0f);

	vblHandle = AddVBlankInt((APTR)VBLInterrupt, NULL);
	vBuffer = magAllocateVertexBuffer(6 * 4);
	magUploadVertexBuffer(vBuffer, CubeVertices, 0, 6 * 4);

	iBuffer = magAllocateIndexBuffer(6 * 5 - 1);
	magUploadIndexBuffer(iBuffer, CubeIndices, 0, 6 * 5 - 1);

	while(!(ReadJoyPort(0) & JPF_BUTTON_RED)) /* While left mouse button not pressed */
	{
		ULONG *pixels;
		mat4 xRot, yRot, rotMatrix;

		*SAGA_ChunkyData = (ULONG)screenPixels[currentBufferNumber];

		currentBufferNumber = (currentBufferNumber + 1) % NFRAMES;
		pixels = (ULONG *)screenPixels[currentBufferNumber];

		WaitVBLPassed();

		mat4_rotateX(&xRot, xangle);
		mat4_rotateY(&yRot, yangle);
		mat4_mul(&rotMatrix, &xRot, &yRot);

		magBeginScene();
		magSetDrawMode(MAG_DRAWMODE_BILINEAR | MAG_DRAWMODE_LIGHTING | MAG_DRAWMODE_DEPTHBUFFER);
		magSetScreenMemory((APTR)pixels, XRES, YRES);

		magClear(MAG_CLEAR_COLOUR | MAG_CLEAR_DEPTH);

		magSetLightPosition(0, 0.0f, 0.0f, -20.0f);
		magSetLightDirection(0, 0.0f, 0.0f, -1.0f);
		magSetLightColour(0, 0x00ffffff);
		magSetLightAttenuation(0, 250.0f);
		magSetLightCone(0, 15.0f * 3.1415927f / 180.0f);
		magSetLightType(0, MAG_LIGHT_SPOT);

		magSetLightColour(1, 0x000f0f0f);
		magSetLightType(1, MAG_LIGHT_AMBIENT);

		magSetTexture(0, txtr);

		magSetVertexBuffer(vBuffer);
		magSetIndexBuffer(iBuffer);

		magSetViewMatrix((float *)&viewMatrix);
		magSetPerspectiveMatrix((float *)&perspective);

		for(int i = 0; i < 7; ++i)
		{
			for(int j = 0; j < 7; ++j)
			{
				mat4 transMatrix;

				if((i^j) & 1)
					continue;
				mat4_translate(&transMatrix, (float)(i - 3.0f) * 2.5f, 0.0f, (float)(j - 3.0f) * 2.5f);
				mat4_mul(&worldMatrix, &rotMatrix, &transMatrix);
				magSetWorldMatrix((float *)&worldMatrix);

				magDrawIndexedPolygons(0, 6 * 4, 0, 6 * 5 - 1);
			}
		}
		magEndScene();


		xangle += 0.01f;
		yangle += 0.0123f;
	}
	magFreeTexture(txtr);
	magFreeVertexBuffer(vBuffer);
	magFreeIndexBuffer(iBuffer);

	RemVBlankInt(vblHandle);

	// Back to the screen's own bitmap before closing it and freeing ours.
	*SAGA_ChunkyData = oldScreen;
	WaitTOF();

	CloseWindow(window);
	CloseScreen(screen);

	FreeMem(screenMem, SCREENSIZE * NFRAMES + 16);

	CloseLibrary(LowLevelBase);
	RemLibrary(MaggieBase);
	CloseLibrary(MaggieBase);

	return 0;
}
