#include <stdlib.h>

int host_fail_allocs;
int host_free_calls;

void *host_AllocMem(unsigned long size, unsigned long flags)
{
	(void)flags;
	if(host_fail_allocs > 0)
	{
		host_fail_allocs--;
		return NULL;
	}
	return calloc(1, size ? size : 1);
}

void host_FreeMem(void *ptr, unsigned long size)
{
	(void)size;
	host_free_calls++;
	free(ptr);
}

unsigned long RGBToGrayScale(unsigned long rgb)
{
	return rgb & 0xffffu;
}

void CompressRGB(unsigned char *dst, unsigned char *src, int width, int height, int pixelSize, int quality, void *lib)
{
	(void)dst;
	(void)src;
	(void)width;
	(void)height;
	(void)pixelSize;
	(void)quality;
	(void)lib;
}

void DeCompressDXT1(unsigned char *dst, unsigned char *src, int width, int height, void *lib)
{
	(void)dst;
	(void)src;
	(void)width;
	(void)height;
	(void)lib;
}

void setRoundingModeRZ(void)
{
}

void DebugReset(void)
{
}

void FlushImmediateMode(void *lib)
{
	(void)lib;
}

void magFastClear(void *buffer, unsigned long nBytes, unsigned long data)
{
	(void)buffer;
	(void)nBytes;
	(void)data;
}
