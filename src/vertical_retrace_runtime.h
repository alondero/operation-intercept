#pragma once
#include <cstdint>

// Narrow Vertical Retrace Manager host boundary. Queue ownership, periodic
// callback execution, slot hardware, and result handling remain host concerns.
// Installation choice, task-record identity, and slot argument are translated.
struct VerticalRetraceRuntime {
    void (*slot_vinstall)(uint32_t task_record, uint16_t slot);
    void (*vinstall)(uint32_t task_record);
};
extern const VerticalRetraceRuntime* g_vertical_retrace_runtime;
