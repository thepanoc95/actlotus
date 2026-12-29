#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#define F_RD      0x0001
#define F_WR      0x0002
#define F_EOF     0x0004
#define F_ERR     0x0008
#define F_UNGET   0x0010
#define F_STATIC  0x0040
#define F_CLOSED  0x0080

struct __actual_file {
	int fd;
	unsigned int flags;
	int mode;              /* _IOFBF / _IOLBF / _IONBF */
	int ungot;
	unsigned char *buf;
	size_t cap;
	size_t rpos, rlen;     /* read window */
	size_t wlen;           /* pending write bytes */
	unsigned char owned_buf;
	unsigned char unbuf;
	struct __actual_file *next;
};

static struct __actual_file stdin_file = {
	.fd = 0, .flags = F_RD | F_STATIC, .mode = _IOFBF, .ungot = -1,
};
static struct __actual_file stdout_file = {
	.fd = 1, .flags = F_WR | F_STATIC, .mode = _IOLBF, .ungot = -1,
};
static struct __actual_file stderr_file = {
	.fd = 2, .flags = F_WR | F_STATIC, .mode = _IONBF, .ungot = -1,
};

FILE *stdin = &stdin_file;
FILE *stdout = &stdout_file;
FILE *stderr = &stderr_file;

static struct __actual_file *open_files;

void __actual_stdio_init(void)
{
	/* Static streams are initialized at load time; nothing else is needed. */
}

static int ensure_buf(FILE *f)
{
	if (f->buf != NULL)
		return 0;
	if (f->mode == _IONBF) {
		f->buf = &f->unbuf;
		f->cap = 1;
		f->owned_buf = 0;
		return 0;
	}
	f->buf = malloc(BUFSIZ);
	if (f->buf == NULL) {
		f->buf = &f->unbuf;
		f->cap = 1;
		f->mode = _IONBF;
		f->owned_buf = 0;
		return 0;
	}
	f->cap = BUFSIZ;
	f->owned_buf = 1;
	return 0;
}

static int flush_write(FILE *f)
{
	size_t off = 0;

	if (!(f->flags & F_WR) || f->wlen == 0)
		return 0;
	while (off < f->wlen) {
		ssize_t n = write(f->fd, f->buf + off, f->wlen - off);

		if (n < 0) {
			if (errno == EINTR)
				continue;
			f->flags |= F_ERR;
			/* Keep unwritten bytes in the buffer if possible. */
			if (off > 0) {
				memmove(f->buf, f->buf + off, f->wlen - off);
				f->wlen -= off;
			}
			return EOF;
		}
		if (n == 0) {
			f->flags |= F_ERR;
			return EOF;
		}
		off += (size_t)n;
	}
	f->wlen = 0;
	return 0;
}

static int flush_all(void)
{
	struct __actual_file *files[3];
	struct __actual_file *f;
	int rc = 0;
	size_t i;

	files[0] = &stdin_file;
	files[1] = &stdout_file;
	files[2] = &stderr_file;
	for (i = 0; i < 3; i++) {
		if (!(files[i]->flags & F_CLOSED) && flush_write(files[i]) == EOF)
			rc = EOF;
	}
	for (f = open_files; f != NULL; f = f->next) {
		if (!(f->flags & F_CLOSED) && flush_write(f) == EOF)
			rc = EOF;
	}
	return rc;
}

int __actual_stdio_flush_all(void)
{
	return flush_all();
}

int fflush(FILE *stream)
{
	if (stream == NULL)
		return flush_all();
	if (stream->flags & F_CLOSED) {
		errno = EBADF;
		return EOF;
	}
	return flush_write(stream);
}

static int read_fill(FILE *f)
{
	ssize_t n;

	if (f->rpos < f->rlen)
		return 1;
	if (!(f->flags & F_RD)) {
		f->flags |= F_ERR;
		errno = EBADF;
		return -1;
	}
	if (f->flags & F_CLOSED) {
		f->flags |= F_ERR;
		errno = EBADF;
		return -1;
	}
	ensure_buf(f);
	for (;;) {
		n = read(f->fd, f->buf, f->cap);
		if (n < 0 && errno == EINTR)
			continue;
		break;
	}
	if (n < 0) {
		f->flags |= F_ERR;
		return -1;
	}
	if (n == 0) {
		f->flags |= F_EOF;
		return 0;
	}
	f->rpos = 0;
	f->rlen = (size_t)n;
	return 1;
}

int fgetc(FILE *stream)
{
	if (stream == NULL) {
		errno = EINVAL;
		return EOF;
	}
	if (stream->flags & F_UNGET) {
		stream->flags &= ~F_UNGET;
		return stream->ungot;
	}
	if (stream->rpos >= stream->rlen) {
		if (read_fill(stream) <= 0)
			return EOF;
	}
	return stream->buf[stream->rpos++];
}

int getc(FILE *stream) { return fgetc(stream); }
int getchar(void) { return fgetc(stdin); }

int ungetc(int c, FILE *stream)
{
	if (stream == NULL || c == EOF) {
		errno = EINVAL;
		return EOF;
	}
	if (stream->flags & F_UNGET)
		return EOF;
	stream->ungot = (unsigned char)c;
	stream->flags |= F_UNGET;
	stream->flags &= ~F_EOF;
	return (unsigned char)c;
}

int fputc(int c, FILE *stream)
{
	unsigned char ch = (unsigned char)c;

	if (stream == NULL) {
		errno = EINVAL;
		return EOF;
	}
	if (!(stream->flags & F_WR) || (stream->flags & F_CLOSED)) {
		stream->flags |= F_ERR;
		errno = EBADF;
		return EOF;
	}
	ensure_buf(stream);
	if (stream->wlen >= stream->cap) {
		if (flush_write(stream) == EOF)
			return EOF;
	}
	stream->buf[stream->wlen++] = ch;
	if (stream->mode == _IONBF || stream->wlen >= stream->cap ||
	    (stream->mode == _IOLBF && ch == '\n')) {
		if (flush_write(stream) == EOF)
			return EOF;
	}
	return ch;
}

int putc(int c, FILE *stream) { return fputc(c, stream); }
int putchar(int c) { return fputc(c, stdout); }

int fputs(const char *s, FILE *stream)
{
	while (*s != '\0') {
		if (fputc((unsigned char)*s++, stream) == EOF)
			return EOF;
	}
	return 0;
}

int puts(const char *s)
{
	if (fputs(s, stdout) == EOF)
		return EOF;
	if (fputc('\n', stdout) == EOF)
		return EOF;
	return 0;
}

size_t fread(void *ptr, size_t size, size_t nmemb, FILE *stream)
{
	unsigned char *dst = ptr;
	size_t i, j;

	if (size == 0 || nmemb == 0)
		return 0;
	for (i = 0; i < nmemb; i++) {
		for (j = 0; j < size; j++) {
			int c = fgetc(stream);

			if (c == EOF) {
				/* A partial element is discarded per C semantics. */
				return i;
			}
			dst[i * size + j] = (unsigned char)c;
		}
	}
	return nmemb;
}

size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream)
{
	const unsigned char *src = ptr;
	size_t total, i;

	if (size == 0 || nmemb == 0)
		return 0;
	total = size * nmemb;
	for (i = 0; i < total; i++) {
		if (fputc(src[i], stream) == EOF)
			return i / size;
	}
	return nmemb;
}

char *fgets(char *s, int size, FILE *stream)
{
	int i = 0, c;

	if (s == NULL || size <= 0) {
		errno = EINVAL;
		return NULL;
	}
	while (i < size - 1) {
		c = fgetc(stream);
		if (c == EOF) {
			if (i == 0)
				return NULL;
			break;
		}
		s[i++] = (char)c;
		if (c == '\n')
			break;
	}
	s[i] = '\0';
	return s;
}

static void reset_stream(FILE *f)
{
	if (f->owned_buf && f->buf != NULL)
		free(f->buf);
	f->buf = NULL;
	f->cap = 0;
	f->owned_buf = 0;
	f->rpos = f->rlen = 0;
	f->wlen = 0;
	f->ungot = -1;
	f->flags &= F_STATIC;
}

static int mode_to_flags(const char *mode, int *open_flags)
{
	int rd = 0, wr = 0;
	int flags = 0;

	if (mode == NULL || *mode == '\0')
		return -1;
	switch (*mode) {
	case 'r':
		rd = 1;
		flags = O_RDONLY;
		break;
	case 'w':
		wr = 1;
		flags = O_WRONLY | O_CREAT | O_TRUNC;
		break;
	case 'a':
		wr = 1;
		flags = O_WRONLY | O_CREAT | O_APPEND;
		break;
	default:
		return -1;
	}
	mode++;
	/* Optional 'b' and '+' in either order, plus glibc 'e'/'x'. */
	while (*mode != '\0') {
		if (*mode == '+') {
			if (rd && wr)
				return -1;
			rd = wr = 1;
			if (flags == O_RDONLY)
				flags = O_RDWR;
			else
				flags = (flags & ~O_ACCMODE) | O_RDWR;
		} else if (*mode == 'b' || *mode == 'e') {
			/* accepted and ignored */
		} else if (*mode == 'x') {
			flags |= O_EXCL;
		} else {
			return -1;
		}
		mode++;
	}
	*open_flags = flags;
	return (rd ? F_RD : 0) | (wr ? F_WR : 0) |
	    (rd && wr ? F_RD | F_WR : 0);
}

FILE *fopen(const char *path, const char *mode)
{
	int oflags = 0, sflags = mode_to_flags(mode, &oflags);
	int fd;
	FILE *f;

	if (sflags < 0) {
		errno = EINVAL;
		return NULL;
	}
	fd = open(path, oflags, 0666);
	if (fd < 0)
		return NULL;
	f = calloc(1, sizeof(*f));
	if (f == NULL) {
		close(fd);
		errno = ENOMEM;
		return NULL;
	}
	f->fd = fd;
	f->flags = (unsigned int)sflags;
	f->mode = _IOFBF;
	f->ungot = -1;
	f->next = open_files;
	open_files = f;
	return f;
}

FILE *fdopen(int fd, const char *mode)
{
	int oflags = 0, sflags = mode_to_flags(mode, &oflags);
	FILE *f;

	(void)oflags;
	if (sflags < 0 || fd < 0) {
		errno = EINVAL;
		return NULL;
	}
	f = calloc(1, sizeof(*f));
	if (f == NULL) {
		errno = ENOMEM;
		return NULL;
	}
	f->fd = fd;
	f->flags = (unsigned int)sflags;
	f->mode = _IOFBF;
	f->ungot = -1;
	f->next = open_files;
	open_files = f;
	return f;
}

FILE *freopen(const char *path, const char *mode, FILE *stream)
{
	int oflags = 0, sflags;
	int fd;
	unsigned int keep = stream != NULL ? (stream->flags & F_STATIC) : 0;
	struct __actual_file **pp;

	if (stream == NULL || mode == NULL) {
		errno = EINVAL;
		return NULL;
	}
	sflags = mode_to_flags(mode, &oflags);
	if (sflags < 0) {
		errno = EINVAL;
		return NULL;
	}
	if (path == NULL) {
		/* Not portable; reject for now. */
		errno = EINVAL;
		return NULL;
	}
	flush_write(stream);
	if (!(stream->flags & F_STATIC) && stream->fd >= 0)
		close(stream->fd);
	reset_stream(stream);
	stream->flags |= keep;
	fd = open(path, oflags, 0666);
	if (fd < 0) {
		stream->flags |= F_CLOSED;
		return NULL;
	}
	stream->fd = fd;
	stream->flags = (unsigned int)sflags | keep;
	stream->mode = _IOFBF;
	stream->ungot = -1;
	if (stream->flags & F_STATIC) {
		/* already in the static set */
	} else {
		for (pp = &open_files; *pp != NULL; pp = &(*pp)->next) {
			if (*pp == stream)
				break;
		}
		if (*pp == NULL) {
			stream->next = open_files;
			open_files = stream;
		}
	}
	return stream;
}

int fclose(FILE *stream)
{
	struct __actual_file **pp;
	int rc = 0;
	unsigned int is_static;

	if (stream == NULL) {
		errno = EINVAL;
		return EOF;
	}
	if (stream->flags & F_CLOSED) {
		errno = EBADF;
		return EOF;
	}
	if (stream->flags & F_WR)
		rc = flush_write(stream);
	is_static = stream->flags & F_STATIC;
	if (stream->fd >= 0 && close(stream->fd) < 0)
		rc = EOF;
	if (stream->owned_buf && stream->buf != NULL)
		free(stream->buf);
	stream->buf = NULL;
	stream->cap = 0;
	stream->owned_buf = 0;
	stream->wlen = 0;
	stream->rpos = stream->rlen = 0;
	stream->ungot = -1;
	stream->flags = (is_static ? F_STATIC : 0) | F_CLOSED;
	if (!is_static) {
		for (pp = &open_files; *pp != NULL; pp = &(*pp)->next) {
			if (*pp == stream) {
				*pp = stream->next;
				break;
			}
		}
		free(stream);
	}
	return rc;
}

int fseek(FILE *stream, long offset, int whence)
{
	off_t cur, target;
	size_t unread = 0;

	if (stream == NULL || (stream->flags & F_CLOSED)) {
		errno = EBADF;
		return -1;
	}
	if (stream->flags & F_WR) {
		if (flush_write(stream) == EOF)
			return -1;
	}
	if (stream->flags & F_RD) {
		unread = stream->rlen - stream->rpos;
		if (stream->flags & F_UNGET) {
			stream->flags &= ~F_UNGET;
			unread++;
		}
		if (whence == SEEK_CUR) {
			if (unread > (size_t)LONG_MAX) {
				errno = EOVERFLOW;
				return -1;
			}
			offset -= (long)unread;
		}
	}
	if (whence == SEEK_SET)
		target = (off_t)offset;
	else if (whence == SEEK_CUR) {
		cur = lseek(stream->fd, 0, SEEK_CUR);
		if (cur < 0)
			return -1;
		target = cur + (off_t)offset;
	} else if (whence == SEEK_END) {
		target = (off_t)offset;
		whence = SEEK_END;
	} else {
		errno = EINVAL;
		return -1;
	}
	if (whence == SEEK_SET) {
		if (lseek(stream->fd, target, SEEK_SET) < 0)
			return -1;
	} else if (whence == SEEK_CUR) {
		if (lseek(stream->fd, target, SEEK_SET) < 0)
			return -1;
	} else {
		if (lseek(stream->fd, target, SEEK_END) < 0)
			return -1;
	}
	stream->rpos = stream->rlen = 0;
	stream->flags &= ~(F_EOF | F_UNGET);
	return 0;
}

long ftell(FILE *stream)
{
	off_t cur;
	size_t unread;

	if (stream == NULL || (stream->flags & F_CLOSED)) {
		errno = EBADF;
		return -1;
	}
	if (stream->flags & F_WR) {
		if (flush_write(stream) == EOF)
			return -1;
	}
	cur = lseek(stream->fd, 0, SEEK_CUR);
	if (cur < 0)
		return -1;
	unread = stream->rlen - stream->rpos;
	if (stream->flags & F_UNGET)
		unread++;
	return (long)(cur - (off_t)unread);
}

void rewind(FILE *stream)
{
	fseek(stream, 0, SEEK_SET);
	clearerr(stream);
}

int feof(FILE *stream) { return (stream->flags & F_EOF) != 0; }
int ferror(FILE *stream) { return (stream->flags & F_ERR) != 0; }
void clearerr(FILE *stream) { stream->flags &= ~(F_EOF | F_ERR); }
int fileno(FILE *stream) { return stream->fd; }

int setvbuf(FILE *stream, char *buf, int mode, size_t size)
{
	if (stream == NULL || mode < _IOFBF || mode > _IONBF) {
		errno = EINVAL;
		return -1;
	}
	if (stream->owned_buf && stream->buf != NULL)
		free(stream->buf);
	stream->buf = NULL;
	stream->cap = 0;
	stream->owned_buf = 0;
	stream->rpos = stream->rlen = stream->wlen = 0;
	stream->mode = mode;
	if (buf != NULL && size > 0) {
		stream->buf = (unsigned char *)buf;
		stream->cap = size;
	} else if (mode != _IONBF && size > 0) {
		stream->buf = malloc(size);
		if (stream->buf == NULL) {
			errno = ENOMEM;
			return -1;
		}
		stream->cap = size;
		stream->owned_buf = 1;
	}
	return 0;
}

void setbuf(FILE *stream, char *buf)
{
	setvbuf(stream, buf, buf != NULL ? _IOFBF : _IONBF, BUFSIZ);
}

int remove(const char *path) { return unlink(path); }

void perror(const char *s)
{
	char buf[256];
	char *msg = strerror(errno);
	int n;

	if (s != NULL && *s != '\0')
		n = snprintf(buf, sizeof(buf), "%s: %s\n", s, msg);
	else
		n = snprintf(buf, sizeof(buf), "%s\n", msg);
	if (n > 0) {
		size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
		(void)write(STDERR_FILENO, buf, len);
	}
}

/* ---- formatted output ---- */

struct fmt_state {
	char *buf;
	size_t cap;
	size_t len;
};

static void fmt_put(struct fmt_state *st, char c)
{
	if (st->buf != NULL && st->len + 1 < st->cap)
		st->buf[st->len] = c;
	st->len++;
}

static void fmt_pad(struct fmt_state *st, char c, size_t count)
{
	while (count-- > 0)
		fmt_put(st, c);
}

static void fmt_emit_str(struct fmt_state *st, const char *s, size_t len)
{
	while (len-- > 0)
		fmt_put(st, *s++);
}

static int fmt_number(struct fmt_state *st, unsigned long long value,
    int base, int upper, int negative, int plus, int space, int alt,
    int zero_pad, int left, int width, int precision, int is_octal)
{
	char digits[65];
	char prefix[4];
	int plen = 0, ndigits = 0, zeros = 0, pad;
	int i;
	const char *digitchars = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	int hasexact = precision >= 0;

	if (negative)
		prefix[plen++] = '-';
	else if (plus)
		prefix[plen++] = '+';
	else if (space)
		prefix[plen++] = ' ';

	if (alt && base == 16 && value != 0) {
		prefix[plen++] = '0';
		prefix[plen++] = upper ? 'X' : 'x';
	}
	if (precision == 0 && value == 0)
		ndigits = 0;
	else {
		do {
			unsigned int rem = 0;

			value = __actual_udivmod_small(value, (unsigned)base, &rem);
			digits[ndigits++] = digitchars[rem];
		} while (value != 0);
	}
	if (precision > ndigits)
		zeros = precision - ndigits;
	if (alt && is_octal && base == 8) {
		int has_zero = (ndigits > 0 && digits[ndigits - 1] == '0') ||
		    zeros > 0;
		if (!has_zero)
			zeros++;
	}
	{
		int total = plen + zeros + ndigits;

		pad = width > total ? width - total : 0;
	}
	if (!left && !(zero_pad && !hasexact))
		fmt_pad(st, ' ', (size_t)pad);
	fmt_emit_str(st, prefix, (size_t)plen);
	if (!left && zero_pad && !hasexact)
		fmt_pad(st, '0', (size_t)pad);
	fmt_pad(st, '0', (size_t)zeros);
	for (i = ndigits - 1; i >= 0; i--)
		fmt_put(st, digits[i]);
	if (left)
		fmt_pad(st, ' ', (size_t)pad);
	return 0;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
	struct fmt_state st;

	st.buf = (size > 0) ? buf : NULL;
	st.cap = size;
	st.len = 0;
	while (*fmt != '\0') {
		int left = 0, plus = 0, space = 0, alt = 0, zero = 0;
		int width = 0, precision = -1;
		int lmod = 0; /* 0 none, 1 hh, 2 h, 3 l, 4 ll, 5 z, 6 t, 7 j */
		char c;

		if (*fmt != '%') {
			fmt_put(&st, *fmt++);
			continue;
		}
		fmt++;
		for (;; fmt++) {
			if (*fmt == '-') left = 1;
			else if (*fmt == '+') plus = 1;
			else if (*fmt == ' ') space = 1;
			else if (*fmt == '#') alt = 1;
			else if (*fmt == '0') zero = 1;
			else break;
		}
		if (*fmt == '*') {
			width = va_arg(ap, int);
			fmt++;
			if (width < 0) {
				left = 1;
				width = -width;
			}
		} else {
			while (*fmt >= '0' && *fmt <= '9')
				width = width * 10 + (*fmt++ - '0');
		}
		if (*fmt == '.') {
			fmt++;
			precision = 0;
			if (*fmt == '*') {
				precision = va_arg(ap, int);
				fmt++;
				if (precision < 0)
					precision = -1;
			} else {
				while (*fmt >= '0' && *fmt <= '9')
					precision = precision * 10 + (*fmt++ - '0');
			}
		}
		if (*fmt == 'h') {
			fmt++;
			lmod = 2;
			if (*fmt == 'h') {
				lmod = 1;
				fmt++;
			}
		} else if (*fmt == 'l') {
			fmt++;
			lmod = 3;
			if (*fmt == 'l') {
				lmod = 4;
				fmt++;
			}
		} else if (*fmt == 'z') {
			lmod = 5;
			fmt++;
		} else if (*fmt == 't') {
			lmod = 6;
			fmt++;
		} else if (*fmt == 'j') {
			lmod = 7;
			fmt++;
		} else if (*fmt == 'L') {
			lmod = 4;
			fmt++;
		}
		c = *fmt;
		if (c == '\0')
			break;
		fmt++;
		switch (c) {
		case 'd':
		case 'i': {
			long long v;

			if (lmod == 4)
				v = va_arg(ap, long long);
			else if (lmod == 3)
				v = va_arg(ap, long);
			else if (lmod == 5 || lmod == 6)
				v = (long long)va_arg(ap, ssize_t);
			else if (lmod == 7)
				v = (long long)va_arg(ap, intmax_t);
			else
				v = va_arg(ap, int);
			{
				int neg = v < 0;
				unsigned long long uv = neg ?
				    (unsigned long long)(-(v + 1)) + 1ULL :
				    (unsigned long long)v;
				fmt_number(&st, uv, 10, 0, neg, plus,
				    space, alt, zero, left, width, precision, 0);
			}
			break;
		}
		case 'u':
		case 'o':
		case 'x':
		case 'X': {
			unsigned long long v;
			int base = (c == 'o') ? 8 : ((c == 'u') ? 10 : 16);

			if (lmod == 4)
				v = va_arg(ap, unsigned long long);
			else if (lmod == 3)
				v = va_arg(ap, unsigned long);
			else if (lmod == 5)
				v = va_arg(ap, size_t);
			else if (lmod == 6)
				v = (unsigned long long)va_arg(ap, size_t);
			else if (lmod == 7)
				v = va_arg(ap, uintmax_t);
			else
				v = va_arg(ap, unsigned int);
			if (c == 'u')
				alt = 0;
			fmt_number(&st, v, base, c == 'X', 0, 0, 0, alt,
			    zero, left, width, precision, c == 'o');
			break;
		}
		case 'c': {
			char ch = (char)va_arg(ap, int);
			int pad = width > 1 ? width - 1 : 0;

			if (!left)
				fmt_pad(&st, ' ', (size_t)pad);
			fmt_put(&st, ch);
			if (left)
				fmt_pad(&st, ' ', (size_t)pad);
			break;
		}
		case 's': {
			const char *s = va_arg(ap, const char *);
			size_t len;
			int pad;

			if (s == NULL)
				s = "(null)";
			len = strlen(s);
			if (precision >= 0 && (size_t)precision < len)
				len = (size_t)precision;
			pad = width > (int)len ? width - (int)len : 0;
			if (!left)
				fmt_pad(&st, ' ', (size_t)pad);
			fmt_emit_str(&st, s, len);
			if (left)
				fmt_pad(&st, ' ', (size_t)pad);
			break;
		}
		case 'p': {
			uintptr_t v = (uintptr_t)va_arg(ap, void *);
			char tmp[24];
			int n = 0, pad;

			if (v == 0) {
				tmp[n++] = '0';
			} else {
				while (v != 0) {
					int d = (int)(v & 0xf);
					tmp[n++] = (char)(d < 10 ? '0' + d :
					    'a' + d - 10);
					v >>= 4;
				}
			}
			pad = width > n + 2 ? width - (n + 2) : 0;
			if (!left)
				fmt_pad(&st, ' ', (size_t)pad);
			fmt_put(&st, '0');
			fmt_put(&st, 'x');
			while (n-- > 0)
				fmt_put(&st, tmp[n]);
			if (left)
				fmt_pad(&st, ' ', (size_t)pad);
			break;
		}
		case 'n': {
			int *p = va_arg(ap, int *);
			if (p != NULL)
				*p = (int)st.len;
			break;
		}
		case '%':
			fmt_put(&st, '%');
			break;
		default:
			fmt_put(&st, '%');
			fmt_put(&st, c);
			break;
		}
	}
	if (st.buf != NULL) {
		size_t pos = st.len < st.cap ? st.len : st.cap - 1;
		st.buf[pos] = '\0';
	}
	if (st.len > (size_t)INT_MAX) {
		errno = EOVERFLOW;
		return -1;
	}
	return (int)st.len;
}

int snprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	int rv;

	va_start(ap, fmt);
	rv = vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return rv;
}

int sprintf(char *buf, const char *fmt, ...)
{
	va_list ap;
	int rv;

	va_start(ap, fmt);
	rv = vsnprintf(buf, (size_t)-1, fmt, ap);
	va_end(ap);
	return rv;
}

int vfprintf(FILE *stream, const char *fmt, va_list ap)
{
	va_list ap2;
	char small[512];
	char *tmp = small;
	int n, rv;
	size_t got;

	va_copy(ap2, ap);
	n = vsnprintf(small, sizeof(small), fmt, ap);
	if (n < 0) {
		va_end(ap2);
		return -1;
	}
	if ((size_t)n < sizeof(small)) {
		va_end(ap2);
		got = fwrite(small, 1, (size_t)n, stream);
		return got == (size_t)n ? n : -1;
	}
	tmp = malloc((size_t)n + 1);
	if (tmp == NULL) {
		va_end(ap2);
		errno = ENOMEM;
		return -1;
	}
	rv = vsnprintf(tmp, (size_t)n + 1, fmt, ap2);
	va_end(ap2);
	if (rv < 0) {
		free(tmp);
		return -1;
	}
	got = fwrite(tmp, 1, (size_t)rv, stream);
	free(tmp);
	return got == (size_t)rv ? rv : -1;
}

int vprintf(const char *fmt, va_list ap)
{
	return vfprintf(stdout, fmt, ap);
}

int printf(const char *fmt, ...)
{
	va_list ap;
	int rv;

	va_start(ap, fmt);
	rv = vfprintf(stdout, fmt, ap);
	va_end(ap);
	return rv;
}

int fprintf(FILE *stream, const char *fmt, ...)
{
	va_list ap;
	int rv;

	va_start(ap, fmt);
	rv = vfprintf(stream, fmt, ap);
	va_end(ap);
	return rv;
}

int vsprintf(char *buf, const char *fmt, va_list ap)
{
	return vsnprintf(buf, (size_t)-1, fmt, ap);
}

int vdprintf(int fd, const char *fmt, va_list ap)
{
	va_list ap2;
	char small[512];
	char *tmp = small;
	int n, rv;
	size_t off = 0;

	va_copy(ap2, ap);
	n = vsnprintf(small, sizeof(small), fmt, ap);
	if (n < 0) {
		va_end(ap2);
		return -1;
	}
	if ((size_t)n < sizeof(small)) {
		va_end(ap2);
		while (off < (size_t)n) {
			ssize_t w = write(fd, small + off, (size_t)n - off);
			if (w < 0) {
				if (errno == EINTR)
					continue;
				return -1;
			}
			off += (size_t)w;
		}
		return n;
	}
	tmp = malloc((size_t)n + 1);
	if (tmp == NULL) {
		va_end(ap2);
		errno = ENOMEM;
		return -1;
	}
	rv = vsnprintf(tmp, (size_t)n + 1, fmt, ap2);
	va_end(ap2);
	if (rv < 0) {
		free(tmp);
		return -1;
	}
	while (off < (size_t)rv) {
		ssize_t w = write(fd, tmp + off, (size_t)rv - off);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			free(tmp);
			return -1;
		}
		off += (size_t)w;
	}
	free(tmp);
	return rv;
}

int dprintf(int fd, const char *fmt, ...)
{
	va_list ap;
	int rv;

	va_start(ap, fmt);
	rv = vdprintf(fd, fmt, ap);
	va_end(ap);
	return rv;
}
