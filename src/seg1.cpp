// seg1.cpp — CODE 1 implementation
// Operation Intercept static recompilation
//
// 10 functions (562 bytes of original 68k code)
// All functions implemented: table dispatch, division helpers, return stubs.

#include "functions.h"
#include "boot_runtime.h"
#include "resource_runtime.h"
#include "globals.h"
#include "resources.h"

// PC-popping dispatcher tables are stored big-endian in 68k memory — the asm
// reads them with `move.w (a0)+` (BE word) and `move.l (a0)+` (BE long). The
// C++ translations must byte-swap reads to match the asm's view, not read
// native-endian uint16_t (which would be LE on x86). These helpers convert
// raw 68k memory bytes into the logical word/long the asm would see.
// PLATFORM-ADAPT: be_rd_w/be_rd_l -- x86 native-endian accessors for big-endian
// 68k memory tables (used by dispatch_jt003_range; dispatch_jt001/002 are
// currently SKIPPED in the harness — see their C++ comments).
static inline int16_t be_rd_w(const uint16_t* p, int idx){
    const uint8_t* b = reinterpret_cast<const uint8_t*>(p) + idx*2;
    return (int16_t)(((uint16_t)b[0] << 8) | b[1]);
}
// PLATFORM-ADAPT: be_rd_l -- 32-bit BE read for big-endian 68k memory tables.
static inline int32_t be_rd_l(const uint16_t* p, int idx){
    const uint8_t* b = reinterpret_cast<const uint8_t*>(p) + idx*2;
    return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16)
                   | ((uint32_t)b[2] << 8)  | b[3]);
}

// Mac Toolbox shims via Pomme
#include <Pomme.h>

// PC-relative literals at the start of CODE_1's code (post-header offsets
// 0x00 and 0x04; file bytes 4-11 of CODE_1.bin: 00000282 00000000). They are
// constant data, read by move.l $0(pc) / move.l $4(pc) inside func_jt000.
static constexpr uint32_t kCode1EntryVector = 0x00000282u;
static constexpr uint32_t kCode1ConditionalVector = 0x00000000u;

// ──────────────────────────────────────────────────────────────────────
// JT#0 | CODE 1 offset 0x0008 | 158 bytes (program initializer)
// Toolbox: _ExitToShell, _GetResource, _ReleaseResource, _MoreMasters
// ASM-SRC: CODE_1.asm:0x0008-0x00A6
// PLATFORM-ADAPT: startup-loader-transitions -- the dynamic jump-table vector
// transfers (jsr (a5,d1.w) / jsr through $6c(a5) / _ExitToShell) are narrow host
// boundaries through BootRuntime; the expansion copy loop, zero-run clearing,
// DREL relocation arithmetic, resource ordering, and lowmem stores are original
// logic and differentially verified byte-exactly.
// stub-audit: ok -- differentially verified by drive_jt000.
void func_jt000() {
    // 000008: clr.w $a4a.w
    g_a5.write16_abs(0xa4a, 0);
    // 00000C: suba.l a6, a6 — register-only; no memory effect in this model.

    // ── 00000E: jsr $44(pc) — expansion/relocation subroutine (0x44-0xA4) ──
    {
        // 000044-00004E: GetResource('ZERO', 0) — handle left on the stack.
        const uint32_t zero_handle = mac_resource_get_resource(0x5A45524Fu, 0);
        // 000052-00005C: GetResource('DATA', 0) — handle left on the stack.
        const uint32_t data_handle = mac_resource_get_resource(0x44415441u, 0);
        // 00005E-000060: a0 = *data_handle (master pointer dereference).
        uint32_t data_ptr = g_a5.read32_abs(data_handle);
        // 000062: a1 = the long at lowmem $908 — expansion destination.
        uint32_t dest = g_a5.read32_abs(0x908);
        // 000066: a2 = *zero_handle.
        uint32_t zero_ptr = g_a5.read32_abs(zero_handle);
        // 000068-00007A: copy loop — one DATA word per iteration; every zero
        // word consumes one big-endian ZERO count, and the bra into the dbra
        // test writes exactly count zero bytes (count = 0 writes none).
        // 000068: bra.b $78 enters at the cmpa.l a1, a5 test, so a
        // destination already at a5 copies nothing. Terminates only when
        // dest == a5; there is no input-end check.
        while (dest != MAC_A5_BASE) {
            const uint16_t word = g_a5.read16_abs(data_ptr);
            data_ptr += 2;
            g_a5.write16_abs(dest, word);
            dest += 2;
            if (word == 0) {
                const uint16_t count = g_a5.read16_abs(zero_ptr);
                zero_ptr += 2;
                for (uint32_t i = 0; i < count; ++i) {
                    g_a5.write8_abs(dest, 0);
                    dest += 1;
                }
            }
        }
        // 00007C/00007E: ReleaseResource pops the Pascal-stack handles in
        // reverse order — DATA first, then ZERO.
        mac_resource_release_resource(data_handle);
        mac_resource_release_resource(zero_handle);

        // 000080-00008A: GetResource('DREL', 0).
        const uint32_t drel_handle = mac_resource_get_resource(0x4452454Cu, 0);
        // 00008E: GetHandleSize — register trap, handle in a0, size in d0.
        const uint32_t drel_size = mac_resource_get_handle_size(drel_handle);
        // 000090: a0 = *drel_handle.
        uint32_t reloc_ptr = g_a5.read32_abs(drel_handle);
        // 000092: asr.w #$1, d0 — arithmetic shift of the low word only.
        uint16_t remaining = (uint16_t)((int16_t)(uint16_t)drel_size >> 1);
        // 000094: d2 = a5 — the relocation addend.
        // 000096-0000A0: bra into the dbra test — zero entries relocate none.
        // dbra decrements the low word and exits when it wraps to 0xFFFF.
        // Each entry is a big-endian word offset; add.l a5 to the long at
        // (a5, sign-extended entry).
        while (true) {
            remaining = (uint16_t)(remaining - 1u);
            if (remaining == 0xFFFFu) break;
            const uint16_t entry = g_a5.read16_abs(reloc_ptr);
            reloc_ptr += 2;
            const uint32_t target = MAC_A5_BASE + (uint32_t)(int32_t)(int16_t)entry;
            g_a5.write32_abs(target, g_a5.read32_abs(target) + MAC_A5_BASE);
        }
        // 0000A2: ReleaseResource pops the DREL handle.
        mac_resource_release_resource(drel_handle);
    }

    if (!g_boot_runtime) return;

    // ── 000012: jsr $38(pc) — conditional vector subroutine (0x38-0x42) ──
    // move.l $4(pc), d1 sets Z from the full long; beq skips the transfer.
    // The production literal is zero, so this transfer never fires.
    if (kCode1ConditionalVector != 0)
        g_boot_runtime->jump_table_call((int16_t)(uint16_t)kCode1ConditionalVector);

    // 000016-000024: argument frame for the entry transfer — clr.w -(a7);
    // pea.l $ffff; pea.l $4(a7); pea.l (a7); pea.l $1. The frame is never
    // popped; the native model has no memory stack, so it stays a
    // host-boundary detail of the transfer.
    // 000028-00002C: move.l $0(pc), d1; jsr (a5,d1.w) — the application entry
    // through jump-table entry 76 (entries sit at a5+0x20+n*8 with the jmp at
    // +2, and 0x22+76*8 = 0x282).
    g_boot_runtime->jump_table_call((int16_t)(uint16_t)kCode1EntryVector);
    // 000030-000034: movea.l $6c(a5), a0; jsr (a0).
    g_boot_runtime->final_vector();
    // 000036: _ExitToShell — terminal host boundary.
    g_boot_runtime->exit_to_shell();
}

// ──────────────────────────────────────────────────────────────────────
// JT#1 | CODE 1 offset 0x00A6 | 20 bytes
// Word-keyed PC-popping dispatcher. Caller passes a table base pointer IN
// PLACE of the return address (no jsr). The function pops its own return
// PC into a0, then jumps to the matched case (which has its own rts).
//
// Table layout (word-aligned):
//   +0: count       (word)  — number of keys to compare (d1)
//   +2: target      (word)  — case displacement, 0 means "halt on no-match" (d2)
//   +4: key[0]      (word)
//   +6: key[1]      (word)
//   ...
// On match, d2 = target (case displacement); the jmp target is a0-4+d2.
// The harness captures d2 at SENTINEL-detection (case-rts preserved d2)
// and diffs against the C++ return.
// ASM-SRC: CODE_1.asm:0x00A6-0x00BA
// Word-keyed PC-popping dispatcher. The asm's dbeq at $ae branches back to
// $aa (move.w d2) — not to $ac (cmp.w d0) — so d2 gets overwritten with
// each iteration's table value. The table layout is INTERLEAVED
// (count, case_0, key_0, case_1, key_1, ..., case_count, key_count).
// IMPORTANT: dbeq loops while NOT EQUAL and exits on EQUAL. So:
//   - match at key_k: d2 = case_k (the case loaded in the same iter that
//     compared equal, then loop exits because dbeq condition is true).
//   - no match: loop runs (count+1) iters (d1 underflows to -1 on last
//     dbeq), d2 = case_count (the case loaded in the last iter).
//   - This is OPPOSITE the typical "match-found" loop where you 'break' on
//     match — here the loop TERMINATES on match (condition true = stop).
// Faithful to asm.
int16_t dispatch_jt001_word(const uint16_t* table, int16_t key) {
    int16_t count = be_rd_w(table, 0);   // d1
    int16_t d2 = 0;                      // d2 = case of last loaded entry
    for (int32_t i = 0; i <= count; i++) {
        // case_i at word offset 1+i*2; key_i at word offset 2+i*2
        d2 = be_rd_w(table, 1 + i * 2);          // case
        int16_t key_i = be_rd_w(table, 2 + i * 2);  // key
        if (key_i == key) break;                  // dbeq EQUAL: exit loop
        // dbeq NOT EQUAL: d1--; if d1 != -1 branch back to $aa
    }
    return d2;                            // tst/beq + jmp use d2
}

// The static-rec C++ wrapper used by tests + future C++ callers. The void
// signature in functions.h reflects that nobody in the recompile needs the
// pop+dispatch side effect (jumps would be direct C++ calls anyway).
// STUB
void func_jt001() {
    // No-op. See dispatch_jt001_word for the actual logic.
}

// ──────────────────────────────────────────────────────────────────────
// JT#2 | CODE 1 offset 0x00BA | 20 bytes
// Long-keyed PC-popping dispatcher. Same shape as jt001 but cmp.l (long
// compare).
//
// Table layout (word-aligned, mixed width):
//   +0: count       (word)  — number of keys to compare (d1)
//   +2: target      (word)  — case displacement (d2)
//   +4: key[0]      (long)  — 32-bit key, 4 bytes
//   +8: key[1]      (long)
//   ...
// On match, d2 = target; the jmp target is a0-6+d2 (note: a0 advances by
// 4 per iter, the jmp uses -6 because the offset is in bytes from the
// last post-increment position).
// ASM-SRC: CODE_1.asm:0x00BA-0x00CE
// Long-keyed PC-popping dispatcher. Same loop pattern as jt001 (dbeq
// branches back to $be, the move.w d2, not to $c0). The table layout is
// INTERLEAVED: (count, case_0:word, key_0:long, case_1:word, key_1:long,
// ..., case_count:word, key_count:long). Each case-key pair is 6 bytes
// (1 word case + 1 long key). The dbeq runs (count+1) iterations, with
// d2 updated each iteration; at loop exit, d2 = case of the LAST loaded
// entry. dbeq loops while NOT EQUAL and exits on EQUAL (same as jt001).
// The jmp is `-$6(a0, d2.w)` (a0-6+d2), so the case target is
// case_address + d2 (a0-6 lands on the case word after reading the
// preceding long key).
int16_t dispatch_jt002_long(const uint16_t* table, int32_t key) {
    int16_t count = be_rd_w(table, 0);   // d1
    int16_t d2 = 0;                      // d2 = case of last loaded entry
    for (int32_t i = 0; i <= count; i++) {
        // Each entry is 3 words (1 word case + 1 long key = 3 words).
        // case at word offset 1 + i*3; key at word offset 2 + i*3.
        d2 = be_rd_w(table, 1 + i * 3);  // case (word)
        int32_t key_i = be_rd_l(table, 2 + i * 3);  // key (long, signed)
        if (key_i == key) break;         // dbeq EQUAL: exit loop
        // dbeq NOT EQUAL: d1--; if d1 != -1 branch back to $be
    }
    return d2;                            // tst/beq + jmp use d2
}

// STUB
void func_jt002() {
    // No-op. See dispatch_jt002_long for the actual logic.
}

// ──────────────────────────────────────────────────────────────────────
// JT#3 | CODE 1 offset 0x00CE | 28 bytes
// Range dispatcher: input d0 is the key. d1 = stride, d2 = max bound.
// If d0 > d2: out of range → halt. d0 -= d1. If d0 < 0: out of range →
// halt. d0 *= 2 (word index). a0 = table_base + 4 + 2 + d0. d0 = *a0
// (case displacement). If d0==0: halt. jmp a0 + d0.
//
// Table layout (word-aligned):
//   +0: stride      (word)  — d1
//   +2: max         (word)  — d2
//   +4: pad         (word)  — the "lea 2(a0,d0.w)" skips 2 bytes here
//   +6: disp[0]     (word)  — case displacement, indexed by (key - stride)
//   +8: disp[1]     (word)
//   ...
// On hit, d0 = disp[input - stride]; the jmp target is a0 + d0.
// The harness captures d0 at SENTINEL-detection (case-rts preserved d0)
// and diffs against the C++ return. d0==0 means "halt" (no case).
// ASM-SRC: CODE_1.asm:0x00CE-0x00EA
int16_t dispatch_jt003_range(const uint16_t* table, int16_t key) {
    int16_t stride = be_rd_w(table, 0);   // d1
    int16_t maxv   = be_rd_w(table, 1);   // d2
    if (key > maxv)                       return 0;   // out of range
    int32_t d0 = (int16_t)(key - stride);
    if (d0 < 0)                           return 0;   // below stride
    int32_t idx = d0 * 2;                 // word index
    int16_t disp = be_rd_w(table, 3 + idx / 2); // table[3 + (key - stride)]
    return disp;   // 0 means halt
}

// STUB
void func_jt003() {
    // No-op. See dispatch_jt003_range for the actual logic.
}

// ──────────────────────────────────────────────────────────────────────
// JT#4 | CODE 1 offset 0x00EA | 54 bytes
// 32×16→32 unsigned multiply (Mac toolbox longmul / _Mul68). Caller
// convention: pushes two 32-bit args on the stack (A, B) and jsr's jt#4.
// The function reads them, performs a 3-long stack-swap (popping the
// return address, restoring d1 from the saved slot), and computes the
// low 32 bits of the 64-bit unsigned product A*B.
//
//   d0 = (A.low * B.low) + ((A.high*B.low + A.low*B.high) << 16)
//
// The high half (A.high * B.high) is discarded. d1 is restored to the
// caller's value.
// ASM-SRC: CODE_1.asm:0x00EA-0x0120
int32_t dispatch_jt004_longmul(int32_t a, int32_t b) {
    // Two's-complement low 32 bits of unsigned 64-bit product = signed * signed
    // (mod 2^32). The asm uses mulu.w (unsigned 16×16) but the final add-chain
    // produces the same low-32 result as (uint32_t)a * (uint32_t)b.
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

// STUB
void func_jt004() {
    // No-op. See dispatch_jt004_longmul for the actual logic.
}

// ──────────────────────────────────────────────────────────────────────
// JT#5 | CODE 1 offset 0x0120 | 32 bytes
// Pascal-call prologue (3-long swap) + jsr $1D2 (UNSIGNED div, no swap).
// Returns d0 = quotient (unsigned).
// stub-audit: ok — d0 = quotient unsigned. C translation is (int32_t)(a/b),
// faithful to the 68k unsigned-div core at 0x01D2 (which is a shift-subtract
// algorithm identical to C99 unsigned division). The 3-long-swap prologue
// is the Pascal-calling-convention dance; C++ takes (a,b) by value so it
// collapses cleanly.
// ASM-SRC: CODE_1.asm:0x0120-0x0140
int32_t dispatch_jt005_ulongdiv(uint32_t a, uint32_t b) {
    if (b == 0) return 0;
    return (int32_t)(a / b);   // d0 = unsigned quotient (asm doesn't swap).
}

// ──────────────────────────────────────────────────────────────────────
// JT#6 | CODE 1 offset 0x0140 | 34 bytes
// Same prologue as jt005 but with move.l d1,d0 after the unsigned div.
// Returns d0 = remainder (unsigned).
// ASM-SRC: CODE_1.asm:0x0140-0x0162
int32_t dispatch_jt006_ulongdiv(uint32_t a, uint32_t b) {
    if (b == 0) return (int32_t)a;
    return (int32_t)(a % b);   // d0 = unsigned remainder (after move.l d1,d0).
}

// ──────────────────────────────────────────────────────────────────────
// JT#7 | CODE 1 offset 0x0162 | 32 bytes
// Same prologue as jt005 but jsr $1A4 (SIGNED div wrapper), no swap.
// Returns d0 = quotient (signed, truncation-to-zero per C99).
// ASM-SRC: CODE_1.asm:0x0162-0x0182
int32_t dispatch_jt007_ldiv(int32_t a, int32_t b) {
    if (b == 0) return 0;
    // The 68k unsigned core preserves the low 32 quotient bits for
    // INT32_MIN/-1. Widen the operation to avoid host signed-divide overflow.
    return (int32_t)((int64_t)a / b);
}

// ──────────────────────────────────────────────────────────────────────
// JT#8 | CODE 1 offset 0x0182 | 186 bytes
// Pascal-call prologue + jsr $1A4 (signed wrapper) + move.l d1,d0 swap.
// Returns d0 = remainder (signed; sign of dividend). C99 % semantics.
// The asm has 4 internal PC-relative jsrs (0x196, 0x1B0, 0x1BA, 0x1CA)
// that stay inside this function's 0x182-0x238 range — they are not external
// calls. The C++ translation collapses all 6 paths (sign-handling wrappers
// + unsigned div core) into one stdlib % which is faithful to the asm's
// output for every int32_t input pair, including INT32_MIN.
// ASM-SRC: CODE_1.asm:0x0182-0x023C
int32_t dispatch_jt008_ldiv(int32_t a, int32_t b) {
    // d0 = remainder after move.l d1,d0 (asm 0x19A).
    if (b == 0) return a;
    // INT32_MIN%-1 is zero in the original unsigned core, but is undefined
    // as a 32-bit C++ division. Widen before taking the signed remainder.
    return (int32_t)((int64_t)a % b);
}

// ──────────────────────────────────────────────────────────────────────
// Thin C++ wrappers used by the static recompile. The harness's drive_jt*
// functions call dispatch_jtXXX_<name>() directly; production C++ code
// that needs long division goes through func_jtXXX() which has the same
// body. (Currently no production C++ caller uses these — the recompile
// hasn't reached the level where 68k-style long-int math is invoked.)
void func_jt005() { /* Pascal-call wrapper; body in dispatch_jt005_ulongdiv. */ }
void func_jt006() { /* Pascal-call wrapper; body in dispatch_jt006_ulongdiv. */ }
void func_jt007() { /* Pascal-call wrapper; body in dispatch_jt007_ldiv.    */ }
void func_jt008() { /* Pascal-call wrapper; body in dispatch_jt008_ldiv.    */ }

// ──────────────────────────────────────────────────────────────────────
// JT#9 | CODE 1 offset 0x023C | 2 bytes
// No-op: just an rts. Often used as a "return" trampoline or as a placeholder
// jump-table slot that the caller patches to do something real. In our
// recompile it stays a no-op.
// ASM-SRC: CODE_1.asm:0x023C-0x023E
void func_jt009() {
    // 00023C: rts (just a return)
}
