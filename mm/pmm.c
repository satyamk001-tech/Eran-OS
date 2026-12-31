#include "pmm.h"
#include "layout.h"

#define MAX_FRAMES 32768u
static uint32_t pmm_bitmap[MAX_FRAMES / 32u];
static uint32_t total_frames;
static uint32_t used_frames;
static uint32_t reserved_frames;

static inline uint32_t frame_mask(uint32_t frame) {
    return UINT32_C(1) << (frame % 32u);
}

static inline int test_bit(uint32_t frame) {
    return (pmm_bitmap[frame / 32u] & frame_mask(frame)) != 0;
}

void pmm_init(uint32_t total_memory_kb) {
    if (total_memory_kb == 0) total_memory_kb = ERAN_RAM_KB;

    /* Divide before multiplying to avoid overflow on oversized inputs. */
    total_frames = total_memory_kb / (PAGE_SIZE / 1024u);
    if (total_frames > MAX_FRAMES) total_frames = MAX_FRAMES;

    reserved_frames = ERAN_PMM_FREE_BASE / PAGE_SIZE;
    if (reserved_frames > total_frames) reserved_frames = total_frames;

    for (uint32_t i = 0; i < MAX_FRAMES / 32u; ++i)
        pmm_bitmap[i] = UINT32_MAX;

    used_frames = reserved_frames;
    for (uint32_t frame = reserved_frames; frame < total_frames; ++frame)
        pmm_bitmap[frame / 32u] &= ~frame_mask(frame);
}

uint32_t pmm_alloc_page(void) {
    /* Include the final partially occupied bitmap word. */
    for (uint32_t i = reserved_frames / 32u; i < (total_frames + 31u) / 32u; ++i) {
        if (pmm_bitmap[i] == UINT32_MAX) continue;
        for (uint32_t bit = 0; bit < 32u; ++bit) {
            uint32_t frame = i * 32u + bit;
            if (frame >= total_frames) return 0;
            if (frame < reserved_frames || test_bit(frame)) continue;
            pmm_bitmap[i] |= frame_mask(frame);
            ++used_frames;
            return frame * PAGE_SIZE;
        }
    }
    return 0;
}

void pmm_free_page(uint32_t page_addr) {
    if (page_addr % PAGE_SIZE != 0) return;
    uint32_t frame = page_addr / PAGE_SIZE;
    if (frame < reserved_frames || frame >= total_frames || !test_bit(frame)) return;
    pmm_bitmap[frame / 32u] &= ~frame_mask(frame);
    --used_frames;
}

uint32_t pmm_get_total_memory_kb(void) {
    return total_frames * (PAGE_SIZE / 1024u);
}

uint32_t pmm_get_used_memory_kb(void) {
    return used_frames * (PAGE_SIZE / 1024u);
}

uint32_t pmm_get_free_memory_kb(void) {
    return (total_frames - used_frames) * (PAGE_SIZE / 1024u);
}
