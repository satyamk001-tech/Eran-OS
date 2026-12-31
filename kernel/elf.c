#include "elf.h"
#include "../mm/layout.h"
#include "../drivers/vga.h"
#include "../process/process.h"

extern void enter_user_mode(uint32_t entry_point, uint32_t user_stack);

static volatile uint32_t elf_entry_target = 0;
static volatile uint32_t elf_stack_target = 0;

static void elf_process_wrapper(void) {
    enter_user_mode(elf_entry_target, elf_stack_target);
}

int elf_load_and_run(const void *buffer, size_t size) {
    if (!elf_validate(buffer, size)) {
        kprintf("elf: Invalid ELF32 binary executable!\n");
        return -1;
    }

    const elf32_header_t *hdr = (const elf32_header_t *)buffer;
    const uint8_t *file_bytes = (const uint8_t *)buffer;

    /* The loader currently supports one fixed-address user program at a time.
       Clear its reserved arena before loading another program. */
    volatile uint8_t *arena = (volatile uint8_t *)ERAN_USER_IMAGE_BASE;
    for (uint32_t i = 0; i < ERAN_USER_STACK_TOP - ERAN_USER_IMAGE_BASE; ++i)
        arena[i] = 0;

    kprintf("[ELF] Loading 32-bit executable...\n");
    kprintf("[ELF] Entry Point: 0x%x, Program Headers: %u\n", hdr->e_entry, hdr->e_phnum);

    for (uint16_t i = 0; i < hdr->e_phnum; i++) {
        const elf32_program_header_t *ph = (const elf32_program_header_t *)(file_bytes + hdr->e_phoff + i * hdr->e_phentsize);
        if (ph->p_type == PT_LOAD) {
            kprintf("  -> Segment %d: VAddr 0x%x, FileSz %u bytes, MemSz %u bytes\n",
                    i, ph->p_vaddr, ph->p_filesz, ph->p_memsz);

            // Copy file segment to virtual address
            uint8_t *dst = (uint8_t *)ph->p_vaddr;
            const uint8_t *src = file_bytes + ph->p_offset;
            for (uint32_t b = 0; b < ph->p_filesz; b++) {
                dst[b] = src[b];
            }

            // Zero remaining memory (BSS section)
            for (uint32_t b = ph->p_filesz; b < ph->p_memsz; b++) {
                dst[b] = 0;
            }
        }
    }

    // The scheduler sets TSS.esp0 to the selected process kernel stack.
    uint32_t user_stack = ERAN_USER_STACK_TOP;

    kprintf("[ELF] Spawning Ring 3 process for user binary (CS=0x1B, DS=0x23)...\n");

    elf_entry_target = hdr->e_entry;
    elf_stack_target = user_stack;

    process_t *proc = process_create("user_elf", elf_process_wrapper);
    if (!proc) {
        kprintf("elf: Failed to allocate process for executable!\n");
        return -1;
    }

    // Yield CPU to user process until completion
    int max_wait = 100;
    while (proc->state != PROCESS_TERMINATED && max_wait-- > 0) {
        process_yield();
    }

    if (proc->state != PROCESS_TERMINATED) {
        /* The calling task is running on this single-core scheduler; the
           timed-out program must never resume after its arena is reused. */
        proc->state = PROCESS_TERMINATED;
        kprintf("elf: Process PID %d exceeded its execution budget.\n", proc->pid);
        return -1;
    }
    kprintf("[ELF] Process PID %d finished execution.\n", proc->pid);
    return 0;
}

void elf_print_info(const void *buffer, size_t size) {
    if (!elf_validate(buffer, size)) {
        kprintf("elf: Invalid ELF32 binary!\n");
        return;
    }

    const elf32_header_t *hdr = (const elf32_header_t *)buffer;
    kprintf("===================================================================\n");
    kprintf("                    ELF32 EXECUTABLE BINARY HEADER                 \n");
    kprintf("===================================================================\n");
    kprintf(" Format Identifier     : ELF32 Standard (Little-Endian)\n");
    kprintf(" Machine Target        : Intel 80386 (x86 32-bit Protected Mode)\n");
    kprintf(" Entry Point Linear    : 0x%x\n", hdr->e_entry);
    kprintf(" Program Header Offset : 0x%x (%u headers)\n", hdr->e_phoff, hdr->e_phnum);
    kprintf(" Section Header Offset : 0x%x (%u headers)\n", hdr->e_shoff, hdr->e_shnum);
    kprintf(" Execution Privilege   : Ring 3 User Space (DPL=3)\n");
    kprintf("===================================================================\n");
}
