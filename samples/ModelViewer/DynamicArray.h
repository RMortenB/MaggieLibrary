#ifndef DYNAMIC_ARRAY_H_INCLUDED
#define DYNAMIC_ARRAY_H_INCLUDED

#include <stdlib.h>
#include <string.h>

/*****************************************************************************/

typedef struct
{
	int nElements;
	int nCapacity;
	int objSize;
	void *data;
} DynamicArray;

/*****************************************************************************/

static void *DynamicArrayData(const DynamicArray *array)
{
	return array->data;
}

/*****************************************************************************/

static int DynamicArraySize(const DynamicArray *array)
{
	return array->nElements;
}

/*****************************************************************************/

static void AddElement(DynamicArray *array, const void *data)
{
	if(array->nElements == array->nCapacity)
	{
		array->nCapacity = array->nCapacity * 2;
		array->data = realloc(array->data, array->nCapacity * array->objSize);
		memset(((char *)array->data) + array->nElements * array->objSize, 0, (array->nCapacity - array->nElements) * array->objSize);
	}
	memcpy(((char *)array->data) + array->nElements * array->objSize, data, array->objSize);
	array->nElements++;
}

/*****************************************************************************/

static void *GetElement(const DynamicArray *array, int index)
{
	return ((char *)array->data) + index * array->objSize;
}

/*****************************************************************************/

void FreeDynamicArray(DynamicArray *array);
DynamicArray *CreateDynamicArray(int objSize);

void ReserveDynamicArray(DynamicArray *array, int nCapacity);
void ResizeDynamicArray(DynamicArray *array, int nElements);
void ClearDynamicArray(DynamicArray *array);

/*****************************************************************************/


#endif // DYNAMIC_ARRAY_H_INCLUDED
