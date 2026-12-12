#pragma once
#include <cstdint>
#include <span>

// Explicit, diagnostic Toolbox contract. All addresses name stable big-endian
// Macintosh records. A result describes the trap return, never a host pointer.
// Logical arguments follow the Toolbox API order; OS register arguments are
// named in docs/startup-runtime-contract.md. No default provider is installed.
struct StartupTrapResult {
    uint32_t value = 0;
    uint32_t auxiliary = 0;
    int16_t error = 0;
};
struct StartupRuntime {
    uint32_t stack_top;
    uint32_t code4_base; // owner of the original SANE constants at +0x152/+0x154
    uint8_t* (*map_record)(uint32_t address, uint32_t size);
    StartupTrapResult (*toolbox)(uint16_t opcode, std::span<const uint32_t> arguments);
    // Stop at an original unresolved error/warning callee, without simulating
    // its dialog or claiming that it returns. entry is a CODE 5 offset.
    void (*error_boundary)(uint32_t entry, uint32_t pascal_string);
    // Optional read-only evidence observer at original controller boundaries.
    void (*checkpoint)(uint32_t code5_offset)=nullptr;
    // Original application-orchestration callee boundaries. Production wiring
    // may compose the translated callees; differential drives may record them.
    void (*startup_controller)()=nullptr;
    void (*game_loop)()=nullptr;
};
extern const StartupRuntime* g_startup_runtime;
