#include <actual/types.h>
#include <actual/console.h>
#include <actual/platform.h>
#include <actual/arch.h>
#include <actual/boot.h>
#include <actual/mm.h>
#include <actual/time.h>
#include <actual/kthread.h>
#include <actual/ipc.h>
#include <actual/service.h>
#include <actual/net.h>
#include <actual/selftest.h>
#include <actual/rump.h>
#include <actual/string.h>
#include <actual/errno.h>

extern char _kernel_end[];

static void early_demo_handler(const struct ipc_message *req,
    struct ipc_message *reply)
{
	if (req->length <= IPC_DATA_MAX) {
		memcpy(reply->data, req->data, req->length);
		reply->length = req->length;
	}
	reply->status = 0;
}

void kernel_main(const struct boot_info *bi)
{
	int failures;
	console_init();
	console_printf("\nloading actual...\n");
	console_printf("build %s %s\n", __DATE__, __TIME__);
	console_printf("arch: %s  platform: %s\n", arch_name(), platform_name());
	console_printf("boot: cmdline=\"%s\"\n", bi->cmdline ? bi->cmdline : "");
	console_printf("mem:  lower=%u KiB upper=%u KiB\n",
	    (u32)bi->mem_lower_kb, (u32)bi->mem_upper_kb);

	mm_init(bi->mem_lower_kb, bi->mem_upper_kb, (uintptr_t)_kernel_end);
	{
		size_t total, used, freeb;
		mm_stats(&total, &used, &freeb);
		console_printf("mm:   heap=%u KiB at 0x%x\n", (u32)(total / 1024),
		    (u32)(uintptr_t)_kernel_end);
	}
	time_init();
	console_printf("time: tsc calibrated, t=%u ms\n", (u32)clock_ms());
	kthread_init();
	arch_irq_init();       /* GDT, IDT, PIC, PIT; interrupts still off */
	ipc_init();
	console_printf("kthread: preemptive scheduler ready, tick=%u Hz, main id=%d\n",
	    arch_tick_hz(), kthread_current_id());
	arch_irq_enable();

	/* Exercise the message path before bringing up larger subsystems. */
	{
		int svc = service_create("echo", early_demo_handler);
		struct ipc_message req, rep;
		int rv;
		console_printf("service: echo port=%d\n", svc);
		memset(&req, 0, sizeof(req));
		req.type = 1;
		memcpy(req.data, "hello-ipc", 9);
		req.length = 9;
		rv = ipc_call(svc, &req, &rep, 1000);
		console_printf("ipc:  call rv=%d status=%d len=%u data=", rv,
		    rep.status, rep.length);
		console_write((const char *)rep.data, rep.length);
		console_putc('\n');
	}

	net_init();
	rump_host_init();

	failures = selftest_run();
	console_printf("selftest: %s (%d failure%s)\n",
	    failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
	if (bi->cmdline && strstr(bi->cmdline, "selftest"))
		platform_exit(failures ? 1 : 0);

	console_printf("Actual: entering scheduler idle loop\n");
	for (;;)
		kthread_block();
}
