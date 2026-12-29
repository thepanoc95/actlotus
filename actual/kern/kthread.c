#include <actual/kthread.h>
#include <actual/mm.h>
#include <actual/console.h>
#include <actual/arch.h>
#include <actual/time.h>
#include <actual/string.h>
#include <actual/errno.h>

extern void kthread_trampoline(void);

static struct kthread threads[KTHREAD_MAX];
static int current_id;
static int next_scan_start;
static int initialised;
static int need_resched;
static int sched_idle;

static struct kthread *cur(void)
{
	return &threads[current_id];
}

__used void kthread_trampoline_c(void)
{
	struct kthread *t = cur();
	/* Fresh contexts start with interrupts disabled.  They must be
	 * preemptible before entering the thread body. */
	arch_irq_enable();
	if (t->retfn)
		t->retval = t->retfn(t->arg);
	else if (t->fn)
		t->fn(t->arg);
	kthread_exit();
}

void kthread_init(void)
{
	arch_flags_t flags;
	if (initialised)
		return;
	flags = arch_irq_save();
	memset(threads, 0, sizeof(threads));
	initialised = 1;
	current_id = 0;
	threads[0].id = 0;
	threads[0].joiner = -1;
	strlcpy(threads[0].name, "main", KTHREAD_NAME_MAX);
	threads[0].state = KT_RUNNING;
	for (int i = 1; i < KTHREAD_MAX; i++) {
		threads[i].id = i;
		threads[i].joiner = -1;
	}
	next_scan_start = 0;
	need_resched = 0;
	sched_idle = 0;
	arch_irq_restore(flags);
}

static int create_common(const char *name, kthread_fn_t fn,
    kthread_ret_fn_t retfn, void *arg, int joinable)
{
	arch_flags_t flags;
	struct kthread *t;
	u32 *sp;
	int id = -1;
	if (!initialised)
		kthread_init();
	flags = arch_irq_save();
	for (int i = 1; i < KTHREAD_MAX; i++) {
		int cand = (next_scan_start + i) % KTHREAD_MAX;
		if (cand == 0)
			continue;
		if (threads[cand].state == KT_UNUSED) {
			id = cand;
			break;
		}
	}
	if (id < 0) {
		arch_irq_restore(flags);
		return -ENOMEM;
	}
	next_scan_start = id;
	t = &threads[id];
	memset(t, 0, sizeof(*t));
	t->id = id;
	t->joiner = -1;
	strlcpy(t->name, name ? name : "thread", KTHREAD_NAME_MAX);
	t->fn = fn;
	t->retfn = retfn;
	t->arg = arg;
	t->joinable = joinable;
	t->stack = kzalloc(KTHREAD_STACK_SIZE);
	if (!t->stack) {
		arch_irq_restore(flags);
		return -ENOMEM;
	}
	sp = (u32 *)(t->stack + KTHREAD_STACK_SIZE);
	sp = (u32 *)((uintptr_t)sp & ~15u);
	/* Context switch pops 4 saved registers and a return address.
	 * Five words leave esp 16-byte aligned at the trampoline entry. */
	sp -= 5;
	memset(sp, 0, 5 * sizeof(*sp));
	sp[4] = (u32)(uintptr_t)kthread_trampoline;
	t->esp = sp;
	t->state = KT_READY;
	arch_irq_restore(flags);
	return id;
}

int kthread_create(const char *name, kthread_fn_t fn, void *arg)
{
	return create_common(name, fn, NULL, arg, 0);
}

int kthread_spawn(const char *name, kthread_ret_fn_t fn, void *arg,
    int joinable)
{
	return create_common(name, NULL, fn, arg, joinable);
}

static struct kthread *pick_next(void)
{
	for (int i = 1; i <= KTHREAD_MAX; i++) {
		int id = (current_id + i) % KTHREAD_MAX;
		if (threads[id].state == KT_READY)
			return &threads[id];
	}
	return NULL;
}

static void check_timers(void)
{
	u64 now = clock_ms();
	for (int i = 0; i < KTHREAD_MAX; i++) {
		struct kthread *t = &threads[i];
		if (t->state == KT_BLOCKED && t->wake_deadline &&
		    now >= t->wake_deadline) {
			t->wake_deadline = 0;
			t->state = KT_READY;
		}
	}
}

/* Reclaim non-joinable threads that have exited.  Called with interrupts
 * disabled; the current thread is skipped because it is still using its
 * stack.  Any other zombie has already context-switched away. */
static void reap_dead_locked(void)
{
	for (int i = 1; i < KTHREAD_MAX; i++) {
		struct kthread *t = &threads[i];
		if (i == current_id || t->state != KT_ZOMBIE || t->joinable ||
		    t->joined)
			continue;
		if (t->stack)
			kfree(t->stack);
		memset(t, 0, sizeof(*t));
		t->id = i;
		t->joiner = -1;
		t->state = KT_UNUSED;
	}
}

/* Must be called with interrupts disabled. */
static void schedule_locked(void)
{
	struct kthread *prev, *next;
	if (!initialised)
		return;
	reap_dead_locked();
	prev = cur();
	for (;;) {
		check_timers();
		next = pick_next();
		if (next)
			break;
		if (prev->state == KT_RUNNING)
			return;
		/* Nothing runnable: service polled devices, then wait for the
		 * next interrupt (normally the periodic timer).  Timer
		 * wakeups are re-checked after every wakeup. */
		{
			extern void net_poll_all(void);
			net_poll_all();
		}
		check_timers();
		next = pick_next();
		if (next)
			break;
		sched_idle = 1;
		arch_idle_wait();
		sched_idle = 0;
	}
	if (next == prev) {
		if (prev->state != KT_RUNNING)
			prev->state = KT_RUNNING;
		return;
	}
	need_resched = 0;
	if (prev->state == KT_RUNNING)
		prev->state = KT_READY;
	current_id = next->id;
	next->state = KT_RUNNING;
	arch_context_switch((void **)&prev->esp, next->esp);
}

void schedule(void)
{
	arch_flags_t flags = arch_irq_save();
	schedule_locked();
	arch_irq_restore(flags);
}

void kthread_yield(void)
{
	arch_flags_t flags = arch_irq_save();
	if (cur()->state == KT_RUNNING)
		cur()->state = KT_READY;
	schedule_locked();
	arch_irq_restore(flags);
}

void kthread_block(void)
{
	arch_flags_t flags = arch_irq_save();
	cur()->state = KT_BLOCKED;
	schedule_locked();
	arch_irq_restore(flags);
}

void kthread_wake(int tid)
{
	arch_flags_t flags;
	if (tid < 0 || tid >= KTHREAD_MAX)
		return;
	flags = arch_irq_save();
	if (threads[tid].state == KT_BLOCKED) {
		threads[tid].wake_deadline = 0;
		threads[tid].state = KT_READY;
	}
	arch_irq_restore(flags);
}

void kthread_wake_after(int tid, u32 ms)
{
	arch_flags_t flags;
	if (tid < 0 || tid >= KTHREAD_MAX)
		return;
	flags = arch_irq_save();
	if (threads[tid].state != KT_UNUSED &&
	    threads[tid].state != KT_ZOMBIE)
		threads[tid].wake_deadline = clock_ms() + (ms ? ms : 1);
	arch_irq_restore(flags);
}

void kthread_exit(void)
{
	struct kthread *t;
	arch_irq_disable();
	t = cur();
	t->state = KT_ZOMBIE;
	t->wake_deadline = 0;
	if (t->joinable && t->joiner >= 0 && t->joiner < KTHREAD_MAX &&
	    threads[t->joiner].state == KT_BLOCKED) {
		threads[t->joiner].wake_deadline = 0;
		threads[t->joiner].state = KT_READY;
	}
	for (;;)
		schedule_locked();
	/* NOTREACHED */
}

int kthread_join(int tid, void **retval)
{
	arch_flags_t flags;
	struct kthread *t;
	if (!initialised)
		return -EINVAL;
	if (tid <= 0 || tid >= KTHREAD_MAX)
		return -EINVAL;
	if (tid == current_id)
		return -EDEADLK;
	flags = arch_irq_save();
	t = &threads[tid];
	if (t->state == KT_UNUSED) {
		arch_irq_restore(flags);
		return -ESRCH;
	}
	if (!t->joinable || t->joined) {
		arch_irq_restore(flags);
		return -EINVAL;
	}
	t->joined = 1;
	while (t->state != KT_ZOMBIE) {
		t->joiner = current_id;
		cur()->state = KT_BLOCKED;
		schedule_locked();
	}
	if (retval)
		*retval = t->retval;
	t->joiner = -1;
	if (t->stack) {
		kfree(t->stack);
		t->stack = NULL;
	}
	memset(t, 0, sizeof(*t));
	t->id = tid;
	t->joiner = -1;
	t->state = KT_UNUSED;
	arch_irq_restore(flags);
	return 0;
}

void kthread_sleep_ms(u32 ms)
{
	arch_flags_t flags;
	if (ms == 0) {
		kthread_yield();
		return;
	}
	flags = arch_irq_save();
	cur()->wake_deadline = clock_ms() + ms;
	cur()->state = KT_BLOCKED;
	schedule_locked();
	arch_irq_restore(flags);
}

void kthread_timer_tick(void)
{
	if (!initialised)
		return;
	reap_dead_locked();
	check_timers();
	if (cur()->state == KT_RUNNING && pick_next() != NULL)
		need_resched = 1;
}

void kthread_preempt_check(void)
{
	if (!initialised || !need_resched || sched_idle)
		return;
	need_resched = 0;
	if (cur()->state != KT_RUNNING)
		return;
	schedule_locked();
}

int kthread_current_id(void)
{
	return current_id;
}

const char *kthread_current_name(void)
{
	return cur()->name;
}

struct kthread *kthread_current(void)
{
	return cur();
}

void kthread_set_rump_lwp(void *lwp)
{
	cur()->rump_lwp = lwp;
}

void *kthread_get_rump_lwp(void)
{
	return cur()->rump_lwp;
}

void kthread_set_rump_errno(int err)
{
	cur()->rump_errno = err;
}

int kthread_get_rump_errno(void)
{
	return cur()->rump_errno;
}

int kthread_count(void)
{
	int n = 0;
	for (int i = 0; i < KTHREAD_MAX; i++)
		if (threads[i].state != KT_UNUSED)
			n++;
	return n;
}

void kthread_dump(void)
{
	static const char *names[] = {
		"unused", "ready", "running", "blocked", "zombie"
	};
	console_printf("kthreads (%d):\n", kthread_count());
	for (int i = 0; i < KTHREAD_MAX; i++) {
		if (threads[i].state == KT_UNUSED)
			continue;
		console_printf("  [%d] %-12s %s\n", i, threads[i].name,
		    names[threads[i].state]);
	}
}

/*----------------------------------------------------------------------
 * Minimal cooperative blocking primitive used by the rumpuser port.
 *--------------------------------------------------------------------*/
