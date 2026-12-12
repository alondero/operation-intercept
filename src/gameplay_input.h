#pragma once

#include <PommeTypes.h>
#include <cstdint>

// The three input traps used by CODE_8 0x22A2. The oracle supplies the same
// local Point and button state to each side; host mapping remains diagnostic.
struct GameplayInputTraps {
    bool (*button)();
    void (*set_port)(uint32_t mac_port);
    uint32_t (*get_port)();
    Point (*get_mouse)();
};
extern const GameplayInputTraps* g_gameplay_input_traps;
bool Mac_GameplayButton();
void Mac_GameplaySetPort(uint32_t mac_port);
uint32_t Mac_GameplayGetPort();
Point Mac_GameplayGetMouse();
