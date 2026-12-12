#pragma once
#include <cstdint>

// PLATFORM-ADAPT: bootstrap loader transition host boundary.
// The original startup bootstrap (CODE_1 0x0008, func_jt000) transfers control
// through dynamic jump-table vectors (jsr (a5,d1.w) and jsr through the long
// at $6c(a5)). In the static recompilation those vectors have no literal
// memory image; the exact transition points, their A5 offsets and their
// ordering are the contract, verified through the asm-diff harness.
// Ownership of the vector targets stays with the host.
struct BootRuntime {
    // jsr (a5,d1.w) — jump-table transfer at the sign-extended word offset
    // d1.w. Production fires exactly once, at a5+0x282 (jump-table entry 76,
    // the application entry).
    void (*jump_table_call)(int16_t a5_offset);
    // jsr through the long at $6c(a5) — final vector transition.
    void (*final_vector)();
    // _ExitToShell — terminal host boundary; never returns in production.
    void (*exit_to_shell)();
};
extern const BootRuntime* g_boot_runtime;
