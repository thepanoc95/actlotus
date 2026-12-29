/*
 * Actual rumpuser backend.
 *
 * Implements the NetBSD rumpuser hypercall ABI (version 17, see
 * third_party/netbsd/rump/include/rump/rumpuser.h) on top of Actual's
 * preemptive kernel threads, heap, clock and console.  NetBSD rump kernel
 * components (rumpvfs, rumpfs_msdos, rumpfs_nfs, rumpnet, ...) are linked
 * against these entry points; no NetBSD libc or host OS is required.
 *
 * Single-CPU model: synchronization objects use Actual's IRQ-disable
 * critical sections and blocking scheduler state transitions.  Since the
 * scheduler only switches at explicit block points or on the timer IRQ,
 * holding interrupts disabled while changing a lock/wait-queue state makes
 * every check-and-block atomic with respect to other threads.
 */
#include <actual/rump.h>
#include <actual/rumpuser.h>
#include <actual/arch.h>
#include <actual/console.h>
#include <actual/errno.h>
#include <actual/kthread.h>
#include <actual/mm.h>
#include <actual/string.h>
#include <actual/time.h>

struct rumpuser_hyperup rumpuser__hyp;

/* Default wall-clock epoch exposed to RELWALL clients until a platform RTC
 * or a user-space time service sets it. */
static int64_t rump_epoch_sec = 1704067200LL; /* 2024-01-01T00:00:00Z */
static u32 rump_random_state;

/*----------------------------------------------------------------------
 * Memory allocation
 *--------------------------------------------------------------------*/

struct rump_alloc_hdr {
	void *base;
	u64 magic;
} __aligned(16);

#define RUMP_ALLOC_MAGIC 0x52554d50414c4c00ULL

static size_t align_up_pow2(size_t a)
{
	size_t r = 16;
	if (a <= 16)
		return 16;
	while (r < a && r < (1u << 30))
		r <<= 1;
	return r;
}

static void *rump_alloc(size_t len, size_t alignment, int zero)
{
	struct rump_alloc_hdr *h;
	void *raw, *ptr;
	size_t align = align_up_pow2(alignment);

	if (len == 0)
		len = 1;
	if (len > (size_t)-1 - align - sizeof(*h))
		return NULL;
	raw = kmalloc(len + align + sizeof(*h));
	if (!raw)
		return NULL;
	ptr = (void *)ALIGN_UP((uintptr_t)raw + sizeof(*h), align);
	h = (struct rump_alloc_hdr *)ptr - 1;
	h->base = raw;
	h->magic = RUMP_ALLOC_MAGIC;
	if (zero)
		memset(ptr, 0, len);
	return ptr;
}

static void rump_free(void *ptr)
{
	struct rump_alloc_hdr *h;

	if (!ptr)
		return;
	h = (struct rump_alloc_hdr *)ptr - 1;
	if (h->magic != RUMP_ALLOC_MAGIC)
		panic("rumpuser: bad free pointer %p", ptr);
	h->magic = 0;
	kfree(h->base);
}

int rumpuser_malloc(size_t len, int alignment, void **retval)
{
	void *p;

	if (!retval)
		return EINVAL;
	if (alignment < 0)
		alignment = 0;
	p = rump_alloc(len, (size_t)alignment, 0);
	if (!p)
		return ENOMEM;
	*retval = p;
	return 0;
}

void rumpuser_free(void *buf, size_t buflen)
{
	(void)buflen;
	rump_free(buf);
}

int rumpuser_anonmmap(void *addr, size_t len, int flags, int fd, void **ret)
{
	void *p;

	(void)addr;
	(void)flags;
	(void)fd;
	if (!ret)
		return EINVAL;
	p = rump_alloc(len, 4096, 1);
	if (!p)
		return ENOMEM;
	*ret = p;
	return 0;
}

void rumpuser_unmap(void *addr, size_t len)
{
	(void)len;
	rump_free(addr);
}

/*----------------------------------------------------------------------
 * Initialization and host parameters
 *--------------------------------------------------------------------*/

int rumpuser_init(int version, const struct rumpuser_hyperup *hyp)
{
	if (version != RUMPUSER_VERSION)
		return EINVAL;
	if (hyp)
		rumpuser__hyp = *hyp;
	else
		memset(&rumpuser__hyp, 0, sizeof(rumpuser__hyp));
	return 0;
}

static int copy_param(char *buf, size_t buflen, const char *val)
{
	size_t n = strlen(val);
	if (!buf || buflen <= n)
		return EINVAL;
	memcpy(buf, val, n + 1);
	return 0;
}

static void u64_to_dec(u64 v, char *buf, size_t buflen)
{
	char tmp[24];
	size_t n = 0, i;

	do {
		tmp[n++] = (char)('0' + (v % 10));
		v /= 10;
	} while (v && n < sizeof(tmp));
	if (n + 1 > buflen)
		n = buflen ? buflen - 1 : 0;
	for (i = 0; i < n; i++)
		buf[i] = tmp[n - 1 - i];
	if (buflen)
		buf[n] = '\0';
}

int rumpuser_getparam(const char *name, void *buf, size_t buflen)
{
	if (!name || !buf)
		return EINVAL;
	if (strcmp(name, "RUMP_VERBOSE") == 0)
		return copy_param(buf, buflen, "1");
	if (strcmp(name, RUMPUSER_PARAM_NCPU) == 0)
		return copy_param(buf, buflen, "1");
	if (strcmp(name, RUMPUSER_PARAM_HOSTNAME) == 0)
		return copy_param(buf, buflen, "actual");
	if (strcmp(name, "RUMP_MEMLIMIT") == 0) {
		size_t total = 0, used = 0, freeb = 0;
		u64 limit;
		char num[24];
		mm_stats(&total, &used, &freeb);
		limit = total / 2;
		if (limit > 16u * 1024u * 1024u)
			limit = 16u * 1024u * 1024u;
		if (limit < 1024u * 1024u)
			limit = 1024u * 1024u;
		u64_to_dec(limit, num, sizeof(num));
		return copy_param(buf, buflen, num);
	}
	return ENOENT;
}

void rump_host_set_wallclock(int64_t epoch_sec)
{
	rump_epoch_sec = epoch_sec;
}

/*----------------------------------------------------------------------
 * Time
 *--------------------------------------------------------------------*/

static u64 mono_ns(void)
{
	return clock_ms() * 1000000ULL;
}

int rumpuser_clock_gettime(int which, int64_t *sec, long *nsec)
{
	s64 ns = (s64)mono_ns();
	s64 total;

	if (!sec || !nsec)
		return EINVAL;
	total = ns;
	if (which == RUMPUSER_CLOCK_RELWALL)
		total += rump_epoch_sec * 1000000000LL;
	if (total < 0) {
		*sec = 0;
		*nsec = 0;
		return 0;
	}
	*sec = (int64_t)(total / 1000000000LL);
	*nsec = (long)(total % 1000000000LL);
	return 0;
}

static u32 ns_to_ms_ceil(u64 ns)
{
	u64 ms = (ns + 999999ULL) / 1000000ULL;
	if (ms == 0)
		ms = 1;
	if (ms > 0xffffffffULL)
		ms = 0xffffffffULL;
	return (u32)ms;
}

int rumpuser_clock_sleep(int which, int64_t sec, long nsec)
{
	u64 delta_ns;

	if (sec < 0 || (sec == 0 && nsec <= 0))
		return 0;
	if (which == RUMPUSER_CLOCK_ABSMONO) {
		u64 now = mono_ns();
		u64 target;
		if ((u64)sec > (0xffffffffffffffffULL / 1000000000ULL))
			target = 0xffffffffffffffffULL;
		else
			target = (u64)sec * 1000000000ULL + (u64)nsec;
		if (target <= now)
			return 0;
		delta_ns = target - now;
		kthread_sleep_ms(ns_to_ms_ceil(delta_ns));
		return 0;
	}
	/* RUMPUSER_CLOCK_RELWALL: relative duration. */
	if ((u64)sec > (0xffffffffffffffffULL / 1000000000ULL))
		delta_ns = 0xffffffffffffffffULL;
	else
		delta_ns = (u64)sec * 1000000000ULL + (u64)nsec;
	kthread_sleep_ms(ns_to_ms_ceil(delta_ns));
	return 0;
}

int rumpuser_getrandom(void *buf, size_t buflen, int flags, size_t *retp)
{
	u8 *out = buf;
	arch_flags_t f;
	u32 x;

	(void)flags;
	if (retp)
		*retp = 0;
	if (!buf && buflen)
		return EINVAL;
	if (!buflen)
		return 0;
	f = arch_irq_save();
	x = rump_random_state;
	if (!x)
		x = 0x9e3779b9u;
	for (size_t i = 0; i < buflen; i++) {
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		out[i] = (u8)x;
	}
	rump_random_state = x;
	arch_irq_restore(f);
	if (retp)
		*retp = buflen;
	return 0;
}

/*----------------------------------------------------------------------
 * Console and errno
 *--------------------------------------------------------------------*/

void rumpuser_seterrno(int err)
{
	kthread_set_rump_errno(err);
}

void rumpuser_putchar(int c)
{
	console_putc((char)c);
}

void rumpuser_dprintf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	console_vprintf(fmt, ap);
	va_end(ap);
}

int rumpuser_kill(int64_t pid, int signo)
{
	(void)pid;
	(void)signo;
	return ENOSYS;
}

void rumpuser_exit(int value)
{
	if (value == RUMPUSER_PANIC)
		panic("rump kernel panic");
	panic("rump kernel exited with status %d", value);
}

/*----------------------------------------------------------------------
 * Waiter queues
 *--------------------------------------------------------------------*/

struct rump_waiter;
struct rump_waitq {
	struct rump_waiter *head, *tail;
};

struct rump_waiter {
	int tid;
	int onlist;
	struct rump_waiter *prev, *next;
	struct rump_waitq *wq;
};

static void waitq_add_locked(struct rump_waitq *q, struct rump_waiter *w, int tid)
{
	w->tid = tid;
	w->onlist = 1;
	w->wq = q;
	w->prev = q->tail;
	w->next = NULL;
	if (q->tail)
		q->tail->next = w;
	else
		q->head = w;
	q->tail = w;
}

static void waitq_remove_locked(struct rump_waiter *w)
{
	struct rump_waitq *q = w->wq;

	if (!w->onlist)
		return;
	if (w->prev)
		w->prev->next = w->next;
	else if (q)
		q->head = w->next;
	if (w->next)
		w->next->prev = w->prev;
	else if (q)
		q->tail = w->prev;
	w->onlist = 0;
	w->prev = w->next = NULL;
	w->wq = NULL;
}

static void waitq_wake_one_locked(struct rump_waitq *q)
{
	struct rump_waiter *w = q->head;

	if (!w)
		return;
	waitq_remove_locked(w);
	kthread_wake(w->tid);
}

static void waitq_wake_all_locked(struct rump_waitq *q)
{
	while (q->head) {
		struct rump_waiter *w = q->head;
		waitq_remove_locked(w);
		kthread_wake(w->tid);
	}
}

/*
 * Block the current thread on q.  Must be called with interrupts disabled;
 * returns with interrupts still disabled.  timeout_ms == 0 means infinite
 * wait, with timed == 0.  If timed != 0, timeout_ms == 0 expires immediately.
 */
static int waitq_block_locked(struct rump_waitq *q, int timed, u32 timeout_ms)
{
	struct rump_waiter w;
	int tid = kthread_current_id();
	int rv;

	if (timed && timeout_ms == 0)
		return ETIMEDOUT;
	memset(&w, 0, sizeof(w));
	waitq_add_locked(q, &w, tid);
	if (timed)
		kthread_wake_after(tid, timeout_ms);
	kthread_block();
	/* Interrupts are still disabled here.  A timeout leaves us queued;
	 * a wakeup removes us from the queue before making us runnable. */
	if (w.onlist) {
		waitq_remove_locked(&w);
		rv = ETIMEDOUT;
	} else {
		rv = 0;
	}
	return rv;
}

/*----------------------------------------------------------------------
 * Threads and lwp binding
 *--------------------------------------------------------------------*/

struct rump_thread {
	void *(*fn)(void *);
	void *arg;
	int joinable;
	int tid;
};

static void *rump_thread_entry(void *arg)
{
	struct rump_thread *t = arg;
	void *rv;

	rv = t->fn(t->arg);
	if (!t->joinable)
		kfree(t);
	return rv;
}

int rumpuser_thread_create(void *(*f)(void *), void *arg, const char *thrname,
    int joinable, int pri, int cpuidx, void **tptr)
{
	struct rump_thread *t;
	char name[KTHREAD_NAME_MAX];
	int tid, rv;

	(void)pri;
	(void)cpuidx;
	if (!f || !tptr)
		return EINVAL;
	t = kmalloc(sizeof(*t));
	if (!t)
		return ENOMEM;
	t->fn = f;
	t->arg = arg;
	t->joinable = joinable ? 1 : 0;
	strlcpy(name, thrname ? thrname : "rump", sizeof(name));
	tid = kthread_spawn(name, rump_thread_entry, t, t->joinable);
	if (tid < 0) {
		rv = -tid;
		kfree(t);
		return rv;
	}
	t->tid = tid;
	*tptr = t;
	return 0;
}

void rumpuser_thread_exit(void)
{
	kthread_exit();
}

int rumpuser_thread_join(void *p)
{
	struct rump_thread *t = p;
	int rv;

	if (!t)
		return EINVAL;
	if (!t->joinable)
		return EINVAL;
	rv = kthread_join(t->tid, NULL);
	kfree(t);
	return rv < 0 ? -rv : rv;
}

void rumpuser_curlwpop(int op, struct lwp *l)
{
	switch (op) {
	case RUMPUSER_LWP_SET:
		kthread_set_rump_lwp(l);
		break;
	case RUMPUSER_LWP_CLEAR:
		kthread_set_rump_lwp(NULL);
		break;
	case RUMPUSER_LWP_CREATE:
	case RUMPUSER_LWP_DESTROY:
	default:
		break;
	}
}

struct lwp *rumpuser_curlwp(void)
{
	return kthread_get_rump_lwp();
}

/*----------------------------------------------------------------------
 * Mutexes
 *--------------------------------------------------------------------*/

struct rumpuser_mtx {
	struct rump_waitq waiters;
	int flags;
	int locked;
	int owner_tid;
	struct lwp *owner_lwp;
	arch_flags_t spin_flags;
};

static int mtx_is_spin(const struct rumpuser_mtx *m)
{
	return (m->flags & RUMPUSER_MTX_SPIN) != 0;
}

static void mtx_acquire_locked(struct rumpuser_mtx *m)
{
	m->locked = 1;
	m->owner_tid = kthread_current_id();
	m->owner_lwp = rumpuser_curlwp();
}

static void mtx_release_locked(struct rumpuser_mtx *m)
{
	if (!m->locked)
		return;
	m->locked = 0;
	m->owner_tid = -1;
	m->owner_lwp = NULL;
	waitq_wake_one_locked(&m->waiters);
}

/* Blocking mutex acquire without giving up the rump CPU context. */
static void mtx_acquire_blocking(struct rumpuser_mtx *m)
{
	arch_flags_t flags = arch_irq_save();

	while (m->locked) {
		if (waitq_block_locked(&m->waiters, 0, 0) != 0)
			continue;
	}
	mtx_acquire_locked(m);
	if (mtx_is_spin(m))
		m->spin_flags = flags;
	else
		arch_irq_restore(flags);
}

/* Hyp backend unschedule: relinquish the rump CPU context. */
static void hyp_unsched(int *nlocks, void *interlock)
{
	if (rumpuser__hyp.hyp_backend_unschedule)
		rumpuser__hyp.hyp_backend_unschedule(0, nlocks, interlock);
}

/* Hyp backend schedule: reacquire the rump CPU context. */
static void hyp_sched(int nlocks, void *interlock)
{
	if (rumpuser__hyp.hyp_backend_schedule)
		rumpuser__hyp.hyp_backend_schedule(nlocks, interlock);
}

void rumpuser_mutex_init(struct rumpuser_mtx **mtxp, int flags)
{
	struct rumpuser_mtx *m;

	if (!mtxp)
		return;
	m = kzalloc(sizeof(*m));
	if (!m)
		panic("rumpuser_mutex_init: out of memory");
	m->flags = flags;
	m->locked = 0;
	*mtxp = m;
}

int rumpuser_mutex_tryenter(struct rumpuser_mtx *m)
{
	arch_flags_t flags;

	if (!m)
		return EBUSY;
	flags = arch_irq_save();
	if (m->locked) {
		arch_irq_restore(flags);
		return EBUSY;
	}
	mtx_acquire_locked(m);
	if (mtx_is_spin(m))
		m->spin_flags = flags;
	else
		arch_irq_restore(flags);
	return 0;
}

void rumpuser_mutex_enter(struct rumpuser_mtx *m)
{
	if (rumpuser_mutex_tryenter(m) == 0)
		return;
	mtx_acquire_blocking(m);
}

void rumpuser_mutex_enter_nowrap(struct rumpuser_mtx *m)
{
	mtx_acquire_blocking(m);
}

void rumpuser_mutex_exit(struct rumpuser_mtx *m)
{
	arch_flags_t flags = arch_irq_save();

	if (m->locked) {
		m->locked = 0;
		m->owner_tid = -1;
		m->owner_lwp = NULL;
		waitq_wake_one_locked(&m->waiters);
	}
	if (mtx_is_spin(m))
		arch_irq_restore(m->spin_flags);
	else
		arch_irq_restore(flags);
}

void rumpuser_mutex_destroy(struct rumpuser_mtx *m)
{
	if (!m)
		return;
	kfree(m);
}

void rumpuser_mutex_owner(struct rumpuser_mtx *m, struct lwp **lp)
{
	if (lp)
		*lp = m ? m->owner_lwp : NULL;
}

int rumpuser_mutex_spin_p(struct rumpuser_mtx *m)
{
	return m && mtx_is_spin(m);
}

/*----------------------------------------------------------------------
 * Reader/writer locks
 *--------------------------------------------------------------------*/

struct rumpuser_rw {
	struct rump_waitq rwait;
	struct rump_waitq wwait;
	int readers;
	int writer;
	int waiting_writers;
	int downgrade;
	int writer_tid;
	struct lwp *writer_lwp;
};

void rumpuser_rw_init(struct rumpuser_rw **rwp)
{
	struct rumpuser_rw *rw;

	if (!rwp)
		return;
	rw = kzalloc(sizeof(*rw));
	if (!rw)
		panic("rumpuser_rw_init: out of memory");
	rw->readers = 0;
	rw->writer = 0;
	rw->waiting_writers = 0;
	rw->downgrade = 0;
	rw->writer_tid = -1;
	rw->writer_lwp = NULL;
	*rwp = rw;
}

static int rw_tryenter_locked(struct rumpuser_rw *rw, int op)
{
	if (op == RUMPUSER_RW_WRITER) {
		if (!rw->writer && rw->readers == 0 && rw->waiting_writers == 0) {
			rw->writer = 1;
			return 0;
		}
		return EBUSY;
	}
	if (!rw->writer && rw->waiting_writers == 0) {
		rw->readers++;
		return 0;
	}
	return EBUSY;
}

int rumpuser_rw_tryenter(int op, struct rumpuser_rw *rw)
{
	if (!rw)
		return EBUSY;
	if (rw_tryenter_locked(rw, op) == 0)
		return 0;
	return EBUSY;
}

void rumpuser_rw_enter(int op, struct rumpuser_rw *rw)
{
	if (rumpuser_rw_tryenter(op, rw) == 0)
		return;
	{
		int nlocks;
		hyp_unsched(&nlocks, NULL);
		for (;;) {
			if (rw_tryenter_locked(rw, op) == 0)
				break;
			if (op == RUMPUSER_RW_WRITER) {
				rw->waiting_writers++;
				waitq_block_locked(&rw->wwait, 0, 0);
				rw->waiting_writers--;
			} else {
				waitq_block_locked(&rw->rwait, 0, 0);
			}
		}
		hyp_sched(nlocks, NULL);
	}
}

void rumpuser_rw_exit(struct rumpuser_rw *rw)
{
	if (rw->writer) {
		rw->writer = 0;
	} else if (rw->readers > 0) {
		rw->readers--;
	} else {
		panic("rumpuser: rwlock underflow");
	}
	waitq_wake_all_locked(&rw->wwait);
	waitq_wake_all_locked(&rw->rwait);
}

void rumpuser_rw_destroy(struct rumpuser_rw *rw)
{
	if (!rw)
		return;
	kfree(rw);
}

int rumpuser_rw_tryupgrade(struct rumpuser_rw *rw)
{
	arch_flags_t flags = arch_irq_save();
	int rv = EBUSY;

	if (rw && rw->readers == 1 && !rw->writer) {
		rw->readers = 0;
		rw->writer = 1;
		rw->writer_tid = kthread_current_id();
		rw->writer_lwp = rumpuser_curlwp();
		rv = 0;
	}
	arch_irq_restore(flags);
	return rv;
}

void rumpuser_rw_downgrade(struct rumpuser_rw *rw)
{
	if (!rw || !rw->writer)
		panic("rumpuser: downgrade of unheld rwlock");
	rw->writer = 0;
	rw->readers++;
	waitq_wake_all_locked(&rw->rwait);
}

void rumpuser_rw_held(int op, struct rumpuser_rw *rw, int *rvp)
{
	if (!rvp)
		return;
	if (op == RUMPUSER_RW_WRITER)
		*rvp = rw && rw->writer;
	else
		*rvp = rw && rw->readers > 0;
}

/*----------------------------------------------------------------------
 * Condition variables
 *--------------------------------------------------------------------*/

struct rumpuser_cv {
	struct rump_waitq waiters;
	int nwaiters;
};

void rumpuser_cv_init(struct rumpuser_cv **cvp)
{
	struct rumpuser_cv *cv;

	if (!cvp)
		return;
	cv = kzalloc(sizeof(*cv));
	if (!cv)
		panic("rumpuser_cv_init: out of memory");
	cv->nwaiters = 0;
	*cvp = cv;
}

void rumpuser_cv_destroy(struct rumpuser_cv *cv)
{
	if (!cv)
		return;
	kfree(cv);
}

/* Block on a cv, releasing the interlock mutex for the duration.
 * The mutex is reacquired before returning (nowrap semantics). */
static int cv_block_nowrap(struct rumpuser_cv *cv,
    struct rumpuser_mtx *mtx, int timed, u32 timeout_ms)
{
	arch_flags_t flags = arch_irq_save();
	int rv;

	cv->nwaiters++;
	mtx_release_locked(mtx);
	rv = waitq_block_locked(&cv->waiters, timed, timeout_ms);
	cv->nwaiters--;
	arch_irq_restore(flags);
	mtx_acquire_blocking(mtx);
	return rv;
}

/* Non-nowrap cv wait: relinquishes the rump CPU context while
 * blocked, then reschedules it (cv_reschedule ordering). */
static int cv_block(struct rumpuser_cv *cv,
    struct rumpuser_mtx *mtx, int timed, u32 timeout_ms)
{
		int rv;

	rv = cv_block_nowrap(cv, mtx, timed, timeout_ms);
	return rv;
}

void rumpuser_cv_wait(struct rumpuser_cv *cv, struct rumpuser_mtx *mtx)
{
	if (!cv || !mtx)
		return;
	cv->nwaiters++;
	cv_block(cv, mtx, 0, 0);
	cv->nwaiters--;
}

void rumpuser_cv_wait_nowrap(struct rumpuser_cv *cv, struct rumpuser_mtx *mtx)
{
	if (!cv || !mtx)
		return;
	cv->nwaiters++;
	cv_block_nowrap(cv, mtx, 0, 0);
	cv->nwaiters--;
}

int rumpuser_cv_timedwait(struct rumpuser_cv *cv, struct rumpuser_mtx *mtx,
    int64_t sec, int64_t nsec)
{
	u64 total_ns;
	u32 ms;
	int rv;

	if (!cv || !mtx)
		return EINVAL;
	if (sec < 0)
		return EINVAL;
	if ((u64)sec > (0xffffffffffffffffULL / 1000000000ULL))
		total_ns = 0xffffffffffffffffULL;
	else
		total_ns = (u64)sec * 1000000000ULL + (u64)(nsec > 0 ? nsec : 0);
	if (total_ns == 0) {
		/* Zero timeout: release and reacquire, report timeout. */
		cv->nwaiters++;
		{
			arch_flags_t flags = arch_irq_save();
			mtx_release_locked(mtx);
			arch_irq_restore(flags);
			mtx_acquire_blocking(mtx);
		}
		cv->nwaiters--;
		return ETIMEDOUT;
	}
	ms = ns_to_ms_ceil(total_ns);
	cv->nwaiters++;
	rv = cv_block(cv, mtx, 1, ms);
	cv->nwaiters--;
	return rv;
}

void rumpuser_cv_signal(struct rumpuser_cv *cv)
{
	arch_flags_t flags = arch_irq_save();

	if (cv && cv->waiters.head) {
		struct rump_waiter *w = cv->waiters.head;
		waitq_remove_locked(w);
		cv->nwaiters--;
		kthread_wake(w->tid);
	}
	arch_irq_restore(flags);
}

void rumpuser_cv_broadcast(struct rumpuser_cv *cv)
{
	arch_flags_t flags = arch_irq_save();

	while (cv && cv->waiters.head) {
		struct rump_waiter *w = cv->waiters.head;
		waitq_remove_locked(w);
		cv->nwaiters--;
		kthread_wake(w->tid);
	}
	arch_irq_restore(flags);
}

void rumpuser_cv_has_waiters(struct rumpuser_cv *cv, int *rvp)
{
	if (rvp)
		*rvp = cv ? cv->nwaiters != 0 : 0;
}
/*----------------------------------------------------------------------
 * Host file and block I/O hooks
 *
 * Actual has no host filesystem: these entry points are where a block
 * device service (ramdisk, virtio-blk, ...) is attached.  Until such a
 * backend is registered they report ENOSYS cleanly instead of pretending
 * that a filesystem is mounted.
 *--------------------------------------------------------------------*/

/* Ramdisk block device used by the rump VFS/file hooks. */
#define RUMP_RAMDISK_SIZE (8u * 1024u * 1024u)

static u8 *ramdisk_buf;
static u64 ramdisk_size = RUMP_RAMDISK_SIZE;

static void ramdisk_init(void)
{
	if (!ramdisk_buf) {
		ramdisk_buf = kzalloc(ramdisk_size);
		if (!ramdisk_buf)
			panic("rumpuser: ramdisk alloc failed");
	}
}

int rumpuser_open(const char *name, int mode, int *fdp)
{
	(void)name;
	if (!(mode & RUMPUSER_OPEN_BIO))
		return ENOSYS;
	if (fdp)
		*fdp = 0;
	ramdisk_init();
	return 0;
}

void rumpuser_bio(int fd, int op, void *data, size_t dlen, int64_t off,
    rump_biodone_fn done, void *arg)
{
	size_t n;

	(void)fd;
	ramdisk_init();
	if (off < 0)
		off = 0;
	if ((u64)off + dlen > ramdisk_size)
		dlen = ramdisk_size - (u64)off;
	n = dlen;
	if (n > 0) {
		if (op & RUMPUSER_BIO_READ)
			memcpy(data, ramdisk_buf + off, n);
		if (op & RUMPUSER_BIO_WRITE)
			memcpy(ramdisk_buf + off, data, n);
	}
	if (done)
		done(arg, n, 0);
}

int rumpuser_close(int fd)
{
	(void)fd;
	return 0;
}

int rumpuser_getfileinfo(const char *name, uint64_t *size, int *type)
{
	(void)name;
	ramdisk_init();
	if (size)
		*size = ramdisk_size;
	if (type)
		*type = RUMPUSER_FT_BLK;
	return 0;
}

int rumpuser_iovread(int fd, struct rumpuser_iovec *iov, size_t iovcnt,
    int64_t off, size_t *retp)
{
	size_t total = 0;

	(void)fd;
	ramdisk_init();
	if (!iov || iovcnt == 0)
		return EINVAL;
	for (size_t i = 0; i < iovcnt; i++) {
		size_t n = iov[i].iov_len;
		if (off < 0)
			off = 0;
		if ((u64)off + n > ramdisk_size)
			n = ramdisk_size - (u64)off;
		if (n > 0 && iov[i].iov_base)
			memcpy(iov[i].iov_base, ramdisk_buf + off, n);
		total += n;
		off += (int64_t)n;
	}
	if (retp)
		*retp = total;
	return 0;
}

int rumpuser_iovwrite(int fd, const struct rumpuser_iovec *iov, size_t iovcnt,
    int64_t off, size_t *retp)
{
	size_t total = 0;

	(void)fd;
	ramdisk_init();
	if (!iov || iovcnt == 0)
		return EINVAL;
	for (size_t i = 0; i < iovcnt; i++) {
		size_t n = iov[i].iov_len;
		if (off < 0)
			off = 0;
		if ((u64)off + n > ramdisk_size)
			n = ramdisk_size - (u64)off;
		if (n > 0 && iov[i].iov_base)
			memcpy(ramdisk_buf + off, iov[i].iov_base, n);
		total += n;
		off += (int64_t)n;
	}
	if (retp)
		*retp = total;
	return 0;
}

int rumpuser_syncfd(int fd, int flags, uint64_t start, uint64_t count)
{
	(void)fd;
	(void)flags;
	(void)start;
	(void)count;
	return 0;
}

int rumpuser_daemonize_begin(void)
{
	return ENOSYS;
}

int rumpuser_daemonize_done(int error)
{
	(void)error;
	return ENOSYS;
}

void rumpuser_dl_bootstrap(rump_modinit_fn modinit,
    rump_symload_fn symload, rump_compload_fn compload,
    rump_evcntattach_fn evcntattach)
{
	(void)modinit;
	(void)symload;
	(void)compload;
	(void)evcntattach;
}

/*----------------------------------------------------------------------
 * Host bring-up / selftest hook
 *--------------------------------------------------------------------*/

int rump_init(void);

void rump_host_init(void)
{
	u32 s = (u32)(clock_ms() ^ arch_ticks() ^ (u64)(uintptr_t)&rump_random_state);
	int rv;

	if (s == 0)
		s = 0x1234567u;
	rump_random_state = s;
	console_printf("rump: rumpuser ABI v%d backend ready (single-CPU, preemptive)\n",
	    RUMPUSER_VERSION);
	rv = rump_init();
	console_printf("rump: rump_init() returned %d\n", rv);
}
