TARGET=maggie.library

COMPILER=/home/morten/amiga/apollo/ApolloCrossDev/Compilers/GCC-6.50-Patched/bin

AS=vasmm68k_mot
CXX=$(COMPILER)/m68k-amigaos-g++
CC=$(COMPILER)/m68k-amigaos-gcc
AR=$(COMPILER)/m68k-amigaos-ar

STATIC_TARGET=libmaggie.a

SOURCES=maggie.c \
		maggie_funcs.c \
		maggie_transform.c \
		maggie_lighting.c \
		maggie_draw.c \
		maggie_clip.c \
		maggie_linedraw.c \
		maggie_drawspans.c \
		raster/maggie_raster.s \
		maggie_texture.c \
		maggie_buffers.s \
		maggie_edgewalk.s \
		maggie_setuptri.s \
		maggie_setuppoly.s \
		maggie_divsetup.c \
		maggie_softspan.c \
		raster/maggie_softraster.s \
		maggie_dxt1.c \
		maggie_stabs.c \
		maggie_debug.c

#		maggie_raster32.c \
#		maggie_raster16.c \

ASFLAGS=-m68080 -m68882 -quiet -Fhunk -I /opt/amiga/m68k-amigaos/ndk-include

# -fexcess-precision=fast: -Ofast implies it, but -std=c11 silently forces it
# back to `standard`, which makes the backend round every float intermediate to
# single via a Dn round-trip. That inflates live ranges past the 8 FPU registers
# and the setup code ends up spilling extended (12-byte) values to the stack -
# 1320 such spills library-wide, ~40 of them per triangle in DrawTriangle alone.
# Restoring `fast` keeps intermediates in the register file (which is also more
# accurate, not less) and removes essentially all of them.
#
# -MMD -MP: emit header dependencies. This matters more than usual here - the asm
# reaches into MaggieBase at offsets hardcoded as MB_* in raster/raster_structs.i,
# and _Static_asserts in maggie_draw.c are what keep the two honest. Without
# header deps an edit to maggie_internal.h left stale objects behind, so those
# asserts were never re-evaluated and a moved field corrupted silently.
CFLAGS=-std=c11 -fexcess-precision=fast -noixemul -Ofast -fno-unsafe-math-optimizations -fomit-frame-pointer -m68080 -mregparm -mhard-float -I include -Wdouble-promotion -MMD -MP

# Optional profiling build, TextOut'd per frame at magEndScene. Needs nothing from
# the game — leave the game uninstrumented. (This is the lib's own profiler, NOT
# -finstrument-functions; the latter would need the game's __cyg_* hooks to link.)
#
#   make static PROFILE=1   Frame / Clear / Spans / Setup (+Trans/TexGen/Light)
#                           and per-primitive averages. Spans is the raster,
#                           Setup is the CPU cost of feeding it.
#   make static PROFILE=2   also the per-edge timer. It calls GetClocks twice per
#                           edge and nearly doubles DrawEdge, so it inflates both
#                           Lines and Setup - read it on its own, not alongside
#                           the raster-vs-setup split.
#
# Must be a number: it is passed through as the value of the PROFILE macro.
ifdef PROFILE
CFLAGS += -DPROFILE=$(PROFILE)
endif

# Diagnostic: runs oow below full scale, which moves every pixel to a lower reciprocal-ROM
# index without changing the coordinate, because uow and the biases scale with it.
#   make static OOW_SCALE_DIV=1.6f    near point lands on ROM index 159 instead of 255
ifdef OOW_SCALE_DIV
CFLAGS += -DOOW_SCALE_DIV=$(OOW_SCALE_DIV)
endif

# Boundary the texture DATA is aligned to (not the magTexture header). The chipset is handed
# GetTextureData(), so this is the alignment it actually sees.
#   make static TEXTURE_DATA_ALIGN=64
ifdef TEXTURE_DATA_ALIGN
CFLAGS += -DTEXTURE_DATA_ALIGN=$(TEXTURE_DATA_ALIGN)
endif

# Treats the machine as Apollo board n, e.g. 2 runs the V2 path (software spans, two-operand
# asm) on a V4. Only maggie_funcs.o reads it, and nothing rebuilds on a changed -D, so touch
# maggie_funcs.c when switching.
#   make MAGGIE_FORCE_BOARD=2
ifdef MAGGIE_FORCE_BOARD
CFLAGS += -DMAGGIE_FORCE_BOARD=$(MAGGIE_FORCE_BOARD)
endif

LFLAGS=-nostartfiles
LDLIBS=

OBJSC=$(SOURCES:.c=.o)
OBJS=$(OBJSC:.s=.o)

# The V2 cores (Apollo boards 1, 2, 6) lack the three-operand FPU forms, so the asm the software
# path runs is assembled a second time with them expanded to two-operand pairs (fpu2op.awk), its
# public symbols suffixed V2. MaggiePresent's board ID picks the set at init.
V2_SOURCES=maggie_setuptri.s maggie_setuppoly.s maggie_edgewalk.s maggie_buffers.s
V2_OBJS=$(addprefix v2/,$(V2_SOURCES:.s=.o))
OBJS+=$(V2_OBJS)

# V4 cores from 12969 on run the FPU on e0-e23 and its three-operand forms wrongly, so the asm is assembled a
# third time re-encoded for the new FPU (fpu12.py), its public symbols suffixed V12. lib->newFPU picks the set at init.
V12_SOURCES=$(V2_SOURCES) raster/maggie_raster.s
V12_INCS=$(addprefix v12/raster/,edge_walk.inc raster_affine.inc raster_affine_depth.inc \
	raster_perspective16.inc raster_perspective16_depth.inc raster_perspective_hw.inc)
V12_OBJS=$(addprefix v12/,$(V12_SOURCES:.s=.o))
OBJS+=$(V12_OBJS)
DEPS=$(filter %.d,$(SOURCES:.c=.d))

# Static-library variant: the same objects as the resident build, minus the
# resident entry glue in maggie.c (romTag/functionTable/maggieInit/Open/Close/
# Expunge), plus the plain-C context lifecycle in maggie_static.c. Built with
# the identical CFLAGS so the -mregparm/-mhard-float ABI matches the callers.
STATIC_OBJS=$(filter-out maggie.o,$(OBJS)) maggie_static.o

all: $(SOURCES) $(TARGET) $(STATIC_TARGET) Makefile

$(TARGET): $(OBJS) Makefile
	$(CC) $(LFLAGS) $(OBJS) $(LDLIBS) -o $(TARGET)

$(STATIC_TARGET): $(STATIC_OBJS) Makefile
	rm -f $(STATIC_TARGET)
	$(AR) rcs $(STATIC_TARGET) $(STATIC_OBJS)

static: $(STATIC_TARGET)

purge: clean
	rm -f $(TARGET)

strip:
	m68k-amigaos-strip $(TARGET)

clean:
	rm -f $(OBJS) $(DEPS) maggie_static.o maggie_static.d $(TARGET) $(STATIC_TARGET)
	rm -rf v2 v12

# The .s files have no automatic dependency scanning, so name the shared include
# explicitly - it carries the hardcoded MaggieBase offsets.
raster/maggie_raster.o maggie_buffers.o maggie_edgewalk.o maggie_setuptri.o maggie_setuppoly.o: raster/raster_structs.i
maggie_edgewalk.o: raster/edge_walk.inc
raster/maggie_softraster.o: raster/raster_structs.i raster/raster_soft_run.inc raster/raster_soft_scan.inc

v2/%.s: %.s fpu2op.awk
	@mkdir -p $(dir $@)
	awk -f fpu2op.awk $< > $@

v2/raster/edge_walk.inc: raster/edge_walk.inc fpu2op.awk
	@mkdir -p $(dir $@)
	awk -f fpu2op.awk $< > $@

v12/%.s: %.s fpu12.py
	@mkdir -p $(dir $@)
	python3 fpu12.py $< $@

v12/raster/%.inc: raster/%.inc fpu12.py
	@mkdir -p $(dir $@)
	python3 fpu12.py $< $@

.PRECIOUS: v12/%.s v12/raster/%.inc

$(V12_OBJS): raster/raster_structs.i
v12/raster/maggie_raster.o: ASFLAGS+=-DDEPTH_ALIGN_RUNS=1
v12/maggie_buffers.o: ASFLAGS+=-DV128_CLEAR=1
v12/maggie_edgewalk.o: v12/raster/edge_walk.inc
v12/raster/maggie_raster.o: $(V12_INCS)
$(V2_OBJS): raster/raster_structs.i
v2/maggie_edgewalk.o: v2/raster/edge_walk.inc
raster/maggie_raster.o: raster/raster_affine.inc raster/raster_affine_depth.inc \
	raster/raster_perspective16.inc raster/raster_perspective16_depth.inc \
	raster/raster_perspective_hw.inc

-include $(DEPS) maggie_static.d
