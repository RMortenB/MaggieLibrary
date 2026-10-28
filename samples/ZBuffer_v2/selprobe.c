#include <stdio.h>
#include <proto/exec.h>

// Opens the library the samples open and prints which path maggieInit picked. Draws nothing.
int main(void)
{
	struct Library *base = OpenLibrary((UBYTE *)"libs/maggie.library", 0);
	if(!base)
	{
		printf("Can't open libs/maggie.library\n");
		return 1;
	}
	printf("id: %s", base->lib_IdString);
	printf("base %08lx open count %d\n", (unsigned long)base, base->lib_OpenCnt);
	printf("hasMaggie = %ld, twoOperandFPU = %ld\n", *(long *)((UBYTE *)base + 46), *(long *)((UBYTE *)base + 158450));
	RemLibrary(base);
	CloseLibrary(base);
	return 0;
}
