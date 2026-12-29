#ifndef ACTUAL_KTHREAD_H
#define ACTUAL_KTHREAD_H

#include <actual/types.h>

#define KTHREAD_MAX 48
#define KTHREAD_NAME_MAX 16
#define KTHREAD_STACK_SIZE 32768

typedef void (*kthread_fn_t)(void *arg);
typedef void *(*kthread_ret_fn_t)(void *arg);

enum kthread_state {
	KT_UNUSED = 0,
	KT_READY,
	KT_RUNNING,
	KT_BLOCKED,
	KT_ZOMBIE,
};

struct kthread {
	int id;
	char name[KTHREAD_NAME_MAX];
	kthread_fn_t fn;
	kthread_ret_fn_t retfn;
	void *arg;
	void *retval;
	u32 *esp;
	u8 *stack;
	enum kthread_state state;
	u64 wake_deadline;     /* 0 = no timer wakeup */
	int joinable;
	int joined;
	int joiner;            /* tid waiting in kthread_join, or -1 */
	void *rump_lwp;        /* rumpuser per-thread lwp pointer */
	int rump_errno;        /* rumpuser per-thread errno */
};

/* Core lifecycle. */
void kthread_init(void);
int kthread_create(const char *name, kthread_fn_t fn, void *arg);
int kthread_spawn(const char *name, kthread_ret_fn_t fn, void *arg,
    int joinable);
int kthread_join(int tid, void **retval);

/* Scheduling. */
void schedule(void);
void kthread_yield(void);
void kthread_exit(void) __noreturn;
void kthread_sleep_ms(u32 ms);
void kthread_block(void);
void kthread_wake(int tid);
void kthread_wake_after(int tid, u32 ms);

/* Called by the architecture timer interrupt with interrupts disabled. */
void kthread_timer_tick(void);
void kthread_preempt_check(void);

/* Introspection and per-thread storage used by the rumpuser port. */
int kthread_current_id(void);
const char *kthread_current_name(void);
struct kthread *kthread_current(void);
int kthread_count(void);
void kthread_dump(void);
void kthread_set_rump_lwp(void *lwp);
void *kthread_get_rump_lwp(void);
void kthread_set_rump_errno(int err);
int kthread_get_rump_errno(void);

#endif
