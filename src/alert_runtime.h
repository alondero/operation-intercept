#pragma once
#include <cstdint>

// Alert/dialog host boundary. Cursor visibility, param-text substitution,
// modal alert presentation, and the user's button response stay outside the
// static game-logic contract; exact ordered arguments are original logic.
struct AlertRuntime {
    void (*show_cursor)();
    void (*hide_cursor)();
    void (*param_text)(uint32_t param0, uint32_t param1, uint32_t param2, uint32_t param3);
    uint16_t (*alert)(uint16_t alert_id, uint32_t filter_proc);
};
extern const AlertRuntime* g_alert_runtime;

void mac_show_cursor();
void mac_hide_cursor();
void mac_param_text(uint32_t param0, uint32_t param1, uint32_t param2, uint32_t param3);
uint16_t mac_alert(uint16_t alert_id, uint32_t filter_proc);
