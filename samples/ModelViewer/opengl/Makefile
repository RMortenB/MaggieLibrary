# Host build of the OpenGL reference: offscreen through EGL, no window needed.

modelviewer_gl: modelviewer_gl.c Makefile
	gcc -O2 -Wall -Wno-unused-function -I ../../../include -o $@ $< -lEGL -lGL -lGLU -lm

clean:
	rm -f modelviewer_gl glcap*.ppm
