#include <stdlib.h>
#include <string.h>
#include "DynamicArray.h"

/*****************************************************************************/

void ClearDynamicArray(DynamicArray *array)
{
	array->nElements = 0;
}

/*****************************************************************************/

static int NextPow2(int n)
{
	int i = 1;
	while(i < n)
		i <<= 1;
	return i;
}

/*****************************************************************************/

void ReserveDynamicArray(DynamicArray *array, int nCapacity)
{
	array->nCapacity = nCapacity;
	array->data = realloc(array->data, array->nCapacity * array->objSize);
}

/*****************************************************************************/

void ResizeDynamicArray(DynamicArray *array, int nElements)
{
	if(nElements > array->nCapacity)
	{
		array->nCapacity = NextPow2(nElements);
		array->data = realloc(array->data, array->nCapacity * array->objSize);
		memset(((char *)array->data) + array->nElements * array->objSize, 0, (array->nCapacity - array->nElements) * array->objSize);
	}
	array->nElements = nElements;
}

/*****************************************************************************/

void FreeDynamicArray(DynamicArray *array)
{
	if(array)
	{
		free(array->data);
		free(array);
	}
}

/*****************************************************************************/

DynamicArray *CreateDynamicArray(int objSize)
{
	DynamicArray *array = (DynamicArray *)malloc(sizeof(DynamicArray));
	array->objSize = objSize;
	array->nElements = 0;
	array->nCapacity = 8;
	array->data = malloc(array->nCapacity * objSize);
	return array;
}

/*****************************************************************************/
