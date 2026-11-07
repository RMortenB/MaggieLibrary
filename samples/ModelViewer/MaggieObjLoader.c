#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <assert.h>
#include "MaggieObject.h"
#include "maggie_vertex.h"
#include "maggie_vec.h"
#include "maggie_flags.h"
#include "proto/Maggie.h"

#include "DynamicArray.h"

/*****************************************************************************/

#define MAX_TEXTURES 8

typedef struct
{
	float r, g, b; 
} MaggieRGB;

typedef struct
{
	char name[64];
	MaggieRGB ambient;
	MaggieRGB diffuse;
	MaggieRGB specular;
	float transp;
	float spec_coeff;
	int illumination_model;
	char map_kd[64];
	unsigned int txtr[MAX_TEXTURES];
	UWORD texture;
} ObjMaterial;

/*****************************************************************************/

static void StripWhites(char *dest, char *src)
{
	int spos = 0;

	while(src[spos] && isspace(src[spos]))
		spos++;

	strcpy(dest, src + spos);

	int dlen = strlen(dest) - 1;
	while(dlen && isspace(dest[dlen]))
	{
		dest[dlen] = 0;
		dlen--;
	}
}

/*****************************************************************************/

static void GetBasePath(char *basePath, int maxLen, const char *modelName)
{
	strncpy(basePath, modelName, maxLen - 1);
	int pathLen = strlen(basePath);
	if(pathLen > maxLen)
		pathLen = maxLen;
	while(pathLen)
	{
		if(basePath[pathLen] == '/')
		{
			basePath[pathLen] = 0;
			return;
		}
		pathLen--;
	}
	basePath[0] = 0;
}

/*****************************************************************************/

static int SplitString(char *dest[], char *src, char sep)
{
	int spos = 0;
	int nStrings = 0;
	dest[nStrings++] = src;
	while(src[spos])
	{
		if(src[spos] == sep)
		{
			src[spos++] = 0;
			while(src[spos] == sep)
			{
				src[spos++] = 0;
			}
			dest[nStrings++] = src + spos;
		}
		spos++;
	}

	dest[spos] = 0;

	return nStrings;
}

/*****************************************************************************/

void *LoadFile(const char *filename, int *size)
{
	FILE *fp = fopen(filename, "rb");
	if(!fp)
	{
		printf("No file %s\n", filename);
		return NULL;
	}

	fseek(fp, 0, SEEK_END);
	*size = ftell(fp);
	fseek(fp, 0, SEEK_SET);

	void *data = malloc(*size);
	fread(data, 1, *size, fp);
	fclose(fp);

	return data;
}

/*****************************************************************************/

typedef struct
{
	ULONG			magic;
	struct
	{
		ULONG			size;
		ULONG			flags;
		ULONG			height;
		ULONG			width;
		ULONG			pitchOrLinearSize;
		ULONG			depth;
		ULONG			mipMapCount;
		ULONG			reserved1[11];
		struct
		{
			ULONG		size;
			ULONG		flags;
			ULONG		fourCC;
			ULONG		RGBBitCount;
			ULONG		rBitMask;
			ULONG		gBitMask;
			ULONG		bBitMask;
			ULONG		aBitMask;
		} format;
		ULONG			caps;
		ULONG			caps2;
		ULONG			caps3;
		ULONG			caps4;
		ULONG			reserved2;
	} DDSHeader;
} ImgHeader;

/*****************************************************************************/

static void ByteSwapInts(ULONG *data, int size)
{
	for(int i = 0; i < size; ++i)
	{
		data[i] = __builtin_bswap32(data[i]);
	}
}

/*****************************************************************************/

static int GetTextureSize(int dimension)
{
	int size = 1;
	int texSize = 0;
	while(size < dimension)
	{
		size <<= 1;
		texSize++;
	}
	return texSize;
}

/*****************************************************************************/

static void LoadTextures(DynamicArray *materials, const char *basePath)
{
	ObjMaterial *materialData = DynamicArrayData(materials);
	int size = DynamicArraySize(materials);
	for(int i = 0; i < size; ++i)
	{
		ObjMaterial *mat = &materialData[i];
		if(!mat->name[0])
		{
			printf("No texture name\n");
			mat->texture = 0xffff;
			continue;
		}
		int size;
		char textureFileName[256];
		if(basePath[0] == 0)
		{
			snprintf(textureFileName, sizeof(textureFileName), "%s", mat->map_kd);
		}
		else
		{
			snprintf(textureFileName, sizeof(textureFileName), "%s/%s", basePath, mat->map_kd);
		}

		char *data = LoadFile(textureFileName, &size);
		if(!data || (size < sizeof(ImgHeader)))
		{
			printf("No texture %s\n", mat->name);
			mat->texture = 0xffff;
			free(data);
			continue;
		}
		ImgHeader *header = (ImgHeader *)data;
		if(!((header->magic == 0x44445320) && (header->DDSHeader.format.fourCC == 0x44585431)))
		{
			printf("Texture %s is not a DDS/DXT1 texture!\n", mat->map_kd);
			mat->texture = 0xffff;
			free(data);
			continue;
		}
		ByteSwapInts((ULONG *)&header->DDSHeader, sizeof(header->DDSHeader) / sizeof(ULONG));
		if((header->DDSHeader.width == header->DDSHeader.height) && (header->DDSHeader.width <= 1024) && (header->DDSHeader.width >= 32))
		{
			printf("Texture %s -> %dx%d\n", mat->map_kd, header->DDSHeader.width, header->DDSHeader.height);
			int texSize = GetTextureSize(header->DDSHeader.width);
			char *imagePtr = data + sizeof(ImgHeader);
			mat->texture = magAllocateTexture(texSize);
			int width = header->DDSHeader.width;
			for(int i = 0; i < header->DDSHeader.mipMapCount; ++i)
			{
				magUploadTexture(mat->texture, texSize, imagePtr, MAG_TEXFMT_DXT1);
				texSize--;
				imagePtr += width * width / 2;
				width >>= 1;
				if(width < 32)
					break;
			}
		}
		else
		{
			printf("Texture %s is not square (%dx%d)!\n", mat->map_kd, header->DDSHeader.width, header->DDSHeader.height);
			mat->texture = 0xffff;
		}
		free(data);
	}
}

static void ReadMaterials(const char *filename, DynamicArray *objMaterials)
{
	FILE *fp = fopen(filename, "rt");
	if(!fp)
	{
		printf("No material file \"%s\"!\n", filename);
		return;
	}

	ObjMaterial mat;
	bool material_started = false;

	while(!feof(fp))
	{
		static char inputLine[2048];
		static char line[2048];

		memset(inputLine, 0, sizeof(inputLine));

		if(fgets(inputLine, sizeof(inputLine), fp) == NULL)
			break;

		StripWhites(line, inputLine);
		if(!strncmp(line, "newmtl ", 7))
		{
			if(material_started)
				AddElement(objMaterials, &mat);
			memset(&mat, 0, sizeof(mat));
			int values = sscanf(line + 7, "%64s", mat.name);
			assert(values == 1);
			material_started = true;
		}
		else if(!strncmp(line, "Ka ", 3))
		{
			assert(material_started);
			int values = sscanf(line + 3, "%f %f %f", &mat.ambient.r, &mat.ambient.g, &mat.ambient.b);
			assert(values == 3);
		}
		else if(!strncmp(line, "Kd ", 3))
		{
			assert(material_started);
			int values = sscanf(line + 3, "%f %f %f", &mat.diffuse.r, &mat.diffuse.g, &mat.diffuse.b);
			assert(values == 3);
		}
		else if(!strncmp(line, "Ks ", 3))
		{
			assert(material_started);
			int values = sscanf(line + 3, "%f %f %f", &mat.specular.r, &mat.specular.g, &mat.specular.b);
			assert(values == 3);
		}
		else if(!strncmp(line, "Tr ", 3))
		{
			assert(material_started);
			int values = sscanf(line + 3, "%f", &mat.transp);
			assert(values == 1);
		}
		else if(!strncmp(line, "Ns ", 3))
		{
			assert(material_started);
			int values = sscanf(line + 3, "%f", &mat.spec_coeff);
			assert(values == 1);
		}
		else if(!strncmp(line, "map_Kd ", 7))
		{
			assert(material_started);
			int values = sscanf(line + 7, "%64s", mat.map_kd);
			assert(values == 1);
		}
	}
	if(material_started)
		AddElement(objMaterials, &mat);
	fclose(fp);
}

/*****************************************************************************/

static int FindMaterial(DynamicArray *materials, const char *name)
{
	for(int i = 0; i < materials->nElements; ++i)
	{
		MaggieMaterial *mat = (MaggieMaterial *)GetElement(materials, i);
		if(!strcmp(mat->name, name))
		{
			printf("Found material %s at index %d\n", name, i);
			return i;
		}
	}
	return -1;
}

/*****************************************************************************/

typedef struct
{
	struct MaggieVertex *vtx;
	int indx;
} TempVertex;

/*****************************************************************************/

static int tmpVertexCompare(const void *p0, const void *p1)
{
	const TempVertex *tv0 = (const TempVertex *)p0;
	const TempVertex *tv1 = (const TempVertex *)p1;
	int rval = memcmp(&tv0->vtx->pos, &tv1->vtx->pos, sizeof(vec3));
	if(rval)
		return rval;
	return memcmp(&tv0->vtx->tex[0], &tv1->vtx->tex[0], sizeof(struct MaggieTexCoord));
}

/*****************************************************************************/

static void OptimiseMesh(DynamicArray *vtxBuffer, DynamicArray *indxBuffer, const DynamicArray *srcVertices)
{
	int nVerts = DynamicArraySize(srcVertices);
	struct MaggieVertex *vtx = DynamicArrayData(srcVertices);

	TempVertex *tmpVertex = malloc(sizeof(TempVertex) * nVerts);
	int *remap = malloc(sizeof(int) * nVerts);
	memset(remap, 0, sizeof(int) * nVerts);

	for(int i = 0; i < nVerts; ++i)
	{
		tmpVertex[i].vtx = &vtx[i];
		tmpVertex[i].indx = i;
	}

	qsort(tmpVertex, nVerts, sizeof(TempVertex), tmpVertexCompare);

	int currentIndex = 0;
	AddElement(vtxBuffer, tmpVertex[0].vtx);
	remap[tmpVertex[0].indx] = currentIndex;
	vec3 bbmin, bbmax;
	bbmin = bbmax = tmpVertex[0].vtx->pos;
	for(int i = 1; i < nVerts; ++i)
	{
		if(memcmp(tmpVertex[i - 1].vtx, tmpVertex[i].vtx, sizeof(struct MaggieVertex)) != 0)
		{
			currentIndex++;
			AddElement(vtxBuffer, tmpVertex[i].vtx);
			vec3_min(&bbmin, &bbmin, &tmpVertex[i].vtx->pos);
			vec3_max(&bbmax, &bbmax, &tmpVertex[i].vtx->pos);
		}
		remap[tmpVertex[i].indx] = currentIndex;
	}

	for(int i = 0; i < nVerts; i += 3)
	{
		unsigned short i0, i1, i2;
		i0 = remap[i + 0];
		i1 = remap[i + 1];
		i2 = remap[i + 2];
		if(i0 == i1)
			continue;
		if(i0 == i2)
			continue;
		if(i1 == i2)
			continue;
		AddElement(indxBuffer, &i0);
		AddElement(indxBuffer, &i1);
		AddElement(indxBuffer, &i2);
	}
	free(remap);
	free(tmpVertex);

	for(int i = 0; i < DynamicArraySize(vtxBuffer); ++i)
	{
		struct MaggieVertex *vtx = (struct MaggieVertex *)GetElement(vtxBuffer, i);
		vtx->normal.x = 0.0f;
		vtx->normal.y = 0.0f;
		vtx->normal.z = 0.0f;
	}
	int nIndices = DynamicArraySize(indxBuffer);
	unsigned short *indices = (unsigned short *)DynamicArrayData(indxBuffer);
	for(int i = 0; i < nIndices; i += 3)
	{
		struct MaggieVertex *v0 = (struct MaggieVertex *)GetElement(vtxBuffer, indices[i + 0]);
		struct MaggieVertex *v1 = (struct MaggieVertex *)GetElement(vtxBuffer, indices[i + 1]);
		struct MaggieVertex *v2 = (struct MaggieVertex *)GetElement(vtxBuffer, indices[i + 2]);
		vec3 edge1, edge2, normal;
		vec3_sub(&edge1, &v1->pos, &v0->pos);
		vec3_sub(&edge2, &v2->pos, &v0->pos);
		vec3_cross(&normal, &edge1, &edge2);
		vec3_add(&v0->normal, &v0->normal, &normal);
		vec3_add(&v1->normal, &v1->normal, &normal);
		vec3_add(&v2->normal, &v2->normal, &normal);
	}
	for(int i = 0; i < DynamicArraySize(vtxBuffer); ++i)
	{
		struct MaggieVertex *vtx = (struct MaggieVertex *)GetElement(vtxBuffer, i);
		vec3_normalise(&vtx->normal, &vtx->normal);
	}
}

/*****************************************************************************/

static void AddSubObject(DynamicArray *subObjects, DynamicArray *vertices, int matIndex)
{
	MaggieSubObject subObject;

	DynamicArray *subMeshVertices = CreateDynamicArray(sizeof(struct MaggieVertex));
	DynamicArray *subMeshIndices = CreateDynamicArray(sizeof(unsigned short));

	OptimiseMesh(subMeshVertices, subMeshIndices, vertices);

	subObject.nVertices = DynamicArraySize(subMeshVertices);
	subObject.nIndices = DynamicArraySize(subMeshIndices);
	subObject.vBuffer = magAllocateVertexBuffer(subObject.nVertices);
	magUploadVertexBuffer(subObject.vBuffer, DynamicArrayData(subMeshVertices), 0, subObject.nVertices);
	subObject.iBuffer = magAllocateIndexBuffer(subObject.nIndices);
	magUploadIndexBuffer(subObject.iBuffer, DynamicArrayData(subMeshIndices), 0, subObject.nIndices);
	subObject.texture = matIndex;

	AddElement(subObjects, &subObject);
	printf("Num subs %d\n", DynamicArraySize(subObjects));
	FreeDynamicArray(subMeshVertices);
	FreeDynamicArray(subMeshIndices);
}

/*****************************************************************************/

static float my_atof(const char *str)
{
	float val = atof(str);
	if(str[0] == '-')
	{
		val = -val;
	}
	return val;
}

/*****************************************************************************/

MaggieObject *MaggieObjectFromObjFile(const char *filename)
{
	FILE *fp = fopen(filename, "rb");
	if(!fp)
	{
		printf("No object %s\n", filename);
		return NULL;
	}
	char basePath[256];

	GetBasePath(basePath, sizeof(basePath), filename);

	DynamicArray *positions = CreateDynamicArray(sizeof(vec3));
	DynamicArray *normals = CreateDynamicArray(sizeof(vec3));
	DynamicArray *texCoords = CreateDynamicArray(sizeof(struct MaggieTexCoord));
	DynamicArray *colours = CreateDynamicArray(sizeof(ULONG));
	DynamicArray *objMaterials = CreateDynamicArray(sizeof(ObjMaterial));
	DynamicArray *vertices = CreateDynamicArray(sizeof(struct MaggieVertex));
	DynamicArray *subObjects = CreateDynamicArray(sizeof(MaggieSubObject));

	int currentMaterial = -1;

	while(!feof(fp))
	{
		static char line[2048];
		static char paramline[2048];
		static char *tokens[16];
		memset(line, 0, sizeof(line));
		memset(paramline, 0, sizeof(paramline));
	
		fgets(line, sizeof(line), fp);
		if(!strncmp(line, "v ", 2))
		{
			StripWhites(paramline, line + 2);
			int nComps = SplitString(tokens, paramline, ' ');
			if(nComps != 3)
				continue;
			vec3 vector;
			vector.x = my_atof(tokens[0]);
			vector.y = my_atof(tokens[1]);
			vector.z = my_atof(tokens[2]);
			AddElement(positions, &vector);
		}
		else if(!strncmp(line, "vn ", 3))
		{
			StripWhites(paramline, line + 2);
			int nComps = SplitString(tokens, paramline, ' ');
			if(nComps != 3)
				continue;
			vec3 vector;
			vector.x = my_atof(tokens[0]);
			vector.y = my_atof(tokens[1]);
			vector.z = my_atof(tokens[2]);
			AddElement(normals, &vector);
		}
		else if(!strncmp(line, "vt ", 3))
		{
			StripWhites(paramline, line + 2);
			int nComps = SplitString(tokens, paramline, ' ');
			if(nComps < 2)
				continue;
			vec3 vector;
			vector.x = my_atof(tokens[0]);
			vector.y = 1.0f - my_atof(tokens[1]);
			vector.z = 1.0f;
			AddElement(texCoords, &vector);
		}
		else if(!strncmp(line, "f ", 2))
		{
			StripWhites(paramline, line + 1);

			int nComps = SplitString(tokens, paramline, ' ');
			if(nComps < 2)
				continue;

			struct MaggieVertex polygon[16];

			for(int i = 0; i < nComps; ++i)
			{
				char tmpTokens[256];
				char *faceIndx[3];
				strcpy(tmpTokens, tokens[i]);
				int nIndx = SplitString(faceIndx, tmpTokens, '/');
				if(nIndx < 1)
					continue;
				int indxvertex = atoi(faceIndx[0]) - 1;
				int indxtexcoord = atoi(faceIndx[1]) - 1;
				int indxnormal = atoi(faceIndx[2]) - 1;
				polygon[i].pos = *(vec3 *)GetElement(positions, indxvertex);
				if(normals->nElements)
					polygon[i].normal = *(vec3 *)GetElement(normals, indxnormal);
				if(texCoords->nElements)
					polygon[i].tex[0] = *(struct MaggieTexCoord *)GetElement(texCoords, indxtexcoord);
				polygon[i].colour = 0xffffffff;
			}
			for(int i = 0; i < nComps - 2; ++i)
			{
				AddElement(vertices, &polygon[0]);
				AddElement(vertices, &polygon[i + 1]);
				AddElement(vertices, &polygon[i + 2]);
			}
		}
		else if(!strncmp(line, "usemtl ", 7))
		{
			StripWhites(paramline, line + 7);
			if(DynamicArraySize(vertices) && currentMaterial != -1)
			{
				AddSubObject(subObjects, vertices, currentMaterial);
				ClearDynamicArray(vertices);
			}
			currentMaterial = FindMaterial(objMaterials, paramline);
			if(currentMaterial == -1)
			{
				printf("No material %s\n", paramline);
			}
		}
		else if(!strncmp(line, "mtllib ", 7))
		{
			char materialFileName[256];

			StripWhites(paramline, line + 7);
			if(basePath[0] == 0)
			{
				snprintf(materialFileName, sizeof(materialFileName), "%s", paramline);
			}
			else
			{
				snprintf(materialFileName, sizeof(materialFileName), "%s/%s", basePath, paramline);
			}
			ReadMaterials(materialFileName, objMaterials);
		}
	}
	if(DynamicArraySize(vertices))
	{
		AddSubObject(subObjects, vertices, currentMaterial);
	}
	FreeDynamicArray(positions);
	FreeDynamicArray(normals);
	FreeDynamicArray(texCoords);
	FreeDynamicArray(colours);
	FreeDynamicArray(vertices);

	MaggieObject *object = (MaggieObject *)malloc(sizeof(MaggieObject));
	memset(object, 0, sizeof(MaggieObject));
	object->nMaterials = DynamicArraySize(objMaterials);
	object->materials = (MaggieMaterial *)malloc(object->nMaterials * sizeof(MaggieMaterial));
	object->nSubObjects = DynamicArraySize(subObjects);
	object->subObjects = (MaggieSubObject *)malloc(object->nSubObjects * sizeof(MaggieSubObject));

	ObjMaterial *objMaterialData = (ObjMaterial *)DynamicArrayData(objMaterials);

	for(int i = 0; i < object->nMaterials; ++i)
	{
		strcpy(object->materials[i].name, objMaterialData[i].name);
	}
	LoadTextures(objMaterials, basePath); // Track this shite!

	MaggieSubObject *subObjectData = (MaggieSubObject *)DynamicArrayData(subObjects);
	int nTris = 0;
	int nVerts = 0;
	for(int i = 0; i < object->nSubObjects; ++i)
	{
		object->subObjects[i].nVertices = subObjectData[i].nVertices;
		object->subObjects[i].nIndices = subObjectData[i].nIndices;
		object->subObjects[i].vBuffer = subObjectData[i].vBuffer;
		object->subObjects[i].iBuffer = subObjectData[i].iBuffer;
		object->subObjects[i].texture = objMaterialData[subObjectData[i].texture].texture;
		nTris += object->subObjects[i].nIndices / 3;
		nVerts += object->subObjects[i].nVertices;
	}
	FreeDynamicArray(objMaterials);
	DynamicArrayData(subObjects);

	fclose(fp);
	return object;
}

/*****************************************************************************/
