
#include <exec/types.h>
#include "maggie_vertex.h"
#include "maggie_internal.h"
#include <math.h>

/*****************************************************************************/

static void LerpTransVertex(struct MaggieTransVertex *res, const struct MaggieTransVertex *v0, const struct MaggieTransVertex *v1, float t, int screen)
{
	res->pos.x = (v1->pos.x - v0->pos.x) * t + v0->pos.x;
	res->pos.y = (v1->pos.y - v0->pos.y) * t + v0->pos.y;
	res->pos.z = (v1->pos.z - v0->pos.z) * t + v0->pos.z;
	res->pos.w = (v1->pos.w - v0->pos.w) * t + v0->pos.w;
	for(int i = 0; i < MAGGIE_MAX_TEXCOORDS; ++i)
	{
		res->tex[i].u = (v1->tex[i].u - v0->tex[i].u) * t + v0->tex[i].u;
		res->tex[i].v = (v1->tex[i].v - v0->tex[i].v) * t + v0->tex[i].v;
		res->tex[i].w = (v1->tex[i].w - v0->tex[i].w) * t + v0->tex[i].w;
	}
	// Intensity is interpolated linearly on screen, so it takes the edge's screen-space fraction.
	if(screen)
		t *= v1->pos.w / res->pos.w;
	res->colour = ((int)v1->colour - (int)v0->colour) * t + (int)v0->colour;
}

/*****************************************************************************/

// The scratch buffer a pass writes into: whichever of the two the previous pass did not.

static struct MaggieTransVertex *NextClipBuffer(const struct MaggieTransVertex *in, struct MaggieTransVertex *tmp0, struct MaggieTransVertex *tmp1)
{
	return (in == tmp0) ? tmp1 : tmp0;
}

/*****************************************************************************/

static UBYTE ClipCode(const vec4 *v)
{
	UBYTE code = 0;

	if(-v->w >= v->x) code |= 0x01;
	if( v->w <= v->x) code |= 0x02;
	if(-v->w >= v->y) code |= 0x04;
	if( v->w <= v->y) code |= 0x08;
	if( 0.0f >= v->z) code |= 0x10;
	if( v->w <= v->z) code |= 0x20;

	return code;
}

/*****************************************************************************/

// Runs only the planes whose bit is set in planes, the OR of the primitive's clip codes: a vertex the clipper makes is a blend of ones already inside every other plane.

int ClipPolygon(struct MaggieTransVertex *verts, int nVerts, int planes)
{
	static struct MaggieTransVertex tmpPoly0[MAG_MAX_POLYSIZE + 6];
	static struct MaggieTransVertex tmpPoly1[MAG_MAX_POLYSIZE + 6];
	const struct MaggieTransVertex *inBuffer = verts;
	struct MaggieTransVertex *outBuffer;
	int prevVertex;
	const struct MaggieTransVertex *vLast;
	int lastOut;
	int nOutput;

	// The near plane goes first: past it every w is positive, which the screen-space intensity of the other planes needs.
	if(planes & 0x10)
	{
		outBuffer = NextClipBuffer(inBuffer, tmpPoly0, tmpPoly1);
		prevVertex = nVerts - 1;
		vLast = &inBuffer[prevVertex];
		lastOut = vLast->pos.z < 0.0f;
		nOutput = 0;

		for(int i = 0; i < nVerts; ++i)
		{
			const struct MaggieTransVertex *v0 = &inBuffer[prevVertex];
			const struct MaggieTransVertex *v1 = &inBuffer[i];
			int out = v1->pos.z < 0.0f;
			if(out != lastOut)
			{
				// Intersect
				float t = v0->pos.z / (v0->pos.z - v1->pos.z);
				if(t < 0.0f) t = 0.0f;
				if(t > 1.0f) t = 1.0f;
				LerpTransVertex(&outBuffer[nOutput++], v0, v1, t, 0);
			}
			if(!out)
			{
				outBuffer[nOutput++] = inBuffer[i];
			}
			prevVertex = i;
			lastOut = out;
		}
		if(nOutput < 3)
			return 0;
		inBuffer = outBuffer;
		nVerts = nOutput;
	}

	if(planes & 0x01)
	{
		outBuffer = NextClipBuffer(inBuffer, tmpPoly0, tmpPoly1);
		prevVertex = nVerts - 1;
		vLast = &inBuffer[prevVertex];
		lastOut = -vLast->pos.w > vLast->pos.x;
		nOutput = 0;

		for(int i = 0; i < nVerts; ++i)
		{
			const struct MaggieTransVertex *v0 = &inBuffer[prevVertex];
			const struct MaggieTransVertex *v1 = &inBuffer[i];
			int out = -v1->pos.w > v1->pos.x;
			if(out != lastOut)
			{
				// Intersect
				float t = (v0->pos.w + v0->pos.x) / (v0->pos.x - v1->pos.x + v0->pos.w - v1->pos.w);
				if(t < 0.0f) t = 0.0f;
				if(t > 1.0f) t = 1.0f;
				LerpTransVertex(&outBuffer[nOutput++], v0, v1, t, 1);
			}
			if(!out)
			{
				outBuffer[nOutput++] = inBuffer[i];
			}
			prevVertex = i;
			lastOut = out;
		}
		if(nOutput < 3)
			return 0;
		inBuffer = outBuffer;
		nVerts = nOutput;
	}

	if(planes & 0x02)
	{
		outBuffer = NextClipBuffer(inBuffer, tmpPoly0, tmpPoly1);
		prevVertex = nVerts - 1;
		vLast = &inBuffer[prevVertex];
		lastOut = vLast->pos.w < vLast->pos.x;
		nOutput = 0;

		for(int i = 0; i < nVerts; ++i)
		{
			const struct MaggieTransVertex *v0 = &inBuffer[prevVertex];
			const struct MaggieTransVertex *v1 = &inBuffer[i];
			int out = v1->pos.w < v1->pos.x;
			if(out != lastOut)
			{
				// Intersect
				float t = (v0->pos.w - v0->pos.x) / (v1->pos.x - v0->pos.x - v1->pos.w + v0->pos.w);
				if(t < 0.0f) t = 0.0f;
				if(t > 1.0f) t = 1.0f;
				LerpTransVertex(&outBuffer[nOutput++], v0, v1, t, 1);
			}
			if(!out)
			{
				outBuffer[nOutput++] = inBuffer[i];
			}
			prevVertex = i;
			lastOut = out;
		}
		if(nOutput < 3)
			return 0;
		inBuffer = outBuffer;
		nVerts = nOutput;
	}

	if(planes & 0x04)
	{
		outBuffer = NextClipBuffer(inBuffer, tmpPoly0, tmpPoly1);
		prevVertex = nVerts - 1;
		vLast = &inBuffer[prevVertex];
		lastOut = -vLast->pos.w > vLast->pos.y;
		nOutput = 0;

		for(int i = 0; i < nVerts; ++i)
		{
			const struct MaggieTransVertex *v0 = &inBuffer[prevVertex];
			const struct MaggieTransVertex *v1 = &inBuffer[i];
			int out = -v1->pos.w > v1->pos.y;
			if(out != lastOut)
			{
				// Intersect
				float t = (v0->pos.w + v0->pos.y) / (v0->pos.y - v1->pos.y + v0->pos.w - v1->pos.w);
				if(t < 0.0f) t = 0.0f;
				if(t > 1.0f) t = 1.0f;
				LerpTransVertex(&outBuffer[nOutput++], v0, v1, t, 1);
			}
			if(!out)
			{
				outBuffer[nOutput++] = inBuffer[i];
			}
			prevVertex = i;
			lastOut = out;
		}
		if(nOutput < 3)
			return 0;
		inBuffer = outBuffer;
		nVerts = nOutput;
	}

	if(planes & 0x08)
	{
		outBuffer = NextClipBuffer(inBuffer, tmpPoly0, tmpPoly1);
		prevVertex = nVerts - 1;
		vLast = &inBuffer[prevVertex];
		lastOut = vLast->pos.w < vLast->pos.y;
		nOutput = 0;

		for(int i = 0; i < nVerts; ++i)
		{
			const struct MaggieTransVertex *v0 = &inBuffer[prevVertex];
			const struct MaggieTransVertex *v1 = &inBuffer[i];
			int out = v1->pos.w < v1->pos.y;
			if(out != lastOut)
			{
				// Intersect
				float t = (v0->pos.w - v0->pos.y) / (v1->pos.y - v0->pos.y - v1->pos.w + v0->pos.w);
				if(t < 0.0f) t = 0.0f;
				if(t > 1.0f) t = 1.0f;
				LerpTransVertex(&outBuffer[nOutput++], v0, v1, t, 1);
			}
			if(!out)
			{
				outBuffer[nOutput++] = inBuffer[i];
			}
			prevVertex = i;
			lastOut = out;
		}
		if(nOutput < 3)
			return 0;
		inBuffer = outBuffer;
		nVerts = nOutput;
	}

	if(planes & 0x20)
	{
		outBuffer = NextClipBuffer(inBuffer, tmpPoly0, tmpPoly1);
		prevVertex = nVerts - 1;
		vLast = &inBuffer[prevVertex];
		lastOut = vLast->pos.w < vLast->pos.z;
		nOutput = 0;

		for(int i = 0; i < nVerts; ++i)
		{
			const struct MaggieTransVertex *v0 = &inBuffer[prevVertex];
			const struct MaggieTransVertex *v1 = &inBuffer[i];
			int out = v1->pos.w < v1->pos.z;
			if(out != lastOut)
			{
				// Intersect
				float t = (v0->pos.w - v0->pos.z) / (v1->pos.z - v0->pos.z - v1->pos.w + v0->pos.w);
				if(t < 0.0f) t = 0.0f;
				if(t > 1.0f) t = 1.0f;
				LerpTransVertex(&outBuffer[nOutput++], v0, v1, t, 1);
			}
			if(!out)
			{
				outBuffer[nOutput++] = inBuffer[i];
			}
			prevVertex = i;
			lastOut = out;
		}
		if(nOutput < 3)
			return 0;
		inBuffer = outBuffer;
		nVerts = nOutput;
	}

	if(inBuffer != verts)
	{
		for(int i = 0; i < nVerts; ++i)
			verts[i] = inBuffer[i];
	}
	return nVerts;
}

/*****************************************************************************/

