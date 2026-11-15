#ifndef MINIOS_EXCEPTIONS_H
#define MINIOS_EXCEPTIONS_H

#define X86_EXCEPTION_COUNT 32
#define INTERRUPT_FRAME_VECTOR_OFFSET 32
#define INTERRUPT_FRAME_ERROR_OFFSET 36
#define INTERRUPT_FRAME_EIP_OFFSET 40
#define INTERRUPT_FRAME_SOFTWARE_BYTES (INTERRUPT_FRAME_EIP_OFFSET - INTERRUPT_FRAME_VECTOR_OFFSET)

#ifndef __ASSEMBLER__
#include "types.h"

/* Marco CPL 0. PUSHAL, vector y error normalizados, marco de retorno de la CPU. */
struct interrupt_frame {
    uint32_t edi, esi, ebp, esp_at_pushal, ebx, edx, ecx, eax;
    uint32_t vector, error_code;
    uint32_t eip, cs, eflags;
};

_Static_assert(__builtin_offsetof(struct interrupt_frame, eax) == 28, "PUSHAL");
_Static_assert(__builtin_offsetof(struct interrupt_frame, vector) == INTERRUPT_FRAME_VECTOR_OFFSET, "Vector");
_Static_assert(__builtin_offsetof(struct interrupt_frame, error_code) == INTERRUPT_FRAME_ERROR_OFFSET, "Error");
_Static_assert(__builtin_offsetof(struct interrupt_frame, eip) == INTERRUPT_FRAME_EIP_OFFSET, "EIP");
_Static_assert(__builtin_offsetof(struct interrupt_frame, cs) == 44, "CS");
_Static_assert(__builtin_offsetof(struct interrupt_frame, eflags) == 48, "EFLAGS");
_Static_assert(sizeof(struct interrupt_frame) == 52, "Marco CPL 0");

void exception_dispatch(const struct interrupt_frame* frame);
#endif

#endif
