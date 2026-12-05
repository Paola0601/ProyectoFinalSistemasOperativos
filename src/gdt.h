#ifndef MINIOS_GDT_H
#define MINIOS_GDT_H

#define GDT_KERNEL_CODE 0x08
#define GDT_KERNEL_DATA 0x10
#define GDT_USER_CODE 0x1b
#define GDT_USER_DATA 0x23
#define GDT_TASK_STATE 0x28

#ifndef __ASSEMBLER__
void gdt_init(void);
#endif

#endif
