#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "maggie_internal.h"

extern int host_fail_allocs;
extern int host_free_calls;

static int failed;

static void expect(int condition, const char *name)
{
	if(!condition)
	{
		printf("FAIL %s\n", name);
		failed++;
	}
	else
	{
		printf("ok %s\n", name);
	}
}

static MaggieBase *new_library(void)
{
	MaggieBase *lib = calloc(1, sizeof(*lib));
	if(lib == NULL)
	{
		fprintf(stderr, "library allocation failed\n");
		exit(1);
	}
	lib->txtrIndex = 0xffff;
	lib->upVertexBuffer = 0xffff;
	lib->upIndexBuffer = 0xffff;
	return lib;
}

static void test_index_placement(MaggieBase *lib)
{
	UWORD buffer = magAllocateIndexBuffer(8, lib);
	UWORD source[2] = { 0x1111, 0x2222 };
	UWORD *stored;

	expect(buffer != 0xffff, "index-allocated");
	magUploadIndexBuffer(buffer, source, 3, 2, lib);
	stored = GetIBIndices(lib->indexBuffers[buffer]);
	expect(stored[0] == 0 && stored[1] == 0 && stored[2] == 0, "index-prefix-untouched");
	expect(stored[3] == 0x1111 && stored[4] == 0x2222, "index-written-at-start");
	expect(stored[5] == 0, "index-tail-untouched");
	magFreeIndexBuffer(buffer, lib);
}

static void test_upload_past_capacity(MaggieBase *lib)
{
	UWORD buffer = magAllocateVertexBuffer(4, lib);
	vec3 source;
	vec3 *positions;

	expect(buffer != 0xffff, "vertex-allocated");
	source.x = 1.0f;
	source.y = 2.0f;
	source.z = 3.0f;
	magUploadVertexPositions(buffer, &source, 65535, 1, lib);
	positions = lib->vertexBuffers[buffer]->positions;
	expect(positions[0].x == 0.0f && positions[3].x == 0.0f, "start-past-end-copies-nothing");
	magUploadVertexPositions(buffer, &source, 3, 4, lib);
	expect(positions[3].x == 1.0f && positions[0].x == 0.0f, "upload-clamped-to-capacity");
	magFreeVertexBuffer(buffer, lib);
}

static void test_triangle_and_polygon_bounds(void)
{
	UWORD indices[4] = { 0, 1, 2, 3 };
	UWORD outside[3] = { 0, 1, 99 };
	UWORD early[3] = { 0, 1, 2 };
	int i0 = -1;
	int i1 = -1;
	int i2 = -1;

	expect(magRangeCount(65535, 1, 10) == 0, "range-start-past-capacity");
	expect(magRangeCount(8, 5, 10) == 2, "range-clamped");
	expect(magRangeCount(0, 4, 10) == 4, "range-inside");
	expect(magReadIndexedTriangle(indices, 3, 4, 0, 4, 4, &i0, &i1, &i2) < 0, "triangle-tail-not-read");
	expect(magReadIndexedTriangle(indices, 0, 3, 0, 4, 4, &i0, &i1, &i2) == 1, "triangle-accepted");
	expect(i0 == 0 && i1 == 1 && i2 == 2, "triangle-indices");
	expect(magReadIndexedTriangle(outside, 0, 3, 0, 4, 4, &i0, &i1, &i2) == 0, "triangle-index-outside-buffer");
	expect(magReadIndexedTriangle(early, 0, 3, 2, 2, 8, &i0, &i1, &i2) == 0, "triangle-index-outside-window");
	expect(!magPolygonIndexUsable(0xffff, 0, 4, 4), "polygon-terminator");
	expect(!magPolygonIndexUsable(99, 0, 4, 4), "polygon-index-outside-buffer");
	expect(magPolygonIndexUsable(2, 0, 4, 4), "polygon-index-inside");
}

static void test_failed_allocation(MaggieBase *lib)
{
	UWORD buffer;
	int frees;

	host_fail_allocs = 1;
	buffer = magAllocateVertexBuffer(4, lib);
	expect(buffer == 0xffff, "vertex-alloc-failure");
	expect(lib->vertexBuffers[0] == NULL, "vertex-slot-cleared");

	host_fail_allocs = 1;
	buffer = magAllocateIndexBuffer(4, lib);
	expect(buffer == 0xffff, "index-alloc-failure");
	expect(lib->indexBuffers[0] == NULL, "index-slot-cleared");

	lib->vertexBuffers[1] = (VertexBufferMemory *)1;
	frees = host_free_calls;
	magFreeVertexBuffer(1, lib);
	expect(lib->vertexBuffers[1] == NULL, "sentinel-slot-cleared");
	expect(host_free_calls == frees, "sentinel-not-freed");
	expect(!magHeapBlockLive((const void *)1) && !magHeapBlockLive(NULL), "sentinel-not-live");

	buffer = magAllocateVertexBuffer(2, lib);
	expect(buffer != 0xffff && magHeapBlockLive(lib->vertexBuffers[buffer]), "vertex-alloc-live");
	magFreeVertexBuffer(buffer, lib);
	expect(lib->vertexBuffers[buffer] == NULL, "vertex-freed");
}

static void test_texture_format(MaggieBase *lib)
{
	UWORD texture;
	magTexture *header;
	UBYTE *pixels;
	UBYTE rgba[4096];
	UBYTE dxt[512];
	ULONG rgba_offset;
	ULONG dxt_offset;

	memset(rgba, 0x5a, sizeof(rgba));
	memset(dxt, 0x3c, sizeof(dxt));
	rgba_offset = GetTextureMipMapOffset(MAG_TEXFMT_RGBA, 6, 5);
	dxt_offset = GetTextureMipMapOffset(MAG_TEXFMT_DXT1, 6, 5);
	expect(rgba_offset == 16384 && dxt_offset == 2048, "mip-offsets-differ");

	lib->hasMaggie = 0;
	texture = magAllocateTexture(6, lib);
	expect(texture != 0xffff, "software-texture-allocated");
	header = lib->textures[texture];
	expect(header->format == MAG_TEXFMT_RGBA, "software-texture-is-rgba");
	pixels = GetTextureData(header);
	magUploadTexture(texture, 5, rgba, MAG_TEXFMT_RGBA, lib);
	expect(pixels[rgba_offset] == 0x5a && pixels[rgba_offset + 4095] == 0x5a, "rgba-mip-at-rgba-offset");
	expect(pixels[dxt_offset] == 0, "rgba-mip-not-at-dxt-offset");
	magFreeTexture(texture, lib);

	lib->hasMaggie = 1;
	texture = magAllocateTexture(6, lib);
	expect(texture != 0xffff, "hardware-texture-allocated");
	header = lib->textures[texture];
	expect(header->format == MAG_TEXFMT_DXT1, "hardware-texture-is-dxt1");
	pixels = GetTextureData(header);
	magUploadTexture(texture, 5, dxt, MAG_TEXFMT_DXT1, lib);
	expect(pixels[dxt_offset] == 0x3c && pixels[dxt_offset + 511] == 0x3c, "dxt-mip-at-dxt-offset");
	magFreeTexture(texture, lib);
}

int main(void)
{
	MaggieBase *lib = new_library();

	test_index_placement(lib);
	test_upload_past_capacity(lib);
	test_triangle_and_polygon_bounds();
	test_failed_allocation(lib);
	test_texture_format(lib);
	free(lib);

	printf("failed=%d\n", failed);
	return failed == 0 ? 0 : 1;
}
