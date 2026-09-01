#include <stabs.h>

#if __STDC_VERSION__ >= 201112L
 __asm("_maggieRegs=0xdff250;.globl _maggieRegs");  // double underscore for c11 asm
 __asm("_maggieDivRegs=0xdff240;.globl _maggieDivRegs");
#else
 ABSDEF(maggieRegs, 0xdff250);
 ABSDEF(maggieDivRegs, 0xdff240);
#endif