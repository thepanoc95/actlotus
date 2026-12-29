/* Actual kernel linker script (i386 Multiboot ELF). */
ENTRY(_start)

PHDRS
{
	text PT_LOAD FLAGS(5);   /* R + X */
	data PT_LOAD FLAGS(6);   /* R + W */
}

SECTIONS
{
	. = 2M;

	.text ALIGN(4096) :
	{
		KEEP(*(.multiboot))
		*(.text .text.*)
	} :text

	.rodata ALIGN(4096) :
	{
		*(.rodata .rodata.*)
		/* NetBSD link sets used by rump kernel components/modules. */
		PROVIDE(__start_link_set_modules = .);
		KEEP(*(link_set_modules))
		PROVIDE(__stop_link_set_modules = .);
		PROVIDE(__start_link_set_rump_components = .);
		KEEP(*(link_set_rump_components))
		PROVIDE(__stop_link_set_rump_components = .);
		PROVIDE(__start_link_set_sysctl_funcs = .);
		KEEP(*(link_set_sysctl_funcs))
		PROVIDE(__stop_link_set_sysctl_funcs = .);
		PROVIDE(__start_link_set_evcnts = .);
		KEEP(*(link_set_evcnts))
		PROVIDE(__stop_link_set_evcnts = .);
		PROVIDE(__start_link_set_prop_linkpools = .);
		KEEP(*(link_set_prop_linkpools))
		PROVIDE(__stop_link_set_prop_linkpools = .);
		PROVIDE(__start_link_set_bufq_strats = .);
		KEEP(*(link_set_bufq_strats))
		PROVIDE(__stop_link_set_bufq_strats = .);
		PROVIDE(__start_link_set_domains = .);
		KEEP(*(link_set_domains))
		PROVIDE(__stop_link_set_domains = .);
		PROVIDE(__start_link_set_dkwedge_methods = .);
		KEEP(*(link_set_dkwedge_methods))
		PROVIDE(__stop_link_set_dkwedge_methods = .);
		PROVIDE(__start_link_set_ieee80211_funcs = .);
		KEEP(*(link_set_ieee80211_funcs))
		PROVIDE(__stop_link_set_ieee80211_funcs = .);
	} :text

	.data ALIGN(4096) :
	{
		*(.data .data.*)
	} :data

	.bss ALIGN(4096) :
	{
		*(COMMON)
		*(.bss .bss.*)
	} :data

	_kernel_end = .;
}
