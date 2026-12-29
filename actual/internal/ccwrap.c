/*
%========================%
|     Copyright Notice   |
|         -------        |
|   Actual is built usi- |
|  ng opensource code,   |
| no propriertary source |
| is included in the tree|
| no AT&T UNIX code, no  |
| Intel chipset code, no |
| AMD chipset code or Sun|
| Sparc microcode.       |
| This project uses the  |
| BSD-3-Clause permissive|
| license.               |
%========================%
*/
/*
 * Prefers non-GNU compilers.
 *
 * Usage:
 *   actcc [compiler arguments]
 *
 * Override:
 *   CC=clang ccwrap -o program program.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_COMPILERS 16

static const char *compilers[] = {
    "clang",
    "icc",
    "icx",
    "suncc",
    "xlc",
    "cc",
    "gcc",
    "cl"
};

static int compiler_count =
    sizeof(compilers) / sizeof(compilers[0]);

/* Quote an argument for a POSIX shell. */
static char *shell_quote(const char *s)
{
    size_t len = 3;
    size_t i;
    char *result;
    char *p;

    for (i = 0; s[i] != '\0'; i++) {
        if (s[i] == '\'')
            len += 4;
        else
            len++;
    }

    result = (char *)malloc(len);

    if (result == NULL)
        return NULL;

    p = result;
    *p++ = '\'';

    for (i = 0; s[i] != '\0'; i++) {
        if (s[i] == '\'') {
            *p++ = '\'';
            *p++ = '\\';
            *p++ = '\'';
            *p++ = '\'';
        } else {
            *p++ = s[i];
        }
    }

    *p++ = '\'';
    *p = '\0';

    return result;
}

/* Check whether a compiler exists in PATH. */
static int compiler_exists(const char *name)
{
    char *quoted;
    char *command;
    int status;

    quoted = shell_quote(name);

    if (quoted == NULL)
        return 0;

    command = (char *)malloc(strlen(quoted) + 32);

    if (command == NULL) {
        free(quoted);
        return 0;
    }

    sprintf(command, "command -v %s >/dev/null 2>&1",
            quoted);

    status = system(command);

    free(quoted);
    free(command);

    return status == 0;
}

/* Reject GNU cc aliases before the final GCC fallback. */
static int is_gnu_cc(void)
{
    int status;

    status = system(
        "cc --version 2>&1 | grep -i 'gcc' >/dev/null 2>&1"
    );

    return status == 0;
}

/* Find a suitable compiler. */
static const char *find_compiler(void)
{
    const char *override;
    int i;

    override = getenv("CC");

    if (override != NULL && override[0] != '\0') {
        if (compiler_exists(override))
            return override;

        fprintf(stderr,
                "actcc: requested compiler '%s' not found\n",
                override);
        return NULL;
    }

    for (i = 0; i < compiler_count; i++) {
        if (strcmp(compilers[i], "gcc") == 0)
            continue;

        if (strcmp(compilers[i], "cc") == 0 &&
            is_gnu_cc())
            continue;

        if (compiler_exists(compilers[i]))
            return compilers[i];
    }

    if (compiler_exists("gcc"))
        return "gcc";

    return NULL;
}

/* Execute the selected compiler. */
static int run_compiler(const char *compiler,
                        int argc, char **argv)
{
    size_t size;
    size_t i;
    char *command;
    char *quoted;
    char *p;
    int status;

    size = strlen(compiler) * 5 + 16;

    for (i = 1; i < (size_t)argc; i++)
        size += strlen(argv[i]) * 5 + 8;

    command = (char *)malloc(size);

    if (command == NULL) {
        fprintf(stderr, "actcc: out of memory\n");
        return 1;
    }

    p = command;

    quoted = shell_quote(compiler);

    if (quoted == NULL) {
        free(command);
        return 1;
    }

    strcpy(p, quoted);
    p += strlen(quoted);

    free(quoted);

    for (i = 1; i < (size_t)argc; i++) {
        quoted = shell_quote(argv[i]);

        if (quoted == NULL) {
            free(command);
            return 1;
        }

        *p++ = ' ';
        strcpy(p, quoted);
        p += strlen(quoted);

        free(quoted);
    }

    *p = '\0';

    printf("actcc: using %s\n", compiler);

    status = system(command);

    free(command);

    if (status == -1)
        return 127;

    return status == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    const char *compiler;

    compiler = find_compiler();

    if (compiler == NULL) {
        fprintf(stderr,
                "actcc: no supported C compiler found\n");
        return 127;
    }

    return run_compiler(compiler, argc, argv);
}

