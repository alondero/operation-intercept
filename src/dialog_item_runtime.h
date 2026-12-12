#pragma once
#include <cstdint>

// Narrow Dialog Manager item host boundary. Dialog records and item storage
// remain host concerns; the caller-visible arguments and copied item type /
// rectangle are part of the translated contract. A user-item procedure is a
// symbolic static-recompilation token rather than a Macintosh memory handle.
struct DialogItemRect {
    uint16_t top;
    uint16_t left;
    uint16_t bottom;
    uint16_t right;
};
struct DialogItemState {
    uint16_t type;
    uint32_t handle;
    DialogItemRect rect;
};
struct DialogItemRuntime {
    void (*get_ditem)(uint32_t dialog, uint16_t item, DialogItemState* out);
    void (*set_ditem)(uint32_t dialog, uint16_t item, uint16_t type,
                      uint32_t item_handle, const DialogItemRect* rect);
};
extern const DialogItemRuntime* g_dialog_item_runtime;

// Symbolic user-item procedure tokens. 1 is the jump-table procedure at
// A5+0x1F2, which dispatches to the CODE 5 0x33BE dialog backdrop routine.
inline constexpr uint32_t kDialogBackdropUserItem = 1;
