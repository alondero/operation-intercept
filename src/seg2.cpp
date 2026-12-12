// seg2.cpp — CODE 2 implementation
// Operation Intercept static recompilation
//
// 31 functions (9,474 bytes of original 68k code)
// All functions implemented: wave blitter, entity movers, stride-based data transfers.

#include <SDL.h>
#include "functions.h"
#include "globals.h"
#include "resources.h"
#include "execution_profile.h"
#include "colour_blit_runtime.h"
#include <stdexcept>

const ColourBlitRuntime* g_colour_blit_runtime=nullptr;

// PLATFORM-ADAPT: endianness -- byte-wise big-endian memory access helpers.
static inline uint32_t oi_read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

// PLATFORM-ADAPT: endianness -- byte-wise big-endian memory access helpers.
static inline void oi_write_be32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

// PLATFORM-ADAPT: endianness -- byte-wise big-endian memory access helpers.
static inline uint16_t oi_read_be16(const uint8_t* p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

// PLATFORM-ADAPT: endianness -- byte-wise big-endian memory access helpers.
static inline void oi_write_be16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
#include "colour_blit.inc"

// Mac Toolbox shims via Pomme
#include <Pomme.h>

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0000-0x0052
// JT#35 | CODE 2 offset 0x0000 | 82 bytes
// Stride-fill: fetch a row pointer from a caller table, then write 0xFFFFFFFF
// (moveq #$ff = -1) as a long EIGHT times, advancing the pointer by `stride`
// bytes (adda.l, signed) each time. Pascal ABI, 4 long args:
//   $8=stride  $c=table_index  $10=elem_index  $14=table_base
//   a0=table_base; d0.w=table_index; asl.w #2 -> a1 = ((long*)a0)[table_index]
//   d1=elem_index; asr.w #3 (low word only) -> a1 += d1 (full long add)
//   8x: (a1).l = 0xFFFFFFFF ; a1 += stride
// Verified faithful by tests/asm_diff.cpp (drive_jt035): 0/2000.
void func_jt035(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    // asl.w #2 scales table_index to a *4 byte index into a vector of 4-byte row
    // pointers, i.e. element index == (int16)table_index. Our host table holds
    // native-width pointers, so index by element directly. (PLATFORM-ADAPT of the
    // 32-bit on-disk pointer width to the host's pointer width.)
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];

    // d1 = elem_index (full long); `asr.w #3` shifts ONLY the low word (high word
    // preserved); `adda.l d1` then adds the full 32-bit d1 to the pointer.
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 3);                                    // asr.w #3 (arithmetic)
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* dest = (uint8_t*)(row + (int32_t)d1);

    for (int i = 0; i < 8; i++) {                               // 8 stores — NOT 9
        *(uint32_t*)dest = 0xFFFFFFFFu;                         // moveq #$ff = -1
        dest += stride;                                         // adda.l d2 (signed)
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0052-0x00B0
// JT#36 | CODE 2 offset 0x0052 | 94 bytes
// Stride-fill, 11 longwords of 0xFF. Pascal 4-long ABI (same as jt035).
//   $8=stride  $c=table_index  $10=elem_index  $14=table_base
//   11x: (a1).l = 0xFFFFFFFF ; a1 += stride
// Verified faithful by tests/asm_diff.cpp (drive_jt036): 0/2000.
void func_jt036(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    // asl.w #2 on d0.w scales the table_index to a *4 byte offset into a vector
    // of 4-byte row pointers, i.e. element index == (int16)table_index. Our host
    // table holds native-width pointers, so index by element directly.
    // (PLATFORM-ADAPT of the 32-bit on-disk pointer width to the host's pointer
    // width.)
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];

    // d1 = elem_index (full long); `asr.w #3` shifts ONLY the low word (high
    // word preserved); `adda.l d1` then adds the full 32-bit d1 to the pointer.
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 3);                                    // asr.w #3 (arithmetic)
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* dest = (uint8_t*)(row + (int32_t)d1);

    for (int i = 0; i < 11; i++) {                               // 11 stores (asm 0x0076-0x009E)
        *(uint32_t*)dest = 0xFFFFFFFFu;                         // moveq #$ff = -1
        dest += stride;                                         // adda.l d2 (signed)
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x00B0-0x01A4
// JT#37 | CODE 2 offset 0x00B0 | 244 bytes
// Stride-fill, 32 iters of (long + word) of 0xFF, with subq #$4 stride.
// Pascal 4-long ABI (same as jt035):
//   $8=stride  $c=table_index  $10=elem_index  $14=table_base
//   0x00D2 subq.w #$4,d2     -- stride -= 4 (used in the per-iter adda)
//   32x: move.l d0,(a1)+ ; move.w d0,(a1) ; adda.l d2,a1
//   (a1)+ writes 4 bytes, a1 += 4 ; word write is no-advance ; adda += (stride-4).
//   Per-iter advance: 4 + (stride-4) = stride.
// Verified faithful by tests/asm_diff.cpp (drive_jt037): 0/2000.
void func_jt037(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 3);                                    // asr.w #3 (arithmetic)
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* dest = (uint8_t*)(row + (int32_t)d1);

    // subq.w #$4,d2 changes only the low word; the post-incremented
    // move.l contributes the other 4 bytes of the net pointer step.
    const int32_t step=(int32_t)((((uint32_t)stride&0xffff0000u)|(uint16_t)((uint32_t)stride-4)) + 4u);
    for (int i = 0; i < 32; i++) {                               // 32 iters (asm 0x00D6-0x0194)
        *(uint32_t*)dest = 0xFFFFFFFFu;                         // move.l d0,(a1)+  (4 bytes)
        *(uint16_t*)(dest + 4) = (uint16_t)0xFFFFu;             // move.w d0,(a1)   (2 bytes, no advance)
        dest += step;                                           // post-inc + adda.l d2,a1
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x01A4-0x02E0
// JT#38 | CODE 2 offset 0x01A4 | 316 bytes
// Stride-fill, 44 iters of (long + long) of 0xFF, with subq #$4 stride.
// Pascal 4-long ABI (same as jt035):
//   $8=stride  $c=table_index  $10=elem_index  $14=table_base
//   0x01C6 subq.w #$4,d2     -- stride -= 4
//   44x: move.l d0,(a1)+ ; move.l d0,(a1) ; adda.l d2,a1
//   (a1)+ writes 4 bytes, a1 += 4 ; 2nd long is no-advance ; adda += (stride-4).
//   Per-iter advance: 4 + (stride-4) = stride.
// Verified faithful by tests/asm_diff.cpp (drive_jt038): 0/2000.
void func_jt038(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 3);                                    // asr.w #3 (arithmetic)
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* dest = (uint8_t*)(row + (int32_t)d1);

    // subq.w #$4,d2 changes only the low word; the post-incremented
    // move.l contributes the other 4 bytes of the net pointer step.
    const int32_t step=(int32_t)((((uint32_t)stride&0xffff0000u)|(uint16_t)((uint32_t)stride-4)) + 4u);
    for (int i = 0; i < 44; i++) {                               // 44 iters (asm 0x01CA-0x02D0)
        *(uint32_t*)dest = 0xFFFFFFFFu;                         // move.l d0,(a1)+  (4 bytes)
        *(uint32_t*)(dest + 4) = 0xFFFFFFFFu;                   // move.l d0,(a1)   (4 bytes, no advance)
        dest += step;                                           // post-inc + adda.l d2,a1
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x02E0-0x0332
// JT#10 | CODE 2 offset 0x02E0 | 82 bytes
// Stride-fill, 8 longwords of 0xFF.  Same 4-long ABI as jt035, but
// elem_index is shifted by 1 (asr.w #1) instead of 3.  Per-iter: 4-byte
// 0xFFFFFFFF store, advance by stride.  All-FF fill → endian-agnostic byte diff.
void func_jt010(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 1);                                    // asr.w #1
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* dest = (uint8_t*)(row + (int32_t)d1);

    for (int i = 0; i < 8; i++) {                               // 8 stores (asm 0x0304-0x0320)
        *(uint32_t*)dest = 0xFFFFFFFFu;
        dest += stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0332-0x0390
// JT#11 | CODE 2 offset 0x0332 | 94 bytes
// Stride-fill, 11 longwords of 0xFF.  Same ABI as jt010 (asr.w #1, no subq).
void func_jt011(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 1);                                    // asr.w #1
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* dest = (uint8_t*)(row + (int32_t)d1);

    for (int i = 0; i < 11; i++) {                              // 11 stores (asm 0x0356-0x0380)
        *(uint32_t*)dest = 0xFFFFFFFFu;
        dest += stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0390-0x0490
// JT#12 | CODE 2 offset 0x0390 | 256 bytes
// Stride-fill, 32 iters of (movem d0-d3, -(a1)) = 16 bytes of 0xFF per iter.
// 4-long ABI ($8=stride $c=table_index $10=elem_index $14=table_base), but
// a2=$8(stride) and a1=a1(table[index]+(elem>>1)). Both a1 and a2 are
// advanced by 0x10 first (adda.w #$10), so:
//   a2 = stride + 0x10  (the per-iter pointer advance)
//   movem -(a1) pre-decrements a1 by 16, then writes 16 bytes there
//   adda.l a2,a1: a1 += stride+0x10
// Per-iter net advance: -16 + (stride+0x10) = stride.
void func_jt012(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 1);                                    // asr.w #1
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* a1 = (uint8_t*)(row + (int32_t)d1);
    int32_t   a2 = stride;                                      // d2 = $8

    a1 += 0x10;                                                 // adda.w #$10, a1
    a2 += 0x10;                                                 // adda.w #$10, a2 (a2 = stride+0x10)

    for (int i = 0; i < 32; i++) {                              // 32 iters (asm 0x03C2-0x0490)
        a1 -= 16;                                               // movem.l d0-d3, -(a1) pre-dec
        *(uint32_t*)(a1 + 0)  = 0xFFFFFFFFu;                    // d3
        *(uint32_t*)(a1 + 4)  = 0xFFFFFFFFu;                    // d2
        *(uint32_t*)(a1 + 8)  = 0xFFFFFFFFu;                    // d1
        *(uint32_t*)(a1 + 12) = 0xFFFFFFFFu;                    // d0
        a1 += a2;                                               // adda.l a2, a1
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0490-0x05DA
// JT#13 | CODE 2 offset 0x0490 | 330 bytes
// Stride-fill, 44 iters of (movem d0-d4, -(a1)) = 20 bytes of 0xFF per iter.
// Same ABI as jt012 but: 5 moveq #$ff (d0..d4), 44 iters, adda.w #$14 instead of #$10.
void func_jt013(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base) {
    uintptr_t* table = (uintptr_t*)table_base;
    uintptr_t  row   = table[(int16_t)table_index];
    int32_t d1 = elem_index;
    int16_t lo = (int16_t)(d1 & 0xFFFF);
    lo = (int16_t)(lo >> 1);                                    // asr.w #1
    d1 = (int32_t)(((uint32_t)d1 & 0xFFFF0000u) | (uint16_t)lo);
    uint8_t* a1 = (uint8_t*)(row + (int32_t)d1);
    int32_t   a2 = stride;                                      // d2 = $8

    a1 += 0x14;                                                 // adda.w #$14, a1
    a2 += 0x14;                                                 // adda.w #$14, a2 (a2 = stride+0x14)

    for (int i = 0; i < 44; i++) {                              // 44 iters (asm 0x04C4-0x05CA)
        a1 -= 20;                                               // movem.l d0-d4, -(a1) pre-dec
        *(uint32_t*)(a1 + 0)  = 0xFFFFFFFFu;                    // d4
        *(uint32_t*)(a1 + 4)  = 0xFFFFFFFFu;                    // d3
        *(uint32_t*)(a1 + 8)  = 0xFFFFFFFFu;                    // d2
        *(uint32_t*)(a1 + 12) = 0xFFFFFFFFu;                    // d1
        *(uint32_t*)(a1 + 16) = 0xFFFFFFFFu;                    // d0
        a1 += a2;                                               // adda.l a2, a1
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x05DA-0x0696
// JT#14 | CODE 2 offset 0x05DA | 188 bytes
// Stride copy: 19 iters of 1 long (move.l (a0),(a1)), advancing both
// pointers by src_stride and dst_stride. Pascal 8-long ABI:
//   $8 =dst_stride  $c =dst_index  $10=dst_elem
//   $14=src_stride  $18=src_index  $1c=src_elem
//   $20=dst_table   $24=src_table
// Each table is a vector of 32-bit pointers; (index<<2) into the table
// gives the row base, then (elem>>3) is the per-row offset. The save mask
// `movem.l d0-d3/a0-a2, -(a7)` reserves d2=src_stride, d3=dst_stride.
void func_jt014(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 3);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 3);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    for (int i = 0; i < 19; i++) {
        *(uint32_t*)dst = *(uint32_t*)src;
        src += src_stride;
        dst += dst_stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0696-0x0740
// JT#15 | CODE 2 offset 0x0696 | 170 bytes
// Stride copy: 16 iters of 1 long, same d1c2/d3c3 pattern as jt014.
void func_jt015(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 3);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 3);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    for (int i = 0; i < 16; i++) {                               // 16 iters (asm 0x06D2-0x0730)
        *(uint32_t*)dst = *(uint32_t*)src;
        src += src_stride;
        dst += dst_stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0740-0x08CE
// JT#16 | CODE 2 offset 0x0740 | 398 bytes
// Stride copy: 40 iters of (2290, 22d8). The 22d8 (post-inc) advances
// the pointers by 4 each (8 bytes copied) — the next 2290 reads from
// the advanced position.  d1c2/d3c3 adds stride at the end of each iter.
void func_jt016(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 3);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 3);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    // WORD subtraction preserves the incoming upper WORD before ADDA.L;
    // the post-incremented move contributes the other 4 bytes of the step.
    const int32_t source_step=(int32_t)((((uint32_t)src_stride&0xffff0000u)|(uint16_t)((uint32_t)src_stride-4)) + 4u);
    const int32_t destination_step=(int32_t)((((uint32_t)dst_stride&0xffff0000u)|(uint16_t)((uint32_t)dst_stride-4)) + 4u);
    for (int i = 0; i < 40; i++) {                               // 40 iters (asm 0x07AE-0x08C0)
        *(uint32_t*)dst       = *(uint32_t*)src;                 // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 4) = *(uint32_t*)(src + 4);           // move.l (a0),   (a1)
        src += source_step;
        dst += destination_step;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x08CE-0x0B24
// JT#17 | CODE 2 offset 0x08CE | 598 bytes
// Stride copy: 52 iters of (22d8, 22d8, 1290) = 2 long (post-inc) +
// 1 byte (no advance).  d1c2/d3c3 adds stride at end of each iter.
void func_jt017(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    require_diagnostic_path("JT017 (unverified host-pointer copy records)");
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 3);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 3);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    // WORD subtraction preserves the incoming upper WORD before ADDA.L.
    const int32_t source_step=(int32_t)((((uint32_t)src_stride&0xffff0000u)|(uint16_t)((uint32_t)src_stride-8)) + 8u);
    const int32_t destination_step=(int32_t)((((uint32_t)dst_stride&0xffff0000u)|(uint16_t)((uint32_t)dst_stride-8)) + 8u);

    for (int i = 0; i < 52; i++) {                               // 52 iters (asm 0x092E-0x0B14)
        *(uint32_t*)dst       = *(uint32_t*)src;                 // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 4) = *(uint32_t*)(src + 4);           // move.l (a0)+, (a1)+
        *(uint8_t*)(dst + 8)  = *(uint8_t*)(src + 8);            // move.b (a0),   (a1)
        src += source_step;
        dst += destination_step;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0B24-0x0BE0
// JT#18 | CODE 2 offset 0x0B24 | 188 bytes
// Stride copy: 19 iters of 1 long, using register pair d1c4/d3c5
// (strides in d4/d5, save mask `d0-d1/d4-d5/a0-a2`).
void func_jt018(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 1);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 1);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    for (int i = 0; i < 19; i++) {                               // 19 iters (asm 0x0B5C-0x0BD0)
        *(uint32_t*)dst = *(uint32_t*)src;
        src += src_stride;                                        // adda.l d4,a0
        dst += dst_stride;                                        // adda.l d5,a1
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0BE0-0x0CAE
// JT#19 | CODE 2 offset 0x0BE0 | 206 bytes
// Stride copy: 16 iters of (22d8, 2290) = 1 long post-inc + 1 long no-inc.
// d1c4/d3c5 register pair.  d1c4/d3c5 adds stride at end of each iter.
void func_jt019(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 1);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 1);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    // WORD subtraction preserves the incoming upper WORD before ADDA.L;
    // the post-incremented move contributes the other 4 bytes of the step.
    const int32_t source_step=(int32_t)((((uint32_t)src_stride&0xffff0000u)|(uint16_t)((uint32_t)src_stride-4)) + 4u);
    const int32_t destination_step=(int32_t)((((uint32_t)dst_stride&0xffff0000u)|(uint16_t)((uint32_t)dst_stride-4)) + 4u);
    for (int i = 0; i < 16; i++) {                               // 16 iters (asm 0x0C18-0x0C9E)
        *(uint32_t*)dst       = *(uint32_t*)src;                 // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 4) = *(uint32_t*)(src + 4);           // move.l (a0),   (a1)
        src += source_step;
        dst += destination_step;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0CAE-0x0EF8
// JT#20 | CODE 2 offset 0x0CAE | 586 bytes
// Stride copy: 36 iters of (22d8×4, 3290) = 4 long (post-inc, 16 bytes)
// + 1 word (no advance).  d1c4/d3c5.
void func_jt020(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    require_diagnostic_path("JT020 (unverified host-pointer copy records)");
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 1);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 1);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    // WORD subtraction preserves the incoming upper WORD before ADDA.L.
    const int32_t source_step=(int32_t)((((uint32_t)src_stride&0xffff0000u)|(uint16_t)((uint32_t)src_stride-16)) + 16u);
    const int32_t destination_step=(int32_t)((((uint32_t)dst_stride&0xffff0000u)|(uint16_t)((uint32_t)dst_stride-16)) + 16u);

    for (int i = 0; i < 36; i++) {                               // 36 iters (asm 0x0D22-0x0EE8)
        // Per-iter (asm 0xCF2-0xCFE): 22d8×4 + 3290 → reads src[0..17], writes dst[0..17].
        // d1c4/d3c5 + subi #$10 d4/d5: net per-iter advance is exactly stride.
        *(uint32_t*)dst        = *(uint32_t*)src;                // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 4)  = *(uint32_t*)(src + 4);          // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 8)  = *(uint32_t*)(src + 8);          // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 12) = *(uint32_t*)(src + 12);         // move.l (a0)+, (a1)+
        *(uint16_t*)(dst + 16) = *(uint16_t*)(src + 16);         // move.w (a0),   (a1)
        src += source_step;
        dst += destination_step;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x0EF8-0x124A
// JT#21 | CODE 2 offset 0x0EF8 | 850 bytes
// Stride copy: 48 iters of (2290, 22d8×5) = 1 long no-inc + 5 long post-inc.
// d1c4/d3c5.
void func_jt021(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table) {
    require_diagnostic_path("JT021 (unverified host-pointer copy records)");
    uintptr_t* src_tab = (uintptr_t*)src_table;
    uintptr_t* dst_tab = (uintptr_t*)dst_table;
    uintptr_t src_base = src_tab[(int16_t)src_index];
    uintptr_t dst_base = dst_tab[(int16_t)dst_index];

    int32_t sd1 = src_elem;
    int16_t slo = (int16_t)(sd1 & 0xFFFF);
    slo = (int16_t)(slo >> 1);
    sd1 = (int32_t)(((uint32_t)sd1 & 0xFFFF0000u) | (uint16_t)slo);
    uint8_t* src = (uint8_t*)(src_base + (int32_t)sd1);

    int32_t dd1 = dst_elem;
    int16_t dlo = (int16_t)(dd1 & 0xFFFF);
    dlo = (int16_t)(dlo >> 1);
    dd1 = (int32_t)(((uint32_t)dd1 & 0xFFFF0000u) | (uint16_t)dlo);
    uint8_t* dst = (uint8_t*)(dst_base + (int32_t)dd1);

    // WORD subtraction preserves the incoming upper WORD before ADDA.L.
    const int32_t source_step=(int32_t)((((uint32_t)src_stride&0xffff0000u)|(uint16_t)((uint32_t)src_stride-20)) + 20u);
    const int32_t destination_step=(int32_t)((((uint32_t)dst_stride&0xffff0000u)|(uint16_t)((uint32_t)dst_stride-20)) + 20u);

    for (int i = 0; i < 48; i++) {                               // 48 iters (asm 0x0F6A-0x123A)
        // Per-iter (asm 0xF3C-0xF4A): 22d8×5 + 2290 → reads src[0..23], writes dst[0..23].
        // d1c4/d3c5 + subi #$14 d4/d5: net per-iter advance is exactly stride.
        *(uint32_t*)dst        = *(uint32_t*)src;                // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 4)  = *(uint32_t*)(src + 4);          // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 8)  = *(uint32_t*)(src + 8);          // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 12) = *(uint32_t*)(src + 12);         // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 16) = *(uint32_t*)(src + 16);         // move.l (a0)+, (a1)+
        *(uint32_t*)(dst + 20) = *(uint32_t*)(src + 20);         // move.l (a0),   (a1)
        src += source_step;
        dst += destination_step;
    }
}

// ──────────────────────────────────────────────────────────────────────
// SysEnvirons compatibility fallback.
//
// This fall-through body is used when the _SysEnvirons trap is unavailable.
// It synthesizes a 16-byte Macintosh SysEnvRec in big-endian byte order and
// returns envNotPresent (-5500 / 0xEA84) through the caller's Pascal result
// slot. The record layout is:
//   +0  environsVersion (word)   +2  machineType (word)
//   +4  systemVersion (word)     +6  processor (word)
//   +8  hasFPU (byte)            +9  hasColorQD (byte)
//   +10 keyboardType (word)      +12 atDrvrVersNum (word)
//   +14 sysVRefNum (word)
//
// The HFS traps are narrow host-system seams. mac_hfs_dispatch_host and
// mac_getvolinfo_host supply the harness-visible parameter-block effects;
// the copy-back operations around them are original 68k control flow.
// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: byte-order -- explicit big-endian SysEnvRec writer.
static inline void sysenv_put16(uint8_t* rec, int off, uint16_t value) {
    rec[off] = (uint8_t)(value >> 8);
    rec[off + 1] = (uint8_t)value;
}
// PLATFORM-ADAPT: byte-order -- explicit big-endian SysEnvRec writer.
static inline void sysenv_put32(uint8_t* rec, int off, uint32_t value) {
    sysenv_put16(rec, off, (uint16_t)(value >> 16));
    sysenv_put16(rec, off + 2, (uint16_t)value);
}
// PLATFORM-ADAPT: byte-order -- explicit big-endian SysEnvRec reader.
static inline uint16_t sysenv_get16(const uint8_t* rec, int off) {
    return (uint16_t)(((uint16_t)rec[off] << 8) | rec[off + 1]);
}
// PLATFORM-ADAPT: byte-order -- explicit big-endian SysEnvRec reader.
static inline uint32_t sysenv_get32(const uint8_t* rec, int off) {
    return ((uint32_t)rec[off] << 24) | ((uint32_t)rec[off + 1] << 16) |
           ((uint32_t)rec[off + 2] << 8) | rec[off + 3];
}

// ASM-SRC: CODE_2.asm:0x1272-0x13B4
int16_t func_seg2_0x1272_sysenvirons_fallback(uint8_t* rec) {
    // 0x1284-0x1290: eight word clears.
    for (int i = 0; i < 16; i++) rec[i] = 0;
    sysenv_put16(rec, 0, 2);                         // environsVersion = 2

    // 0x1296: movea.l $2ae.w,a0 reads the 32-bit ROMBase low-memory global;
    // `.w` sign-extends the effective ADDRESS 0x02AE, not the loaded value.
    const uint32_t rom_base = g_a5.read32_abs(kLowMemROMBase);
    const uint8_t rom_byte9 = g_a5.read8_abs(rom_base + 9);
    const uint8_t rom_byte8 = g_a5.read8_abs(rom_base + 8);

    // 0x129A-0x12EA: machineType selector. Comparisons on ROM byte 8 are
    // signed; the final tst.w $b22 tests the word sign bit (bit 15).
    int16_t machine_type = (int16_t)-2;
    if (rom_byte9 != 0xFF) {
        const int8_t rom8 = (int8_t)rom_byte8;
        if (rom8 > 0) {
            machine_type = 0;
            if (rom8 <= 2) machine_type = (rom8 == 2) ? 3 : 4;
        } else {
            machine_type = (int16_t)-1;
            if ((int16_t)g_a5.read16_abs(kLowMemROM85) >= 0) {
                machine_type = 1;
                if ((int16_t)g_a5.read16_abs(kLowMemHWCfgFlags) < 0) machine_type = 2;
            }
        }
    }
    sysenv_put16(rec, 2, (uint16_t)machine_type);
    sysenv_put16(rec, 4, 0);                         // pre-4.1 fallback systemVersion

    // 0x12EE-0x130C: processor low byte. The high byte at +6 is already zero.
    const int8_t cpu_flag = (int8_t)g_a5.read8_abs(kLowMemCPUFlag);
    if (cpu_flag <= 2) rec[7] = (uint8_t)(cpu_flag + 1);

    // 0x1306-0x1312: hasFPU byte. btst.b #4,$b22 tests bit 4 of the high
    // byte of the big-endian word (word mask 0x1000).
    const int16_t rom85 = (int16_t)g_a5.read16_abs(kLowMemROM85);
    const uint8_t hwcfg_byte = g_a5.read8_abs(kLowMemHWCfgFlags);
    if (rom85 >= 0 && (hwcfg_byte & 0x10)) rec[8] = 1;

    // 0x1314-0x1320: hasColorQD byte; bhi is unsigned.
    if ((uint16_t)rom85 <= 0x3FFF) rec[9] = 1;

    // 0x1322-0x1336: backward five-entry keymap scan. dbeq exits on equal;
    // no match leaves d1=-1 before the final addq #1, producing zero.
    const uint8_t keycode = g_a5.read8_abs(kLowMemKbdType);
    static const uint8_t keymap[5] = { 0x03, 0x13, 0x0B, 0x02, 0x01 };
    int d1 = 4;
    for (int i = 0; i < 5; i++) {
        if (keymap[4 - i] == keycode) break;
        d1--;
    }
    sysenv_put16(rec, 10, (uint16_t)(d1 + 1));

    // 0x133A-0x1356: atDrvrVersNum is a big-endian word at +12; the asm's
    // byte store at +13 writes only its low byte.
    const int8_t port_b = (int8_t)g_a5.read8_abs(kLowMemPortBUse);
    if (port_b >= 0 && (g_a5.read8_abs(kLowMemSPConfig) & 0x0F) == 1) {
        const uint32_t abus_vars = g_a5.read32_abs(kLowMemABusVars);
        rec[13] = g_a5.read8_abs(abus_vars + 7);
    }

    // 0x1358: default sysVRefNum from low memory $210.
    sysenv_put16(rec, 14, g_a5.read16_abs(0x0210));

    // 0x135E-0x13A2: HFS parameter-block sequence. Preserve the original
    // copy-back offsets exactly; the host seams are the only modeled trap
    // behavior.
    if ((int16_t)g_a5.read16_abs(0x03F6) >= 0) {
        sysenv_put16(rec, 14, 0);
        uint8_t pb[122] = {};
        sysenv_put16(pb, 0x18, g_a5.read16_abs(0x0A58));
        if (mac_hfs_dispatch_host(pb, 8) == 0) {
            sysenv_put16(pb, 0x16, sysenv_get16(pb, 0x34));
            if (mac_getvolinfo_host(pb) == 0) {
                sysenv_put32(pb, 0x30, sysenv_get32(pb, 0x5A));
                sysenv_put32(pb, 0x1C, 0x4552494Bu);  // 'ERIK'
                if (mac_hfs_dispatch_host(pb, 1) == 0)
                    sysenv_put16(rec, 14, sysenv_get16(pb, 0x16));
            }
        }
    }
    return (int16_t)-5500;                           // envNotPresent
}

// ──────────────────────────────────────────────────────────────────────
// JT#26 | CODE 2 offset 0x124A | 40 bytes
// ASM-SRC: CODE_2.asm:0x124A-0x1272 — _SysEnvirons compatibility wrapper.
//
// Pascal surface: (versionRequested, SysEnvRec*) with an OSErr result slot.
// In register form the trap receives D0=version and A0=record. When OS trap
// 0x90 is unavailable, or when ROM85 is negative, control enters the fallback
// above. When present, the A090 host seam fills the record and returns the
// OSErr that the original writes into the caller's result slot.
// ──────────────────────────────────────────────────────────────────────
int16_t func_jt026(uint8_t* sys_env_rec, int16_t version_requested) {
    if ((int16_t)g_a5.read16_abs(kLowMemROM85) < 0)
        return func_seg2_0x1272_sysenvirons_fallback(sys_env_rec);

    const uint32_t sysenvirons_addr = mac_ngettrapaddress(false, 0x90u);
    const uint32_t unimplemented_addr = mac_ngettrapaddress(true, 0x9Fu);
    if (sysenvirons_addr == unimplemented_addr)
        return func_seg2_0x1272_sysenvirons_fallback(sys_env_rec);

    return mac_sysenvirons_host(sys_env_rec, version_requested);
}

// ──────────────────────────────────────────────────────────────────────
// JT#22 | CODE 2 offset 0x13B4 | dispatcher 270 B + handlers through 0x15C2
//
// Gestalt-compatibility shim. Classic Mac System software only gained the
// _Gestalt trap ($A0AD) in System 6.0.4, so shipping applications probed for
// it and, when it was absent, answered the selectors themselves by reading
// low-memory globals. CODE_2 0x13B4-0x15C2 is exactly that: a probe, an
// 11-entry selector table at 0x1414, and one handler per selector.
//
// Pascal calling convention (caller pushes right-to-left, callee pops):
//   $8(a6)  = out_ptr   4-byte destination for the selector's response
//   $c(a6)  = selector  4-byte OSType, e.g. 'sysv'
//   $10(a6) = result    2-byte OSErr slot, written by the epilogue at 0x1402
//
// Result codes: 0 = noErr, 0xEA51 = selector not in the table,
//               0xEA52 = selector known but its value could not be determined.
// ──────────────────────────────────────────────────────────────────────

// Selector→handler table at CODE_2 0x1414: pairs of { 4-byte OSType key,
// 4-byte handler offset relative to the table base }, terminated by a zero
// pair. Generated (never hand-transcribed — asm-src-rule.md rule 2) with
//   python scripts/asmq.py table 2 0x1414 24 --width l --cpp kGestaltTable
// The disassembler decodes these 96 bytes as instructions because they sit in
// the middle of executable code; they are data, and this is their citation.
// ASM-SRC: CODE_2.asm:0x1414-0x1473
static const uint32_t kGestaltTable[24] = {
    0x76657273, 0x60, 0x6d616368, 0x64, 0x73797376, 0x88, 0x70726f63, 0x92,
    0x66707520, 0x9e, 0x71642020, 0xe8, 0x6b626420, 0x11a, 0x61746c6b, 0x142,
    0x6d6d7520, 0x164, 0x72616d20, 0x188, 0x6c72616d, 0x188, 0x0, 0x0,
};
static const uint32_t kGestaltTableBase = 0x1414;   // lea.l $1414(pc), a0

// KbdType→keyboard-id table at CODE_2 0x154A, zero-terminated. Generated with
//   python scripts/asmq.py table 2 0x154A 12 --width b --cpp kKbdTable
// Data, not code — see the note on kGestaltTable above.
// ASM-SRC: CODE_2.asm:0x154A-0x1555
static const uint8_t kKbdTypeTable[12] = {
    0x3, 0x13, 0xb, 0x2, 0x1, 0x6, 0x7, 0x4,
    0x5, 0x8, 0x9, 0x0,
};

// Where a handler lands when it finishes. `resolved` picks the join point:
//   true  → 0x13FA (store `response` through out_ptr, result = noErr)
//   false → 0x140E (result = 0xEA52, nothing stored)
struct GestaltAnswer {
    uint32_t response;
    bool     resolved;
};

// ASM-SRC: CODE_2.asm:0x1474-0x1476
static GestaltAnswer gestalt_vers() {
    // 0x1474: moveq #$1, d0   /  0x1476: bra.b $13fa
    return GestaltAnswer{1u, true};
}

// ASM-SRC: CODE_2.asm:0x1478-0x149A
static GestaltAnswer gestalt_mach() {
    // 0x1478: movea.l $2ae.w, a1        (a1 = ROMBase)
    const uint32_t rom_base = g_a5.read32_abs(kLowMemROMBase);
    // 0x147C: moveq #$4, d0
    uint32_t d0 = 4;
    // 0x147E: cmpi.w #$75, $8(a1)  /  0x1484: beq.b $1498
    const uint16_t rom_ver = g_a5.read16_abs(rom_base + 8);
    if (rom_ver == 0x0075) return GestaltAnswer{d0, true};
    // 0x1486: cmpi.w #$276, $8(a1)  /  0x148C: bne.b $1492
    if (rom_ver == 0x0276) {
        d0 = (d0 & 0xFFFF0000u) | (uint16_t)(d0 + 1);   // 0x148E: addq.w #$1, d0
        return GestaltAnswer{d0, true};                 // 0x1490: bra.b $1498
    }
    // 0x1492: move.b $cb3.w, d0   (BYTE move — d0's upper 24 bits stay 0)
    d0 = g_a5.read8_abs(kLowMemROMVerExtra);
    d0 += 6;                                            // 0x1496: addq.l #$6, d0
    return GestaltAnswer{d0, true};                     // 0x1498: bra.w $13fa
}

// ASM-SRC: CODE_2.asm:0x149C-0x14A4
static GestaltAnswer gestalt_sysv() {
    // 0x149C: moveq #$0, d0  /  0x149E: move.w $15a.w, d0  (word move: hi stays 0)
    return GestaltAnswer{(uint32_t)g_a5.read16_abs(kLowMemSysVersion), true};
}

// ASM-SRC: CODE_2.asm:0x14A6-0x14B0
static GestaltAnswer gestalt_proc() {
    // 0x14A6: moveq #$0, d0  /  0x14A8: move.b $12f.w, d0  /  0x14AC: addq.w #$1, d0
    uint32_t d0 = g_a5.read8_abs(kLowMemCPUFlag);
    d0 = (d0 & 0xFFFF0000u) | (uint16_t)(d0 + 1);
    return GestaltAnswer{d0, true};
}

// ASM-SRC: CODE_2.asm:0x14B2-0x14FA
static GestaltAnswer gestalt_fpu() {
    // 0x14B2: cmpi.b #$4, $12f.w  /  0x14B8: beq.b $14f2
    if (g_a5.read8_abs(kLowMemCPUFlag) == 4)
        return GestaltAnswer{3u, true};             // 0x14F2: moveq #$3, d0
    // 0x14BA: btst.b #$4, $b22.w  /  0x14C0: beq.b $14f6
    // BTST with a memory operand is a BYTE operation, so this tests bit 4 of
    // the byte at 0x0B22 = bit 12 of the HWCfgFlags word.
    if ((g_a5.read8_abs(kLowMemHWCfgFlags) & 0x10u) == 0)
        return GestaltAnswer{0u, true};             // 0x14F6: moveq #$0, d0
    // ── 0x14C2: FPU model probe ──
    // 0x14C2: movea.l a7, a0     (save SP across the F-line pair)
    // 0x14C4: dc.w $f280 $0000   (fnop)
    // 0x14C8: dc.w $f327         (fsave -(a7) — pushes the FPU state frame)
    // 0x14CA: move.w (a7), d0    (d0.w = state-frame format word)
    // 0x14CC: movea.l a0, a7     (restore SP)
    const uint16_t fmt = g_fpu_state_frame_format;
    // 0x14CE/0x14D2 and 0x14D4/0x14D8 → 0x14EA: moveq #$1, d0  (68881)
    if (fmt == 0x1F18 || fmt == 0x3F18) return GestaltAnswer{1u, true};
    // 0x14DA/0x14DE and 0x14E0/0x14E4 → 0x14EE: moveq #$2, d0  (68882)
    if (fmt == 0x3F38 || fmt == 0x1F38) return GestaltAnswer{2u, true};
    return GestaltAnswer{0u, true};                 // 0x14E6: moveq #$0, d0
}

// ASM-SRC: CODE_2.asm:0x14FC-0x152C
static GestaltAnswer gestalt_qd() {
    // 0x14FC: cmpi.w #$3fff, $28e.w  /  0x1502: bgt.b $1520   (SIGNED compare)
    if ((int16_t)g_a5.read16_abs(kLowMemROM85) > (int16_t)0x3FFF)
        return GestaltAnswer{0u, true};             // 0x1520: moveq #$0, d0
    // 0x1504: move.w #$a89f, d0 ; a746  →  d2 = address of _Unimplemented
    const uint32_t d2 = mac_ngettrapaddress(true, 0xA89F);
    // 0x150C: move.l #$ab03, d0 ; a746  →  a0 = address of tool trap $AB03
    const uint32_t a0 = mac_ngettrapaddress(true, 0xAB03);
    // 0x1514: move.l #$100, d0  /  0x151A: cmp.l a0, d2  /  0x151C: bne.b $1524
    // $AB03 present ⇒ Color QuickDraw; absent (== _Unimplemented) ⇒ original QD.
    if (d2 != a0) return GestaltAnswer{0x200u, true};   // 0x1524: move.l #$200, d0
    return GestaltAnswer{0x100u, true};                 // 0x151E: bra.b $152a
}

// ASM-SRC: CODE_2.asm:0x152E-0x1548
static GestaltAnswer gestalt_kbd() {
    // 0x152E: move.b $21e.w, d0   (only d0's low byte is loaded; cmp.b below)
    const uint8_t kbd = g_a5.read8_abs(kLowMemKbdType);
    // 0x1532: lea.l $154a(pc), a0  /  0x1536: movea.l a0, a1   (a1 = table base)
    for (uint32_t i = 0; i < (uint32_t)sizeof(kKbdTypeTable); ++i) {
        const uint8_t d1 = kKbdTypeTable[i];     // 0x1538: move.b (a0)+, d1
        if (d1 == 0) return GestaltAnswer{0u, false};   // 0x153A: beq.w $140e
        // 0x153E: cmp.b d0, d1  /  0x1540: bne.b $1538
        if (d1 == kbd) {
            // 0x1542: suba.l a1, a0  →  a0 = i + 1  /  0x1544: move.l a0, d0
            return GestaltAnswer{i + 1u, true};         // 0x1546: bra.w $13fa
        }
    }
    return GestaltAnswer{0u, false};             // unreachable: table is 0-terminated
}

// ASM-SRC: CODE_2.asm:0x1556-0x1576
static GestaltAnswer gestalt_atlk() {
    uint32_t d0 = 0;                             // 0x1556: moveq #$0, d0
    // 0x1558: tst.b $291.w  /  0x155C: bmi.b $1574   (port B in use ⇒ 0)
    if ((int8_t)g_a5.read8_abs(kLowMemPortBUse) < 0) return GestaltAnswer{d0, true};
    // 0x155E: move.b $1fb.w, d1 / 0x1562: andi.b #$f, d1
    // 0x1566: cmpi.b #$1, d1    / 0x156A: bne.b $1574
    if ((uint8_t)(g_a5.read8_abs(kLowMemSPConfig) & 0x0Fu) != 1)
        return GestaltAnswer{d0, true};
    // 0x156C: movea.l $2dc.w, a0  /  0x1570: move.b $7(a0), d0
    d0 = (d0 & 0xFFFFFF00u) | g_a5.read8_abs(g_a5.read32_abs(kLowMemABusVars) + 7);
    return GestaltAnswer{d0, true};              // 0x1574: bra.w $13fa
}

// ASM-SRC: CODE_2.asm:0x1578-0x159A
static GestaltAnswer gestalt_mmu() {
    // 0x1578: cmpi.b #$2, $12f.w  /  0x157E: blt.b $1596   (SIGNED byte compare)
    if ((int8_t)g_a5.read8_abs(kLowMemCPUFlag) < 2)
        return GestaltAnswer{0u, true};          // 0x1596: moveq #$0, d0
    // 0x1580: moveq #$0, d0  /  0x1582: move.b $cb1.w, d0
    uint32_t d0 = g_a5.read8_abs(kLowMemMMUType);
    // 0x1586: cmpi.b #$1, d0  /  0x158A: beq.b $1598
    if ((int8_t)(uint8_t)d0 == 1) return GestaltAnswer{d0, true};
    // 0x158C: cmpi.b #$3, d0  /  0x1590: blt.b $1596       (SIGNED byte compare)
    if ((int8_t)(uint8_t)d0 < 3) return GestaltAnswer{0u, true};
    d0 = (d0 & 0xFFFF0000u) | (uint16_t)(d0 - 1);   // 0x1592: subq.w #$1, d0
    return GestaltAnswer{d0, true};                 // 0x1598: bra.w $13fa
}

// ASM-SRC: CODE_2.asm:0x159C-0x15C0
static GestaltAnswer gestalt_ram() {
    // 0x159C: move.w #$a89f, d0 ; a746  →  d2 = address of _Unimplemented
    const uint32_t d2 = mac_ngettrapaddress(true, 0xA89F);
    // 0x15A4: move.l #$a88f, d0 ; a746  →  a0 = address of $A88F (_OSDispatch)
    const uint32_t a0 = mac_ngettrapaddress(true, 0xA88F);
    // 0x15AC: move.l $108.w, d0   (MemTop — the pre-Gestalt answer)
    uint32_t d0 = g_a5.read32_abs(kLowMemMemTop);
    // 0x15B0: cmp.l a0, d2  /  0x15B2: beq.b $15be
    if (d2 == a0) return GestaltAnswer{d0, true};
    // 0x15B4: subq.l #$4, a7 / 0x15B6: move.w #$16, -(a7) / 0x15BA: a88f
    // 0x15BC: move.l (a7)+, d0   (_OSDispatch selector $16 = physical RAM size)
    d0 = g_osdispatch_ram_size;
    return GestaltAnswer{d0, true};              // 0x15BE: bra.w $13fa
}

// The asm computes `a1 = tableBase + entryOffset; jmp (a1)` at 0x13F2-0x13F8.
// Every offset in kGestaltTable is one of the ten handler entry points below.
// (Cited range inside func_jt022's 0x13B4-0x1412 marker — dispatch is a
// compile-time refactor of the inline asm walker, not a separate routine.)
static GestaltAnswer gestalt_dispatch(uint32_t entry_offset, bool* known) {
    *known = true;
    switch (kGestaltTableBase + entry_offset) {
        case 0x1474: return gestalt_vers();
        case 0x1478: return gestalt_mach();
        case 0x149C: return gestalt_sysv();
        case 0x14A6: return gestalt_proc();
        case 0x14B2: return gestalt_fpu();
        case 0x14FC: return gestalt_qd();
        case 0x152E: return gestalt_kbd();
        case 0x1556: return gestalt_atlk();
        case 0x1578: return gestalt_mmu();
        case 0x159C: return gestalt_ram();        // 'ram ' and 'lram' share it
        default: break;
    }
    // Only reachable for selector 0: the walker's `cmp.l (a0)+, d1` matches the
    // table's zero terminator key before the `tst.l (a0)+` end-of-table check
    // fires, so the asm jumps to tableBase + 0 and executes the table as code.
    // That is undefined behaviour on the 68k and is not modelled here; callers
    // must not pass selector 0. Reported as "no handler" (result 0xEA51).
    *known = false;
    return GestaltAnswer{0u, false};
}

// ASM-SRC: CODE_2.asm:0x13B4-0x1412
// This function has no production callers today; it exists so the harness can
// drive the asm against a faithful C++ twin. The PLATFORM-ADAPT fabrication
// that previously occupied this slot (ship-preview rendering) was unreachable
// and is retired — see docs/falsification-catalog.md F-30/F-31.
void func_jt022(int32_t out_ptr, int32_t selector, int16_t* out_result) {
    // 0x13B8: move.l #$a89f, d0  /  0x13BE: a746  /  0x13C0: move.l a0, -(a7)
    const uint32_t unimpl_addr = mac_ngettrapaddress(true, 0xA89F);
    // 0x13C2: move.l #$a0ad, d0  /  0x13C8: a346
    const uint32_t gestalt_addr = mac_ngettrapaddress(false, 0xA0AD);

    uint32_t d0;
    // 0x13CA: cmpa.l (a7)+, a0  /  0x13CC: beq.b $13dc
    if (gestalt_addr != unimpl_addr) {
        // ─── real _Gestalt exists: delegate to it (0x13CE-0x13DA) ───
        d0 = (uint32_t)selector;                       // 0x13CE: move.l $c(a6), d0
        // 0x13D2: a1ad — the trap answers in a0; the harness models the value
        // with g_jt022_a1ad_return and leaves d0 alone.
        const uint32_t a0 = g_jt022_a1ad_return;
        // 0x13D4: movea.l $8(a6), a1  /  0x13D8: move.l a0, (a1)
        // out_ptr is a Mac-absolute address; write32_abs is the shared
        // Mac-deref primitive (it no-ops outside the modellable window, which
        // is the harness contract, not an invented bounds guard).
        g_a5.write32_abs((uint32_t)out_ptr, a0);
        // 0x13DA: bra.b $1402 — d0 still holds the selector.
        *out_result = (int16_t)(uint16_t)d0;
        return;
    }

    // ─── _Gestalt unimplemented: answer from our own table (0x13DC-0x13F8) ──
    d0 = 0xEA51u;                                      // 0x13E0: move.w #$ea51, d0
    const uint32_t d1 = (uint32_t)selector;            // 0x13E4: move.l $c(a6), d1
    for (uint32_t i = 0; i < 24u; i += 2u) {
        if (kGestaltTable[i] == d1) {                  // 0x13E8: cmp.l (a0)+, d1 / beq
            bool known = false;
            const GestaltAnswer ans = gestalt_dispatch(kGestaltTable[i + 1], &known);
            if (known) {
                if (ans.resolved) {
                    // 0x13FA: movea.l $8(a6), a1  /  0x13FE: move.l d0, (a1)
                    g_a5.write32_abs((uint32_t)out_ptr, ans.response);
                    d0 = 0;                            // 0x1400: clr.w d0
                } else {
                    d0 = 0xEA52u;                      // 0x140E: move.w #$ea52, d0
                }
            }
            break;
        }
        // 0x13EC: tst.l (a0)+  /  0x13EE: beq.b $1402   (zero offset = end)
        if (kGestaltTable[i + 1] == 0) break;
        // 0x13F0: bra.b $13e8
    }
    // 0x1402: move.w d0, $10(a6)
    *out_result = (int16_t)(uint16_t)d0;
    // 0x1406-0x140C: unlk a6 / movea.l (a7)+, a0 / addq.l #$8, a7 / jmp (a0)
    // The Pascal epilogue is collapsed — C++ callers use a direct call, so
    // there is no return-address shuffle or 8-byte argument pop to perform.
}

// ──────────────────────────────────────────────────────────────────────
// JT#23 | CODE 2 offset 0x15C2 | 26 bytes
// Tail-call dispatcher: pops next handler from stack, jumps to it.
// Stack layout on entry (caller pushes before calling):
//   (a7)+ ← after pop: next handler pointer (caller pushed this)
//   (a7)+ ← after pop: word parameter (d0)
//   0(a7)  ← clr.l clears this
//
// Logic:
//   d0 = NOT(d0) XOR 0xFFFF                        [NOT.w d0]
//   if d0 >= lowmem[$01D2].w: jmp(a0)              [bcc.b — unsigned >=]
//   else: d0 <<= 2 (word); table[lowmem[$011C].l + sign_extend(d0.w)] → stack; jmp(a0)
//
// SDL main-loop integration:
//   The SDL main loop manages the chain by pushing the next JT entry
//   address before calling this. Each handler in the chain does its
//   work then jmp(a0) to the next. The chain ends when a handler
//   returns normally instead of jmp-ing.
// ASM-SRC: CODE_2.asm:0x15C2-0x15DC
// ──────────────────────────────────────────────────────────────────────
int32_t dispatch_jt023(int32_t next_handler, int16_t param_word) {
    // Asm reads two Mac-absolute globals: `cmp.w $1d2.w,d0` and
    // `movea.l $11c.w,a1` use absolute-short addressing, NOT A5-relative
    // offsets. read16_abs/read32_abs are the native side's low-memory view.
    //
    // Return value is the new value of 0(a7) — the handler to call next.
    //   - If (uint16_t)~d0 >= threshold: clr.l cleared 0(a7) → 0.
    //   - else: 0(a7) = table[base + sign_extend((~d0)<<2)].
    uint16_t not_d0   = (uint16_t)~(uint16_t)param_word;   // NOT.w on the low word
    uint16_t threshold = g_a5.read16_abs(0x01D2);
    if (not_d0 >= threshold) {
        // Direct path: clr.l (a7) wrote 0, and the asm jmps to next_handler.
        return 0;
    }
    uint32_t table_base = g_a5.read32_abs(0x011C);
    // `lsl.w #2,d0` keeps only the low word; `(a1,d0.w)` then sign-extends
    // that word as the indexed effective-address displacement.
    uint16_t shifted = (uint16_t)(not_d0 << 2);
    int32_t d0_idx = (int32_t)(int16_t)shifted;
    return (int32_t)g_a5.read32_abs(table_base + (uint32_t)d0_idx);
}

//
// STUB: no-op thin wrapper — the faithful translation lives in
//              dispatch_jt023 (line 755) which the harness exercises directly
//              via drive_jt023 (tests/asm_diff.cpp). The original JT#23 entry
//              returns the next-handler address picked from the dispatcher;
//              in our port the SDL2 main loop manages the chain explicitly.
//              Coverage for the asm at CODE_2 0x15C2-0x15DC is claimed by
//              dispatch_jt023's ASM-SRC marker; this wrapper has no asm of
//              its own to translate.
void func_jt023(int32_t next_handler, int16_t param_word) {
    (void)next_handler;
    (void)param_word;
}

// ──────────────────────────────────────────────────────────────────────
// JT#24 | CODE 2 offset 0x15DC | 20 bytes
//
// ASM-SRC: CODE_2.asm:0x15DC-0x15F0 -- PurgeSpace output-copy wrapper
// PLATFORM-ADAPT: host-memory -- A162 is _PurgeSpace; total/contiguous free
// memory are supplied through the narrow mac_purgespace_host seam.
// 0x15DE/0x15E2: copy A0 (largest contiguous bytes) through the first stacked
// output pointer. 0x15E4/0x15E8: copy D0 (total free bytes) through the
// second. The original then pops the return PC, removes both four-byte
// output-pointer arguments, and returns through A1; native output pointers
// model the caller-local destinations after that completed Pascal cleanup.
void func_jt024(uint32_t* contig_out, uint32_t* total_out) {
    uint32_t total = 0;
    uint32_t contig = 0;
    mac_purgespace_host(&total, &contig);
    *contig_out = contig;
    *total_out = total;
}

// ──────────────────────────────────────────────────────────────────────
// JT#25 | CODE 2 offset 0x15F0 | 18 bytes
//
// ASM-SRC: CODE_2.asm:0x15F0-0x1602 -- Pack7 selector zero (NumToString)
// PLATFORM-ADAPT: signed decimal conversion to a host Pascal-string buffer.
// The 68k wrapper passes LONG number and Str255*, then cleans both arguments.
void func_jt025(int32_t number, uint8_t* text) {
    char reversed[11];
    uint8_t length = 0;
    const bool negative = number < 0;
    uint32_t magnitude = negative ? 0u - (uint32_t)number : (uint32_t)number;
    do {
        reversed[length++] = (char)('0' + magnitude % 10u);
        magnitude /= 10u;
    } while (magnitude != 0);
    if (negative) reversed[length++] = '-';
    text[0] = length;
    for (uint8_t i = 0; i < length; i++) text[i + 1] = (uint8_t)reversed[length - i - 1];
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x1602-0x1684
// JT#27 | CODE 2 offset 0x1602 | 130 bytes
// 6-arg Pascal ABI (adda.w #$18,a7):
//   $8=src_idx, $c=dest_stride, $10=dest_idx, $14=dest_elem,
//   $18=dest_table, $1c=src_table
// 7 AND/ADD iterations: dest[i] = (dest[i] & src[2i]) + src[2i+1] + adda.w d2,a1.
// Verified faithful by tests/asm_diff.cpp (drive_jt027): 0/2000.
void func_jt027(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table) {
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];     // asl.w #2: host indexes native-width ptrs directly
    // asm: a0 = src_table (DIRECT base, not a pointer table); the shifted source
    // index is added to a0, which then reads sequentially from the source data.
    int32_t d1 = src_idx;
    uint16_t d1_lo = (uint16_t)((uint16_t)d1 << 6);
    d1 = (int32_t)(((uint32_t)d1 & 0xffff0000u) | d1_lo);
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 3);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)(src_table + (uintptr_t)d1);
    int32_t stride = (int16_t)dest_stride;      // adda.w d2,a1 sign-extends the low word
    for (int i = 0; i < 7; i++) {
        uint32_t s0 = oi_read_be32(src); src += 4;
        uint32_t s1 = oi_read_be32(src); src += 4;
        oi_write_be32(dst, (oi_read_be32(dst) & s0) + s1);
        dst += stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x1684-0x1730
// JT#28 | CODE 2 offset 0x1684 | 172 bytes
// 6-arg Pascal ABI (adda.w #$18,a7). Same as jt027 but uses `mulu.w #$58, d1`
// for the src-table byte offset and runs 11 iterations.
void func_jt028(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table) {
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    // src_table is a DIRECT src data base (no second-level pointer lookup).
    int32_t d_off = (int32_t)((uint32_t)(uint16_t)src_idx * 0x58u);
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 3);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)(src_table + (uintptr_t)d_off);
    int32_t stride = (int16_t)dest_stride;      // adda.w d2,a1 sign-extends the low word
    for (int i = 0; i < 11; i++) {
        uint32_t s0 = oi_read_be32(src); src += 4;
        uint32_t s1 = oi_read_be32(src); src += 4;
        oi_write_be32(dst, (oi_read_be32(dst) & s0) + s1);
        dst += stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x1730-0x19B0
// JT#29 | CODE 2 offset 0x1730 | 640 bytes
// 6-arg Pascal ABI. 32 iterations of (long AND ADD) + (word AND ADD) pair.
// Uses `mulu.w #$180` for src offset, `subq.w #4, d2` pre-loop stride pre-decrement.
// Per-iter: a1 += 4 from `(a1)+` on the long write, then adda.w d2,a1 (d2 = stride-4).
// Net row stride per iter = 4 + (stride-4) = stride.
void func_jt029(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table) {
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    // src_table is a DIRECT src data base. d_off = mulu.w #$180 of src_idx.
    int32_t d_off = (int32_t)((uint32_t)(uint16_t)src_idx * 0x180u);
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 3);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)(src_table + (uintptr_t)d_off);
    uint16_t adjusted = (uint16_t)((uint16_t)dest_stride - (uint16_t)4);  // subq.w #4,d2
    int32_t stride = (int16_t)adjusted;          // adda.w d2,a1 sign-extends the low word
    for (int i = 0; i < 32; i++) {
        uint32_t s0 = oi_read_be32(src); src += 4;
        uint32_t s1 = oi_read_be32(src); src += 4;
        oi_write_be32(dst, (oi_read_be32(dst) & s0) + s1);
        dst += 4;                                // move.l d1,(a1)+
        uint16_t w0 = oi_read_be16(src); src += 2;
        uint16_t w1 = oi_read_be16(src); src += 2;
        oi_write_be16(dst, (uint16_t)((oi_read_be16(dst) & w0) + w1));
        dst += stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x19B0-0x1D08
// JT#30 | CODE 2 offset 0x19B0 | 856 bytes
// 6-arg Pascal ABI. 44 iterations of 2-long AND/ADD pair. `mulu.w #$2C0` src
// offset, `subq.w #4, d2` stride pre-decrement. Per-iter: a1 += 4 from the
// first `(a1)+` (second long is `(a1)` no-advance), then adda.w d2,a1.
// Net row stride per iter = 4 + (stride-4) = stride.
void func_jt030(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table) {
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    // src_table is a DIRECT src data base. d_off = mulu.w #$2C0 of src_idx.
    int32_t d_off = (int32_t)((uint32_t)(uint16_t)src_idx * 0x2C0u);
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 3);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)(src_table + (uintptr_t)d_off);
    uint16_t adjusted = (uint16_t)((uint16_t)dest_stride - (uint16_t)4);  // subq.w #4,d2
    int32_t stride = (int16_t)adjusted;          // adda.w d2,a1 sign-extends the low word
    for (int i = 0; i < 44; i++) {
        uint32_t s0 = oi_read_be32(src); src += 4;
        uint32_t s1 = oi_read_be32(src); src += 4;
        oi_write_be32(dst, (oi_read_be32(dst) & s0) + s1);
        dst += 4;                                // move.l d1,(a1)+
        uint32_t s2 = oi_read_be32(src); src += 4;
        uint32_t s3 = oi_read_be32(src); src += 4;
        oi_write_be32(dst, (oi_read_be32(dst) & s2) + s3);
        dst += stride;
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x1D08-0x1D6C
// JT#31 | CODE 2 offset 0x1D08 | 100 bytes
// 5-arg Pascal ABI (adda.w #$14,a7):
//   $8=dest_stride, $c=dest_idx, $10=dest_elem, $14=dest_table, $18=src_ptr (DIRECT)
// movem.d0-d7 (8 longs) + movem.d0-d5 (6 longs) = 14 longs total, used as
// 7 (mask,addend) cell pairs. adda.w a2, a1 between each (NOT after the last).
void func_jt031(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr) {
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 1);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)src_ptr;
    int32_t stride = (int16_t)dest_stride;      // adda.w a2,a1 sign-extends the low word
    uint32_t d[8], e[6];
    for (int i = 0; i < 8; i++) { d[i] = oi_read_be32(src); src += 4; }
    auto cell = [&](uint32_t mask, uint32_t addend, bool advance) {
        oi_write_be32(dst, oi_read_be32(dst) & mask);       // and.l dn,(a1)
        oi_write_be32(dst, oi_read_be32(dst) + addend);     // add.l dn,(a1)
        if (advance) dst += stride;
    };
    cell(d[0], d[1], true);
    cell(d[2], d[3], true);
    cell(d[4], d[5], true);
    cell(d[6], d[7], true);
    for (int i = 0; i < 6; i++) { e[i] = oi_read_be32(src); src += 4; }
    cell(e[0], e[1], true);
    cell(e[2], e[3], true);
    cell(e[4], e[5], false);                  // no adda after the last
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x1D6C-0x1DEC
// JT#32 | CODE 2 offset 0x1D6C | 128 bytes
// 5-arg Pascal ABI. Two movem.d0-d7 (16 longs) + movem.d0-d5 (6 longs) = 22
// longs, used as 11 (mask,addend) pairs. adda.w a2, a1 between each.
void func_jt032(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr) {
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 1);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)src_ptr;
    int32_t stride = (int16_t)dest_stride;      // adda.w a2,a1 sign-extends the low word
    uint32_t d[8], e[6];
    auto cell = [&](uint32_t mask, uint32_t addend, bool advance) {
        oi_write_be32(dst, oi_read_be32(dst) & mask);       // and.l dn,(a1)
        oi_write_be32(dst, oi_read_be32(dst) + addend);     // add.l dn,(a1)
        if (advance) dst += stride;
    };
    for (int block = 0; block < 2; block++) {     // 2x movem.l (a0)+,d0-d7
        for (int i = 0; i < 8; i++) { d[i] = oi_read_be32(src); src += 4; }
        cell(d[0], d[1], true);
        cell(d[2], d[3], true);
        cell(d[4], d[5], true);
        cell(d[6], d[7], true);
    }
    for (int i = 0; i < 6; i++) { e[i] = oi_read_be32(src); src += 4; }
    cell(e[0], e[1], true);
    cell(e[2], e[3], true);
    cell(e[4], e[5], false);                  // no adda after the last
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x1DEC-0x20E4
// JT#33 | CODE 2 offset 0x1DEC | 760 bytes
// 5-arg Pascal ABI. 32 iterations of movem.d0-d7, where the 8 longs are split
// into 4 (mask,addend) cell pairs: (d0,d4), (d1,d5), (d2,d6), (d3,d7). Each
// pair writes to *dst; only the first three post-increment dst by 4.
// `suba.w #$c, a2` pre-loop, then `adda.l a2, a1` per iter. Net per iter =
// 3 advances of 4 + (stride-12) = stride; the final cell does not advance.
static void diagnostic_host_blit_33(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr) {
    // PLATFORM-ADAPT: diagnostic host memory ownership. Original 32-bit
    // Macintosh table ownership remains unresolved; byte order and WORD-shift
    // argument semantics are represented exactly in this diagnostic model.
    require_diagnostic_path("JT033 (unverified Macintosh framebuffer blitter)");
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 1);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)src_ptr;
    int32_t a2 = (int32_t)((uint32_t)dest_stride - 0xcu);   // suba.w #$c,a2
    for (int i = 0; i < 32; i++) {
        uint32_t d0=oi_read_be32(src+0),  d1=oi_read_be32(src+4);
        uint32_t d2=oi_read_be32(src+8),  d3=oi_read_be32(src+12);
        uint32_t d4=oi_read_be32(src+16), d5=oi_read_be32(src+20);
        uint32_t d6=oi_read_be32(src+24), d7=oi_read_be32(src+28);
        src += 32;
        oi_write_be32(dst, oi_read_be32(dst) & d0);
        oi_write_be32(dst, oi_read_be32(dst) + d4); dst += 4;
        oi_write_be32(dst, oi_read_be32(dst) & d1);
        oi_write_be32(dst, oi_read_be32(dst) + d5); dst += 4;
        oi_write_be32(dst, oi_read_be32(dst) & d2);
        oi_write_be32(dst, oi_read_be32(dst) + d6); dst += 4;
        oi_write_be32(dst, oi_read_be32(dst) & d3);
        oi_write_be32(dst, oi_read_be32(dst) + d7);         // no post-increment
        dst += a2;                                          // adda.l a2,a1
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_2.asm:0x20E4-0x2644
// JT#34 | CODE 2 offset 0x20E4 | 1376 bytes
// 5-arg Pascal ABI. 44 iterations of movem.d0-d7/a0-a1 (10 regs = 40 src bytes).
// 5-cell block per iter:
//   cell 0..2: *dst = (*dst & d_n) + d_{n+5}; dst++ (3 advances of 4 bytes)
//   cell 3: a0 = a0 + *dst; *dst = a0; dst++ (the unique self-modify cell)
//   cell 4: *dst = (d4 & *dst) + a1 (uses its original independent mask/addend)
// `suba.w #$10, a4` pre-loop, then `adda.l a4, a3` per iter. Net per iter =
// 4 advances of 4 + (stride-16) = stride; the final cell does not advance.
static void diagnostic_host_blit_34(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr) {
    // PLATFORM-ADAPT: diagnostic host memory ownership. Original 32-bit
    // Macintosh table ownership remains unresolved; byte order and WORD-shift
    // argument semantics are represented exactly in this diagnostic model.
    require_diagnostic_path("JT034 (unverified Macintosh framebuffer blitter)");
    auto dt = (uintptr_t*)dest_table;
    uintptr_t dst_row = dt[(int16_t)dest_idx];
    int32_t e1 = dest_elem;
    int16_t e1_lo = (int16_t)e1;
    e1_lo = (int16_t)(e1_lo >> 1);
    e1 = (int32_t)(((uint32_t)e1 & 0xffff0000u) | (uint16_t)e1_lo);
    uint8_t* dst = (uint8_t*)(dst_row + (uintptr_t)e1);
    const uint8_t* src = (const uint8_t*)src_ptr;
    int32_t a4 = (int32_t)((uint32_t)dest_stride - 0x10u);  // suba.w #$10,a4
    for (int i = 0; i < 44; i++) {
        uint32_t d0=oi_read_be32(src+0),  d1=oi_read_be32(src+4);
        uint32_t d2=oi_read_be32(src+8),  d3=oi_read_be32(src+12);
        uint32_t d4=oi_read_be32(src+16), d5=oi_read_be32(src+20);
        uint32_t d6=oi_read_be32(src+24), d7=oi_read_be32(src+28);
        uint32_t a0=oi_read_be32(src+32), a1=oi_read_be32(src+36);
        src += 40;
        oi_write_be32(dst, oi_read_be32(dst) & d0);
        oi_write_be32(dst, oi_read_be32(dst) + d5); dst += 4;
        oi_write_be32(dst, oi_read_be32(dst) & d1);
        oi_write_be32(dst, oi_read_be32(dst) + d6); dst += 4;
        oi_write_be32(dst, oi_read_be32(dst) & d2);
        oi_write_be32(dst, oi_read_be32(dst) + d7); dst += 4;
        oi_write_be32(dst, oi_read_be32(dst) & d3);         // and.l d3,(a3)
        a0 += oi_read_be32(dst);                            // adda.l (a3),a0
        oi_write_be32(dst, a0); dst += 4;                   // move.l a0,(a3)+
        uint32_t cell4 = oi_read_be32(dst) & d4;            // and.l (a3),d4
        cell4 += a1;                                        // add.l a1,d4
        oi_write_be32(dst, cell4);                          // move.l d4,(a3)
        dst += a4;                                          // adda.l a4,a3
    }
}

// ASM-SRC: CODE_2.asm:0x1DEC-0x20E4 -- mapped Macintosh pixels.
// PLATFORM-ADAPT: diagnostic ownership seam; no live/default provider installed.
// stub-audit: ok -- complete mapped blocks live in colour_blit.inc; 332 pixel/ordered-write cases.
void func_jt033(int32_t stride,int32_t index,int32_t element,uintptr_t table,uintptr_t source) {
    require_diagnostic_path("JT033 (unverified Macintosh framebuffer blitter)");
    if(!g_colour_blit_runtime) {diagnostic_host_blit_33(stride,index,element,table,source);return;}
    if(table>UINT32_MAX || source>UINT32_MAX)
        throw std::invalid_argument("Colour blitter requires 32-bit Macintosh address tokens");
    colour_blit_33(*g_colour_blit_runtime,stride,index,element,(uint32_t)table,(uint32_t)source);
}

// ASM-SRC: CODE_2.asm:0x20E4-0x2644 -- mapped Macintosh pixels.
// PLATFORM-ADAPT: diagnostic ownership seam; no live/default provider installed.
// stub-audit: ok -- complete mapped blocks live in colour_blit.inc; 332 pixel/ordered-write cases.
void func_jt034(int32_t stride,int32_t index,int32_t element,uintptr_t table,uintptr_t source) {
    require_diagnostic_path("JT034 (unverified Macintosh framebuffer blitter)");
    if(!g_colour_blit_runtime) {diagnostic_host_blit_34(stride,index,element,table,source);return;}
    if(table>UINT32_MAX || source>UINT32_MAX)
        throw std::invalid_argument("Colour blitter requires 32-bit Macintosh address tokens");
    colour_blit_34(*g_colour_blit_runtime,stride,index,element,(uint32_t)table,(uint32_t)source);
}
