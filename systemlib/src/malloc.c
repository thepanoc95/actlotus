#include "internal.h"
#include <stdlib.h>
#include <string.h>
#include <actual/system.h>

/*
 * Small, dependency-free boundary-tag allocator.
 *
 * The heap is grown in 64 KiB arenas obtained from the backend's mem_map
 * operation (anonymous private memory).  Blocks are aligned to 16 bytes
 * and freed blocks are coalesced within their arena.  This is deliberately
 * simple and deterministic; a future release can swap in a segregated
 * allocator without changing the public interface or backend contract.
 */

#define ALIGNMENT 16u
#define ARENA_MIN (64u * 1024u)
#define ARENA_MASK (~(size_t)(ALIGNMENT - 1u))

struct block {
	size_t size;             /* total block bytes, including this header */
	struct block *prev;
	struct block *next;
	size_t free;             /* nonzero when available */
	unsigned int magic;      /* BLOCK_MAGIC when allocated */
	unsigned int pad;
} __attribute__((aligned(ALIGNMENT)));

struct arena {
	struct arena *next;
	size_t size;
	struct block *first;
} __attribute__((aligned(ALIGNMENT)));

#define BLOCK_MAGIC 0x41435442u
#define BLOCK_FREED 0x41435446u

static struct arena *arenas;

size_t __actual_align_up(size_t value, size_t align)
{
	return (value + align - 1u) & ~(align - 1u);
}

static size_t arena_header_size(void)
{
	return __actual_align_up(sizeof(struct arena), ALIGNMENT);
}

static struct block *arena_new(size_t need)
{
	const struct actual_sys_ops *ops = __actual_ops();
	uintptr_t base = 0;
	size_t chunk = ARENA_MIN;
	size_t hdr = arena_header_size();
	struct arena *a;
	struct block *b;
	long rv;

	if (need > SIZE_MAX - hdr - sizeof(struct block)) {
		errno = ENOMEM;
		return NULL;
	}
	if (need + hdr + sizeof(struct block) > chunk) {
		chunk = __actual_align_up(need + hdr + sizeof(struct block),
		    ALIGNMENT);
		if (chunk < need) {
			errno = ENOMEM;
			return NULL;
		}
	}
	if (ops == NULL || ops->mem_map == NULL) {
		errno = ENOSYS;
		return NULL;
	}
	rv = ops->mem_map(chunk, ACTUAL_PROT_READ | ACTUAL_PROT_WRITE,
	    ACTUAL_MAP_PRIVATE | ACTUAL_MAP_ANONYMOUS, &base);
	if (rv < 0) {
		errno = (int)-rv;
		return NULL;
	}
	a = (struct arena *)base;
	a->next = arenas;
	a->size = chunk;
	b = (struct block *)((unsigned char *)base + hdr);
	b->size = chunk - hdr;
	b->prev = NULL;
	b->next = NULL;
	b->free = 1;
	b->magic = 0;
	a->first = b;
	arenas = a;
	return b;
}

static void split_block(struct block *b, size_t need)
{
	if (b->size >= need + sizeof(struct block) + ALIGNMENT) {
		struct block *rest = (struct block *)((unsigned char *)b + need);

		rest->size = b->size - need;
		rest->prev = b;
		rest->next = b->next;
		rest->free = 1;
		rest->magic = 0;
		if (rest->next != NULL)
			rest->next->prev = rest;
		b->next = rest;
		b->size = need;
	}
}

void *malloc(size_t size)
{
	size_t need, payload;
	struct arena *a;
	struct block *b;

	if (size == 0)
		size = 1;
	if (size > SIZE_MAX - sizeof(struct block) - (ALIGNMENT - 1u)) {
		errno = ENOMEM;
		return NULL;
	}
	payload = __actual_align_up(size, ALIGNMENT);
	need = payload + sizeof(struct block);

	for (a = arenas; a != NULL; a = a->next) {
		for (b = a->first; b != NULL; b = b->next) {
			if (b->free && b->size >= need) {
				split_block(b, need);
				b->free = 0;
				b->magic = BLOCK_MAGIC;
				return (unsigned char *)b + sizeof(struct block);
			}
		}
	}
	b = arena_new(need);
	if (b == NULL)
		return NULL;
	split_block(b, need);
	b->free = 0;
	b->magic = BLOCK_MAGIC;
	return (unsigned char *)b + sizeof(struct block);
}

void free(void *ptr)
{
	struct block *b, *n, *p;

	if (ptr == NULL)
		return;
	b = (struct block *)((unsigned char *)ptr - sizeof(struct block));
	if (b->magic != BLOCK_MAGIC) {
		/* Ignore double-free or corrupt pointers rather than crashing. */
		return;
	}
	b->magic = BLOCK_FREED;
	b->free = 1;

	n = b->next;
	if (n != NULL && n->free) {
		b->size += n->size;
		b->next = n->next;
		if (n->next != NULL)
			n->next->prev = b;
		n->magic = BLOCK_FREED;
	}
	p = b->prev;
	if (p != NULL && p->free) {
		p->size += b->size;
		p->next = b->next;
		if (b->next != NULL)
			b->next->prev = p;
	}
}

void *calloc(size_t nmemb, size_t size)
{
	size_t total;
	void *p;

	if (nmemb != 0 && size > SIZE_MAX / nmemb) {
		errno = ENOMEM;
		return NULL;
	}
	total = nmemb * size;
	p = malloc(total);
	if (p != NULL)
		memset(p, 0, total);
	return p;
}

void *reallocarray(void *ptr, size_t nmemb, size_t size)
{
	if (nmemb != 0 && size > SIZE_MAX / nmemb) {
		errno = ENOMEM;
		return NULL;
	}
	return realloc(ptr, nmemb * size);
}

void *realloc(void *ptr, size_t size)
{
	struct block *b, *n;
	size_t need, payload, old_payload;
	void *np;

	if (ptr == NULL)
		return malloc(size);
	b = (struct block *)((unsigned char *)ptr - sizeof(struct block));
	if (b->magic != BLOCK_MAGIC) {
		errno = EINVAL;
		return NULL;
	}
	if (size == 0) {
		free(ptr);
		return NULL;
	}
	if (size > SIZE_MAX - sizeof(struct block) - (ALIGNMENT - 1u)) {
		errno = ENOMEM;
		return NULL;
	}
	payload = __actual_align_up(size, ALIGNMENT);
	need = payload + sizeof(struct block);
	old_payload = b->size - sizeof(struct block);
	if (payload <= old_payload) {
		split_block(b, need);
		return ptr;
	}
	n = b->next;
	if (n != NULL && n->free && b->size + n->size >= need) {
		b->size += n->size;
		b->next = n->next;
		if (n->next != NULL)
			n->next->prev = b;
		n->magic = BLOCK_FREED;
		split_block(b, need);
		return ptr;
	}
	np = malloc(size);
	if (np == NULL)
		return NULL;
	memcpy(np, ptr, old_payload < size ? old_payload : size);
	free(ptr);
	return np;
}
