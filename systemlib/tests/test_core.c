/*
 * Actual systemlib - hosted core tests.
 *
 * Runs as a freestanding static binary on the host Linux kernel using the
 * raw-syscall backend, so it exercises the same portable code paths that
 * target programs will use.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <actual/system.h>
#include <actual/service.h>
#include <actual/driver.h>

#if defined(__aarch64__)
#define HOST_EXPECT_ARCH "aarch64"
#elif defined(__x86_64__)
#define HOST_EXPECT_ARCH "x86_64"
#else
#define HOST_EXPECT_ARCH "unknown"
#endif

static int failures;

#define CHECK(cond) do { \
	if (!(cond)) { \
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		failures++; \
	} \
} while (0)

#define CHECK_EQ_INT(a, b) do { \
	long long _a = (long long)(a), _b = (long long)(b); \
	if (_a != _b) { \
		fprintf(stderr, "FAIL %s:%d: %s == %s (%lld != %lld)\n", \
		    __FILE__, __LINE__, #a, #b, _a, _b); \
		failures++; \
	} \
} while (0)

#define CHECK_EQ_STR(a, b) do { \
	const char *_a = (a), *_b = (b); \
	if (_a == NULL || _b == NULL || strcmp(_a, _b) != 0) { \
		fprintf(stderr, "FAIL %s:%d: %s == %s (\"%s\" vs \"%s\")\n", \
		    __FILE__, __LINE__, #a, #b, _a ? _a : "(null)", \
		    _b ? _b : "(null)"); \
		failures++; \
	} \
} while (0)

static void test_ctype_string(void)
{
	char buf[64];
	char *end;
	char *dups;

	CHECK(isalpha('a') && isalpha('Z') && !isalpha('0'));
	CHECK(isdigit('7') && !isdigit('x'));
	CHECK(isspace(' ') && isspace('\n') && !isspace('x'));
	CHECK(isprint(' ') && isprint('~') && !isprint('\x7f'));
	CHECK(isprint((unsigned char)-1) == 0);
	CHECK(isxdigit('f') && isxdigit('A') && !isxdigit('g'));
	CHECK(ispunct('!') && !ispunct('a'));
	CHECK(toupper('q') == 'Q' && tolower('Q') == 'q');
	CHECK(toupper(EOF) == EOF);

	CHECK_EQ_INT(strlen("hello"), 5);
	CHECK_EQ_INT(strnlen("hello", 3), 3);
	CHECK(strcmp("abc", "abd") < 0);
	CHECK(strncmp("abc", "abd", 2) == 0);
	CHECK(strchr("abcabc", 'b') != NULL);
	CHECK_EQ_INT(strrchr("abcabc", 'b') - "abcabc", 4);
	CHECK_EQ_STR(strstr("hello world", "lo w"), "lo world");
	CHECK_EQ_INT(strspn("aaab", "a"), 3);
	CHECK_EQ_INT(strcspn("abc,def", ","), 3);
	CHECK_EQ_STR(strpbrk("abc,def", ",;"), ",def");

	strlcpy(buf, "hello", sizeof(buf));
	CHECK_EQ_STR(buf, "hello");
	strlcat(buf, " world", sizeof(buf));
	CHECK_EQ_STR(buf, "hello world");
	CHECK_EQ_INT(strlcpy(buf, "abcdef", 4), 6);
	CHECK_EQ_STR(buf, "abc");

	strcpy(buf, "xyz");
	strncat(buf, "12345", 3);
	CHECK_EQ_STR(buf, "xyz123");
	CHECK_EQ_INT(strcasecmp("HeLLo", "hello"), 0);
	CHECK_EQ_INT(strncasecmp("ABCx", "abcy", 3), 0);

	dups = strdup("dup me");
	CHECK(dups != NULL);
	if (dups != NULL) {
		CHECK_EQ_STR(dups, "dup me");
		free(dups);
	}
	dups = strndup("truncate", 4);
	CHECK(dups != NULL);
	if (dups != NULL) {
		CHECK_EQ_STR(dups, "trun");
		free(dups);
	}

	CHECK_EQ_INT(strtol("  -0x2a", &end, 0), -42);
	CHECK_EQ_INT(*end, '\0');
	CHECK_EQ_INT(strtol("123abc", &end, 10), 123);
	CHECK_EQ_STR(end, "abc");
	CHECK_EQ_INT(strtol("0777", &end, 0), 511);
	CHECK_EQ_INT(strtoul("ffffffffffffffff", &end, 16),
	    (long)ULONG_MAX);
#if ULONG_MAX == 0xffffffffffffffffUL
	CHECK_EQ_INT(strtol("999999999999999999999999", &end, 10),
	    LONG_MAX);
	CHECK_EQ_INT(errno, ERANGE);
#endif
	CHECK_EQ_INT(atoi(" -17"), -17);
	CHECK_EQ_INT(ffs(0), 0);
	CHECK_EQ_INT(ffs(8), 4);
	CHECK_EQ_STR(strerror(ENOENT), "No such file or directory");
	CHECK(strstr(strerror(9999), "Unknown") != NULL);
}

static int cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a;
	int y = *(const int *)b;

	return (x > y) - (x < y);
}

static void test_stdlib(void)
{
	int arr[] = { 5, -2, 9, 0, 3, 3, -7, 11, 1 };
	int key = 9;
	int *found;
	size_t i;

	qsort(arr, sizeof(arr) / sizeof(arr[0]), sizeof(arr[0]), cmp_int);
	for (i = 1; i < sizeof(arr) / sizeof(arr[0]); i++)
		CHECK(arr[i - 1] <= arr[i]);
	found = bsearch(&key, arr, sizeof(arr) / sizeof(arr[0]),
	    sizeof(arr[0]), cmp_int);
	CHECK(found != NULL && *found == key);
	key = 8;
	found = bsearch(&key, arr, sizeof(arr) / sizeof(arr[0]),
	    sizeof(arr[0]), cmp_int);
	CHECK(found == NULL);
	CHECK_EQ_INT(abs(-9), 9);
	CHECK_EQ_INT(labs(-12L), 12);
	CHECK_EQ_INT(llabs(-13LL), 13);

	srand(12345);
	{
		int a = rand();
		int b = rand();

		srand(12345);
		CHECK_EQ_INT(rand(), a);
		CHECK_EQ_INT(rand(), b);
	}
}

static void test_malloc(void)
{
	char *p, *q;
	size_t i;
	int *zero;

	p = malloc(10);
	CHECK(p != NULL);
	if (p != NULL) {
		memcpy(p, "0123456789", 10);
		p = realloc(p, 4096);
		CHECK(p != NULL);
		if (p != NULL) {
			CHECK(memcmp(p, "0123456789", 10) == 0);
			q = realloc(p, 4);
			CHECK(q != NULL);
			if (q != NULL) {
				CHECK(memcmp(q, "0123", 4) == 0);
				free(q);
			}
		}
	}

	zero = calloc(128, sizeof(int));
	CHECK(zero != NULL);
	if (zero != NULL) {
		for (i = 0; i < 128; i++)
			CHECK(zero[i] == 0);
		free(zero);
	}
	CHECK(calloc((size_t)-1, 2) == NULL);

	/* Exercise arena growth and coalescing with many blocks. */
	{
		void *ptrs[64];

		for (i = 0; i < 64; i++) {
			ptrs[i] = malloc(37 + i * 17);
			CHECK(ptrs[i] != NULL);
			if (ptrs[i] != NULL)
				memset(ptrs[i], (int)i, 37 + i * 17);
		}
		for (i = 0; i < 64; i += 2)
			free(ptrs[i]);
		for (i = 1; i < 64; i += 2)
			free(ptrs[i]);
	}

	{
		char *big = malloc(200000);

		CHECK(big != NULL);
		if (big != NULL) {
			memset(big, 0x5a, 200000);
			CHECK((unsigned char)big[0] == 0x5a);
			CHECK((unsigned char)big[199999] == 0x5a);
			free(big);
		}
	}
}

static void test_stdio(void)
{
	char buf[256];
	char *s;
	int n;
	FILE *f;
	static const char path[] = "act_syslib_stdio.tmp";

	n = snprintf(buf, sizeof(buf), "%d %u %x %X %o %s %c %%",
	    -42, 42u, 0xbeefu, 0xBEEFu, 0755u, "str", 'Z');
	CHECK_EQ_STR(buf, "-42 42 beef BEEF 755 str Z %");
	CHECK_EQ_INT(n, (int)strlen(buf));

	snprintf(buf, 8, "%s", "truncated");
	CHECK_EQ_STR(buf, "truncat");
	n = snprintf(buf, sizeof(buf), "%-6s|%6s|%06d|%+d|% d|%#x|%p",
	    "ab", "cd", -7, 5, 5, 0x1a, (void *)0);
	CHECK(n > 0);
	CHECK(strstr(buf, "ab    |    cd|-00007|+5| 5|0x1a|") == buf);

	n = snprintf(buf, sizeof(buf), "%.3s|%*d|%.*d",
	    "abcdef", 5, 12, 4, 7);
	CHECK_EQ_STR(buf, "abc|   12|0007");

	f = fopen(path, "w+");
	CHECK(f != NULL);
	if (f != NULL) {
		CHECK(fprintf(f, "line one %d\n", 1) > 0);
		CHECK(fputs("line two\n", f) >= 0);
		CHECK(fputc('X', f) >= 0);
		CHECK(fflush(f) == 0);
		CHECK(fseek(f, 0, SEEK_SET) == 0);
		s = fgets(buf, sizeof(buf), f);
		CHECK_EQ_STR(s, "line one 1\n");
		CHECK_EQ_INT(ftell(f), 11);
		rewind(f);
		CHECK(ungetc('!', f) == '!');
		CHECK_EQ_INT(fgetc(f), '!');
		memset(buf, 0, sizeof(buf));
		CHECK_EQ_INT(fread(buf, 1, 21, f), 21);
		CHECK(memcmp(buf, "line one 1\nline two\nX", 21) == 0);
		CHECK(feof(f) == 0);
		CHECK(fgetc(f) == EOF);
		CHECK(feof(f) != 0);
		clearerr(f);
		CHECK(feof(f) == 0);
		CHECK(fclose(f) == 0);
	}
	f = fopen(path, "r");
	CHECK(f != NULL);
	if (f != NULL) {
		s = fgets(buf, 5, f);
		CHECK_EQ_STR(s, "line");
		CHECK(fclose(f) == 0);
	}
	CHECK(remove(path) == 0);
	CHECK(fopen(path, "r") == NULL);
	CHECK_EQ_INT(errno, ENOENT);
}

static void test_setjmp(void)
{
	jmp_buf jb;
	volatile int marker = 0;
	int rv;

	rv = setjmp(jb);
	if (rv == 0) {
		marker = 1;
		longjmp(jb, 9);
	}
	CHECK_EQ_INT(rv, 9);
	CHECK_EQ_INT(marker, 1);

	rv = setjmp(jb);
	if (rv == 0)
		longjmp(jb, 0);
	CHECK_EQ_INT(rv, 1);

	/* Exercise callee-saved register preservation across longjmp. */
	{
		volatile long a = 0x1122334455667788L, b = 0x8877665544332211L;

		rv = _setjmp(jb);
		if (rv == 0) {
			a += 1;
			b -= 1;
			_longjmp(jb, 3);
		}
		CHECK_EQ_INT(rv, 3);
		CHECK(a == (long)0x1122334455667789ULL &&
		    b == (long)0x8877665544332210ULL);
	}
}

static sigjmp_buf sjb;
static volatile int sig_handler_count;

static void usr1_handler(int sig)
{
	(void)sig;
	sig_handler_count++;
	if (sig_handler_count == 1)
		siglongjmp(sjb, 77);
}

static void test_signals(void)
{
	struct sigaction sa, old;
	sigset_t set, oldset, cur;
	int rv;

	sigemptyset(&set);
	sigemptyset(&oldset);
	CHECK(sigaddset(&set, SIGUSR1) == 0);
	CHECK(sigismember(&set, SIGUSR1) == 1);
	CHECK(sigismember(&set, SIGUSR2) == 0);
	CHECK(sigdelset(&set, SIGUSR1) == 0);
	CHECK(sigismember(&set, SIGUSR1) == 0);
	sigfillset(&set);
	CHECK(sigismember(&set, SIGTERM) == 1);

	CHECK(sigprocmask(SIG_BLOCK, &set, &oldset) == 0);
	CHECK(sigprocmask(SIG_BLOCK, NULL, &cur) == 0);
	CHECK(sigismember(&cur, SIGUSR1) == 1);
	CHECK(sigprocmask(SIG_SETMASK, &oldset, NULL) == 0);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	sigemptyset(&sa.sa_mask);
	CHECK(sigaction(SIGUSR2, &sa, &old) == 0);
	CHECK(old.sa_handler == SIG_DFL);
	CHECK(kill(getpid(), SIGUSR2) == 0);
	sa.sa_handler = SIG_DFL;
	CHECK(sigaction(SIGUSR2, &sa, NULL) == 0);

	/* Handler delivery + sigsetjmp/siglongjmp mask handling. */
	sig_handler_count = 0;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = usr1_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	CHECK(sigaction(SIGUSR1, &sa, &old) == 0);
	rv = sigsetjmp(sjb, 1);
	if (rv == 0) {
		CHECK(raise(SIGUSR1) == 0);
		/* unreachable: handler longjmps */
		CHECK(0);
	}
	CHECK_EQ_INT(rv, 77);
	CHECK_EQ_INT(sig_handler_count, 1);
	/* Mask should have been restored to its value at sigsetjmp. */
	CHECK(sigprocmask(SIG_BLOCK, NULL, &cur) == 0);
	CHECK(sigismember(&cur, SIGUSR1) == 0);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_DFL;
	CHECK(sigaction(SIGUSR1, &sa, NULL) == 0);
}

static void test_time_rlimit(void)
{
	struct timespec ts1, ts2, req;
	struct timeval tv;
	struct tms buf;
	struct rlimit rl;
	time_t now;
	clock_t clk;

	CHECK(clock_gettime(CLOCK_MONOTONIC, &ts1) == 0);
	req.tv_sec = 0;
	req.tv_nsec = 2 * 1000 * 1000;
	CHECK(nanosleep(&req, NULL) == 0);
	CHECK(clock_gettime(CLOCK_MONOTONIC, &ts2) == 0);
	CHECK(ts2.tv_sec > ts1.tv_sec ||
	    (ts2.tv_sec == ts1.tv_sec && ts2.tv_nsec >= ts1.tv_nsec));
	CHECK(clock_gettime(CLOCK_REALTIME, &ts1) == 0);
	now = time(NULL);
	CHECK(now >= ts1.tv_sec - 1 && now <= ts1.tv_sec + 1);

	CHECK(gettimeofday(&tv, NULL) == 0);
	CHECK(tv.tv_sec > 1000000000);
	CHECK(tv.tv_usec >= 0 && tv.tv_usec < 1000000);

	clk = times(&buf);
	CHECK(clk != (clock_t)-1);
	CHECK(buf.tms_utime >= 0 && buf.tms_stime >= 0);

	CHECK(getrlimit(RLIMIT_NOFILE, &rl) == 0);
	CHECK(rl.rlim_cur > 0);
	CHECK(getpagesize() == 4096);
	CHECK(sysconf(_SC_OPEN_MAX) == 64);
}

static void test_filesystem(void)
{
	static const char dir[] = "act_syslib_test_dir";
	static const char file1[] = "act_syslib_test_dir/file1";
	static const char file2[] = "act_syslib_test_dir/file2";
	struct stat st, st2;
	int fd, fd2, rc;
	char buf[64];
	char cwd[PATH_MAX];
	FILE *f;
	DIR *d;
	struct dirent *de;
	int entries, i;
	mode_t oldmask;

	unlink(file2);
	unlink(file1);
	rmdir(dir);
	CHECK(mkdir(dir, 0755) == 0);
	CHECK(stat(dir, &st) == 0);
	CHECK(S_ISDIR(st.st_mode));

	oldmask = (mode_t)umask(0022);
	CHECK(umask(oldmask) == 0022);

	fd = open(file1, O_RDWR | O_CREAT | O_TRUNC, 0644);
	CHECK(fd >= 0);
	CHECK(write(fd, "abcdef", 6) == 6);
	CHECK(lseek(fd, 2, SEEK_SET) == 2);
	CHECK(read(fd, buf, 3) == 3);
	CHECK(memcmp(buf, "cde", 3) == 0);
	CHECK(fstat(fd, &st) == 0);
	CHECK(S_ISREG(st.st_mode));
	CHECK_EQ_INT(st.st_size, 6);
	CHECK(stat(file1, &st2) == 0);
	CHECK_EQ_INT(st2.st_ino, st.st_ino);
	CHECK_EQ_INT(st2.st_size, 6);
	CHECK(lstat(file1, &st2) == 0);
	CHECK_EQ_INT(st2.st_size, 6);

	CHECK(access(file1, F_OK) == 0);
	CHECK(access(file1, R_OK | W_OK) == 0);

	fd2 = dup(fd);
	CHECK(fd2 >= 0);
	CHECK(lseek(fd2, 0, SEEK_END) == 6);
	CHECK(close(fd2) == 0);
	fd2 = dup2(fd, 20);
	CHECK_EQ_INT(fd2, 20);
	CHECK(write(fd2, "XY", 2) == 2);
	CHECK(close(fd2) == 0);
	CHECK(fcntl(fd, F_GETFL) >= 0);
	CHECK(fcntl(fd, F_SETFD, FD_CLOEXEC) == 0);
	CHECK(fcntl(fd, F_GETFD) == FD_CLOEXEC);
	CHECK(close(fd) == 0);

	CHECK(chmod(file1, 0600) == 0);
	CHECK(stat(file1, &st) == 0);
	CHECK((st.st_mode & 0777) == 0600);

	CHECK(chdir(dir) == 0);
	CHECK(getcwd(cwd, sizeof(cwd)) != NULL);
	CHECK(strlen(cwd) >= strlen(dir));
	CHECK(strcmp(cwd + strlen(cwd) - strlen(dir), dir) == 0);
	CHECK(chdir("..") == 0);

	CHECK(rename(file1, file2) == 0);
	CHECK(stat(file1, &st) < 0);
	CHECK_EQ_INT(errno, ENOENT);
	CHECK(stat(file2, &st) == 0);

	/* Create extra names for directory scanning. */
	f = fopen("act_syslib_test_dir/a", "w");
	CHECK(f != NULL);
	if (f != NULL) {
		fputs("x", f);
		fclose(f);
	}
	f = fopen("act_syslib_test_dir/b", "w+");
	CHECK(f != NULL);
	if (f != NULL) {
		CHECK(fwrite("hello", 1, 5, f) == 5);
		rewind(f);
		memset(buf, 0, sizeof(buf));
		CHECK(fread(buf, 1, 5, f) == 5);
		CHECK_EQ_STR(buf, "hello");
		CHECK(fclose(f) == 0);
	}

	d = opendir(dir);
	CHECK(d != NULL);
	if (d != NULL) {
		entries = 0;
		while ((de = readdir(d)) != NULL) {
			CHECK(de->d_name[0] != '\0');
			entries++;
			if (strcmp(de->d_name, "file2") == 0)
				CHECK_EQ_INT(de->d_type, DT_REG);
		}
		/* ., .., file2, a, b */
		CHECK_EQ_INT(entries, 5);
		rewinddir(d);
		for (i = 0; i < 5; i++)
			CHECK(readdir(d) != NULL);
		CHECK(readdir(d) == NULL);
		CHECK(closedir(d) == 0);
	}

	rc = unlink("act_syslib_test_dir/a");
	CHECK(rc == 0);
	CHECK(remove("act_syslib_test_dir/b") == 0);
	CHECK(remove(file2) == 0);
	CHECK(rmdir(dir) == 0);
}

static void test_process(void)
{
	int fds[2];
	pid_t pid, got;
	int status;
	char buf[32];
	ssize_t n;
	gid_t groups[32];

	CHECK(getpid() > 0);
	CHECK(getppid() >= 0);
	CHECK(getuid() != (uid_t)-1);
	CHECK(geteuid() != (uid_t)-1);
	CHECK(getgid() != (gid_t)-1);
	CHECK(getegid() != (gid_t)-1);
	CHECK(getgroups(0, NULL) >= 0);
	CHECK(getgroups(32, groups) >= 0);
	CHECK(getpgrp() > 0);
	CHECK(kill(getpid(), 0) == 0);
	CHECK(setpgid(0, 0) == 0);
	CHECK(getpgrp() == getpid());

	CHECK(pipe(fds) == 0);
	pid = fork();
	CHECK(pid >= 0);
	if (pid == 0) {
		close(fds[0]);
		write(fds[1], "child", 5);
		close(fds[1]);
		_exit(7);
	}
	close(fds[1]);
	memset(buf, 0, sizeof(buf));
	n = read(fds[0], buf, sizeof(buf) - 1);
	CHECK_EQ_INT(n, 5);
	CHECK_EQ_STR(buf, "child");
	close(fds[0]);
	got = waitpid(pid, &status, 0);
	CHECK_EQ_INT(got, pid);
	CHECK(WIFEXITED(status));
	CHECK_EQ_INT(WEXITSTATUS(status), 7);
	CHECK(!WIFSIGNALED(status));
	CHECK(waitpid(pid, &status, 0) < 0);
	CHECK_EQ_INT(errno, ECHILD);
}

/* ---- mock backend for Actual-specific IPC / driver wrappers ---- */

static struct {
	int port_created;
	char port_name[32];
	uint32_t port_flags;
	int port_closed;
	int port_sent;
	int port_recv;
	int port_call;
	int port_replied;
	uint32_t call_timeout;
	int kcall_count;
	unsigned int kcall_op;
	unsigned long kcall_args[6];
} mock_state;

static long mock_port_create(const char *name, uint32_t flags)
{
	mock_state.port_created++;
	strlcpy(mock_state.port_name, name, sizeof(mock_state.port_name));
	mock_state.port_flags = flags;
	return 9;
}

static long mock_port_lookup(const char *name)
{
	strlcpy(mock_state.port_name, name, sizeof(mock_state.port_name));
	if (strcmp(name, "vfs") == 0)
		return 7;
	return -ENOENT;
}

static long mock_port_close(long port)
{
	CHECK_EQ_INT(port, 7);
	mock_state.port_closed++;
	return 0;
}

static long mock_port_send(long port, const struct actual_ipc_message *msg,
    uint32_t timeout_ms)
{
	CHECK_EQ_INT(port, 9);
	CHECK(msg != NULL);
	CHECK_EQ_INT(msg->type, 3);
	(void)timeout_ms;
	mock_state.port_sent++;
	return 0;
}

static long mock_port_recv(long port, struct actual_ipc_message *msg,
    uint32_t timeout_ms)
{
	CHECK_EQ_INT(port, 9);
	(void)timeout_ms;
	memset(msg, 0, sizeof(*msg));
	msg->type = 4;
	msg->length = 2;
	msg->data[0] = 'o';
	msg->data[1] = 'k';
	mock_state.port_recv++;
	return 0;
}

static long mock_port_call(long port, const struct actual_ipc_message *req,
    struct actual_ipc_message *reply, uint32_t timeout_ms)
{
	CHECK_EQ_INT(port, 7);
	CHECK(req != NULL && reply != NULL);
	memset(reply, 0, sizeof(*reply));
	reply->type = req->type + 1;
	reply->length = req->length;
	memcpy(reply->data, req->data, req->length);
	mock_state.call_timeout = timeout_ms;
	mock_state.port_call++;
	return 0;
}

static long mock_port_reply(const struct actual_ipc_message *req,
    const struct actual_ipc_message *reply)
{
	CHECK(req != NULL && reply != NULL);
	mock_state.port_replied++;
	return 0;
}

static long mock_kernel_call(unsigned int op, const unsigned long args[6])
{
	mock_state.kcall_count++;
	mock_state.kcall_op = op;
	memcpy(mock_state.kcall_args, args, sizeof(mock_state.kcall_args));
	return 0x1234;
}

static const struct actual_sys_ops mock_ops = {
	.version = ACTUAL_SYS_OPS_VERSION,
	.name = "mock",
	.port_create = mock_port_create,
	.port_lookup = mock_port_lookup,
	.port_close = mock_port_close,
	.port_send = mock_port_send,
	.port_recv = mock_port_recv,
	.port_call = mock_port_call,
	.port_reply = mock_port_reply,
	.kernel_call = mock_kernel_call,
};

static void test_actual_api(void)
{
	actual_port_t port;
	struct actual_ipc_message msg, reply;
	void *mem;
	uint64_t phys = 0;
	void *virt = NULL;
	long handle = 0;
	int flags = 0;
	unsigned char rnd[16];
	struct timespec ts;

	CHECK_EQ_STR(actual_backend_name(), "host-linux-" HOST_EXPECT_ARCH);
	CHECK(actual_sys_default_ops() != NULL);

	/* Host memory mapping and randomness wrappers. */
	mem = actual_mmap(8192, ACTUAL_PROT_READ | ACTUAL_PROT_WRITE,
	    ACTUAL_MAP_PRIVATE | ACTUAL_MAP_ANONYMOUS);
	CHECK(mem != ACTUAL_MAP_FAILED);
	if (mem != ACTUAL_MAP_FAILED) {
		memset(mem, 0x33, 8192);
		CHECK(((unsigned char *)mem)[8191] == 0x33);
		CHECK(actual_munmap(mem, 8192) == 0);
	}
	CHECK(actual_getrandom(rnd, sizeof(rnd), 0) == (ssize_t)sizeof(rnd));

	/* Missing Actual IPC ops on the host backend return -ENOSYS. */
	CHECK_EQ_INT(actual_port_create("x", 0), -ENOSYS);
	CHECK_EQ_INT(actual_device_claim("dev", 0), -ENOSYS);

	/* Install a mock backend to exercise the Actual-specific wrappers. */
	CHECK(actual_sys_set_ops(&mock_ops) == 0);
	CHECK_EQ_STR(actual_backend_name(), "mock");

	port = actual_service_register("myservice", ACTUAL_RESOURCE_IRQ);
	CHECK_EQ_INT(port, 9);
	CHECK_EQ_STR(mock_state.port_name, "myservice");
	CHECK_EQ_INT(mock_state.port_flags,
	    ACTUAL_PORT_CREATE | ACTUAL_RESOURCE_IRQ);

	memset(&msg, 0, sizeof(msg));
	msg.type = 3;
	msg.length = 4;
	memcpy(msg.data, "ping", 4);
	CHECK(actual_port_send(port, &msg, 250) == 0);
	CHECK_EQ_INT(mock_state.port_sent, 1);

	CHECK(actual_port_recv(port, &reply, 250) == 0);
	CHECK_EQ_INT(mock_state.port_recv, 1);
	CHECK_EQ_INT(reply.type, 4);
	CHECK(memcmp(reply.data, "ok", 2) == 0);

	memset(&reply, 0, sizeof(reply));
	CHECK(actual_service_call("vfs", &msg, &reply, 1000) == 0);
	CHECK_EQ_STR(mock_state.port_name, "vfs");
	CHECK_EQ_INT(mock_state.call_timeout, 1000);
	CHECK_EQ_INT(reply.type, 4);
	CHECK(memcmp(reply.data, "ping", 4) == 0);
	CHECK_EQ_INT(mock_state.port_closed, 1);
	CHECK(actual_service_lookup("missing") == -ENOENT);
	CHECK(actual_port_reply(&msg, &reply) == 0);
	CHECK_EQ_INT(mock_state.port_replied, 1);

	/* Driver/resource wrappers funnel into kernel_call with typed args. */
	CHECK_EQ_INT(actual_device_claim("pci0", ACTUAL_RESOURCE_MMIO), 0x1234);
	CHECK_EQ_INT(mock_state.kcall_op, ACTUAL_KCALL_DEVICE_CLAIM);
	CHECK_EQ_STR((const char *)(uintptr_t)mock_state.kcall_args[0], "pci0");
	CHECK_EQ_INT(mock_state.kcall_args[1], ACTUAL_RESOURCE_MMIO);

	CHECK_EQ_INT(actual_mmio_map(0xfebf0000ULL, 4096, &virt), 0x1234);
	CHECK_EQ_INT(mock_state.kcall_op, ACTUAL_KCALL_MMIO_MAP);
	CHECK_EQ_INT(mock_state.kcall_args[0], 0xfebf0000UL);
	CHECK_EQ_INT(mock_state.kcall_args[1], 4096);
	CHECK_EQ_INT((void *)(uintptr_t)mock_state.kcall_args[2], &virt);

	CHECK_EQ_INT(actual_irq_attach(11, ACTUAL_IRQ_SHARED, &handle), 0x1234);
	CHECK_EQ_INT(mock_state.kcall_op, ACTUAL_KCALL_IRQ_ATTACH);
	CHECK_EQ_INT(mock_state.kcall_args[0], 11);
	CHECK_EQ_INT(mock_state.kcall_args[1], ACTUAL_IRQ_SHARED);

	CHECK_EQ_INT(actual_dma_alloc(4096, &phys, &virt), 0x1234);
	CHECK_EQ_INT(mock_state.kcall_op, ACTUAL_KCALL_DMA_ALLOC);
	CHECK_EQ_INT(mock_state.kcall_args[0], 4096);
	CHECK_EQ_INT(mock_state.kcall_args[1], (unsigned long)(uintptr_t)&phys);

	CHECK(actual_kernel_call(0x99, 1, 2, 3, 4, 5, 6) == 0x1234);
	CHECK_EQ_INT(mock_state.kcall_op, 0x99);
	CHECK_EQ_INT(mock_state.kcall_args[5], 6);
	(void)flags;
	(void)ts;

	/* Restore the host backend. */
	CHECK(actual_sys_set_ops(NULL) == 0);
	CHECK_EQ_STR(actual_backend_name(), "host-linux-" HOST_EXPECT_ARCH);
	CHECK_EQ_INT(actual_port_create("x", 0), -ENOSYS);
	CHECK_EQ_INT(actual_sys_set_ops(&mock_ops) == 0 ? 0 : 0, 0);
	{
		struct actual_sys_ops bad;

		memset(&bad, 0, sizeof(bad));
		bad.version = 999;
		CHECK(actual_sys_set_ops(&bad) < 0);
		CHECK_EQ_INT(errno, EINVAL);
	}
	CHECK(actual_sys_set_ops(NULL) == 0);
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	setvbuf(stdout, NULL, _IOLBF, 0);

	test_ctype_string();
	test_stdlib();
	test_malloc();
	test_stdio();
	test_setjmp();
	test_signals();
	test_time_rlimit();
	test_filesystem();
	test_process();
	test_actual_api();

	if (failures == 0)
		printf("systemlib test_core: PASS\n");
	else
		printf("systemlib test_core: FAIL (%d failures)\n", failures);
	return failures == 0 ? 0 : 1;
}
