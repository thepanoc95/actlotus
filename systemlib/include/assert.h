#ifndef _ACTUAL_ASSERT_H
#define _ACTUAL_ASSERT_H

#ifdef NDEBUG
#define assert(expr) ((void)0)
#else
void __actual_assert_fail(const char *expr, const char *file, int line,
    const char *func) __attribute__((noreturn));
#define assert(expr) \
	((expr) ? (void)0 : \
	 __actual_assert_fail(#expr, __FILE__, __LINE__, __func__))
#endif

#endif
