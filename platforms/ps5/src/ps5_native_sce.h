#ifndef HAMOOPI_PS5_NATIVE_SCE_H
#define HAMOOPI_PS5_NATIVE_SCE_H

#include <stddef.h>
#include <stdint.h>

int sceSystemServiceLoadExec(const char *path, const char **arguments);
int sceKernelDebugOutText(int channel, const char *text);
int sceKernelUsleep(unsigned int microseconds);
int sceKernelAllocateMainDirectMemory(size_t len, size_t alignment, int type, intptr_t *phys);
int sceKernelMapDirectMemory(void **addr, size_t len, int prot, int flags, intptr_t phys, size_t alignment);
int sceKernelReleaseDirectMemory(intptr_t phys, size_t len);
int sceKernelMunmap(void *addr, size_t len);

#endif
