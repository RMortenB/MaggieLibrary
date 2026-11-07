// OpenGL reference for ModelViewer: the same model, matrices, depth range, culling and filtering, rendered offscreen
// through EGL at each multiple of 36 degrees and saved as glcapNN.ppm. Usage: modelviewer_gl [model.obj], default ../Panda/Panda.obj.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <EGL/egl.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include "maggie_vec.h"

#define XRES 640
#define YRES 360

/*****************************************************************************/

typedef struct { float x, y, z, u, v; } Vertex;

static Vertex *vertices;
static int nVertices;
static char textureFile[512];

// Positions and texture coordinates only, fanned into triangles in file order, v flipped - as MaggieObjLoader does.
static int LoadObj(const char *fileName)
{
	FILE *fp = fopen(fileName, "r");
	if(!fp)
		return 0;

	int nPos = 0, nUV = 0, cap = 0;
	vec3 *pos = malloc(sizeof(vec3) * 65536);
	float (*uv)[2] = malloc(sizeof(float) * 2 * 65536);
	char line[1024], mtl[512] = "";

	while(fgets(line, sizeof(line), fp))
	{
		if(!strncmp(line, "v ", 2))
		{
			sscanf(line + 2, "%f %f %f", &pos[nPos].x, &pos[nPos].y, &pos[nPos].z);
			nPos++;
		}
		else if(!strncmp(line, "vt ", 3))
		{
			sscanf(line + 3, "%f %f", &uv[nUV][0], &uv[nUV][1]);
			uv[nUV][1] = 1.0f - uv[nUV][1];
			nUV++;
		}
		else if(!strncmp(line, "mtllib ", 7))
			sscanf(line + 7, "%511s", mtl);
		else if(!strncmp(line, "f ", 2))
		{
			int vi[16], ti[16], n = 0;
			for(char *tok = strtok(line + 2, " \t\r\n"); tok && n < 16; tok = strtok(NULL, " \t\r\n"))
			{
				vi[n] = atoi(tok) - 1;
				char *slash = strchr(tok, '/');
				ti[n] = slash ? atoi(slash + 1) - 1 : 0;
				n++;
			}
			for(int i = 1; i + 1 < n; ++i)
			{
				if(nVertices + 3 > cap)
				{
					cap = cap ? cap * 2 : 4096;
					vertices = realloc(vertices, sizeof(Vertex) * cap);
				}
				int c[3] = { 0, i, i + 1 };
				for(int k = 0; k < 3; ++k)
				{
					Vertex *dst = &vertices[nVertices++];
					dst->x = pos[vi[c[k]]].x;
					dst->y = pos[vi[c[k]]].y;
					dst->z = pos[vi[c[k]]].z;
					dst->u = nUV ? uv[ti[c[k]]][0] : 0.0f;
					dst->v = nUV ? uv[ti[c[k]]][1] : 0.0f;
				}
			}
		}
	}
	fclose(fp);
	free(pos);
	free(uv);

	// map_Kd from the material library, relative to the model's directory.
	char dir[512];
	strcpy(dir, fileName);
	char *slash = strrchr(dir, '/');
	if(slash)
		slash[1] = 0;
	else
		dir[0] = 0;
	char mtlPath[1024];
	snprintf(mtlPath, sizeof(mtlPath), "%s%s", dir, mtl);
	fp = fopen(mtlPath, "r");
	if(fp)
	{
		while(fgets(line, sizeof(line), fp))
		{
			char name[512];
			if(sscanf(line, " map_Kd %511s", name) == 1)
				snprintf(textureFile, sizeof(textureFile), "%s%s", dir, name);
		}
		fclose(fp);
	}
	return nVertices > 0;
}

/*****************************************************************************/

// The top level of a DXT1 .dds, decoded to RGBA with the standard 1/3 and 2/3 palette.
static unsigned char *LoadDDS(const char *fileName, int *size)
{
	FILE *fp = fopen(fileName, "rb");
	if(!fp)
		return NULL;
	unsigned char header[128];
	if(fread(header, 1, 128, fp) != 128 || memcmp(header, "DDS ", 4) || memcmp(header + 84, "DXT1", 4))
	{
		fclose(fp);
		return NULL;
	}
	int w = header[16] | (header[17] << 8) | (header[18] << 16) | (header[19] << 24);
	unsigned char *blocks = malloc(w * w / 2);
	if(fread(blocks, 1, w * w / 2, fp) != (size_t)(w * w / 2))
	{
		fclose(fp);
		free(blocks);
		return NULL;
	}
	fclose(fp);

	unsigned char *rgba = malloc(w * w * 4);
	const unsigned char *b = blocks;
	for(int by = 0; by < w; by += 4)
	{
		for(int bx = 0; bx < w; bx += 4, b += 8)
		{
			unsigned c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
			unsigned bits = b[4] | (b[5] << 8) | (b[6] << 16) | ((unsigned)b[7] << 24);
			int pal[4][4];
			int e[2][3] = { { (c0 >> 11) * 255 / 31, ((c0 >> 5) & 63) * 255 / 63, (c0 & 31) * 255 / 31 },
							{ (c1 >> 11) * 255 / 31, ((c1 >> 5) & 63) * 255 / 63, (c1 & 31) * 255 / 31 } };
			for(int k = 0; k < 3; ++k)
			{
				pal[0][k] = e[0][k];
				pal[1][k] = e[1][k];
				if(c0 > c1)
				{
					pal[2][k] = (2 * e[0][k] + e[1][k]) / 3;
					pal[3][k] = (e[0][k] + 2 * e[1][k]) / 3;
				}
				else
				{
					pal[2][k] = (e[0][k] + e[1][k]) / 2;
					pal[3][k] = 0;
				}
			}
			pal[0][3] = pal[1][3] = pal[2][3] = 255;
			pal[3][3] = (c0 > c1) ? 255 : 0;
			for(int i = 0; i < 16; ++i)
			{
				int idx = (bits >> (2 * i)) & 3;
				unsigned char *dst = rgba + ((by + i / 4) * w + bx + i % 4) * 4;
				for(int k = 0; k < 4; ++k)
					dst[k] = (unsigned char)pal[idx][k];
			}
		}
	}
	free(blocks);
	*size = w;
	return rgba;
}

/*****************************************************************************/

int main(int argc, char *argv[])
{
	const char *modelFile = (argc > 1) ? argv[1] : "../Panda/Panda.obj";
	if(!LoadObj(modelFile))
	{
		printf("Can't load %s\n", modelFile);
		return 20;
	}

	EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	EGLint major, minor;
	if(!eglInitialize(dpy, &major, &minor))
	{
		printf("No EGL display\n");
		return 20;
	}
	const EGLint cfgAttr[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
							   EGL_DEPTH_SIZE, 24, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE };
	EGLConfig cfg;
	EGLint nCfg;
	eglChooseConfig(dpy, cfgAttr, &cfg, 1, &nCfg);
	const EGLint pbAttr[] = { EGL_WIDTH, XRES, EGL_HEIGHT, YRES, EGL_NONE };
	EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pbAttr);
	eglBindAPI(EGL_OPENGL_API);
	EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, NULL);
	if(!nCfg || surf == EGL_NO_SURFACE || ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ctx))
	{
		printf("No EGL pbuffer context\n");
		return 20;
	}
	printf("GL: %s / %s\n", glGetString(GL_VENDOR), glGetString(GL_RENDERER));

	int texSize = 0;
	unsigned char *rgba = textureFile[0] ? LoadDDS(textureFile, &texSize) : NULL;
	if(!rgba)
	{
		printf("Can't load texture %s\n", textureFile);
		return 20;
	}
	GLuint tex;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, texSize, texSize, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	// MAG_DRAWMODE_BILINEAR | MAG_DRAWMODE_MIPMAP: bilinear within the level, the level chosen per pixel.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
	glEnable(GL_TEXTURE_2D);

	// Exactly the ModelViewer's matrices, from the same maggie_vec.h. They are row-vector matrices, so their memory is the column-major
	// transpose GL wants: they load as they are.
	mat4 perspective, viewMatrix, cameraMatrix, centre;
	mat4_perspective(&perspective, 60.0f, 9.0f / 16.0f, 2.0f, 10.0f);
	perspective.m[1][1] *= -1.0f;
	vec3 camPos = { 0.0f, 0.5f, 5.0f };
	vec3 camTarget = { 0.0f, 0.0f, 0.0f };
	vec3 camUp = { 0.0f, 1.0f, 0.0f };
	mat4_LookAt(&cameraMatrix, &camPos, &camTarget, &camUp);
	mat4_identity(&viewMatrix);	// mat4_inverse leaves it untouched if the camera matrix were singular
	mat4_inverse(&viewMatrix, &cameraMatrix);
	mat4_translate(&centre, 0.0f, -1.05f, 0.0f);

	// maggie.library's z is z/w in 0..1; GL's depth range maps -1..1, so remap 0..1 onto it with an extra scale and bias.
	mat4 glDepth;
	mat4_identity(&glDepth);
	glDepth.m[2][2] = 2.0f;
	glDepth.m[3][2] = -1.0f;
	mat4 projection;
	mat4_mul(&projection, &glDepth, &perspective);

	glViewport(0, 0, XRES, YRES);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	// maggie.library keeps a triangle whose area is <= 0 in its screen coordinates, and GL's window coordinates are the same numbers
	// (both rows are (ndc y + 1) * height / 2), so those are clockwise to GL: this culls what the library culls with CULL_CCW clear.
	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CW);
	glCullFace(GL_BACK);

	unsigned char *pixels = malloc(XRES * YRES * 3);
	for(int k = 0; k < 10; ++k)
	{
		mat4 rotY, world, modelView;
		mat4_rotateY(&rotY, (float)k * 36.0f * 3.1415927f / 180.0f);
		mat4_mul(&world, &rotY, &centre);
		mat4_mul(&modelView, &viewMatrix, &world);

		glMatrixMode(GL_PROJECTION);
		glLoadMatrixf(&projection.m[0][0]);
		glMatrixMode(GL_MODELVIEW);
		glLoadMatrixf(&modelView.m[0][0]);

		glClearColor(0x11 / 255.0f, 0x22 / 255.0f, 0x33 / 255.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glBegin(GL_TRIANGLES);
		for(int i = 0; i < nVertices; ++i)
		{
			glTexCoord2f(vertices[i].u, vertices[i].v);
			glVertex3f(vertices[i].x, vertices[i].y, vertices[i].z);
		}
		glEnd();
		glFinish();

		// GL's rows run bottom-up, and the projection's flipped y already put the image upside down in them, so they read out top-down.
		glReadPixels(0, 0, XRES, YRES, GL_RGB, GL_UNSIGNED_BYTE, pixels);
		char name[32];
		snprintf(name, sizeof(name), "glcap%02d.ppm", k);
		FILE *fp = fopen(name, "wb");
		fprintf(fp, "P6\n%d %d\n255\n", XRES, YRES);
		fwrite(pixels, 1, XRES * YRES * 3, fp);
		fclose(fp);
	}
	printf("Wrote glcap00.ppm .. glcap09.ppm\n");

	eglTerminate(dpy);
	return 0;
}
