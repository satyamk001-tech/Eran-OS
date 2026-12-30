/* Host-side regressions for code shared directly with the freestanding kernel. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mm/layout.h"
#include "mm/pmm.h"
#include "kernel/elf.h"
#include "user/hello_elf_data.h"

static unsigned checks;
#define CHECK(description, expr) do { \
    ++checks; \
    if (!(expr)) { fprintf(stderr, "[FAIL] %s (line %d)\n", description, __LINE__); exit(1); } \
    printf("[PASS] %s\n", description); \
} while (0)

static void test_pmm(void) {
    pmm_init(ERAN_RAM_KB);
    CHECK("default memory accounting", pmm_get_total_memory_kb() == ERAN_RAM_KB &&
        pmm_get_used_memory_kb() == ERAN_PMM_FREE_BASE / 1024u &&
        pmm_get_free_memory_kb() == ERAN_RAM_KB - ERAN_PMM_FREE_BASE / 1024u);
    uint32_t free_before = pmm_get_free_memory_kb();
    pmm_free_page(0);
    pmm_free_page(ERAN_USER_IMAGE_BASE);
    pmm_free_page(ERAN_USER_STACK_BOTTOM);
    pmm_free_page(ERAN_VMM_TEST_PAGE);
    pmm_free_page(ERAN_HEAP_BASE);
    CHECK("reserved frames cannot be freed", pmm_get_free_memory_kb() == free_before);
    uint32_t a = pmm_alloc_page(), b = pmm_alloc_page();
    CHECK("allocator does not overlap fixed regions", a == ERAN_PMM_FREE_BASE && b == a + PAGE_SIZE);
    pmm_free_page(a + 1);
    pmm_free_page(UINT32_MAX);
    CHECK("invalid and unaligned frees ignored", pmm_get_free_memory_kb() == free_before - 8);
    pmm_free_page(a);
    pmm_free_page(a);
    CHECK("double free ignored", pmm_get_free_memory_kb() == free_before - 4);
    CHECK("freed frame can be reused", pmm_alloc_page() == a);
    pmm_free_page(a);
    pmm_free_page(b);
    CHECK("allocation and free balance", pmm_get_free_memory_kb() == free_before);

    pmm_init(ERAN_PMM_FREE_BASE / 1024u + 12u);
    CHECK("partial bitmap word allocates first frame", pmm_alloc_page() == ERAN_PMM_FREE_BASE);
    CHECK("partial bitmap word allocates second frame", pmm_alloc_page() == ERAN_PMM_FREE_BASE + PAGE_SIZE);
    CHECK("partial bitmap word allocates last frame", pmm_alloc_page() == ERAN_PMM_FREE_BASE + 2 * PAGE_SIZE);
    CHECK("physical exhaustion returns zero", pmm_alloc_page() == 0 && pmm_get_free_memory_kb() == 0);
    pmm_init(4096);
    CHECK("undersized memory has no unsafe allocations", pmm_alloc_page() == 0 && pmm_get_free_memory_kb() == 0);
    pmm_init(UINT32_MAX);
    CHECK("oversized memory clamps without overflow", pmm_get_total_memory_kb() == 128u * 1024u);
    pmm_init(0);
    CHECK("zero configuration selects the 32 MiB default", pmm_get_total_memory_kb() == ERAN_RAM_KB);
}

static unsigned char fixture[sizeof(build_hello_elf)];
static elf32_header_t *reset_elf(void) {
    memcpy(fixture, build_hello_elf, sizeof(fixture));
    return (elf32_header_t *)fixture;
}
static elf32_program_header_t *program(elf32_header_t *hdr, unsigned i) {
    return (elf32_program_header_t *)(fixture + hdr->e_phoff) + i;
}

static void test_elf(void) {
    CHECK("actual bundled ELF32 executable accepted", elf_validate(build_hello_elf, sizeof(build_hello_elf)));
    CHECK("null executable rejected", !elf_validate(NULL, sizeof(fixture)));
    CHECK("truncated ELF header rejected", !elf_validate(build_hello_elf, sizeof(elf32_header_t) - 1));
    elf32_header_t *hdr = reset_elf();
    hdr->e_ident[0] = 0;
    CHECK("invalid ELF magic rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_ident[4] = 2;
    CHECK("64-bit image rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_type = ET_DYN;
    CHECK("dynamic executable rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_phentsize = 1;
    CHECK("invalid program-header stride rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_phnum = 0;
    CHECK("empty program-header table rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_phoff = UINT32_MAX;
    CHECK("out-of-bounds program-header offset rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_phnum = 128;
    CHECK("truncated program-header table rejected", !elf_validate(fixture, 256));
    hdr = reset_elf(); program(hdr, 0)->p_offset = UINT32_MAX;
    CHECK("out-of-bounds segment offset rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_filesz = UINT32_MAX;
    CHECK("oversized file segment rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_memsz = 0;
    CHECK("file larger than memory segment rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_vaddr = 0x10000;
    CHECK("kernel overwrite destination rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_vaddr = ERAN_HEAP_BASE;
    CHECK("kernel heap overwrite destination rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_vaddr = ERAN_USER_STACK_BOTTOM;
    CHECK("program cannot overwrite its stack reservation", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_memsz = UINT32_MAX;
    CHECK("virtual address overflow rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_align = 3;
    CHECK("non-power-of-two segment alignment rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 0)->p_vaddr = program(hdr, 1)->p_vaddr;
    CHECK("overlapping memory segments rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); hdr->e_entry = ERAN_USER_STACK_TOP;
    CHECK("entry outside executable memory rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 1)->p_flags &= ~PF_X;
    CHECK("entry in non-executable segment rejected", !elf_validate(fixture, sizeof(fixture)));
    hdr = reset_elf(); program(hdr, 3)->p_type = PT_INTERP;
    CHECK("unsupported dynamic interpreter rejected", !elf_validate(fixture, sizeof(fixture)));
}

int main(void) {
    CHECK("user arena and heap do not overlap", ERAN_USER_STACK_TOP <= ERAN_HEAP_BASE);
    CHECK("kernel addresses cannot be passed as user pointers", !eran_user_range(0x10000, 1));
    CHECK("user range accepts last byte only", eran_user_range(ERAN_USER_STACK_TOP - 1, 1) &&
        !eran_user_range(ERAN_USER_STACK_TOP - 1, 2));
    CHECK("overflowing and empty user ranges rejected", !eran_user_range(ERAN_USER_IMAGE_BASE, SIZE_MAX) &&
        !eran_user_range(ERAN_USER_IMAGE_BASE, 0));
    test_pmm();
    test_elf();
    printf("\n[RESULT] %u core regression checks passed.\n", checks);
    return 0;
}
