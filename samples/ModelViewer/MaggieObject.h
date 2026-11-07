#ifndef OBJECT_H_INCLUDED
#define OBJECT_H_INCLUDED

#include <exec/types.h>

typedef struct
{
	UWORD vBuffer, iBuffer, texture;
	int nVertices, nIndices;
} MaggieSubObject;

/*****************************************************************************/

typedef struct
{
	char name[64];
	UWORD texture;
} MaggieMaterial;

/*****************************************************************************/

typedef struct
{
	int nSubObjects;
	MaggieSubObject *subObjects;
	int nMaterials;
	MaggieMaterial *materials;
} MaggieObject;

/*****************************************************************************/

void DrawMaggieObject(MaggieObject *object);
void FreeMaggieObject(MaggieObject *object);

/*****************************************************************************/

#endif // OBJECT_H_INCLUDED
