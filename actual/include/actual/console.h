#ifndef ACTUAL_CONSOLE_H
#define ACTUAL_CONSOLE_H

#include <actual/types.h>

void console_init(void);
void console_putc(char c);
void console_write(const char *s, size_t len);
void console_puts(const char *s);
int console_vprintf(const char *fmt, va_list ap);
int console_printf(const char *fmt, ...);
void panic(const char *fmt, ...) __noreturn;

#endif
