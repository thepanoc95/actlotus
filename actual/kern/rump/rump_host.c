/*
 * rump host integration bootstrap and self-tests.
 *
 * The hypercall backend itself lives in rumpuser.c; these tests exercise it
 * through the same ABI a linked NetBSD rump component will use.
 */
#include <actual/rump.h>
#include <actual/rumpuser.h>
#include <actual/arch.h>
#include <actual/console.h>
#include <actual/errno.h>
#include <actual/kthread.h>
#include <actual/string.h>
#include <actual/time.h>

#define MUTEX_ITERS 2000

struct mutex_test_ctx {
	struct rumpuser_mtx *mtx;
	volatile int *counter;
};

static void *mutex_worker(void *arg)
{
	struct mutex_test_ctx *ctx = arg;

	for (int i = 0; i < MUTEX_ITERS; i++) {
		rumpuser_mutex_enter(ctx->mtx);
		(*ctx->counter)++;
		rumpuser_mutex_exit(ctx->mtx);
	}
	return NULL;
}

static int test_mutex(void)
{
	struct rumpuser_mtx *mtx = NULL;
	struct mutex_test_ctx ctx;
	volatile int counter = 0;
	void *th[2] = { NULL, NULL };
	int failures = 0;

	rumpuser_mutex_init(&mtx, 0);
	ctx.mtx = mtx;
	ctx.counter = &counter;
	for (int i = 0; i < 2; i++) {
		int rv = rumpuser_thread_create(mutex_worker, &ctx,
		    i == 0 ? "rump-mtx0" : "rump-mtx1", 1, 0, 0, &th[i]);
		if (rv != 0) {
			failures++;
			break;
		}
	}
	for (int i = 0; i < 2; i++) {
		if (th[i] && rumpuser_thread_join(th[i]) != 0)
			failures++;
	}
	if (counter != 2 * MUTEX_ITERS)
		failures++;
	rumpuser_mutex_destroy(mtx);
	return failures;
}

struct cv_test_ctx {
	struct rumpuser_mtx *mtx;
	struct rumpuser_cv *cv;
	int signaled;
};

static void *cv_worker(void *arg)
{
	struct cv_test_ctx *ctx = arg;

	/* Relative sleep exercises the clock hypercall before signaling. */
	rumpuser_clock_sleep(RUMPUSER_CLOCK_RELWALL, 0, 5000000);
	rumpuser_mutex_enter(ctx->mtx);
	ctx->signaled = 1;
	rumpuser_cv_broadcast(ctx->cv);
	rumpuser_mutex_exit(ctx->mtx);
	return NULL;
}

static int test_cv(void)
{
	struct rumpuser_mtx *mtx = NULL;
	struct rumpuser_cv *cv = NULL;
	struct cv_test_ctx ctx;
	void *th = NULL;
	int failures = 0;

	rumpuser_mutex_init(&mtx, 0);
	rumpuser_cv_init(&cv);
	ctx.mtx = mtx;
	ctx.cv = cv;
	ctx.signaled = 0;
	if (rumpuser_thread_create(cv_worker, &ctx, "rump-cv", 1, 0, 0,
	    &th) != 0) {
		failures++;
	} else {
		rumpuser_mutex_enter(mtx);
		while (!ctx.signaled)
			rumpuser_cv_wait(cv, mtx);
		rumpuser_mutex_exit(mtx);
		if (rumpuser_thread_join(th) != 0)
			failures++;
	}
	/* Timed wait with nobody signaling must return ETIMEDOUT. */
	{
		u64 t0 = clock_ms();
		int rv;
		rumpuser_mutex_enter(mtx);
		rv = rumpuser_cv_timedwait(cv, mtx, 0, 8000000);
		rumpuser_mutex_exit(mtx);
		if (rv != ETIMEDOUT || clock_ms() - t0 < 5)
			failures++;
	}
	rumpuser_cv_destroy(cv);
	rumpuser_mutex_destroy(mtx);
	return failures;
}

struct cv_spin_ctx {
	struct rumpuser_mtx *mtx;
	struct rumpuser_cv *cv;
	int signaled;
};

static void *cv_spin_worker(void *arg)
{
	struct cv_spin_ctx *ctx = arg;

	rumpuser_clock_sleep(RUMPUSER_CLOCK_RELWALL, 0, 3000000);
	rumpuser_mutex_enter(ctx->mtx);
	ctx->signaled = 1;
	rumpuser_cv_signal(ctx->cv);
	rumpuser_mutex_exit(ctx->mtx);
	return NULL;
}

static int test_cv_spin_mutex(void)
{
	struct rumpuser_mtx *mtx = NULL;
	struct rumpuser_cv *cv = NULL;
	struct cv_spin_ctx ctx;
	void *th = NULL;
	int failures = 0;

	rumpuser_mutex_init(&mtx, RUMPUSER_MTX_SPIN);
	rumpuser_cv_init(&cv);
	ctx.mtx = mtx;
	ctx.cv = cv;
	ctx.signaled = 0;
	if (rumpuser_thread_create(cv_spin_worker, &ctx, "rump-cvsp", 1, 0, 0,
	    &th) != 0) {
		failures++;
	} else {
		rumpuser_mutex_enter(mtx);
		while (!ctx.signaled)
			rumpuser_cv_wait(cv, mtx);
		rumpuser_mutex_exit(mtx);
		if (rumpuser_thread_join(th) != 0)
			failures++;
	}
	/* IRQ state must be restored after spin mutex release: scheduler tick
	 * and sleeping must still work. */
	{
		u64 t0 = clock_ms();
		kthread_sleep_ms(2);
		if (clock_ms() - t0 < 1)
			failures++;
	}
	rumpuser_cv_destroy(cv);
	rumpuser_mutex_destroy(mtx);
	return failures;
}

struct churn_ctx {
	struct rumpuser_mtx *mtx;
	volatile int *counter;
};

static void *churn_worker(void *arg)
{
	struct churn_ctx *ctx = arg;

	rumpuser_mutex_enter(ctx->mtx);
	(*ctx->counter)++;
	rumpuser_mutex_exit(ctx->mtx);
	return NULL;
}

static int test_thread_churn(void)
{
	struct rumpuser_mtx *mtx = NULL;
	volatile int counter = 0;
	struct churn_ctx ctx;
	int failures = 0;

	/* More non-joinable threads than KTHREAD_MAX slots: exited threads
	 * must be reaped, otherwise later creations fail with ENOMEM. */
	rumpuser_mutex_init(&mtx, 0);
	ctx.mtx = mtx;
	ctx.counter = &counter;
	for (int round = 0; round < 5; round++) {
		int target = (round + 1) * 16;
		for (int i = 0; i < 16; i++) {
			void *th = NULL;
			int rv = rumpuser_thread_create(churn_worker, &ctx,
			    "rump-churn", 0, 0, 0, &th);
			if (rv != 0) {
				failures++;
				break;
			}
		}
		for (int spin = 0; spin < 100 && counter < target; spin++)
			kthread_sleep_ms(1);
		if (counter != target) {
			failures++;
			break;
		}
	}
	rumpuser_mutex_destroy(mtx);
	return failures ? 1 : 0;
}

static int test_rwlock(void)
{
	struct rumpuser_rw *rw = NULL;
	int held = 0;
	int failures = 0;

	rumpuser_rw_init(&rw);
	if (rumpuser_rw_tryenter(RUMPUSER_RW_READER, rw) != 0) {
		failures++;
	} else {
		rumpuser_rw_held(RUMPUSER_RW_WRITER, rw, &held);
		if (held)
			failures++;
		if (rumpuser_rw_tryupgrade(rw) != 0) {
			failures++;
		} else {
			rumpuser_rw_held(RUMPUSER_RW_WRITER, rw, &held);
			if (!held)
				failures++;
			rumpuser_rw_downgrade(rw);
			rumpuser_rw_exit(rw);
		}
	}
	rumpuser_rw_destroy(rw);
	return failures;
}

static int test_spin_mutex(void)
{
	struct rumpuser_mtx *mtx = NULL;
	int failures = 0;

	/* A spin mutex disables interrupts while held and must restore them
	 * on release so the timer scheduler keeps running. */
	rumpuser_mutex_init(&mtx, RUMPUSER_MTX_SPIN);
	rumpuser_mutex_enter(mtx);
	if (rumpuser_mutex_tryenter(mtx) == 0) {
		/* Recursive tryenter on a held spin mutex must fail. */
		rumpuser_mutex_exit(mtx);
		failures++;
	}
	rumpuser_mutex_exit(mtx);
	{
		u64 t0 = clock_ms();
		kthread_sleep_ms(3);
		if (clock_ms() - t0 < 2)
			failures++;
	}
	rumpuser_mutex_destroy(mtx);
	return failures;
}

int rump_host_selftest(void)
{
	int failures = 0;
	u32 guard;
	struct rumpuser_hyperup hyp;
	int fake_lwp;

	/* ABI version handshake and per-thread lwp binding. */
	memset(&hyp, 0, sizeof(hyp));
	if (rumpuser_init(RUMPUSER_VERSION, &hyp) != 0)
		failures++;
	if (rumpuser_init(RUMPUSER_VERSION + 1, &hyp) != EINVAL)
		failures++;
	rumpuser_curlwpop(RUMPUSER_LWP_SET, (struct lwp *)&fake_lwp);
	if ((void *)rumpuser_curlwp() != (void *)&fake_lwp)
		failures++;
	rumpuser_curlwpop(RUMPUSER_LWP_CLEAR, NULL);
	if (rumpuser_curlwp() != NULL)
		failures++;

	/* Memory allocation, alignment and zero-fill. */
	{
		void *p = NULL;
		void *z = NULL;
		int rv = rumpuser_malloc(512, 64, &p);
		if (rv != 0 || !p || ((uintptr_t)p & 63) != 0) {
			failures++;
		} else {
			memset(p, 0x5a, 512);
			rumpuser_free(p, 512);
		}
		rv = rumpuser_anonmmap(NULL, 8192, 0, -1, &z);
		if (rv != 0 || !z || ((uintptr_t)z & 4095) != 0) {
			failures++;
		} else {
			const u8 *b = z;
			for (size_t i = 0; i < 8192; i++) {
				if (b[i] != 0) {
					failures++;
					break;
				}
			}
			rumpuser_unmap(z, 8192);
		}
	}
	/* Parameters and randomness. */
	{
		char buf[32];
		u8 rnd[16];
		size_t got = 0;
		if (rumpuser_getparam(RUMPUSER_PARAM_NCPU, buf, sizeof(buf)) != 0 ||
		    strcmp(buf, "1") != 0)
			failures++;
		if (rumpuser_getrandom(rnd, sizeof(rnd), 0, &got) != 0 ||
		    got != sizeof(rnd))
			failures++;
	}
	/* Clock and relative sleep. */
	{
		int64_t s1, s2;
		long n1, n2;
		u64 t0 = clock_ms();
		if (rumpuser_clock_gettime(RUMPUSER_CLOCK_ABSMONO, &s1, &n1) != 0)
			failures++;
		if (rumpuser_clock_sleep(RUMPUSER_CLOCK_RELWALL, 0, 3000000) != 0)
			failures++;
		if (rumpuser_clock_gettime(RUMPUSER_CLOCK_ABSMONO, &s2, &n2) != 0)
			failures++;
		if (clock_ms() - t0 < 2 || s2 < s1 ||
		    (s2 == s1 && n2 <= n1))
			failures++;
	}
	failures += test_spin_mutex();
	failures += test_mutex();
	failures += test_cv();
	failures += test_cv_spin_mutex();
	failures += test_thread_churn();
	failures += test_rwlock();

	/* Global IRQ guard: everything above should leave interrupts usable. */
	guard = arch_irq_save();
	arch_irq_restore(guard);
	{
		u64 t0 = clock_ms();
		kthread_sleep_ms(2);
		if (clock_ms() - t0 < 1)
			failures++;
	}
	return failures;
}
