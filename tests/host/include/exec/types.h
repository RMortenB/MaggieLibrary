#ifndef MAGGIE_HOST_EXEC_TYPES_H
#define MAGGIE_HOST_EXEC_TYPES_H

#include <stddef.h>
#include <stdint.h>

typedef uint16_t UWORD;
typedef uintptr_t ULONG;
typedef uint8_t UBYTE;
typedef int8_t BYTE;
typedef int16_t WORD;
typedef int32_t LONG;
typedef void *APTR;

#define MEMF_ANY 0L
#define MEMF_CLEAR 0x10000L

#endif
