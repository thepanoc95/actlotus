#include <actual/boot.h>
#include <actual/platform.h>
#include <actual/console.h>
#include <actual/types.h>

/*
 * PC/Multiboot platform bootstrap.  This is the only code that knows the
 * Multiboot magic and info structure layout; the generic kernel receives a
 * normalized struct boot_info.
 */
#define MULTIBOOT_MAGIC 0x2BADB002u
#define MULTIBOOT_INFO_MEMORY  0x00000001u
#define MULTIBOOT_INFO_CMDLINE 0x00000004u

struct multiboot_info {
	u32 flags;
	u32 mem_lower;
	u32 mem_upper;
	u32 boot_device;
	u32 cmdline;
	u32 mods_count;
	u32 mods_addr;
	u32 syms[4];
	u32 mmap_length;
	u32 mmap_addr;
	u32 drives_length;
	u32 drives_addr;
	u32 config_table;
	u32 boot_loader_name;
	u32 apm_table;
	u32 vbe_control_info;
	u32 vbe_mode_info;
	u16 vbe_mode;
	u16 vbe_interface_seg;
	u16 vbe_interface_off;
	u16 vbe_interface_len;
} __packed;

static char cmdline_copy[256];

const char *platform_name(void)
{
	return "pc/multiboot";
}

void platform_entry(u32 magic, u32 mbi_addr)
{
	struct boot_info bi;
	const struct multiboot_info *mbi;

	platform_console_init();
	if (magic != MULTIBOOT_MAGIC)
		panic("bad multiboot magic 0x%x (expected 0x%x)",
		    magic, MULTIBOOT_MAGIC);
	mbi = (const struct multiboot_info *)(uintptr_t)mbi_addr;
	bi.boot_magic = magic;
	bi.cmdline = cmdline_copy;
	cmdline_copy[0] = '\0';
	if (mbi->flags & MULTIBOOT_INFO_CMDLINE) {
		const char *src = (const char *)(uintptr_t)mbi->cmdline;
		size_t i = 0;
		/* Copy before the heap can reuse the bootloader-provided
		 * Multiboot strings. */
		while (src[i] && i < sizeof(cmdline_copy) - 1) {
			cmdline_copy[i] = src[i];
			i++;
		}
		cmdline_copy[i] = '\0';
	}
	bi.mem_lower_kb = (mbi->flags & MULTIBOOT_INFO_MEMORY)
	    ? mbi->mem_lower : 0;
	bi.mem_upper_kb = (mbi->flags & MULTIBOOT_INFO_MEMORY)
	    ? mbi->mem_upper : 0;
	kernel_main(&bi);
}
