#include <actual/console.h>
#include <actual/platform.h>
#include <actual/arch.h>
#include <actual/string.h>
#include <actual/ctype.h>

static int console_ready;

void console_init(void)
{
	platform_console_init();
	console_ready = 1;
}

void console_putc(char c)
{
	if (!console_ready) {
		platform_console_putc(c);
		return;
	}
	platform_console_putc(c);
}

void console_write(const char *s, size_t len)
{
	size_t i;
	for (i = 0; i < len; i++)
		console_putc(s[i]);
}

void console_puts(const char *s)
{
	console_write(s, strlen(s));
}

static void print_uint(u32 v, unsigned base, int upper, int width, char pad)
{
	char buf[32];
	const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	int n = 0;
	do {
		buf[n++] = digits[v % base];
		v /= base;
	} while (v);
	while (n < width--)
		console_putc(pad);
	while (n)
		console_putc(buf[--n]);
}

static void print_uint64(u64 v, unsigned base, int upper)
{
	u64 div = 1;
	char buf[32];
	int n = 0;
	if (base == 16) {
		print_uint((u32)(v >> 32), 16, upper, 8, '0');
		print_uint((u32)v, 16, upper, 8, '0');
		return;
	}
	if (base == 10) {
		while (v / div >= 10 && div < (u64)10000000000000000000ULL / 10)
			div *= 10;
		while (div) {
			buf[n++] = (char)('0' + (int)(v / div));
			v %= div;
			div /= 10;
		}
	}
	while (n)
		console_putc(buf[--n]);
}

int console_vprintf(const char *fmt, va_list ap)
{
	int count = 0;
	const char *p = fmt;
	arch_flags_t flags = arch_irq_save();
	while (*p) {
		int width = 0, zero = 0, is_long = 0, is_llong = 0;
		if (*p != '%') {
			console_putc(*p++);
			count++;
			continue;
		}
		p++;
		if (*p == '0') {
			zero = 1;
			p++;
		}
		while (isdigit(*p)) {
			width = width * 10 + (*p - '0');
			p++;
		}
		if (*p == 'l') {
			is_long = 1;
			p++;
			if (*p == 'l') {
				is_llong = 1;
				p++;
			}
		} else if (*p == 'z' || *p == 'j' || *p == 't') {
			is_long = 1;
			p++;
		} else if (*p == 'h') {
			p++;
			if (*p == 'h')
				p++;
		}
		switch (*p) {
		case 's': {
			const char *s = va_arg(ap, const char *);
			if (!s)
				s = "(null)";
			while (*s) {
				console_putc(*s++);
				count++;
			}
			break;
		}
		case 'c':
			console_putc((char)va_arg(ap, int));
			count++;
			break;
		case 'd': {
			int v;
			if (is_llong) {
				s64 sv = va_arg(ap, s64);
				if (sv < 0) {
					console_putc('-');
					print_uint64((u64)(-sv), 10, 0);
				} else {
					print_uint64((u64)sv, 10, 0);
				}
				break;
			}
			v = va_arg(ap, int);
			if (v < 0) {
				console_putc('-');
				print_uint((u32)(-v), 10, 0, width, zero ? '0' : ' ');
			} else {
				print_uint((u32)v, 10, 0, width, zero ? '0' : ' ');
			}
			break;
		}
		case 'u': {
			u32 v = is_long ? (u32)va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
			print_uint(v, 10, 0, width, zero ? '0' : ' ');
			break;
		}
		case 'x':
		case 'X': {
			int up = (*p == 'X');
			if (is_llong) {
				print_uint64(va_arg(ap, u64), 16, up);
			} else {
				u32 v = is_long ? (u32)va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
				print_uint(v, 16, up, width, zero ? '0' : ' ');
			}
			break;
		}
		case 'p': {
			u32 v = (u32)(uintptr_t)va_arg(ap, void *);
			console_putc('0');
			console_putc('x');
			print_uint(v, 16, 0, 8, '0');
			break;
		}
		case '%':
			console_putc('%');
			break;
		case '\0':
			p--;
			break;
		default:
			console_putc('%');
			console_putc(*p);
			break;
		}
		p++;
	}
	arch_irq_restore(flags);
	return count;
}

int console_printf(const char *fmt, ...)
{
	va_list ap;
	int rv;
	va_start(ap, fmt);
	rv = console_vprintf(fmt, ap);
	va_end(ap);
	return rv;
}

void panic(const char *fmt, ...)
{
	va_list ap;
	arch_irq_disable();
	console_puts("\n*** KERNEL PANIC: ");
	va_start(ap, fmt);
	console_vprintf(fmt, ap);
	va_end(ap);
	console_puts(" ***\n");
	arch_halt();
}
