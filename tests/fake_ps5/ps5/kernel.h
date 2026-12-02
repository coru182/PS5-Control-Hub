/* Host stand-in for the PS5 SDK kernel API: test_gta6_sim.c backs it with fake page tables. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
extern off_t KERNEL_OFFSET_PROC_P_VMSPACE;
extern off_t KERNEL_OFFSET_VMSPACE_VM_PMAP;
int32_t kernel_copyin(const void *udaddr, intptr_t kaddr, size_t len);
int32_t kernel_copyout(intptr_t kaddr, void *udaddr, size_t len);
uint64_t kernel_getlong(intptr_t addr);
intptr_t kernel_get_proc(pid_t pid);
int kernel_dynlib_handle(pid_t pid, const char *basename, uint32_t *handle);
intptr_t kernel_dynlib_mapbase_addr(pid_t pid, uint32_t handle);
