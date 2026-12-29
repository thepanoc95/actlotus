#include <actual/platform.h>
#include <actual/io.h>
#include <actual/types.h>

/*
 * PC serial COM1 + VGA text console backend.  The formatting and policy
 * live in the architecture-independent kern/console.c.
 */
#define COM1 0x3F8
#define VGA_MEMORY 0xB8000

static int serial_ready;
static volatile u16 *const vga = (volatile u16 *)VGA_MEMORY;
static int vga_row, vga_col;
static u8 vga_attr = 0x07;

static void serial_init(void)
{
	outb(COM1 + 1, 0x00);
	outb(COM1 + 3, 0x80);
	outb(COM1 + 0, 0x01);
	outb(COM1 + 1, 0x00);
	outb(COM1 + 3, 0x03);
	outb(COM1 + 2, 0xC7);
	outb(COM1 + 4, 0x0B);
	serial_ready = 1;
}

static void serial_putc(char c)
{
	int i;
	if (!serial_ready)
		return;
	for (i = 0; i < 100000; i++) {
		if (inb(COM1 + 5) & 0x20)
			break;
	}
	outb(COM1, (u8)c);
}

static void vga_scroll(void)
{
	int x, y;
	for (y = 0; y < 25 - 1; y++)
		for (x = 0; x < 80; x++)
			vga[y * 80 + x] = vga[(y + 1) * 80 + x];
	for (x = 0; x < 80; x++)
		vga[24 * 80 + x] = (u16)' ' | ((u16)vga_attr << 8);
	vga_row = 24;
}

static void vga_putc(char c)
{
	int i;
	if (c == '\n') {
		vga_col = 0;
		vga_row++;
	} else if (c == '\r') {
		vga_col = 0;
	} else if (c == '\t') {
		for (i = 0; i < 8; i++)
			vga_putc(' ');
	} else if (c == '\b') {
		if (vga_col > 0)
			vga_col--;
		vga[vga_row * 80 + vga_col] =
		    (u16)' ' | ((u16)vga_attr << 8);
	} else {
		vga[vga_row * 80 + vga_col] =
		    (u16)(u8)c | ((u16)vga_attr << 8);
		if (++vga_col >= 80) {
			vga_col = 0;
			vga_row++;
		}
	}
	if (vga_row >= 25)
		vga_scroll();
}

void platform_console_init(void)
{
	int x, y;
	serial_init();
	for (y = 0; y < 25; y++)
		for (x = 0; x < 80; x++)
			vga[y * 80 + x] = (u16)' ' | ((u16)vga_attr << 8);
	vga_row = vga_col = 0;
}

void platform_console_putc(char c)
{
	serial_putc(c);
	vga_putc(c);
}

void platform_exit(int status)
{
	/* QEMU isa-debug-exit: 0x10 -> exit 33 (success), 0x11 -> exit 35. */
	__asm__ volatile("cli");
	outb(0xf4, status == 0 ? 0x10 : 0x11);
	for (;;)
		__asm__ volatile("hlt");
}
