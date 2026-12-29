#include <actual/arch.h>
#include <actual/io.h>
#include <actual/console.h>
#include <actual/kthread.h>
#include <actual/string.h>

#define GDT_CODE 0x08
#define GDT_DATA 0x10
#define IDT_GATE_INTR 0x8E
#define IRQ_BASE 32
#define PIT_INPUT_HZ 1193182u
#define ARCH_TICK_HZ 1000u

struct gdt_entry {
	u16 limit_lo;
	u16 base_lo;
	u8 base_mid;
	u8 access;
	u8 gran;
	u8 base_hi;
} __packed;

struct desc_ptr {
	u16 limit;
	u32 base;
} __packed;

struct idt_entry {
	u16 off_lo;
	u16 selector;
	u8 zero;
	u8 type_attr;
	u16 off_hi;
} __packed;

struct trapframe {
	u32 edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
	u32 vector, err;
	u32 eip, cs, eflags;
};

extern void arch_gdt_flush(const struct desc_ptr *ptr);
extern u32 isr_vector_table[48];

static struct gdt_entry gdt[3];
static struct idt_entry idt[48] __aligned(8);
static struct desc_ptr gdtr, idtr;
static volatile u64 timer_ticks;

static const char *const exception_names[32] = {
	"divide error", "debug", "NMI", "breakpoint", "overflow",
	"bound range", "invalid opcode", "device not available",
	"double fault", "coprocessor segment", "invalid TSS",
	"segment not present", "stack fault", "general protection",
	"page fault", "reserved", "x87 FPU", "alignment check",
	"machine check", "SIMD floating point", "virtualization",
	"control protection", "reserved", "reserved", "reserved",
	"reserved", "reserved", "reserved", "reserved", "reserved",
	"reserved", "reserved"
};

static void set_gdt_entry(int i, u32 base, u32 limit, u8 access, u8 gran)
{
	gdt[i].limit_lo = (u16)(limit & 0xffff);
	gdt[i].base_lo = (u16)(base & 0xffff);
	gdt[i].base_mid = (u8)((base >> 16) & 0xff);
	gdt[i].access = access;
	gdt[i].gran = (u8)(((limit >> 16) & 0x0f) | (gran & 0xf0));
	gdt[i].base_hi = (u8)((base >> 24) & 0xff);
}

static void gdt_init(void)
{
	set_gdt_entry(0, 0, 0, 0, 0);
	set_gdt_entry(1, 0, 0xfffffu, 0x9a, 0xcf);
	set_gdt_entry(2, 0, 0xfffffu, 0x92, 0xcf);
	gdtr.limit = (u16)(sizeof(gdt) - 1);
	gdtr.base = (u32)(uintptr_t)gdt;
	arch_gdt_flush(&gdtr);
}

static void idt_set_gate(int vec, u32 handler)
{
	idt[vec].off_lo = (u16)(handler & 0xffff);
	idt[vec].selector = GDT_CODE;
	idt[vec].zero = 0;
	idt[vec].type_attr = IDT_GATE_INTR;
	idt[vec].off_hi = (u16)(handler >> 16);
}

static void idt_init(void)
{
	for (int i = 0; i < 48; i++)
		idt_set_gate(i, isr_vector_table[i]);
	idtr.limit = (u16)(sizeof(idt) - 1);
	idtr.base = (u32)(uintptr_t)idt;
	__asm__ volatile("lidt %0" : : "m"(idtr));
}

static void pic_init(void)
{
	/* ICW1: cascade, ICW4 needed. */
	outb(0x20, 0x11);
	io_wait();
	outb(0xa0, 0x11);
	io_wait();
	/* ICW2: vector offsets 0x20 and 0x28. */
	outb(0x21, IRQ_BASE);
	io_wait();
	outb(0xa1, IRQ_BASE + 8);
	io_wait();
	/* ICW3: master slave on IRQ2, slave cascade identity 2. */
	outb(0x21, 0x04);
	io_wait();
	outb(0xa1, 0x02);
	io_wait();
	/* ICW4: 8086 mode. */
	outb(0x21, 0x01);
	io_wait();
	outb(0xa1, 0x01);
	io_wait();
	/* Mask everything except IRQ0 (timer). Drivers are polled for now. */
	outb(0x21, 0xfe);
	outb(0xa1, 0xff);
}

static void pit_init(void)
{
	u16 divisor = (u16)(PIT_INPUT_HZ / ARCH_TICK_HZ);
	/* Channel 0, lobyte/hibyte, mode 3 (square wave). */
	outb(0x43, 0x36);
	outb(0x40, (u8)(divisor & 0xff));
	outb(0x40, (u8)(divisor >> 8));
}

static void pic_eoi(u32 vector)
{
	if (vector >= IRQ_BASE + 8)
		outb(0xa0, 0x20);
	outb(0x20, 0x20);
}

void arch_irq_init(void)
{
	arch_irq_disable();
	gdt_init();
	idt_init();
	pic_init();
	pit_init();
}

arch_flags_t arch_irq_save(void)
{
	arch_flags_t flags;
	__asm__ volatile("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
	return flags;
}

void arch_irq_restore(arch_flags_t flags)
{
	__asm__ volatile("pushl %0; popfl" : : "r"(flags) : "memory", "cc");
}

void arch_irq_enable(void)
{
	__asm__ volatile("sti" : : : "memory");
}

void arch_irq_disable(void)
{
	__asm__ volatile("cli" : : : "memory");
}

void arch_idle_wait(void)
{
	/* Called with interrupts disabled; wait for an interrupt and return
	 * with interrupts disabled again. */
	__asm__ volatile("sti; hlt; cli" : : : "memory");
}

void arch_cpu_relax(void)
{
	__asm__ volatile("pause");
}

void arch_halt(void)
{
	for (;;)
		__asm__ volatile("cli; hlt");
}

const char *arch_name(void)
{
	return "i386";
}

u64 arch_ticks(void)
{
	arch_flags_t flags = arch_irq_save();
	u64 v = timer_ticks;
	arch_irq_restore(flags);
	return v;
}

u32 arch_tick_hz(void)
{
	return ARCH_TICK_HZ;
}

void isr_dispatch(struct trapframe *tf)
{
	u32 vec = tf->vector;
	if (vec < 32) {
		arch_irq_disable();
		console_printf("\n*** CPU EXCEPTION %u (%s) err=0x%x eip=0x%x cs=0x%x eflags=0x%x ***\n",
		    vec, vec < 32 ? exception_names[vec] : "?",
		    tf->err, tf->eip, tf->cs, tf->eflags);
		arch_halt();
	}
	if (vec == IRQ_BASE) {
		timer_ticks++;
		/* Acknowledge before the scheduler may switch to another thread. */
		pic_eoi(vec);
		kthread_timer_tick();
		kthread_preempt_check();
		return;
	}
	if (vec < IRQ_BASE + 16)
		pic_eoi(vec);
}
