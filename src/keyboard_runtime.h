#pragma once
#include <cstdint>

// Diagnostic scancode-state source; event delivery/layout parity is unproved.
extern const uint8_t* (*g_keyboard_state_source)(int* count);
// Capture GetKeys directly into the original sixteen A5 bytes.
void Mac_CaptureGameplayKeyMap();
