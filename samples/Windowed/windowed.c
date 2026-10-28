#include <stdio.h>
#include <proto/exec.h>
#include <proto/lowlevel.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>

#include <cybergraphx/cybergraphics.h>

// -DMAGGIE_STATIC links libmaggie.a instead of opening the resident library, so the binary runs
// with no maggie.library installed. Same sample either way; see the Makefile's static target.
#ifdef MAGGIE_STATIC
#include <proto/Maggie_static.h>
#define MaggieOpen()		magCreateContext()
#define MaggieClose(base)	magDeleteContext(base)
#else
#include <proto/Maggie.h>
#define MaggieOpen()		OpenLibrary((UBYTE *)"maggie.library", 0)
#define MaggieClose(base)	CloseLibrary(base)
#endif

#include <maggie_vec.h>
#include <maggie_vertex.h>
#include <maggie_flags.h>

/*****************************************************************************/

#define XRES 640
#define YRES 360
#define BPP 4
#define NFRAMES 3

#define MAGGIE_MODE 0x0b02		/* 640x360x16bpp */
typedef UWORD PixelFormat;

#define SCREENSIZE (XRES * YRES * BPP)

/*****************************************************************************/

struct Library *CyberGfxBase = NULL;
struct Library *MaggieBase = NULL;

/*****************************************************************************/

static volatile int vblPassed;

/*****************************************************************************/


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

UWORD LoadTexture(const char *filename)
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

int main(int argc, char *argv[])
{
	mat4 worldMatrix, viewMatrix, perspective;
	UWORD txtr;
	int vBuffer;
	int iBuffer;
	float xangle = 0.0f;
	float yangle = 0.0f;
	float distance = 4.0f;

	SetSR(0x800, 0x800);

	MaggieBase = MaggieOpen();

	if(!MaggieBase)
	{
		printf("Can't open maggie.library\n");
		return 0;
	}

	CyberGfxBase = OpenLibrary((UBYTE *)"cybergraphics.library", 0);

	if(!CyberGfxBase)
	{
		printf("Can't open cybergraphics.library\n");
		MaggieClose(MaggieBase);
		return 0;
	}

	mat4_identity(&worldMatrix);
	mat4_translate(&viewMatrix, 0.0f, 0.0f, distance);

	mat4_perspective(&perspective, 60.0f, 288.0f / (float)512, 0.1f, 50.0f);

	// Any square power-of-two DXT1 .dds the loader accepts: pass one on the command line to
	// swap textures without a rebuild. argv[1] only - later arguments are ignored.
	txtr = LoadTexture((argc > 1) ? argv[1] : "texture_swim.dds");

	vBuffer = magAllocateVertexBuffer(6 * 4);
	iBuffer = magAllocateIndexBuffer(6 * 5 - 1);
	magUploadVertexBuffer(vBuffer, CubeVertices, 0, 6 * 4);
	magUploadIndexBuffer(iBuffer, CubeIndices, 0, 6 * 5 - 1);

	struct Window *win = OpenWindowTags(NULL,
										WA_InnerWidth, 512,
										WA_InnerHeight, 288,
										WA_MinWidth, 160,
										WA_MinHeight, 90,
										WA_MaxWidth, 1920,
										WA_MaxHeight, 1080,
										WA_Activate, TRUE,
										WA_SimpleRefresh, TRUE,
										WA_ReportMouse, TRUE,
										WA_DragBar, TRUE,
										WA_CloseGadget, TRUE,
										WA_DepthGadget, TRUE,
										WA_SizeGadget, TRUE,
										WA_RMBTrap, TRUE,
										WA_PubScreen, (ULONG)NULL,
										WA_Title, (ULONG)"Maggie library",
										WA_MouseQueue, 1,
										WA_IDCMP,	IDCMP_CLOSEWINDOW |
													IDCMP_MOUSEMOVE | IDCMP_MOUSEBUTTONS | IDCMP_DELTAMOVE |
													IDCMP_REFRESHWINDOW | IDCMP_ACTIVEWINDOW |
													IDCMP_NEWSIZE,
										TAG_DONE);
	if(!win)
	{
		printf("Can't open window\n");
		magFreeTexture(txtr);
		magFreeVertexBuffer(vBuffer);
		magFreeIndexBuffer(iBuffer);
		CloseLibrary(CyberGfxBase);
		MaggieClose(MaggieBase);
		return 0;
	}
	int running = 1;

	APTR scrPixels = AllocMem(1920 * 1080 * 4, MEMF_ANY);

	int borderWidth = win->BorderLeft + win->BorderRight;
	int borderHeight = win->BorderTop + win->BorderBottom;
	int width = win->Width - borderWidth;
	int height = win->Height - borderHeight;

	while(running && scrPixels)
	{
		int msgClass = 0;
		struct IntuiMessage *msg;
		while(msg = (struct IntuiMessage *)GetMsg(win->UserPort))
		{
			msgClass = msg->Class;

			if(msgClass & IDCMP_MOUSEMOVE)
			{
				if(msg->Qualifier & IEQUALIFIER_LEFTBUTTON)
				{
					xangle += msg->MouseY * 0.01f;
					yangle -= msg->MouseX * 0.01f;
				}
				if(msg->Qualifier & IEQUALIFIER_RBUTTON)
				{
					distance += msg->MouseY * 0.05f;
				}
			}
			switch(msgClass & (IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE))
			{
				case IDCMP_CLOSEWINDOW :
					running = 0;
					break;
				case IDCMP_NEWSIZE:
					borderWidth = win->BorderLeft + win->BorderRight;
					borderHeight = win->BorderTop + win->BorderBottom;
					width = win->Width - borderWidth;
					height = win->Height - borderHeight;
					mat4_perspective(&perspective, 60.0f, height / (float)width, 0.1f, 50.0f);
					break;
			}
			ReplyMsg((struct Message *)msg);
		}
		WaitTOF();

		mat4 xRot, yRot;
		mat4_rotateX(&xRot, xangle);
		mat4_rotateY(&yRot, yangle);
		mat4_mul(&worldMatrix, &xRot, &yRot);

		mat4_translate(&viewMatrix, 0.0f, 0.0f, distance);

		magBeginScene();

		magSetDrawMode(MAG_DRAWMODE_32BIT | MAG_DRAWMODE_BILINEAR | MAG_DRAWMODE_LIGHTING);

		magSetScreenMemory(scrPixels, width, height);

		magClear(MAG_CLEAR_COLOUR);

		magSetWorldMatrix((float *)&worldMatrix);
		magSetViewMatrix((float *)&viewMatrix);
		magSetPerspectiveMatrix((float *)&perspective);

		magSetLightPosition(0, 0.0f, 0.0f, -10.0f);
		magSetLightDirection(0, 0.0f, 0.0f, 1.0f);
		magSetLightColour(0, 0x00ffffff);
		magSetLightAttenuation(0, 90.0f);
		magSetLightType(0, MAG_LIGHT_POINT);
		magSetRGB(0x00ffffff);

		magSetLightColour(1, 0x00101010);
		magSetLightType(1, MAG_LIGHT_AMBIENT);

		magSetTexture(0, txtr);
		magSetVertexBuffer(vBuffer);
		magSetIndexBuffer(iBuffer);

		magDrawIndexedPolygons(0, 6 * 4, 0, 6 * 5 - 1);

		magEndScene();
		WritePixelArray(scrPixels, 0, 0, width * 4, win->RPort, win->BorderLeft, win->BorderTop, win->Width - borderWidth, win->Height - borderHeight, RECTFMT_ARGB);
	}
	CloseWindow(win);

	if(scrPixels)
		FreeMem(scrPixels, 1920 * 1080 * 4);

	magFreeTexture(txtr);
	magFreeVertexBuffer(vBuffer);
	magFreeIndexBuffer(iBuffer);

	CloseLibrary(CyberGfxBase);
	MaggieClose(MaggieBase);

	return 0;
}
