#include <actual/arch.h>
#include <actual/time.h>
#include <actual/io.h>

/*
 * i386 TSC time base, calibrated once against PIT channel 2.
 * Tick-driven preemption uses PIT channel 0 (see arch.c).
 */
#define PIT_HZ 1193182u
#define CALIBRATION_US 10000u

static u64 tsc_at_boot;
static u64 tsc_per_ms = 1;

static void pit2_start(u16 count)
{
	u8 v = inb(0x61);
	v &= ~0x02;
	v &= ~0x01;
	outb(0x61, v);
	outb(0x43, 0xB0);
	outb(0x42, (u8)(count & 0xff));
	outb(0x42, (u8)(count >> 8));
	v |= 0x01;
	outb(0x61, v);
}

static int pit2_done(void)
{
	return (inb(0x61) & 0x20) != 0;
}

static void pit2_wait(u16 count)
{
	pit2_start(count);
	while (!pit2_done())
		arch_cpu_relax();
}

void arch_time_init(void)
{
	u16 count = (u16)((PIT_HZ / 1000000u) * CALIBRATION_US);
	u64 start, end;
	u64 ms;
	pit2_wait(count);
	start = rdtsc();
	pit2_wait(count);
	end = rdtsc();
	ms = CALIBRATION_US / 1000u;
	tsc_per_ms = (end > start) ? (end - start) / ms : 1;
	if (tsc_per_ms < 1000)
		tsc_per_ms = 1000;
	tsc_at_boot = rdtsc();
}

u64 arch_clock_ms(void)
{
	u64 now = rdtsc();
	if (now < tsc_at_boot)
		return 0;
	return (now - tsc_at_boot) / tsc_per_ms;
}

void arch_delay_us(u32 us)
{
	u64 ticks = (tsc_per_ms * (u64)us) / 1000u;
	u64 start = rdtsc();
	if (ticks == 0)
		ticks = 1;
	while (rdtsc() - start < ticks)
		arch_cpu_relax();
}
