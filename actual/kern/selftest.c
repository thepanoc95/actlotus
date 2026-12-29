#include <actual/selftest.h>
#include <actual/kthread.h>
#include <actual/ipc.h>
#include <actual/service.h>
#include <actual/time.h>
#include <actual/console.h>
#include <actual/string.h>
#include <actual/errno.h>
#include <actual/rump.h>

static volatile u32 preempt_counters[2];
static volatile int preempt_stop;

static void *preempt_worker(void *arg)
{
	int idx = (int)(uintptr_t)arg;
	while (!preempt_stop)
		preempt_counters[idx]++;
	return NULL;
}

static int test_ipc_echo(void)
{
	struct ipc_message req, rep;
	int port = service_port("echo");
	int rv;
	if (port < 0)
		return 1;
	memset(&req, 0, sizeof(req));
	memset(&rep, 0, sizeof(rep));
	req.type = 7;
	memcpy(req.data, "rump-ready", 10);
	req.length = 10;
	rv = ipc_call(port, &req, &rep, 1000);
	if (rv != 0 || rep.length != 10 ||
	    memcmp(rep.data, "rump-ready", 10) != 0)
		return 1;
	return 0;
}

static int test_preemption(void)
{
	int t0, t1;
	u32 c0, c1;
	u64 start;
	int rv = 0;

	preempt_stop = 0;
	preempt_counters[0] = preempt_counters[1] = 0;
	t0 = kthread_spawn("hog0", preempt_worker, (void *)0, 1);
	t1 = kthread_spawn("hog1", preempt_worker, (void *)1, 1);
	if (t0 < 0 || t1 < 0)
		return 1;
	start = clock_ms();
	/* CPU-bound workers never yield: only the timer IRQ can preempt them
	 * and wake the sleeping main thread. */
	kthread_sleep_ms(50);
	preempt_stop = 1;
	c0 = preempt_counters[0];
	c1 = preempt_counters[1];
	rv |= kthread_join(t0, NULL) != 0;
	rv |= kthread_join(t1, NULL) != 0;
	if (clock_ms() - start < 40)
		rv = 1;
	if (c0 < 50 || c1 < 50)
		rv = 1;
	console_printf("selftest: preemption workers %u/%u ticks in %u ms\n",
	    c0, c1, (u32)(clock_ms() - start));
	return rv;
}

int selftest_run(void)
{
	int failures = 0;
	int r;

	r = test_ipc_echo();
	console_printf("selftest: %s ipc-echo\n", r ? "FAIL" : "PASS");
	failures += r;

	r = test_preemption();
	console_printf("selftest: %s timer-preemption\n", r ? "FAIL" : "PASS");
	failures += r;

	r = rump_host_selftest();
	console_printf("selftest: %s rumpuser-host\n", r ? "FAIL" : "PASS");
	failures += r;

	return failures;
}
