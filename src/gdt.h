#ifndef MINIOS_GDT_H
#define MINIOS_GDT_H

#define GDT_KERNEL_CODE 0x08
#define GDT_KERNEL_DATA 0x10

#ifndef __ASSEMBLER__
void gdt_init(void);
#endif

#endif
