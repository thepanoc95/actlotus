#ifndef ACTUAL_TIME_H
#define ACTUAL_TIME_H

#include <actual/types.h>

void time_init(void);
u64 clock_ms(void);
void delay_us(u32 us);
void delay_ms(u32 ms);

#endif
