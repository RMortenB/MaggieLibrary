#include <stdio.h>
#include <stdint.h>
#include <string.h>

typedef uint16_t UWORD;

typedef struct
{
	float x, y, z;
} vec3;

static int previous_position_upload(void)
{
	UWORD nVerts = 1;
	UWORD startVtx = 65535;
	UWORD capacity = 4;
	vec3 positions[4];
	vec3 source;

	if(startVtx + nVerts > capacity)
		nVerts = capacity - startVtx;
	fprintf(stderr, "wrapped-count=%u\n", nVerts);
	fflush(stderr);

	source.x = 1.0f;
	memset(positions, 0, sizeof(positions));
	memcpy(positions + startVtx, &source, sizeof(vec3) * nVerts);
	return 0;
}

static int previous_index_upload(void)
{
	UWORD indices[2] = { 0x1111, 0x2222 };
	UWORD destination[8];
	UWORD startIndx = 3;

	memset(destination, 0, sizeof(destination));
	for(int i = 0; i < 2; ++i)
		destination[i] = indices[startIndx + i];
	return destination[3] == 0x1111 ? 0 : 1;
}

static int previous_identifier(void)
{
	void *slots[8] = { 0 };
	return slots[65535] == NULL;
}

static int previous_triangle(void)
{
	unsigned short vertices[4] = { 1, 2, 3, 4 };
	int position = 3;
	return vertices[position] + vertices[position + 1] + vertices[position + 2];
}

static int previous_polygon(void)
{
	float scratch[262];
	int count;

	memset(scratch, 0, sizeof(scratch));
	for(count = 0; count < 300; ++count)
		scratch[count] = 1.0f;
	return scratch[0] == 1.0f;
}

static int previous_sprites(void)
{
	unsigned short wrapped = (unsigned short)(16384 * 4);
	unsigned char generated[65536];
	int vertex;

	fprintf(stderr, "wrapped-sprite-verts=%u\n", wrapped);
	fflush(stderr);
	memset(generated, 0, sizeof(generated));
	for(vertex = 0; vertex < 16385 * 4; ++vertex)
		generated[vertex] = 1;
	return wrapped == 0 && generated[0] == 1;
}

int main(int argc, char **argv)
{
	if(argc == 2 && strcmp(argv[1], "positions") == 0)
		return previous_position_upload();
	if(argc == 2 && strcmp(argv[1], "indices") == 0)
		return previous_index_upload();
	if(argc == 2 && strcmp(argv[1], "identifier") == 0)
		return previous_identifier();
	if(argc == 2 && strcmp(argv[1], "triangle") == 0)
		return previous_triangle();
	if(argc == 2 && strcmp(argv[1], "polygon") == 0)
		return previous_polygon();
	if(argc == 2 && strcmp(argv[1], "sprites") == 0)
		return previous_sprites();
	fprintf(stderr, "usage: before-host positions|indices|identifier|triangle|polygon|sprites\n");
	return 2;
}
