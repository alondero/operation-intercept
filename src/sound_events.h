#pragma once

#include <cstdint>

struct MacSoundCommand {
    uint16_t command;
    uint16_t parameter1;
    uint32_t parameter2;
};

struct SoundChannelResult {
    int16_t error;
    bool writes_channel;
    uint32_t channel;
};

// Mac pointers remain numeric. These contracts are used by CODE 5
// 0x0088/0x00B4/0x00E0/0x019C; the host queue, completion callback and PCM output remain unverified.
struct SoundRuntime {
    int16_t (*dispose_channel)(uint32_t channel, bool quiet_now);
    SoundChannelResult (*new_channel)(uint32_t channel_slot, int16_t synth,
                                      uint32_t init, uint32_t callback);
    int16_t (*play)(uint32_t channel, uint32_t resource_handle, bool asynchronous);
    int16_t (*do_command)(uint32_t channel, uint32_t command_address,
                         const MacSoundCommand& command, bool no_wait);
    int16_t (*do_immediate)(uint32_t channel, const MacSoundCommand& command);
};

extern const SoundRuntime* g_sound_runtime;
