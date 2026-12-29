#include "internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include <actual/system.h>

extern int main(int argc, char **argv, char **envp);

static int saved_argc;
static char **saved_argv;
static char *empty_env[1] = { NULL };

char **environ = empty_env;

static void (*atexit_funcs[32])(void);
static int atexit_count;
static int exiting;

static int env_owned;
static size_t env_len;

void __actual_args(int *argc, char ***argv)
{
	if (argc != NULL)
		*argc = saved_argc;
	if (argv != NULL)
		*argv = saved_argv;
}

#if defined(__ANDROID__)
/*
 * Android's dynamic linker inserts the absolute executable path as argv[1]
 * before handing control to the program entry point (bionic's crt startup
 * accounts for this through initial_linker_arg_count).  Freestanding
 * binaries enter at our _start and bypass bionic's __libc_init, so remove
 * that extra slot here to present the normal [executable, args...] layout.
 * Non-Android targets (including the Actual kernel) receive a normal argv.
 */
static void host_normalize_argv(int *argcp, char ***argvp)
{
	if (*argcp > 1 && (*argvp)[1] != NULL && (*argvp)[1][0] == '/') {
		(*argvp)++;
		(*argcp)--;
	}
}
#endif

void actual_start_c(int argc, char **argv, char **envp)
{
#if defined(__ANDROID__)
	host_normalize_argv(&argc, &argv);
#endif
	saved_argc = argc;
	saved_argv = argv;
	environ = (envp != NULL) ? envp : empty_env;
	__actual_stdio_init();
	exit(main(argc, argv, environ));
}

int atexit(void (*func)(void))
{
	if (func == NULL || atexit_count >= (int)(sizeof(atexit_funcs) /
	    sizeof(atexit_funcs[0]))) {
		errno = ENOMEM;
		return -1;
	}
	atexit_funcs[atexit_count++] = func;
	return 0;
}

void _exit(int status)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops != NULL && ops->exit != NULL)
		ops->exit(status);
	for (;;)
		;
}

void _Exit(int status)
{
	_exit(status);
}

void exit(int status)
{
	if (!exiting) {
		exiting = 1;
		while (atexit_count > 0)
			atexit_funcs[--atexit_count]();
		__actual_stdio_flush_all();
	}
	_exit(status);
}

void abort(void)
{
	sigset_t set;

	sigemptyset(&set);
	sigprocmask(SIG_UNBLOCK, &set, NULL);
	raise(SIGABRT);
	/* If the backend could not deliver SIGABRT, terminate the process. */
	_exit(128 + SIGABRT);
}

void __actual_assert_fail(const char *expr, const char *file, int line,
    const char *func)
{
	char buf[256];
	int n;

	n = snprintf(buf, sizeof(buf), "Assertion failed: %s (%s:%d in %s)\n",
	    expr ? expr : "?", file ? file : "?", line, func ? func : "?");
	if (n > 0)
		write(STDERR_FILENO, buf, (size_t)((size_t)n < sizeof(buf) ?
		    (size_t)n : sizeof(buf) - 1));
	abort();
}

/* ---- environment ---- */

static int env_make_owned(void)
{
	char **vec;
	size_t n = 0, i;

	if (env_owned)
		return 0;
	if (environ != NULL) {
		while (environ[n] != NULL)
			n++;
	}
	vec = malloc((n + 1) * sizeof(char *));
	if (vec == NULL) {
		errno = ENOMEM;
		return -1;
	}
	for (i = 0; i < n; i++) {
		vec[i] = strdup(environ[i]);
		if (vec[i] == NULL) {
			while (i > 0)
				free(vec[--i]);
			free(vec);
			errno = ENOMEM;
			return -1;
		}
	}
	vec[n] = NULL;
	environ = vec;
	env_len = n;
	env_owned = 1;
	return 0;
}

char *getenv(const char *name)
{
	size_t len;
	char *const *ep;

	if (name == NULL || *name == '\0' || strchr(name, '=') != NULL)
		return NULL;
	len = strlen(name);
	if (environ == NULL)
		return NULL;
	for (ep = environ; *ep != NULL; ep++) {
		if (strncmp(*ep, name, len) == 0 && (*ep)[len] == '=')
			return *ep + len + 1;
	}
	return NULL;
}

int setenv(const char *name, const char *value, int overwrite)
{
	size_t len, vlen, i;
	char *entry;

	if (name == NULL || *name == '\0' || strchr(name, '=') != NULL ||
	    value == NULL) {
		errno = EINVAL;
		return -1;
	}
	len = strlen(name);
	if (env_make_owned() < 0)
		return -1;
	for (i = 0; i < env_len; i++) {
		if (strncmp(environ[i], name, len) == 0 &&
		    environ[i][len] == '=') {
			if (!overwrite)
				return 0;
			vlen = strlen(value);
			entry = malloc(len + 1 + vlen + 1);
			if (entry == NULL) {
				errno = ENOMEM;
				return -1;
			}
			memcpy(entry, name, len);
			entry[len] = '=';
			memcpy(entry + len + 1, value, vlen + 1);
			free(environ[i]);
			environ[i] = entry;
			return 0;
		}
	}
	vlen = strlen(value);
	entry = malloc(len + 1 + vlen + 1);
	if (entry == NULL) {
		errno = ENOMEM;
		return -1;
	}
	memcpy(entry, name, len);
	entry[len] = '=';
	memcpy(entry + len + 1, value, vlen + 1);
	{
		char **nvec = realloc(environ, (env_len + 2) * sizeof(char *));
		if (nvec == NULL) {
			free(entry);
			errno = ENOMEM;
			return -1;
		}
		environ = nvec;
		environ[env_len++] = entry;
		environ[env_len] = NULL;
	}
	return 0;
}

int unsetenv(const char *name)
{
	size_t len, i, j;

	if (name == NULL || *name == '\0' || strchr(name, '=') != NULL) {
		errno = EINVAL;
		return -1;
	}
	if (environ == NULL)
		return 0;
	if (env_make_owned() < 0)
		return -1;
	len = strlen(name);
	for (i = 0, j = 0; i < env_len; i++) {
		if (strncmp(environ[i], name, len) == 0 &&
		    environ[i][len] == '=') {
			free(environ[i]);
		} else {
			environ[j++] = environ[i];
		}
	}
	env_len = j;
	environ[env_len] = NULL;
	return 0;
}

int putenv(char *string)
{
	char *eq, *name, *value;
	int rc;

	if (string == NULL) {
		errno = EINVAL;
		return -1;
	}
	eq = strchr(string, '=');
	if (eq == NULL) {
		if (unsetenv(string) < 0)
			return -1;
		return 0;
	}
	name = strndup(string, (size_t)(eq - string));
	if (name == NULL)
		return -1;
	value = eq + 1;
	rc = setenv(name, value, 1);
	free(name);
	return rc;
}

int clearenv(void)
{
	size_t i;

	if (env_owned && environ != NULL) {
		for (i = 0; i < env_len; i++)
			free(environ[i]);
		free(environ);
	}
	environ = empty_env;
	env_len = 0;
	env_owned = 0;
	return 0;
}
