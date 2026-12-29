#include <actual/mm.h>
#include <actual/console.h>
#include <actual/string.h>
#include <actual/errno.h>
#include <actual/arch.h>

extern char _kernel_end[];

struct block {
	u32 size;              /* usable bytes following this header */
	struct block *next;    /* valid only while on the free list */
	u32 magic;
} __aligned(16);

#define BLOCK_MAGIC_FREE 0xF4EEB10Cu
#define BLOCK_MAGIC_USED 0xA110C8EDu

static struct block *free_list;
static uintptr_t heap_begin, heap_end;
static size_t heap_total, heap_used;

static void *heap_try_grow_locked(size_t size)
{
	size_t need = ALIGN_UP(size, 16);
	struct block *b = free_list;
	struct block *prev = NULL;
	while (b) {
		if (b->size >= need) {
			if (b->size >= need + sizeof(struct block) + 16) {
				struct block *rest = (struct block *)((u8 *)(b + 1) + need);
				rest->size = b->size - need - sizeof(struct block);
				rest->magic = BLOCK_MAGIC_FREE;
				rest->next = b->next;
				if (prev)
					prev->next = rest;
				else
					free_list = rest;
				b->size = need;
			} else {
				if (prev)
					prev->next = b->next;
				else
					free_list = b->next;
			}
			b->magic = BLOCK_MAGIC_USED;
			b->next = NULL;
			heap_used += b->size;
			return b + 1;
		}
		prev = b;
		b = b->next;
	}
	return NULL;
}

void mm_init(u64 mem_lower_kb, u64 mem_upper_kb, uintptr_t kernel_end)
{
	u64 limit;
	u64 want;
	(void)mem_lower_kb;
	heap_begin = ALIGN_UP(kernel_end, 16);
	/* Reserve up to 24 MiB for the kernel heap, but stay inside RAM. */
	limit = 0x100000ULL + mem_upper_kb * 1024ULL;
	want = (u64)heap_begin + 24ULL * 1024ULL * 1024ULL;
	if (limit <= 0x100000ULL)
		limit = (u64)heap_begin + 4ULL * 1024ULL * 1024ULL;
	if (want > limit)
		want = limit;
	if (want > 0xffffffffULL)
		want = 0xfffff000ULL;
	if (want < (u64)heap_begin + 512ULL * 1024ULL)
		panic("not enough memory for kernel heap (end=0x%x)",
		    (u32)heap_begin);
	heap_end = ALIGN_DOWN((uintptr_t)want, 16);
	heap_total = heap_end - heap_begin;
	free_list = (struct block *)heap_begin;
	free_list->size = heap_total - sizeof(struct block);
	free_list->next = NULL;
	free_list->magic = BLOCK_MAGIC_FREE;
	heap_used = 0;
}

void *kmalloc(size_t size)
{
	arch_flags_t flags;
	void *p;
	if (size == 0)
		size = 1;
	flags = arch_irq_save();
	p = heap_try_grow_locked(size);
	arch_irq_restore(flags);
	return p;
}

void *kzalloc(size_t size)
{
	void *p = kmalloc(size);
	if (p)
		memset(p, 0, size);
	return p;
}

static void kfree_locked(void *ptr)
{
	struct block *b, *prev = NULL, *cur;
	if (!ptr)
		return;
	b = ((struct block *)ptr) - 1;
	if (b->magic != BLOCK_MAGIC_USED)
		panic("kfree: bad pointer %p", ptr);
	heap_used -= b->size;
	b->magic = BLOCK_MAGIC_FREE;
	cur = free_list;
	while (cur && cur < b) {
		prev = cur;
		cur = cur->next;
	}
	b->next = cur;
	if (prev)
		prev->next = b;
	else
		free_list = b;
	if (cur && (u8 *)(b + 1) + b->size == (u8 *)cur) {
		b->size += sizeof(struct block) + cur->size;
		b->next = cur->next;
		cur->magic = 0;
	}
	if (prev && (u8 *)(prev + 1) + prev->size == (u8 *)b) {
		prev->size += sizeof(struct block) + b->size;
		prev->next = b->next;
		b->magic = 0;
	}
}

void kfree(void *ptr)
{
	arch_flags_t flags = arch_irq_save();
	kfree_locked(ptr);
	arch_irq_restore(flags);
}

void *krealloc(void *ptr, size_t size)
{
	arch_flags_t flags;
	struct block *b;
	void *np;
	if (!ptr)
		return kmalloc(size);
	flags = arch_irq_save();
	b = ((struct block *)ptr) - 1;
	if (b->size >= size) {
		arch_irq_restore(flags);
		return ptr;
	}
	np = heap_try_grow_locked(size);
	if (!np) {
		arch_irq_restore(flags);
		return NULL;
	}
	memcpy(np, ptr, b->size);
	kfree_locked(ptr);
	arch_irq_restore(flags);
	return np;
}

void mm_stats(size_t *total, size_t *used, size_t *free_bytes)
{
	if (total)
		*total = heap_total;
	if (used)
		*used = heap_used;
	if (free_bytes)
		*free_bytes = heap_total - heap_used;
}
