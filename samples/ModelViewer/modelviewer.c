// Shows one textured .obj model on a full-size Intuition screen with an orbit camera. Usage: ModelViewer [model.obj], default Panda/Panda.obj.
// Left button and move: rotate. Right button and move up/down: distance. Both buttons: quit.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#include <proto/exec.h>
#include <proto/lowlevel.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/asl.h>
#include <proto/cybergraphics.h>
#include <clib/alib_protos.h>
#include <exec/execbase.h>
#include <libraries/asl.h>
#include <libraries/lowlevel.h>
#include <graphics/displayinfo.h>
#include <cybergraphx/cybergraphics.h>
#include <proto/Maggie.h>
#include <maggie_vec.h>
#include <maggie_vertex.h>
#include <maggie_flags.h>

#include "font8x8.h"
#include "MaggieObject.h"
#include "MaggieObjLoader.h"

/*****************************************************************************/

#define XRES 640
#define YRES 360
#define BPP 2
#define NFRAMES 3

#define SCREENSIZE (XRES * YRES * BPP)

// The pixel format Maggie and the software path write.
#if (BPP == 4)
typedef ULONG PixelType;
# define WANT_PIXFMT PIXFMT_ARGB32
#else
typedef UWORD PixelType;
# define WANT_PIXFMT PIXFMT_RGB16
#endif

/*****************************************************************************/

struct Library *LowLevelBase;
struct Library *MaggieBase;
struct Library *AslBase;
struct Library *CyberGfxBase = NULL;	// initialised, so libnix links no auto-open, which quits on boards without the library (the V2)

// The screen mode comes from an Intuition screen, which works on the V2 as well; frames are swapped through SAGA_ChunkyData.
static volatile ULONG *SAGA_ChunkyDataRead = (ULONG *)0xdfe1ec;
static volatile ULONG *SAGA_ChunkyData = (ULONG *)0xdff1ec;
// Mouse in port 0: counters in JOY0DAT, left button CIAA PRA bit 6, right button POTGOR bit 10 (both active low).
static volatile UWORD *JOY0DAT = (UWORD *)0xdff00a;
static volatile UWORD *POTGOR = (UWORD *)0xdff016;
static volatile UBYTE *CIAA_PRA = (UBYTE *)0xbfe001;

uint32_t GetClocks(void);

/*****************************************************************************/

static void TextOut(PixelType *screen, int xpos, int ypos, const char *fmt, ...)
{
	va_list vl;
	char text[256];

	va_start(vl, fmt);
	vsnprintf(text, sizeof(text), fmt, vl);
	va_end(vl);

	for(int i = 0; text[i] && xpos + 8 <= XRES; ++i, xpos += 8)
	{
		const unsigned int *glyph = &font8x8[(unsigned char)text[i] * 64];
		PixelType *row = screen + ypos * XRES + xpos;

		for(int j = 0; j < 8; ++j, row += XRES)
			for(int k = 0; k < 8; ++k)
				if(*glyph++)
					row[k] = (PixelType)~0;
	}
}

/*****************************************************************************/

// The CPU clock runs at the multiplier in $dff3fc times the 7.09 MHz PAL clock.
static float clocksPerMicro = 7.09f;

static void InitTime(void)
{
	clocksPerMicro = (float)(*(volatile UWORD *)0xdff3fc & 0xff) * 7.09f;
}

/*****************************************************************************/

static volatile int vblPassed;

static int VBLInterrupt(void)
{
	vblPassed = 1;
	return 0;
}

static void WaitVBLPassed(void)
{
	while(!vblPassed)
		;
	vblPassed = 0;
}

/*****************************************************************************/

// An XRES x YRES mode at the right depth and, where cybergraphics can tell, the right pixel format; the requester if there is none.
static ULONG FindDisplayID(void)
{
	for(ULONG modeId = NextDisplayInfo(INVALID_ID); modeId != INVALID_ID; modeId = NextDisplayInfo(modeId))
	{
		struct DisplayInfo dispInfo;
		struct DimensionInfo dimInfo;
		DisplayInfoHandle handle = FindDisplayInfo(modeId);

		if(!GetDisplayInfoData(handle, (APTR)&dispInfo, sizeof(dispInfo), DTAG_DISP, INVALID_ID) || dispInfo.NotAvailable)
			continue;
		if(!GetDisplayInfoData(handle, (APTR)&dimInfo, sizeof(dimInfo), DTAG_DIMS, INVALID_ID))
			continue;
		if(dimInfo.Nominal.MaxX - dimInfo.Nominal.MinX + 1 == XRES &&
		   dimInfo.Nominal.MaxY - dimInfo.Nominal.MinY + 1 == YRES &&
		   dimInfo.MaxDepth == BPP * 8)
		{
			if(CyberGfxBase && (!IsCyberModeID(modeId) || GetCyberIDAttr(CYBRIDATTR_PIXFMT, modeId) != WANT_PIXFMT))
				continue;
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

// Expunge an unused resident maggie.library, so libs/maggie.library is loaded from disk rather than an older copy.
// Returns 0 if one is still loaded: it is in use and would be handed out instead.
static int FlushResidentMaggie(void)
{
	Forbid();
	struct Library *resident = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)"maggie.library");
	if(resident && resident->lib_OpenCnt == 0)
		RemLibrary(resident);
	resident = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)"maggie.library");
	Permit();
	return resident == NULL;
}

/*****************************************************************************/

int main(int argc, char *argv[])
{
	const char *modelFile = (argc > 1) ? argv[1] : "Panda/Panda.obj";

	SetSR(0x800, 0x800);

	if(!FlushResidentMaggie())
	{
		printf("A maggie.library is already loaded and in use; quit what uses it or reboot, so libs/maggie.library is the one tested\n");
		return 20;
	}
	MaggieBase = OpenLibrary((UBYTE *)"libs/maggie.library", 3);
	if(!MaggieBase)
	{
		printf("Can't open libs/maggie.library\n");
		return 20;
	}
	LowLevelBase = OpenLibrary((UBYTE *)"lowlevel.library", 0);
	if(!LowLevelBase)
	{
		printf("Can't open lowlevel.library\n");
		RemLibrary(MaggieBase);
		CloseLibrary(MaggieBase);
		return 20;
	}

	MaggieObject *model = MaggieObjectFromObjFile(modelFile);
	UBYTE *screenMem = malloc(SCREENSIZE * NFRAMES + 32);
	if(!model || !screenMem)
	{
		printf(model ? "Can't allocate screen memory\n" : "Can't load %s\n", modelFile);
		free(screenMem);
		if(model)
			FreeMaggieObject(model);
		CloseLibrary(LowLevelBase);
		RemLibrary(MaggieBase);
		CloseLibrary(MaggieBase);
		return 20;
	}
	memset(screenMem, 0, SCREENSIZE * NFRAMES + 32);

	UBYTE *screenPixels[NFRAMES];
	screenPixels[0] = (UBYTE *)((((ULONG)screenMem) + 31) & ~31);
	for(int i = 1; i < NFRAMES; ++i)
		screenPixels[i] = screenPixels[i - 1] + SCREENSIZE;

	InitTime();

	CyberGfxBase = OpenLibrary((UBYTE *)"cybergraphics.library", 41);
	ULONG displayId = FindDisplayID();
	struct Screen *screen = (displayId == INVALID_ID) ? NULL :
		OpenScreenTags(NULL,
					   SA_Width, XRES,
					   SA_Height, YRES,
					   SA_Depth, BPP * 8,
					   SA_Type, CUSTOMSCREEN,
					   SA_DisplayID, displayId,
					   SA_ShowTitle, FALSE,
					   SA_Quiet, TRUE,
					   TAG_END);
	struct Window *window = !screen ? NULL :
		OpenWindowTags(NULL,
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
		printf("No %dx%d %d-bit screen\n", XRES, YRES, BPP * 8);
		if(screen)
			CloseScreen(screen);
		if(CyberGfxBase)
			CloseLibrary(CyberGfxBase);
		FreeMaggieObject(model);
		free(screenMem);
		CloseLibrary(LowLevelBase);
		RemLibrary(MaggieBase);
		CloseLibrary(MaggieBase);
		return 20;
	}
	static UWORD __chip blankPointer[6];
	SetPointer(window, blankPointer, 1, 16, 0, 0);

	struct NameInfo nameInfo;
	if(!GetDisplayInfoData(FindDisplayInfo(displayId), (APTR)&nameInfo, sizeof(nameInfo), DTAG_NAME, INVALID_ID))
		strcpy((char *)nameInfo.Name, "?");
	printf("screen: mode $%08lx \"%s\", pixel format %ld (want %ld)\n", (unsigned long)displayId, (char *)nameInfo.Name,
		   CyberGfxBase ? (long)GetCyberMapAttr(screen->RastPort.BitMap, CYBRMATTR_PIXFMT) : -1L, (long)WANT_PIXFMT);

	// The V2 cannot read the chunky pointer back ($dfe1ec reads $ffffffff), so prefer the screen's own bitmap; ApolloOS leaves that 0.
	ULONG oldScreen = (ULONG)screen->RastPort.BitMap->Planes[0];
	if(!oldScreen)
		oldScreen = *SAGA_ChunkyDataRead;
	*SAGA_ChunkyData = (ULONG)screenPixels[0];

	APTR vblHandle = AddVBlankInt((APTR)VBLInterrupt, NULL);

	mat4 perspective, viewMatrix, cameraMatrix;
	// The Panda sits 3.8 to 6.2 units out; near 2 and far 10 put it at depth 0.53 to 0.85, about 21000 of the 16-bit levels.
	mat4_perspective(&perspective, 60.0f, 9.0f / 16.0f, 2.0f, 10.0f);
	perspective.m[1][1] *= -1.0f;

	// Framed for the Panda, which stands about 2.1 units tall on the origin.
	vec3 camPos = { 0.0f, 0.5f, 5.0f };
	vec3 camTarget = { 0.0f, 0.0f, 0.0f };
	vec3 camUp = { 0.0f, 1.0f, 0.0f };
	mat4_LookAt(&cameraMatrix, &camPos, &camTarget, &camUp);
	mat4_inverse(&viewMatrix, &cameraMatrix);

	mat4 centre;
	mat4_translate(&centre, 0.0f, -1.05f, 0.0f);

	// No MAG_DRAWMODE_AFFINE_MAPPING, so on Maggie this takes the per-pixel divide path.
	UWORD drawMode = MAG_DRAWMODE_DEPTHBUFFER |
					 MAG_DRAWMODE_MIPMAP |
#if (BPP == 4)
					 MAG_DRAWMODE_32BIT |
#endif
					 MAG_DRAWMODE_BILINEAR;	// no CULL_CCW: with the y-flipped projection, the default culls the back faces of a standard OBJ

#ifndef CAPTURE
	// Orbit camera around camTarget, starting where the fixed camera above sits.
	float camYaw = 0.0f;
	float camPitch = atan2f(camPos.y, camPos.z);
	float camDist = sqrtf(camPos.y * camPos.y + camPos.z * camPos.z);
	UWORD prevMouse = *JOY0DAT;

	// Intuition would act on the buttons too (the right one opens its menus), so take the system over while the loop runs.
	SystemControl(SCON_TakeOverSys, TRUE, TAG_END);
#endif

	int currentBuffer = 0;
	uint32_t prevFrameStart = 0;
	float frameDuration = 0.0f;
	float drawDuration = 0.0f;
	float yRot = 0.0f;

#ifdef CAPTURE
	// Capture build: three frames at each multiple of 36 degrees, the last saved as capNN.raw (raw 16-bit big-endian).
	int captureFrame = 0;
	while(captureFrame < 10 * 3)
#else
	for(;;)
#endif
	{
#ifndef CAPTURE
		// Read the registers, not lowlevel: ApolloOS's ReadJoyPort types the V4's mouse as a joystick and gives no counters.
		int leftButton = !(*CIAA_PRA & 0x40);
		int rightButton = !(*POTGOR & 0x0400);
		if(leftButton && rightButton)
			break;
		// The counters are 8-bit and wrap, so a delta is the signed byte difference.
		UWORD mouse = *JOY0DAT;
		int dx = (BYTE)((mouse & 0xff) - (prevMouse & 0xff));
		int dy = (BYTE)((mouse >> 8) - (prevMouse >> 8));
		prevMouse = mouse;
		if(leftButton)
		{
			camYaw -= dx * 0.01f;
			camPitch += dy * 0.01f;
			if(camPitch > 1.5f)
				camPitch = 1.5f;
			if(camPitch < -1.5f)
				camPitch = -1.5f;
		}
		else if(rightButton)
		{
			camDist += dy * 0.02f;
			if(camDist < 1.5f)
				camDist = 1.5f;
			if(camDist > 20.0f)
				camDist = 20.0f;
		}

		camPos.x = camTarget.x + camDist * cosf(camPitch) * sinf(camYaw);
		camPos.y = camTarget.y + camDist * sinf(camPitch);
		camPos.z = camTarget.z + camDist * cosf(camPitch) * cosf(camYaw);
		mat4_LookAt(&cameraMatrix, &camPos, &camTarget, &camUp);
		mat4_inverse(&viewMatrix, &cameraMatrix);

		// Near and far follow the distance, so the model keeps the depth range the fixed camera gave it.
		float zNear = camDist - 3.0f;
		if(zNear < 0.2f)
			zNear = 0.2f;
		mat4_perspective(&perspective, 60.0f, 9.0f / 16.0f, zNear, camDist + 5.0f);
		perspective.m[1][1] *= -1.0f;
#endif

		// The clock counter wraps; on the frame it does, keep the previous frame's time.
		uint32_t frameStart = GetClocks();
		if(prevFrameStart && frameStart > prevFrameStart)
			frameDuration = (float)(frameStart - prevFrameStart) / clocksPerMicro;
		prevFrameStart = frameStart;

		ULONG shownFrame = (ULONG)screenPixels[currentBuffer];
		currentBuffer = (currentBuffer + 1) % NFRAMES;
		PixelType *pixels = (PixelType *)screenPixels[currentBuffer];

		// Stats go on the frame about to be shown: its spans were queued a frame ago, so Maggie is unlikely to overdraw them.
		TextOut((PixelType *)shownFrame, 0, YRES - 16, "Draw  : %d us", (int)drawDuration);
		if(frameDuration > 0.0f)
			TextOut((PixelType *)shownFrame, 0, YRES - 8, "FPS   : %.2f", 1000000.0f / frameDuration);

		WaitVBLPassed();
		*SAGA_ChunkyData = shownFrame;

		magBeginScene();
		magSetDrawMode(drawMode);
		magSetScreenMemory((APTR)pixels, XRES, YRES);
		magClearColour(0x00112233);
		magClear(MAG_CLEAR_COLOUR | MAG_CLEAR_DEPTH);

		magSetPerspectiveMatrix((float *)&perspective);
		magSetViewMatrix((float *)&viewMatrix);

		mat4 rotY, world;
#ifdef CAPTURE
		yRot = (float)(captureFrame / 3) * 36.0f * 3.1415927f / 180.0f;
#endif
		mat4_rotateY(&rotY, yRot);
		mat4_mul(&world, &rotY, &centre);
		magSetWorldMatrix((float *)&world);

		uint32_t startDraw = GetClocks();
		DrawMaggieObject(model);
		uint32_t endDraw = GetClocks();
		if(endDraw > startDraw)
			drawDuration = (float)(endDraw - startDraw) / clocksPerMicro;

		magEndScene();

#ifdef CAPTURE
		if(captureFrame % 3 == 2)
		{
			char name[16];
			snprintf(name, sizeof(name), "cap%02d.raw", captureFrame / 3);
			FILE *fp = fopen(name, "wb");
			if(fp)
			{
				fwrite(pixels, 1, SCREENSIZE, fp);
				fclose(fp);
			}
		}
		++captureFrame;
#endif
	}

#ifndef CAPTURE
	SystemControl(SCON_TakeOverSys, FALSE, TAG_END);
#endif

	// Span commands are queued, so let Maggie drain before its buffers are freed.
	for(int i = 0; i < 4; ++i)
		WaitVBLPassed();

	RemVBlankInt(vblHandle);

	// Back to the screen's own bitmap before closing it and freeing ours.
	*SAGA_ChunkyData = oldScreen;
	WaitTOF();

	CloseWindow(window);
	CloseScreen(screen);
	if(CyberGfxBase)
		CloseLibrary(CyberGfxBase);

	FreeMaggieObject(model);
	free(screenMem);
	CloseLibrary(LowLevelBase);

	RemLibrary(MaggieBase);
	CloseLibrary(MaggieBase);

	return 0;
}
