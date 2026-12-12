// seg7.cpp — CODE 7 implementation
// Operation Intercept static recompilation
//
// 4 functions (2,880 bytes of original 68k code)
// Original movement-table setup and allocator, plus diagnostic WAV playback.

#include "functions.h"
#include "globals.h"
#include "resources.h"
#include "execution_profile.h"

// Mac Toolbox shims via Pomme
#include <Pomme.h>

// Audio support (optional)
#if HAVE_SDL2_MIXER
#include <SDL.h>
#include <SDL_mixer.h>
#include <unordered_map>
#include <string>

static bool g_audio_initialized = false;
static std::unordered_map<uint16_t, Mix_Chunk*> g_sound_cache;

// Channel allocation for layered sounds:
// ch0 = ambient/engine (looped), ch1-3 = projectile sounds (interruptible),
// ch4-5 = explosions/hits, ch6 = UI/menu beeps, ch7 = music/transitions
enum SoundChannel {
    CHANNEL_AMBENT  = 0,   // Looped engine hum
    CHANNEL_PROJECTILE = 1, // Fire / projectile (interrupt new instances)
    CHANNEL_EXPLOSION = 4, // Enemy/ship explosions
    CHANNEL_UI = 6,        // Menu and transition sounds
    CHANNEL_MUSIC = 7      // Background music / level transitions
};

// Map from small Mac sound_id (used at call sites) to WAV filename
// IDs 1-10 are 1-based indices matching snd resource order (4096-4105)
// IDs 4096-4105 are direct resource IDs (for future callers)
static const struct { uint16_t id; const char* file; int volume; int channel; } kSoundMap[] = {
    { 1,    "4096.enemykill.wav",   80, CHANNEL_EXPLOSION },  // Enemy death
    { 2,    "4097.newlevel.wav",    90, CHANNEL_MUSIC     },  // Level complete / transition
    { 3,    "4098.lowfuel.wav",     60, CHANNEL_UI        },  // Warning beep
    { 4,    "4099.pickup.wav",      70, CHANNEL_PROJECTILE }, // Item pickup
    { 5,    "4100.playerkill.wav", 100, CHANNEL_EXPLOSION },  // Player death / game over
    { 6,    "4101.part1.wav",       50, CHANNEL_UI        },  // Ambient / background
    { 7,    "4102.part2.wav",       50, CHANNEL_UI        },  // Ambient / background
    { 8,    "4103.part3.wav",       50, CHANNEL_UI        },  // Ambient / background
    { 9,    "4104.transition.wav",  75, CHANNEL_MUSIC     },  // Menu transition
    { 10,   "4105.Shieldhit.wav",   65, CHANNEL_EXPLOSION },  // Shield hit / impact
    { 4096, "4096.enemykill.wav",   80, CHANNEL_EXPLOSION },
    { 4097, "4097.newlevel.wav",     90, CHANNEL_MUSIC     },
    { 4098, "4098.lowfuel.wav",     60, CHANNEL_UI        },
    { 4099, "4099.pickup.wav",       70, CHANNEL_PROJECTILE },
    { 4100, "4100.playerkill.wav",  100, CHANNEL_EXPLOSION },
    { 4101, "4101.part1.wav",       50, CHANNEL_UI        },
    { 4102, "4102.part2.wav",        50, CHANNEL_UI        },
    { 4103, "4103.part3.wav",       50, CHANNEL_UI        },
    { 4104, "4104.transition.wav",   75, CHANNEL_MUSIC     },
    { 4105, "4105.Shieldhit.wav",    65, CHANNEL_EXPLOSION },
};
#endif

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 7 offset 0x0000 | 28 bytes | link_prologue
// ASM-SRC: CODE_7.asm:0x0-0x1C
// Returns abs(param) in D0. If param < 0, multiplies by -1 (via moveq #$ff +
// muls.w) and writes back to $8(a6); if param >= 0, no-op. Always returns
// d0 = (int16_t)abs(param) (signed sign-extended from the low word).
//
// EDGE: for param = INT16_MIN (0x8000), -param in int16 is still 0x8000 (C
// wraps), and the asm stores moveq #$ff * sign_extend(0x8000) low-word = 0x8000
// — both sides agree on -32768. Covered by tests/asm_diff.cpp drive_seg7_0000.
int16_t func_seg7_0x0000(int16_t param) {
    if (param < 0) param = (int16_t)(-param);
    return param;
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 7 offset 0x001C | 256 bytes | link_prologue
// Toolbox: _SetPtrSize (A11E, 11 calls)
// Used by: JT082_seg7_0x011C
// ASM-SRC: CODE_7.asm:0x001C-0x011C
//
// Per-voice buffer allocator. The A5 array at -0x22C8 holds fixed-size 0x2E
// (46-byte) records, one per sound voice, indexed by the stacked word arg:
//
//   rec+0x00  .b  sample count n   (READ as input; ext.w -> signed)
//   rec+0x01  .b  pad
//   rec+0x02 .. rec+0x2D   11 long pointer slots, stride 4
//
// The asm computes two allocation sizes from n and calls _SetPtrSize 11 times,
// storing each returned pointer (a0) into its slot. Sizes:
//   d5 = 2n + 2   ("wide" slots: +0x12, +0x16, +0x26, +0x2A)
//   d3 = n + 1    ("narrow" slots: the other seven)
// The apparent six different lea bases in the disassembly (-0x22C8, -0x22BE,
// -0x22BA, -0x22A6, -0x22A2, -0x229E) are all the SAME record: they differ by
// exactly the slot offsets (+0x00, +0x0A, +0x0E, +0x22, +0x26, +0x2A), each
// re-derived as `lea base(a5) + 0x2E*index`.
//
// It then runs a clear loop for d4 = 1 .. n (a signed `cmp.w d6,d4 / bge`, so
// n <= 0 skips the loop entirely) zeroing five per-index cells through the
// just-stored pointers, with a2 = 2*d4 as the 16-bit stride:
//   (rec+0x22 ptr)[d4]      .b = 0
//   (rec+0x26 ptr) + 2*d4   .w = 0
//   (rec+0x2A ptr) + 2*d4   .w = 0
//   (rec+0x0A ptr)[d4]      .b = 0
//   (rec+0x0E ptr)[d4]      .b = 0
// Note the last two dereference the SLOT (movea.l (a1),a1) before indexing,
// matching the asm's extra indirection at 0x00FC and 0x0102-0x0106.
//
// stub-audit: ok -- the low line-to-instruction ratio is real compression, not
// an omission: the asm repeats the same `lea/muls/A11E/move.l a0,slot` sequence
// 11 times (55+ instructions) which becomes one table-driven loop here, and the
// 5-store clear loop is unrolled in the asm. Every store in 0x001C-0x011C has a
// C++ counterpart. Verified by drive_seg7_001C (tests/asm_diff.cpp): 11 slot
// probes + a byte-exact scratch-window diff, 0/2000, with three bug injections
// (slot swap, dropped clear, unsigned count) each confirmed RED.
void func_seg7_0x001C(int16_t sound_index) {
    require_diagnostic_path("CODE 7 0x001C (unverified projectile-table allocation runtime)");
    // CODE 7 offset 0x001C | 256 bytes | link_prologue
    //
    // 00001C: link.w  a6, #$fff8     ; 8-byte local frame
    // 000020: movem.l d3-d7/a2-a4, -(a7)
    // 000024: move.w  $8(a6), d4      ; d4 = sound index (1-9)
    // 000028: moveq   #$2e, d0        ; d0 = 46 (stride per sound entry)
    // 00002A: muls.w  d4, d0          ; d0 = 46 * index
    // 00002C: lea.l   -$22c8(a5), a4  ; a4 = base of sound array in A5
    // 000030: add.l   a4, d0          ; a4 = base + 46*index
    // 000032: movea.l d0, a4
    // 000034: move.b  (a4), d6         ; d6 = byte at array[entry] (count?)
    // 000036: ext.w   d6
    // 000038: movea.w d6, a0         ; a0 = sign-extended d6
    // 00003A: lea.l   $2(a0, d6.w), a0 ; a0 = a0 + 2 + d6*2 (compute ptr offset)
    // 00003E: move.l  a0, d5          ; d5 = computed offset
    // 000040: move.l  d5, d0
    // 000042: _SetPtrSize             ; resize handle
    // [... sets handles at $12, $1e, $2, $16, $1a, $6 ...]
    // 0000DC: moveq   #$1, d4         ; d4 = 1 (loop counter)
    // 0000DE: movea.w d4, a2         ; a2 = 1
    // 0000E0: adda.l  a2, a2         ; a2 = 2 (stride for clear loop)
    // [... clears bytes at computed offsets while d4 <= d6 ...]

    // 0x0024: move.w $8(a6), d4  — the index is used ONLY as a word multiplier
    // below; the asm does not range-check it, so neither do we.
    const int16_t d4_index = sound_index;

    // 0x0028-0x0032: d0 = 0x2E * d4 (muls.w — SIGNED 16x16 -> 32) then
    // a4 = lea(-0x22C8) + d0.  The record base is an A5 displacement.
    const int32_t rec = -0x22C8 + (int32_t)0x2E * (int32_t)d4_index;

    // 0x0034-0x0036: move.b (a4), d6 / ext.w d6  — SIGNED sample count.
    const int16_t n = (int16_t)(int8_t)g_a5.read8(rec);

    // 0x0038-0x003E: movea.w d6,a0 / lea $2(a0,d6.w),a0 / move.l a0,d5
    //   a0 = sign_extend(n); a0 = a0 + 2 + n  =>  d5 = 2n + 2
    // Note: for n <= 0 (negative-after-ext.w or zero), 2n+2 and n+1 may be
    // non-positive; mac_setptrsize_alloc clamps to >= 1 byte, matching the
    // real _SetPtrSize which never hands out a zero-length block either.
    const int32_t d5_wide = 2 * (int32_t)n + 2;
    // 0x0048-0x004C: d3 = d6 + 1 (addq.w then ext.l) => n + 1
    const int32_t d3_narrow = (int32_t)n + 1;

    // The 11 _SetPtrSize calls, in asm order. Each stores a0 into a slot of
    // the SAME 0x2E record. Slot/size pairs cited to their asm offsets:
    //   0x0042 A11E d5 -> 0x0044 move.l a0,$12(a4)
    //   0x0050 A11E d3 -> 0x0052 move.l a0,$1e(a4)
    //   0x0064 A11E d3 -> 0x0066 move.l a0,(a3)        [a3 = rec+0x0A]
    //   0x006A A11E d3 -> 0x006C move.l a0,$2(a4)
    //   0x0072 A11E d5 -> 0x0074 move.l a0,$16(a4)
    //   0x007A A11E d3 -> 0x007C move.l a0,$1a(a4)
    //   0x0090 A11E d3 -> 0x0096 move.l a0,(a1)        [a1 = rec+0x0E]
    //   0x009A A11E d3 -> 0x009C move.l a0,$6(a4)
    //   0x00AE A11E d3 -> 0x00B0 move.l a0,(a4)        [a4 = rec+0x22]
    //   0x00BE A11E d5 -> 0x00C2 move.l a0,(a1)        [a1 = rec+0x26]
    //   0x00D4 A11E d5 -> 0x00DA move.l a0,(a1)        [a1 = rec+0x2A]
    struct Alloc { int32_t slot; int32_t size; };
    const Alloc kAllocs[11] = {
        {0x12, d5_wide}, {0x1E, d3_narrow}, {0x0A, d3_narrow}, {0x02, d3_narrow},
        {0x16, d5_wide}, {0x1A, d3_narrow}, {0x0E, d3_narrow}, {0x06, d3_narrow},
        {0x22, d3_narrow}, {0x26, d5_wide}, {0x2A, d5_wide},
    };
    for (const Alloc& a : kAllocs) {
        g_a5.write32(rec + a.slot, mac_setptrsize_alloc(a.size));
    }

    // 0x00DC-0x0112: clear loop. d4 = 1; a2 = 2*d4; runs while d6 >= d4
    // (cmp.w d4,d6 / bge.b — SIGNED), so n <= 0 performs zero iterations.
    for (int16_t i = 1; i <= n; ++i) {
        const uint16_t a2 = (uint16_t)(2 * i);          // 16-bit stride
        // 0x00E4-0x00E6: movea.l (a4),a0 / clr.b (a0,d4.w)   [a4 = rec+0x22]
        g_a5.write8_abs(g_a5.read32(rec + 0x22) + i, 0);
        // 0x00EA-0x00F0: movea.l d7,a0 / adda.l (a0),a1 / clr.w (a1)
        //   d7 held rec+0x26, so this adds the STORED POINTER to a2.
        g_a5.write16_abs(g_a5.read32(rec + 0x26) + a2, 0);
        // 0x00F2-0x00FA: same shape via -$8(a6) = rec+0x2A
        g_a5.write16_abs(g_a5.read32(rec + 0x2A) + a2, 0);
        // 0x00FC-0x00FE: movea.l (a3),a1 / clr.b (a1,d4.w)   [a3 = rec+0x0A]
        g_a5.write8_abs(g_a5.read32(rec + 0x0A) + i, 0);
        // 0x0102-0x0108: movea.l -$4(a6),a1 / movea.l (a1),a1 / clr.b (a1,d4.w)
        //   -$4(a6) held rec+0x0E, and the EXTRA deref reads the slot.
        g_a5.write8_abs(g_a5.read32(rec + 0x0E) + i, 0);
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#82 | CODE 7 offset 0x011C | movement-table initializer, no arguments.
// ASM-SRC: CODE_7.asm:0x011C-0x0B3E
// The original fills sixteen projectile motion records and their heap arrays.
// Static write data is generated from byte-checked original instructions.
// stub-audit: ok -- all initializer writes live in generated projectile_tables.inc.
// Allocation still uses the diagnostic scratch surrogate; authentic entry
// rejects before any table write or allocation.
void func_jt082() {
    require_diagnostic_path("JT082 (unverified projectile-table allocation runtime)");
#include "projectile_tables.inc"
}

// FABRICATION: F-32 -- legacy guessed WAV/channel mapping, diagnostic only.
// Explicit diagnostic helper; this is not original JT082 behavior.
void Mac_PlayDiagnosticSound(uint16_t sound_id) {
    require_diagnostic_path("diagnostic WAV playback (fabricated sound mapping)");
#if HAVE_SDL2_MIXER
    if (!g_audio_initialized) {
        if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 1024) < 0) {
            SDL_Log("Mix_OpenAudio: %s", Mix_GetError());
            return;
        }
        // Allocate 8 channels with priority assignment
        Mix_AllocateChannels(8);
        g_audio_initialized = true;
    }

    // Load from cache or disk
    Mix_Chunk* chunk = nullptr;
    auto it = g_sound_cache.find(sound_id);
    if (it != g_sound_cache.end()) {
        chunk = it->second;
    } else {
        for (auto& e : kSoundMap) {
            if (e.id == sound_id) {
                std::string path = std::string("assets/audio/") + e.file;
                chunk = Mix_LoadWAV(path.c_str());
                if (chunk) {
                    g_sound_cache[sound_id] = chunk;
                    // Pre-set volume for this chunk
                    Mix_VolumeChunk(chunk, e.volume);
                } else {
                    SDL_Log("Mix_LoadWAV(%s): %s", path.c_str(), Mix_GetError());
                }
                break;
            }
        }
        if (!chunk) { SDL_Log("Mac_PlayDiagnosticSound: unknown sound_id=%u", sound_id); return; }
    }

    // Look up channel assignment for this sound
    int channel = -1; // -1 = first free unreserved
    for (auto& e : kSoundMap) {
        if (e.id == sound_id) { channel = e.channel; break; }
    }

    if (Mix_PlayChannel(channel, chunk, 0) < 0)
        SDL_Log("Mix_PlayChannel: %s", Mix_GetError());
#else
    (void)sound_id;  // Unused if SDL_mixer is not available
#endif
}

// ──────────────────────────────────────────────────────────────────────
// Audio shutdown (cleanup)
// PLATFORM-ADAPT: audio teardown -- release SDL_mixer resources on native shutdown
void Audio_Shutdown() {
#if HAVE_SDL2_MIXER
    for (auto& [id, chunk] : g_sound_cache) Mix_FreeChunk(chunk);
    g_sound_cache.clear();
    if (g_audio_initialized) { Mix_CloseAudio(); g_audio_initialized = false; }
#endif
}

// ──────────────────────────────────────────────────────────────────────
// JT#81 | CODE 7 offset 0x0B3E | 2 bytes
// ASM-SRC: CODE_7.asm:0x0B3E-0x0B40
void func_jt081() {
    // Terminal stub — just rts, nothing to do in static recompilation
    (void)g_a5;
}
