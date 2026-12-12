#pragma once
#include <cstdint>

// QuickDraw port-lifecycle host boundary. Ports are 32-bit Macintosh tokens;
// ownership of the port, its regions, and teardown heap memory remains outside
// the static game-logic contract.
struct PortRuntime {
    void (*close_port)(uint32_t port);
    void (*dispose_pointer)(uint32_t pointer);
};
extern const PortRuntime* g_port_runtime;
