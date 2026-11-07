#include <stdio.h>
#include <stdlib.h>
#include <proto/Maggie.h>
#include <maggie_vertex.h>
#include <maggie_flags.h>
#include <maggie_vec.h>

#include "MaggieObject.h"

/*****************************************************************************/

void DrawMaggieObject(MaggieObject *object)
{
	for(int i = 0; i < object->nSubObjects; ++i)
	{
		MaggieSubObject *subObject = &object->subObjects[i];

		magSetTexture(0, subObject->texture);
		magSetVertexBuffer(subObject->vBuffer);
		magSetIndexBuffer(subObject->iBuffer);

		magDrawIndexedTriangles(0, subObject->nVertices, 0, subObject->nIndices);
	}
}

/*****************************************************************************/

void FreeMaggieObject(MaggieObject *object)
{
	if(object)
	{
		for(int i = 0; i < object->nSubObjects; ++i)
		{
			MaggieSubObject *subObject = &object->subObjects[i];

			magFreeVertexBuffer(subObject->vBuffer);
			magFreeIndexBuffer(subObject->iBuffer);
			magFreeTexture(subObject->texture);
		}
		free(object->subObjects);
		free(object);
	}
}

/*****************************************************************************/

