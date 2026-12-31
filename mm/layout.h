#ifndef ERAN_MM_LAYOUT_H
#define ERAN_MM_LAYOUT_H

#include <stdint.h>
#include <stddef.h>

/* Fixed IA-32 bootstrap layout. Keep every permanent region below PMM_FREE_BASE. */
#define ERAN_RAM_KB             32768u
#define ERAN_IDENTITY_LIMIT     0x01000000u
#define ERAN_VMM_TEST_PAGE      0x002FF000u
#define ERAN_USER_IMAGE_BASE    0x00300000u
#define ERAN_USER_STACK_BOTTOM  0x007F0000u
#define ERAN_USER_STACK_TOP     0x00800000u
#define ERAN_HEAP_BASE          0x00800000u
#define ERAN_HEAP_SIZE          0x00400000u
#define ERAN_PMM_FREE_BASE      (ERAN_HEAP_BASE + ERAN_HEAP_SIZE)

/* Overflow-safe check for a nonempty byte range within the user arena. */
static inline int eran_user_range(uint32_t address, size_t length) {
    return address >= ERAN_USER_IMAGE_BASE && address < ERAN_USER_STACK_TOP &&
           length != 0 && length <= ERAN_USER_STACK_TOP - address;
}

#endif
