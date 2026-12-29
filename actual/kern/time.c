#include <actual/time.h>
#include <actual/arch.h>

void time_init(void)
{
	arch_time_init();
}

u64 clock_ms(void)
{
	return arch_clock_ms();
}

void delay_us(u32 us)
{
	arch_delay_us(us);
}

void delay_ms(u32 ms)
{
	u64 end = clock_ms() + ms;
	while (clock_ms() < end)
		arch_cpu_relax();
}
