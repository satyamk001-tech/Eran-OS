#include "elf.h"
#include "../mm/layout.h"

#define ELF_MAX_PROGRAM_HEADERS 128u

static int load_segment_valid(const elf32_program_header_t *ph, size_t size) {
    if (ph->p_filesz > ph->p_memsz || ph->p_offset > size ||
        ph->p_filesz > size - ph->p_offset) return 0;

    if (ph->p_align > 1 &&
        ((ph->p_align & (ph->p_align - 1)) != 0 ||
         (ph->p_vaddr & (ph->p_align - 1)) != (ph->p_offset & (ph->p_align - 1)))) return 0;

    if (!ph->p_memsz) return 1;
    /* Exclude the stack, heap, devices and all kernel memory; avoid addition overflow. */
    return ph->p_vaddr >= ERAN_USER_IMAGE_BASE &&
           ph->p_vaddr < ERAN_USER_STACK_BOTTOM &&
           ph->p_memsz <= ERAN_USER_STACK_BOTTOM - ph->p_vaddr;
}

int elf_validate(const void *buffer, size_t size) {
    if (!buffer || size < sizeof(elf32_header_t)) return 0;
    const elf32_header_t *hdr = buffer;

    if (hdr->e_ident[0] != 0x7f || hdr->e_ident[1] != 'E' ||
        hdr->e_ident[2] != 'L' || hdr->e_ident[3] != 'F' ||
        hdr->e_ident[4] != 1 || hdr->e_ident[5] != 1 || hdr->e_ident[6] != 1 ||
        hdr->e_machine != EM_386 || hdr->e_type != ET_EXEC || hdr->e_version != 1 ||
        hdr->e_ehsize != sizeof(*hdr) ||
        hdr->e_phentsize != sizeof(elf32_program_header_t) ||
        hdr->e_phnum == 0 || hdr->e_phnum > ELF_MAX_PROGRAM_HEADERS ||
        hdr->e_phoff < sizeof(*hdr) || hdr->e_phoff > size ||
        hdr->e_phnum > (size - hdr->e_phoff) / sizeof(elf32_program_header_t)) return 0;

    const elf32_program_header_t *headers =
        (const elf32_program_header_t *)((const uint8_t *)buffer + hdr->e_phoff);

    int has_entry = 0;
    for (uint16_t i = 0; i < hdr->e_phnum; ++i) {
        const elf32_program_header_t *ph = &headers[i];
        /* Dynamic executables require a loader/relocator that Eran does not yet have. */
        if (ph->p_type == PT_INTERP || ph->p_type == PT_DYNAMIC) return 0;
        if (ph->p_type != PT_LOAD) continue;
        if (!load_segment_valid(ph, size)) return 0;
        if (!ph->p_memsz) continue;

        /* Previous load segments have already passed the range checks. */
        for (uint16_t j = 0; j < i; ++j) {
            const elf32_program_header_t *prev = &headers[j];
            if (prev->p_type != PT_LOAD || !prev->p_memsz) continue;
            if (ph->p_vaddr < prev->p_vaddr + prev->p_memsz &&
                prev->p_vaddr < ph->p_vaddr + ph->p_memsz) return 0;
        }

        if ((ph->p_flags & PF_X) && hdr->e_entry >= ph->p_vaddr &&
            hdr->e_entry - ph->p_vaddr < ph->p_filesz) has_entry = 1;
    }
    return has_entry;
}
