#pragma once
#include <cstdint>

// SANE numeric-package host boundary (Pack4/A9EB). The package implements
// IEEE arithmetic for the host system; the translation supplies exact input
// byte records and consumes exact output byte records. Numeric ownership
// stays outside the static game-logic contract.
struct SaneRuntime {
    // Performs one declared package operation. `source` carries the input
    // operand bytes for two-operand selectors and is empty for the in-place
    // truncation selector 0x0016. `destination` carries the prior bytes for
    // in-place operations and receives the exact result bytes. Returns false
    // when the host rejects the operands.
    bool (*pack4)(uint16_t selector, const uint8_t* source, unsigned source_width,
                  uint8_t* destination, unsigned destination_width);
};
extern const SaneRuntime* g_sane_runtime;

bool mac_sane_pack4(uint16_t selector, const uint8_t* source, unsigned source_width,
                    uint8_t* destination, unsigned destination_width);
