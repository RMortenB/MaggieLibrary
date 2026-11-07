TARGET=ModelViewer

AS=vasmm68k_mot
CC=m68k-amigaos-gcc

SOURCES=modelviewer.c \
		MaggieObject.c \
		MaggieObjLoader.c \
		DynamicArray.c \
		AsmUtils.s

ASFLAGS=-m68080 -m68881 -quiet -Fhunk

CFLAGS=-std=c11 -noixemul -O3 -fno-unsafe-math-optimizations -fomit-frame-pointer -m68080 -mhard-float -Wall -Wno-unused-function -DAMIGA=1 -I ../../include
LFLAGS=-L. -noixemul
LDLIBS=-lamiga -lm

OBJSC=$(SOURCES:.c=.o)
OBJS=$(OBJSC:.s=.o)

all: $(TARGET)

$(TARGET): $(OBJS) Makefile
	$(CC) $(LFLAGS) $(OBJS) $(LDLIBS) -o $(TARGET)

%.o: %.s
	$(AS) $(ASFLAGS) -o $@ $<

strip:
	m68k-amigaos-strip $(TARGET)

clean:
	rm -f $(OBJS) $(TARGET)
