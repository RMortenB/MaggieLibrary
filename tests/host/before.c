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

int main(int argc, char **argv)
{
	if(argc == 2 && strcmp(argv[1], "positions") == 0)
		return previous_position_upload();
	if(argc == 2 && strcmp(argv[1], "indices") == 0)
		return previous_index_upload();
	fprintf(stderr, "usage: before-host positions|indices\n");
	return 2;
}
