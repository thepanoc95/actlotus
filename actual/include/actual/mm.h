#ifndef ACTUAL_MM_H
#define ACTUAL_MM_H

#include <actual/types.h>

void mm_init(u64 mem_lower_kb, u64 mem_upper_kb, uintptr_t kernel_end);
void *kmalloc(size_t size);
void *kzalloc(size_t size);
void *krealloc(void *ptr, size_t size);
void kfree(void *ptr);
void mm_stats(size_t *total, size_t *used, size_t *free_bytes);

#endif
