#ifndef ACTUAL_STRING_H
#define ACTUAL_STRING_H

#include <actual/types.h>

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
size_t strnlen(const char *s, size_t max);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *haystack, const char *needle);
char *strcat(char *dst, const char *src);
int atoi(const char *s);
int parse_uint(const char *s, u32 *out, int base);

/* Bounded string copy; always NUL terminates. */
size_t strlcpy(char *dst, const char *src, size_t size);

#endif
