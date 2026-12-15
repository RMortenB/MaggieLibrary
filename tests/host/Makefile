CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wno-unused-variable -Wno-unused-parameter -Wno-unused-function -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
CPPFLAGS = -DMAGGIE_HOST_TEST -I../../include -I../.. -Iinclude

SRCS = ../../maggie_funcs.c ../../maggie_texture.c ../../maggie_clip.c check.c stubs.c

.PHONY: run before clean

run: maggie-host
	./maggie-host

before: before-host
	./before-host positions; test $$? -ne 0
	./before-host indices; test $$? -ne 0
	./before-host identifier; test $$? -ne 0
	./before-host triangle; test $$? -ne 0
	./before-host polygon; test $$? -ne 0
	./before-host sprites; test $$? -ne 0

maggie-host: $(SRCS) ../../maggie_internal.h include/exec/types.h include/proto/exec.h
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(SRCS)

before-host: before.c
	$(CC) $(CFLAGS) -o $@ before.c

clean:
	rm -f maggie-host before-host
