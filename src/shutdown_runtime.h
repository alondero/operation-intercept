#pragma once
#include <cstdint>

// Shutdown orchestration boundary. The Toolbox operations are host services;
// the named callee operations are independently classified or separately
// inventoried game rows. A runtime may compose the real translations in
// production or record exact ordered boundaries in the differential harness.
struct ShutdownRuntime {
    void (*quiet_sound)(uint32_t channel);
    void (*close_window)(uint32_t window);
    void (*close_colour_port)(uint32_t port);
    void (*close_mono_port)(uint32_t port);
    void (*release_pictures)();
    void (*persist_preferences)();
    void (*persist_high_scores)();
    void (*restore_regions)();
    void (*restore_display)();
    void (*set_cursor)(uint32_t cursor_record);
    void (*show_cursor)();
    void (*cleanup_sound_resources)();
    void (*flush_events)(uint32_t event_mask);
    void (*remove_vbl_task)();
    // Terminal host boundary. This callback must not return in production.
    void (*exit_to_shell)();
};
extern const ShutdownRuntime* g_shutdown_runtime;
