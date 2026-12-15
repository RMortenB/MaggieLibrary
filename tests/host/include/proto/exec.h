#ifndef MAGGIE_HOST_PROTO_EXEC_H
#define MAGGIE_HOST_PROTO_EXEC_H

#include <exec/types.h>

struct Library
{
	unsigned char pad[64];
};

struct ExecBase
{
	int pad;
};

void *host_AllocMem(unsigned long size, unsigned long flags);
void host_FreeMem(void *ptr, unsigned long size);

#define AllocMem(size, flags) host_AllocMem((unsigned long)(size), (unsigned long)(flags))
#define FreeMem(ptr, size) host_FreeMem((ptr), (unsigned long)(size))
#define ObtainSemaphore(sem) ((void)(sem))
#define ReleaseSemaphore(sem) ((void)(sem))

#endif
