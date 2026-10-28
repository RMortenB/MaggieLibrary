TARGET=Windowed

AS=vasmm68k_mot
CC=m68k-amigaos-gcc

SOURCES=windowed.c

ASFLAGS=-m68080 -m68881 -quiet -Fhunk

CFLAGS=-std=c99 -noixemul -Ofast -fomit-frame-pointer -m68080 -mhard-float -Wall -Wno-unused-function -DAMIGA=1 -I ../../include

LFLAGS=-L. -noixemul
LDLIBS=-lamiga -lm

# `make static` builds the same sample against libmaggie.a, so the binary runs with no
# maggie.library installed. Build the archive first from the repo root: `make static`.
STATICTARGET=WindowedStatic
STATICOBJ=windowed_static.o
MAGGIELIB=../../libmaggie.a

OBJSC=$(SOURCES:.c=.o)
OBJS=$(OBJSC:.s=.o)

all: $(SOURCES) $(TARGET) Makefile

$(TARGET): $(OBJS) Makefile
	$(CC) $(LFLAGS) $(OBJS) $(LDLIBS) -o $(TARGET)

static: $(STATICTARGET)

# Archive before -lamiga/-lm so its members' libm/libc references resolve.
$(STATICTARGET): $(STATICOBJ) $(MAGGIELIB) Makefile
	$(CC) $(LFLAGS) $(STATICOBJ) $(MAGGIELIB) $(LDLIBS) -o $(STATICTARGET)

# -DREGLOG is the register-stream diagnostic: one frame, reglog.txt, exit. Drop it to get the
# interactive sample back (and set MAGLOG to 0 in raster/maggie_raster.s).
$(STATICOBJ): $(SOURCES) Makefile
	$(CC) $(CFLAGS) -DMAGGIE_STATIC -c -o $@ $(SOURCES)

# `make selprobe` builds the receding-floor sel probe. No library change needed.
SELTARGET=SelProbe
SELOBJ=selprobe.o

selprobe: $(SELTARGET)

$(SELTARGET): $(SELOBJ) $(MAGGIELIB) Makefile
	$(CC) $(LFLAGS) $(SELOBJ) $(MAGGIELIB) $(LDLIBS) -o $(SELTARGET)

$(SELOBJ): selprobe.c Makefile
	$(CC) $(CFLAGS) -c -o $@ selprobe.c

# `make shiftprobe` builds the affine-vs-perpixel differential probe. No library change needed.
SHIFTTARGET=ShiftProbe
SHIFTOBJ=shiftprobe.o

shiftprobe: $(SHIFTTARGET)

$(SHIFTTARGET): $(SHIFTOBJ) $(MAGGIELIB) Makefile
	$(CC) $(LFLAGS) $(SHIFTOBJ) $(MAGGIELIB) $(LDLIBS) -o $(SHIFTTARGET)

$(SHIFTOBJ): shiftprobe.c Makefile
	$(CC) $(CFLAGS) -c -o $@ shiftprobe.c

# `make divprobe` builds the divide-core transfer-function probe: three frames, six files, one run.
DIVTARGET=DivProbe
DIVOBJ=divprobe.o

divprobe: $(DIVTARGET)

$(DIVTARGET): $(DIVOBJ) $(MAGGIELIB) Makefile
	$(CC) $(LFLAGS) $(DIVOBJ) $(MAGGIELIB) $(LDLIBS) -o $(DIVTARGET)

$(DIVOBJ): divprobe.c Makefile
	$(CC) $(CFLAGS) -c -o $@ divprobe.c

purge: clean
	rm -f $(TARGET) $(STATICTARGET) $(SELTARGET) $(SHIFTTARGET) $(DIVTARGET)

strip:
	m68k-amigaos-strip $(TARGET)
	m68k-amigaos-strip $(STATICTARGET)

clean:
	rm -f $(OBJS) $(STATICOBJ) $(SELOBJ) $(SHIFTOBJ) $(DIVOBJ) $(TARGET) $(STATICTARGET) $(SELTARGET) $(SHIFTTARGET) $(DIVTARGET)

.PHONY: all static selprobe shiftprobe divprobe purge strip clean
