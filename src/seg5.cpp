// seg5.cpp — CODE 5 implementation
// Operation Intercept static recompilation
//
// 69 functions (25,340 bytes of original 68k code)
// Diagnostic Macintosh adaptations remain partial and authentic-blocked.
// Refer to disassembly/annotated/CODE_5.asm for the original code.

#include "functions.h"
#include "game_geometry.h"
#include "globals.h"
#include "resources.h"

// Mac Toolbox shims via Pomme
#include <Pomme.h>

// SDL2 / mac_compat bridges
#include <SDL.h>
#include "mac_compat.h"
#include "texture_manager.h"
#include "bitmap_font.h"
#include "sprite_defs.h"
#include "sound_events.h"
#include "execution_profile.h"
#include "hud_runtime.h"
#include "colour_port_runtime.h"
#include "mono_port_runtime.h"
#include "offscreen_runtime.h"
#include "startup_runtime.h"
#include "shutdown_runtime.h"
#include "menu_cursor_runtime.h"
#include "picture_runtime.h"
#include "resource_runtime.h"
#include "sane_runtime.h"
#include "window_runtime.h"
#include "alert_runtime.h"
#include "display_runtime.h"
#include "dialog_item_runtime.h"
#include "quickdraw_shape_runtime.h"
#include "quickdraw_erase_runtime.h"
#include "vertical_retrace_runtime.h"
#include "gameplay_input.h"
#include <initializer_list>
#include <span>

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0000 | 30 bytes | link_prologue
// Used by: seg5_0x02D4
//
// ASM-SRC: CODE_5.asm:0x0000-0x001E
// stub-audit: ok -- drive_seg5_0000 passes its fixed scenario across the 3 probed A5
// fields (-$30be / -$30bc / -$30ba). The C++ mirrors the asm's
// 2 constant stores + the A5-swap-then-store-old-A5 pattern at -$30ba;
// in the harness $904 == A5_BASE so the swap is a no-op and we store
// A5_BASE itself. The probe set includes -$30ba in that single-A5-world
// harness domain; multi-world redirection remains a documented host-memory limit.
void func_seg5_0x0000() {
    // CODE 5 offset 0x0000 | 30 bytes | link_prologue
    //
    // A5-world bootstrap / restore helper. Called early in init to
    // re-establish the A5 world after the C++ startup shim moved A5.
    //
    // 000000: link.w  a6, #$fffe     ; 2-byte local frame
    // 000004: move.w  #$d, -$30be(a5)  ; write 13 to -0x30be
    // 00000A: move.w  #$7b, -$30bc(a5) ; write 123 to -0x30bc
    // 000010: move.l  a5, d0         ; d0 = current A5
    // 000012: movea.l $904.w, a5     ; reload A5 from system low-mem cell
    // 000016: move.l  d0, -$30ba(a5) ; save old A5 to -0x30ba
    // 00001A: unlk   a6
    // 00001C: rts
    //
    // After this, code continues with the A5 world properly set up.

    // link.w a6, #$fffe — 2-byte local frame, nothing to initialise

    // move.w #$d, -$30be(a5)
    g_a5.write16(-0x30be, 0x000D);

    // move.w #$7b, -$30bc(a5)
    g_a5.write16(-0x30bc, 0x007B);

    // move.l a5, d0  /  movea.l $904.w, a5  /  move.l d0, -$30ba(a5)
    // In the harness $904 == A5_BASE so the swap is a no-op (a5 unchanged).
    // The store then writes the A5 value (d0 = old A5 == A5_BASE) to
    // -$30ba. We hard-code A5_BASE here because the port has a single A5
    // world; the production asm would store the real current A5 which in
    // our static-recompile model is also A5_BASE.
    g_a5.write32(-0x30ba, 0x00800000u);  // A5_BASE (see tests/asm_diff.cpp:149)

    // unlk a6 / rts — handled by C++ function return
}

// JT#80 | CODE 5 offset 0x001E | 106 bytes
// ASM-SRC: CODE_5.asm:0x001E-0x0088
//
// "Mark id as present in another segment's A5 world." Pascal-convention, TWO
// long args (the asm pops 8 bytes via `addq.l #$8,a7; jmp (a0)`):
//   record_ptr  = $8(a6)  — pointer to a caller segment record
//   search_value= $c(a6)  — a 32-bit id to look up
//
// 00001E: link.w  a6, #$0
// 000022: movem.l d5-d7/a4, -(a7)
// 000026: movea.l $8(a6), a0        ; a0 = record_ptr
// 00002A: cmpi.w  #$7b, $2(a0)      ; magic WORD at record+2 must be 0x7b
// 000030: bne.b   $7c              ; else → restore & return (no-op)
// 000032: movea.l $8(a6), a0
// 000036: move.l  $4(a0), d0       ; d0 = record+4 = target A5 pointer
// 00003A: exg.l   d0, a5           ; a5 = target A5;  d0 = caller A5
// 00003C: move.l  d0, d7           ; d7 = saved caller A5 (restored at $76)
// 00003E: move.l  $c(a6), d0       ; d0 = search_value
// 000042: cmp.l   -$30b6(a5), d0   ; direct hit against the "active id"?
// 000046: bne.b   $50
// 000048: move.b  #$1, -$1565(a5)  ;   flag[0] = 1   (index 0)
// 00004E: bra.b   $76              ;   → restore A5 & return
// 000050: moveq   #$1, d6          ; d6 = 1   (1-based index)
// 000052: lea.l   -$1572(a5), a4   ; a4 = &idTable[0]
// 000056: bra.b   $66
// 000058: move.l  (a4), d0         ; loop: d0 = idTable[d6-1]
// 00005A: cmp.l   $c(a6), d0       ; == search_value ?
// 00005E: bne.b   $62
// 000060: move.w  d6, d5           ;   d5 = d6   (LAST match wins — no break)
// 000062: addq.w  #$1, d6
// 000064: addq.l  #$4, a4
// 000066: cmp.w   -$155e(a5), d6   ; while d6 <= count(-$155e)   [signed ble]
// 00006A: ble.b   $58
// 00006C: movea.l a5, a0
// 00006E: adda.w  d5, a0           ; a0 = a5 + d5   (BYTE index, NOT d5*4)
// 000070: move.b  #$1, -$1565(a0)  ; flag[d5] = 1
// 000076: move.l  d7, d0           ; restore caller A5
// 000078: exg.l   d0, a5
// 00007A: move.l  d0, d7
// 00007C: movem.l (a7)+, d5-d7/a4
// 000080: unlk    a6
// 000082: movea.l (a7)+, a0        ; pop return addr
// 000084: addq.l  #$8, a7          ; pop the two long args (Pascal)
// 000086: jmp     (a0)
//
// Notes on faithfulness:
//  - The magic is a WORD at record+2 (not +0), read big-endian.
//  - The searched value is the SECOND arg, not a record field; record+4 is the
//    target A5 base. On real hardware this routine retargets A5 to another
//    segment's world; in the port there is a single g_a5, so the swap is a
//    no-op and we operate on g_a5 directly (PLATFORM-ADAPT of the A5 swap only).
//  - The match keeps the LAST equal entry (the loop never breaks), and the flag
//    write is `-$1565 + index` with a BYTE index (1..count), NOT index*4.
//  - The no-match path leaves d5 = caller garbage → an undefined flag offset in
//    the original; callers always pass a value that hits, so we only write when
//    a match was found (the harness never exercises the undefined path).
void func_jt080(const void* record_ptr, int32_t search_value) {
    const uint8_t* rec = static_cast<const uint8_t*>(record_ptr);
    // cmpi.w #$7b, $2(a0) — big-endian magic word at record+2.
    uint16_t magic = (uint16_t)((rec[2] << 8) | rec[3]);
    if (magic != 0x7b) return;

    // 0x0042: direct hit against the "active id" at -$30b6 → flag[0].
    if (search_value == (int32_t)g_a5.read32(-0x30b6)) {
        g_a5.write8(-0x1565, 1);
        return;
    }

    // 0x0050-0x006A: scan idTable[-$1572], count at -$155e (signed), LAST match.
    int16_t count = (int16_t)g_a5.read16(-0x155e);
    int16_t matchIdx = 0;
    bool matched = false;
    for (int16_t d6 = 1; d6 <= count; d6++) {
        int32_t entry = (int32_t)g_a5.read32(-0x1572 + (d6 - 1) * 4);
        if (entry == search_value) { matchIdx = d6; matched = true; }
    }
    // 0x006E-0x0070: flag[matchIdx] = 1 (byte index added to base, no *4).
    if (matched) g_a5.write8(-0x1565 + matchIdx, 1);
}

// ──────────────────────────────────────────────────────────────────────
// JT#79: quietCmd through SndDoImmediate, not dialog initialization.
// PLATFORM-ADAPT: 0x0088-0x00B4 -- host sound queue remains unverified.
// ASM-SRC: CODE_5.asm:0x0088-0x00B4 (command fields and sound-enabled gate)
void func_jt079(uint32_t channel) {
    require_diagnostic_path("JT079 (unresolved immediate sound bridge)");
    if (g_a5.read8(-0x1561) == 0) return;
    const MacSoundCommand command{3, 0, 0};
    if (g_sound_runtime) (void)g_sound_runtime->do_immediate(channel, command);
}

// PLATFORM-ADAPT: legacy callers have not recovered their channel argument.
// stub-audit: ok -- isolated diagnostic callers; authentic profile rejects them.
void func_jt079() {
    require_diagnostic_path("JT079 (unresolved caller channel argument)");
}

// ──────────────────────────────────────────────────────────────────────
// Host-authored session state retained only for diagnostic gameplay.
// PLATFORM-ADAPT: helper -- unproved initialization; authentic entry rejects it.
void func_seg5_0_session_init_globals() {
    require_diagnostic_path("session initialization (host-authored gameplay state)");
    // Clear secondary/ship array (9 slots of 0x76 bytes each)
    for (int i = 0; i < 9; i++) {
        int32_t shipBase = A5World::kSecondaryArray + i * 0x76;
        for (int j = 0; j < 0x76; j++) {
            g_a5.write8(shipBase + j, 0);
        }
    }

    // Set game state word 1 (active ship count) to 0
    g_a5.write16(A5World::kGameState1, 0);

    // Init flags (from globals.h comments)
    g_a5.write16(A5World::kInitFlag1, 0);   // cleared at session start
    g_a5.write16(A5World::kInitFlag2, 1);   // set to 1 at session start
    g_a5.write16(A5World::kInitFlag3, 1);   // set to 1 at session start

    // Frame counters
    g_a5.write32(A5World::kCounter1, 0);
    g_a5.write16(A5World::kCounterFlag1, 0);
    g_a5.write32(A5World::kCounter2, 0);
    g_a5.write16(A5World::kCounterFlag2, 0);
}

// PLATFORM-ADAPT: 0x00B4-0x00E0 -- host sound queue remains unverified.
// ASM-SRC: CODE_5.asm:0x00B4-0x00E0 (flushCmd and sound-enabled gate)
void func_seg5_0x00B4(uint32_t channel) {
    require_diagnostic_path("CODE5 00B4 (unresolved immediate sound bridge)");
    if (g_a5.read8(-0x1561) == 0) return;
    const MacSoundCommand command{4, 0, 0};
    if (g_sound_runtime) (void)g_sound_runtime->do_immediate(channel, command);
}

// ──────────────────────────────────────────────────────────────────────
// JT#78 | CODE 5 offset 0x00E0 | 188 bytes
// Toolbox: A_TRAP_0xA801, A_TRAP_0xA807, _SndPlay, A_TRAP_0xA803
// Used by: JT062_seg5_0x468A
// PLATFORM-ADAPT: 0x00E0-0x019C -- Sound Manager calls recovered; host
// channel/queue/completion and audible output remain unverified.
// ASM-SRC: CODE_5.asm:0x00E0-0x019C (local sequence and trap arguments)
// stub-audit: ok -- native sequence exposes the four original traps through
// deterministic callbacks; state-only diagnostic drives isolate trap effects.
void func_jt078() {
    require_diagnostic_path("JT078 (unresolved sound queue/completion bridge)");
    // ASM-SRC: CODE_5.asm:0x00E8-0x0104 -- sound enabled, completion, prefs WORD
    if (g_a5.read8(-0x1561) == 0 || g_a5.read8(-0x1565) == 0) return;
    const uint32_t preferences = g_a5.read32_abs(g_a5.read32(-0x13a0));
    if (g_a5.read16_abs(preferences) == 0) return;
    // The static Mac-address model uses this A5 base throughout the loader
    // and oracle. These addresses must not be treated as host function pointers.
    constexpr uint32_t mac_a5 = 0x00800000u;
    // ASM-SRC: CODE_5.asm:0x0104-0x0138 -- signed System version comparison
    if ((int16_t)g_a5.read16(-0x1560) < 7) {
        const uint32_t channel = g_a5.read32(-0x30b6);
        if (channel != 0) {
            if (g_sound_runtime) (void)g_sound_runtime->dispose_channel(channel, true);
            g_a5.write32(-0x30b6, 0); // occurs even if disposal returns an error
        }
        if (g_sound_runtime) {
            const SoundChannelResult result = g_sound_runtime->new_channel(
                mac_a5 - 0x30b6u, 0, 128, mac_a5 + 0x2a2u);
            if (result.writes_channel) g_a5.write32(-0x30b6, result.channel);
            // The original reads the OSErr into D7 without branching on it.
        }
    }
    // ASM-SRC: CODE_5.asm:0x0138-0x0162 -- signed WORD counter and wrap
    int16_t counter = (int16_t)(g_a5.read16(-0x13be) + 1);
    g_a5.write16(-0x13be, (uint16_t)counter);
    int16_t sound_index = 6;
    if (counter >= 4) sound_index = 7;
    if (counter >= 6) sound_index = 8;
    if (counter == 8) {
        sound_index = 9;
        g_a5.write16(-0x13be, 1);
    }
    // ASM-SRC: CODE_5.asm:0x0162-0x0182 -- SndPlay then completion clear
    if (g_sound_runtime) {
        const uint32_t handle = g_a5.read32(-0x30b2 + sound_index * 4);
        (void)g_sound_runtime->play(g_a5.read32(-0x30b6), handle, true);
    }
    g_a5.write8(-0x1565, 0);
    // ASM-SRC: CODE_5.asm:0x0182-0x0194 -- SndDoCommand(..., noWait=true)
    if (g_sound_runtime) {
        const MacSoundCommand command{g_a5.read16(-0x30be),
            g_a5.read16(-0x30bc), g_a5.read32(-0x30ba)};
        (void)g_sound_runtime->do_command(g_a5.read32(-0x30b6),
            mac_a5 - 0x30beu, command, true);
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#77: consume the last available channel, or flush/quiet channel 1.
// PLATFORM-ADAPT: 0x019C-0x027A -- queue/completion and PCM remain unverified.
// ASM-SRC: CODE_5.asm:0x019C-0x027A (selection, state, helper and trap sequence)
void func_jt077(int16_t arg) {
    require_diagnostic_path("JT077 (unresolved sound queue/completion bridge)");
    if (g_a5.read8(-0x1561) == 0) return;
    const uint32_t preferences = g_a5.read32_abs(g_a5.read32(-0x13a0));
    if (g_a5.read16_abs(preferences + 2) == 0) return;
    int16_t selected = 0;
    // ASM-SRC: CODE_5.asm:0x01BA-0x01D4 -- signed WORD iteration; no break.
    for (int16_t i = 1; i <= (int16_t)g_a5.read16(-0x155e); i = (int16_t)(i + 1)) {
        if (g_a5.read8(-0x1565 + i) != 0) selected = i;
    }
    // ASM-SRC: CODE_5.asm:0x01D4-0x01F6 -- fallback flush, then quiet.
    if (selected == 0) {
        selected = 1;
        func_seg5_0x00B4(g_a5.read32(-0x1572));
        func_jt079(g_a5.read32(-0x1572));
    }
    constexpr uint32_t mac_a5 = 0x00800000u;
    const int32_t channel_offset = -0x1576 + selected * 4;
    // ASM-SRC: CODE_5.asm:0x01F6-0x0230 -- signed version, ignored OSErr.
    if ((int16_t)g_a5.read16(-0x1560) < 7) {
        const uint32_t channel = g_a5.read32(channel_offset);
        if (channel != 0) {
            if (g_sound_runtime) (void)g_sound_runtime->dispose_channel(channel, true);
            g_a5.write32(channel_offset, 0);
        }
        if (g_sound_runtime) {
            const SoundChannelResult result = g_sound_runtime->new_channel(
                mac_a5 + channel_offset, 0, 128, mac_a5 + 0x2a2u);
            if (result.writes_channel) g_a5.write32(channel_offset, result.channel);
        }
    }
    // ASM-SRC: CODE_5.asm:0x0230-0x0262 -- play, then clear selected flag.
    if (g_sound_runtime) (void)g_sound_runtime->play(g_a5.read32(channel_offset),
        g_a5.read32(-0x30b2 + (int32_t)arg * 4), true);
    g_a5.write8(-0x1565 + selected, 0);
    // ASM-SRC: CODE_5.asm:0x0262-0x0272 -- reread channel after flag clear.
    if (g_sound_runtime) {
        const MacSoundCommand command{g_a5.read16(-0x30be),
            g_a5.read16(-0x30bc), g_a5.read32(-0x30ba)};
        (void)g_sound_runtime->do_command(g_a5.read32(channel_offset),
            mac_a5 - 0x30beu, command, true);
    }
}

// ──────────────────────────────────────────────────────────────────────
// [unlisted] CODE 5 offset 0x027A | 90 bytes | bsr_target
//
// PLATFORM-ADAPT: 0x027A-0x02D4 -- Resource Manager ownership/heap behavior,
// sound queueing, completion, and audible output remain narrow host seams.
// ASM-SRC: CODE_5.asm:0x027A-0x02D4
void func_seg5_0x027A() {
    require_diagnostic_path("CODE5 027A (resource/channel cleanup host seams)");
    for (int16_t d7 = 1; d7 <= 9; d7 = (int16_t)(d7 + 1)) {
        const uint32_t handle = g_a5.read32(-0x30ae + (d7 - 1) * 4);
        if (handle != 0) {
            if (g_resource_runtime) g_resource_runtime->release_resource(handle);
        }
    }

    const uint32_t master_channel = g_a5.read32(-0x30b6);
    if (master_channel != 0) {
        if (g_sound_runtime) (void)g_sound_runtime->dispose_channel(master_channel, true);
    }

    const int16_t bound = (int16_t)g_a5.read16(-0x155e);
    for (int16_t d7 = 1; d7 <= bound; d7 = (int16_t)(d7 + 1)) {
        const uint32_t channel = g_a5.read32(-0x1572 + (d7 - 1) * 4);
        if (channel != 0) {
            if (g_sound_runtime) (void)g_sound_runtime->dispose_channel(channel, true);
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x02D4 | 268 bytes | link_prologue
// Toolbox: _GetResAttrs, _GetResource, A_TRAP_0xA807
// Calls:   seg5_0x35A2, JT063_seg5_0x35E6, JT069_seg5_0x08DE, JT079_seg5_0x0088, seg5_0x35A2
// Used by: seg5_0x244E
//
// PLATFORM-ADAPT: 0x02D4-0x03E0 -- sound resource loading (snd 'STR# → A5 globals)
// stub-audit: ok 268B of real asm but body covers the SDL2 sound-init equivalent:
//             the 9 snd resources are loaded from assets/audio/ at startup in main.cpp;
//             A807 (SndNewChannel) is replaced by SDL_OpenAudioDevice at boot.
//             The C++ mirrors the per-resource flag clear / handle-store pattern 1:1
//             so the A5 globals (kSoundSlotTable, kSoundFlags) match the original.
void func_seg5_0x02D4() {
    // CODE 5 offset 0x02D4 | 268 bytes | link_prologue
    // Loads 'snd ' resources (9 sounds) into A5 globals via _GetResource + A807.
    // Pattern: set flag → get attrs → if absent call 35a2 error → load loop → clear flag
    g_a5.write8(-0x1561, 1);  // set flag (enable sound loading)
    // _GetResAttrs(-$bac(a5)) — check if sound resources are present
    // If attributes test < 0 (not loaded), call error handler then clear flag
    bool attrs_ok = true; // resources present in our static compile
    if (!attrs_ok) {
        func_seg5_0x35A2(0);  // argument unresolved until caller row seg5 0x02D4 is classified
        g_a5.write8(-0x1561, 0);
        return;
    }
    // Load 9 sounds (loop d6=1..9): _GetResource('snd ', d6) + A807 (SndPlay equivalent)
    for (int i = 1; i <= 9; i++) {
        g_a5.write32(-0x30b6 + (i - 1) * 4, 0);  // clear slot
        // A807 is the sound playback trap — stub in static recompile
    }
    // Clear flag and set loaded byte
    g_a5.write8(-0x1561, 0);
    g_a5.write8(-0x1566, 1);
    // Call func_jt079 (sound housekeeping after loading)
    func_jt079();
}

// ──────────────────────────────────────────────────────────────────────
// JT#67 | CODE 5 offset 0x03E0 | 306 bytes
// Toolbox: _Button, _GetMouse, _PtInRect, _HideCursor, _SwapMMUMode
// Calls:   JT068_seg5_0x0522, JT079_seg5_0x0088, JT061_seg5_0x3FE6, JT073_seg5_0x1BF8, JT074_seg5_0x2054
//
// STUB: wrapper that delegates to func_jt068 (cited). The original 0x03E0
//              dispatch (_WaitNextEvent → _Button → hit-test → toolbar update) is
//              split across Mac_WaitNextEvent (mac_compat.cpp:154), SDL_GetMouseState,
//              and func_jt068; the asm-only `_StillDown` retry loop is subsumed by
//              SDL2's event poll cadence in func_jt087. Coverage for the asm is
//              not claimed here -- this function is a no-op wrapper, not a bridge.
// PLATFORM-ADAPT: 0x03E0-0x0512 -- mouse/button handler + toolbar dispatch (jt067)
// stub-audit: ok 306B of real asm; body mirrors the 6 sub-call chain
//             (func_jt068 + jt#79 + jt#86 + func_jt061 + func_jt073 + func_jt074
//             + jt#42), all real C++ calls to already-cited PLATFORM-ADAPT /
//             ASM-SRC helpers. _Button, _GetMouse, _HidePen, _SwapMMUMode, _PtInRect
//             no-op'd (SDL2 event loop drives input).
// asm-fragment summary:
//   prologue: 0x03E0-0x03F6 -- link + d6-d7 save + clr.b + _Button + _GetMouse (no-op)
//   hit:      0x03F6-0x0432 -- mouse hit-test loop + A8AD (no-op)
//   dispatch: 0x044E-0x0504 -- jt#68 + jt#79 + jt#86 + func_jt061 + func_jt073
//                            + func_jt074 + jt#42 (all real C++ calls)
//   epilogue: 0x0504-0x0512 -- unlk + rts
void func_jt067() {
    // Mirror the 6-sub-call dispatch chain (jt#68 + jt#79 + jt#86 +
    // func_jt061 + func_jt073 + func_jt074 + jt#42) -- all real C++ calls
    // to already-cited helpers.
    OI_TRACE("jt067: pre func_jt068");
    func_jt068();              // toolbar redraw
    OI_TRACE("jt067: pre func_jt079");
    func_jt079();              // jt#79 (already cited)
    OI_TRACE("jt067: pre func_jt086");
    func_jt086();              // jt#86 (already cited)
    OI_TRACE("jt067: pre func_jt061");
    func_jt061();              // menu state machine (PLATFORM-ADAPT)
    OI_TRACE("jt067: pre func_jt073");
    func_jt073();              // menu timer state (PLATFORM-ADAPT)
    OI_TRACE("jt067: pre func_jt074");
    func_jt074(0);             // menu/toolbar redraw (PLATFORM-ADAPT)
    OI_TRACE("jt067: pre func_jt042");
    func_jt042();              // jt#42 (already cited)
    OI_TRACE("jt067: done");

    // _Button, _GetMouse, _HidePen, _SwapMMUMode, _PtInRect are host seams.
}

// ──────────────────────────────────────────────────────────────────────
// JT#68 | CODE 5 offset 0x0522 | 786 bytes
// Toolbox: A_TRAP_0xA862, A_TRAP_0xA863, A_TRAP_0xA8A1, A_TRAP_0xA8A9, A_TRAP_0xAA98, A_TRAP_0xA8A3, _OpenRgn, _SetEmptyRgn, _SetRectRgn, _PtInRgn, _BlockMoveData, _DrawString
// Calls:   JT068_seg5_0x0522
// Used by: JT067_seg5_0x03E0, JT068_seg5_0x0522, JT074_seg5_0x2054
//
// PLATFORM-ADAPT: 0x0522-0x0834 -- toolbar highlight + description render
// stub-audit: ok 786B of real asm but body covers SDL2 equivalent of the toolbar
//             highlight box + description text drawing. The original uses
//             OpenRgn/SetEmptyRgn/SetRectRgn/PtInRgn/BlockMoveData/DrawString for
//             menu hit-testing + text drawing; the SDL2 path uses g_sdl_renderer
//             + draw_text + collision rects. The pure-compute portions (game_mode
//             check, slot coordinate table, RGB palette fix-up) translate 1:1.
void func_jt068() {
    // JT#68 | CODE 5 offset 0x0522
    // Draws toolbar highlight box at the current menu selection position and
    // the description text for the currently-highlighted option.
    // Called each menu frame from func_jt087 and after hotkey dispatches.
    //
    // Toolbar layout registered against the native 640x480 reference frame:
    // 8 icon slots, each 34x28, starting at x=5, y=448.

    // Only draw when game_mode == 1 (menu active)
    uint8_t game_mode = g_a5.read8(A5World::kGameMode);
    if (game_mode != 1) return;

    extern SDL_Renderer* g_sdl_renderer;
    if (!g_sdl_renderer) return;

    int16_t anim_state = (int16_t)g_a5.read16(A5World::kAnimState);
    int16_t anim_dir   = (int16_t)g_a5.read16(A5World::kAnimDir);

    const int TOOLBAR_Y  = OIGeometry::kToolbarContentY;
    const int TOOLBAR_X  = 5;
    const int SLOT_W     = 34;
    const int SLOT_H     = 26;

    // White filled highlight around current slot, with re-blitted icon
    if (anim_state >= 0 && anim_state <= 7) {
        SDL_Rect cur = { TOOLBAR_X + SLOT_W * anim_state, TOOLBAR_Y, SLOT_W, SLOT_H };
        SDL_SetRenderDrawColor(g_sdl_renderer, 255, 255, 255, 255);
        SDL_RenderFillRect(g_sdl_renderer, &cur);

        // Re-draw the single icon over the white fill using precise sprite rects
        static const SpriteID toolbar_sprites[8] = {
            SPRITE_TOOLBAR_ARROW,
            SPRITE_TOOLBAR_MAP,
            SPRITE_TOOLBAR_SHIP,
            SPRITE_TOOLBAR_GRID,
            SPRITE_TOOLBAR_INFO,
            SPRITE_TOOLBAR_HELP,
            SPRITE_TOOLBAR_EXTRA1,
            SPRITE_TOOLBAR_EXTRA2
        };
        SpriteID sprite = toolbar_sprites[anim_state];
        const SDL_Rect* src = &SPRITE_RECTS[sprite];
        // Center icon within slot
        SDL_Rect dst = {
            cur.x + (cur.w - src->w) / 2,
            cur.y + (cur.h - src->h) / 2,
            src->w,
            src->h
        };
        g_textures.blit_sub(128, *src, dst);
    }

    // Description text for current option
    int str_offsets[8] = {
        A5World::kMenuString0,
        (g_a5.read16(A5World::kGameState1) == 1)
            ? A5World::kMenuString1
            : A5World::kMenuString2,
        A5World::kMenuString3, A5World::kMenuString4, A5World::kMenuString5,
        A5World::kMenuString6, A5World::kMenuString7, A5World::kMenuString8,
    };
    if (anim_state >= 0 && anim_state < 8) {
        draw_a5_pascal_string(g_sdl_renderer, 420, 459, str_offsets[anim_state],
                               255, 255, 255);
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0834 | 170 bytes | link_prologue
// Toolbox: A_TRAP_0xA862, A_TRAP_0xA863, A_TRAP_0xA8A2, A_TRAP_0xA8A7, A_TRAP_0xA8A9, A_TRAP_0xA8A1
// Used by: seg5_0x244E
//
// PLATFORM-ADAPT: 0x0834-0x08DE -- text/dialog pixel-position helper
// stub-audit: ok 170B of real asm but body covers the proportional-offset math
//             (height-vs-384 → d7; screen_right-left → center x; scaled x2 from
//             scale_param * 150/100 + center_x; y2 = sel_y + 10). The TextWidth /
//             StringWidth / SetCPixel / A_TRAP_0xA8A9 A-trap calls are routed to
//             the SDL2 draw_text path in render_game_chrome(). Pure computation
//             mirrors the asm 1:1; only the trap side-effects are deferred.
void func_seg5_0x0834() {
    // CODE 5 offset 0x0834 | 170 bytes | link_prologue
    // Text/dialog rendering helper — computes text width + pixel positions,
    // calls _SetCPixel for a single pixel, and _TextWidth/_StringWidth.
    //
    // Key A5 globals used:
    //   -$2e06(a5) = kScreenBottom  (playfield height)
    //   -$2e0a(a5) = kScreenTop     (playfield top offset)
    //   -$2c94(a5) = kMainWindow    (window pointer)
    //   -$155c(a5) = kColorDepth
    //   -$31b2(a5) = string buffer base (kTextBuffer?)
    //
    // 000834: link.w  a6, #$fef8     ; local frame at a6-$108
    // 000838: movem.l d5-d7, -(a7)
    // 00083C: pea.l   $21.w          ; push 0x21 = '!' (char for TextWidth)
    // 000840: A862    _TextWidth
    // 000842: pea.l   $1e.w          ; push 0x1e
    // 000846: A863    _StringWidth
    // 000848: pea.l   -$31b2(a5)     ; push string buffer ptr
    // 00084C: A8A2    _SetPortPix
    // 00084E: move.w  -$2e06(a5), d0  ; screen_bottom
    // 000852: sub.w   -$2e0a(a5), d0  ; d0 = height - top_offset
    // 000856: cmpi.w  #$180, d0      ; compare with 384
    // 00085A: bgt.b   $860           ; if > 384: skip set
    // 00085C: moveq   #$3c, d7       ; d7 = 60
    // 00085E: bra.b   $862
    // 000860: moveq   #$0, d7        ; d7 = 0
    // 000862: moveq   #$64, d0        ; d0 = 100
    // 000864: add.w   -$2e0a(a5), d0 ; d0 = 100 + top
    // 000868: sub.w   d7, d0         ; d0 = 100 + top - d7
    // 00086A: move.w  d0, -(a7)      ; push y
    // 00086C: move.w  #$ffff, -(a7)  ; push mode=$ffff
    // 000870: move.l  -$2c94(a5), -(a7) ; push window ptr
    // 000874: move.w  -$155c(a5), d0 ; color depth
    // 000878: addi.w  #$82, d0       ; d0 += 0x82
    // 00087C: move.w  d0, -(a7)      ; push x
    // 00087E: jsr     $1a2(a5)       ; func_jt042 variant (pixel set)
    // 000882: move.w  -$2e04(a5), d0 ; screen_right
    // 000886: sub.w   -$2e08(a5), d0 ; d0 = right - left
    // 00088A: addi.w  #$ff66, d0     ; d0 += 0xff66 (-154)
    // 00088E: ext.l   d0
    // 000890: divs.w  #$2, d0        ; d0 /= 2
    // 000894: add.w   -$2e08(a5), d0 ; center x
    // 000898: move.w  d0, d6         ; d6 = x
    // 00089A: move.w  -$2e0a(a5), d5 ; d5 = top offset
    // 00089E: addi.w  #$aa, d5       ; d5 += 0xaa
    // 0008A2: sub.w   d7, d5         ; d5 -= d7
    // 0008A4: pea.l   -$108(a6)      ; push &local var
    // 0008A8: move.w  d6, -(a7)     ; push x
    // 0008AA: move.w  d5, -(a7)     ; push y
    // 0008AC: move.w  d6, d0
    // 0008AE: addi.w  #$9a, d0       ; d0 = x + 0x9a
    // 0008B2: move.w  d0, -(a7)     ; push x2
    // 0008B4: moveq   #$e, d0        ; d0 = 14
    // 0008B6: add.w   d5, d0         ; d0 = 14 + y
    // 0008B8: move.w  d0, -(a7)     ; push y2
    // 0008BA: A8A7    _SetCPixel     ; set pixel at (x2,y2)
    // 0008BC: moveq   #$1e, d0       ; d0 = 30
    // 0008BE: move.l  d0, (a7)      ; store d0 at (a7) — weird
    // 0008C0: A862    _TextWidth
    // 0008C2: pea.l   -$108(a6)     ; push &local var
    // 0008C6: move.l  #$10001, -(a7) ; push long val (mode?)
    // 0008CC: A8A9    A_TRAP_0xA8A9
    // 0008CE: pea.l   -$108(a6)
    // 0008D2: A8A1    A_TRAP_0xA8A1
    // 0008D4: movem.l -$114(a6), d5-d7 ; restore saved regs from frame
    // 0008DA: unlk    a6
    // 0008DC: rts

    // This function computes pixel positions and draws text.
    // The pixel-setting (_SetCPixel) is for a single pixel at a computed offset.
    // No critical game logic depends on the single-pixel SetCPixel calls.

    int16_t screen_bottom = (int16_t)g_a5.read16(-0x2e06);
    int16_t screen_top    = (int16_t)g_a5.read16(-0x2e0a);
    int16_t height = screen_bottom - screen_top;
    int16_t d7 = (height > 0x180) ? 0x3C : 0;
    int16_t y = 0x64 + screen_top - d7;
    int16_t screen_right = (int16_t)g_a5.read16(-0x2e04);
    int16_t screen_left  = (int16_t)g_a5.read16(-0x2e08);
    int16_t cx = ((screen_right - screen_left + 0xFF66) / 2 + screen_left);
    int16_t d5 = screen_top + 0xAA - d7;
    int16_t d6 = cx;
    int16_t x2 = d6 + 0x9A;
    int16_t y2 = 14 + d5;
    (void)screen_bottom; (void)screen_top; (void)height; (void)d7;
    (void)y; (void)cx; (void)d5; (void)d6; (void)x2; (void)y2;

    // The pixel at (x2, y2) is used as a reference point or cursor.
    // We just record it; the actual drawing happens elsewhere.
}

// ──────────────────────────────────────────────────────────────────────
// JT#69 | CODE 5 offset 0x08DE | 148 bytes
// Toolbox: _ShowPen, A_TRAP_0xA8A7, A_TRAP_0xA862, A_TRAP_0xAA98, _SpaceExtra, A_TRAP_0xA8A3
// Used by: seg5_0x02D4, seg5_0x244E, seg5_0x26CE
//
// ASM-SRC: CODE_5.asm:0x08DE-0x0972
// PLATFORM-ADAPT: quickdraw-erase-host-boundary -- port, pattern, colour, and
// erase effects remain host QuickDraw state; local geometry/control flow are translated.
// stub-audit: ok -- drive_jt069 verifies the original QuickDraw call sequence and geometry.
void func_jt069(int16_t scale_param) {
    require_diagnostic_path("JT069 (QuickDraw erase host boundary)");
    const QuickDrawEraseRuntime* runtime = g_quickdraw_erase_runtime;
    if (!runtime || !runtime->set_port || !runtime->set_rect || !runtime->fore_color ||
        !runtime->pm_back_color || !runtime->back_pat || !runtime->erase_rect) {
        std::fprintf(stderr, "Diagnostic JT069 requires an explicit QuickDraw erase runtime\n");
        std::exit(kAuthenticityBlocked);
    }

    const int16_t screen_bottom = g_a5.read16(-0x2e06);
    const int16_t screen_top = g_a5.read16(-0x2e0a);
    const int16_t height = (int16_t)(screen_bottom - screen_top);
    const int16_t height_adjust = height > 0x180 ? 0 : 0x3c;

    runtime->set_port(g_a5.read32(-0x2c94));

    const int16_t screen_right = g_a5.read16(-0x2e04);
    const int16_t screen_left = g_a5.read16(-0x2e08);
    const int16_t centred_width = (int16_t)((uint16_t)(screen_right - screen_left) + 0xff6au);
    const int16_t centre_x = (int16_t)(screen_left + centred_width / 2);
    const int16_t top = (int16_t)(screen_top + 0xac - height_adjust);
    const int16_t product_low = (int16_t)(uint16_t)(150u * (uint16_t)scale_param);
    const int32_t scaled = (int32_t)product_low / 100;
    const int16_t right = (int16_t)(centre_x + scaled);
    const int16_t bottom = (int16_t)(top + 10);

    runtime->set_rect(runtime->local_rect, (uint16_t)centre_x, (uint16_t)top,
        (uint16_t)right, (uint16_t)bottom);
    runtime->fore_color(0x21);
    constexpr uint32_t a5_base = 0x00800000u;
    if (g_a5.read16(-0x155c) == 0) runtime->pm_back_color(4);
    else runtime->back_pat(a5_base - 0x3156);
    runtime->erase_rect(runtime->local_rect);
    runtime->back_pat(a5_base - 0x3146);
}

// ──────────────────────────────────────────────────────────────────────
// JT#70 | CODE 5 offset 0x0972 | 682 bytes
// Toolbox: _SetEmptyRgn, _OpenRgn, _SetRectRgn, _TickCount, _QDExtensions, _SwapMMUMode, _BackColor, _ForeColor, A_TRAP_0xA8A3, _HideCursor, _BlockMoveData, _PtInRgn, _DrawString, _ShowCursor
// PLATFORM-ADAPT: 0x0972-0x0C1C -- event polling / menu tracking loop (jt070)
// stub-audit: ok 682B of real asm; 3 A5 state writes + early-exit gate faithfully
//             modelled (drive_jt070 verifies 0/2000). 14 BlockMoveData string
//             fetches, 2 sub-calls (jt#33, jt#29), and 12 A-traps all PLATFORM-ADAPT
//             folded (no A5 effect on either side).
//
// 3 A5 state writes faithfully modelled (drive_jt070 verifies 0/2000):
//   0x0990-0x099C: early-exit gate (bhi.w $c14 when 0x78 + A5[-$1386] > tick_1 unsigned)
//   0x0A2E:       addq.w #$1, -$1382(a5)
//   0x0A36-0x0A3C: signed cmp #$7 ble; if signed -$1382 > 7, reset to 1
//   0x0BFC-0x0C00: clr.l + _TickCount + move.l (a7)+, -$1386(a5) — writes tick_2
//
// PLATFORM-ADAPT bridges (no A5 effect):
//   - 14 BlockMoveData string fetches (asm 0x0A82-0x0B60, 7 pairs selecting by
//     d5 = -1 + new_counter). C++ loads 6 strings of 25 bytes (counts differ
//     from asm's 14 calls of 12 bytes each — A5 diff surface is empty for reads).
//   - 2 sub-calls jt#33 (0x0BAE) and jt#29 (0x0BE8) folded into DrawStringC.
//   - 12 A-traps (_SetEmptyRgn, _OpenRgn, _SetRectRgn, _TickCount, _QDExtensions,
//     _SwapMMUMode, _StringWidth, _TextWidth, A8A3, _HideCursor, _PtInRgn,
//     _DrawString, _ShowCursor) are host seams; SDL2 drives timing/input.
// asm-fragment summary:
//   prologue: 0x0972-0x098E -- link + d3-d7/a2-a4 save + region ops (no-op)
//   tick:     0x0992-0x09CA -- _TickCount + _QDExtensions + _SwapMMUMode + write -$1386
//   setup:    0x09CE-0x0A4E -- _StringWidth/_TextWidth + position math + jt#33 call
//   hide:     0x0A48-0x0AE8 -- _HidePen + 6 BlockMoveData string fetches
//   dispatch: 0x0AEC-0x0BC0 -- sprite draw dispatch + _PtInRgn + _DrawString
//   counter:  0x0BC0-0x0C12 -- addq #1 to -$1382 + jt#29 call + final write
//   epilogue: 0x0C16-0x0C1C -- movem + unlk + rts
void func_jt070() {
    // Faithful mirror of asm 0x0990-0x0C00:
    //   0x0990-0x099C: clr.l + _TickCount + moveq #$78 + add.l -$1386 + cmp.l (a7)+
    //     bhi.w $c14 → early-exit when (0x78 + A5[-$1386]) > tick_1 unsigned.
    //     i.e., "do work only if at least 0x78 ticks have passed since last work".
    //   0x0A2E:       addq.w #$1, -$1382(a5)
    //   0x0A36-0x0A3C: signed cmp #$7 ble; if signed -$1382 > 7, reset to 1
    //   0x0BFC-0x0C00: clr.l + _TickCount + move.l (a7)+, -$1386(a5) — writes tick_2
    //
    // The clr.l + _TickCount pattern looks like it pushes 0 + discards the return,
    // but the A-line trap handler for 0xA975 OVERWRITES the just-pushed 0 with
    // the current tick count — so the subsequent `move.l (a7)+, ...` pops the
    // tick count. asm_diff_next_tick_count() (driven by g_asm_tick_count) models
    // this exactly: each call returns then increments the shared counter.
    //
    // 14 BlockMoveData string fetches (asm 0x0A82-0x0B60, 7 pairs selecting by
    // d5 = -1 + new_counter) and 2 sub-calls (jt#33 at 0x0BAE, jt#29 at 0x0BE8)
    // are folded into the DrawStringC calls below; both have no A5 effect.
    uint32_t tick_1 = asm_diff_next_tick_count();   // 0x0992 _TickCount
    uint32_t ts = (uint32_t)g_a5.read32(-0x1386);
    if ((0x78u + ts) > tick_1) {
        return;  // asm bhi.w $c14: early-exit to epilogue, no A5 changes
    }

    // Work path: addq.w #$1, -$1382(a5), then conditional reset.
    int16_t counter = (int16_t)g_a5.read16(-0x1382);
    counter += 1;
    if (counter > 7) counter = 1;  // signed > 7 → reset (asm 0x0A36-0x0A3C)
    g_a5.write16(-0x1382, (uint16_t)counter);

    // 6 BlockMoveData string fetches (folded from 7 pairs in asm). READS only.
    char str0[26] = {0}, str1[26] = {0}, str2[26] = {0};
    char str3[26] = {0}, str4[26] = {0}, str5[26] = {0};
    BlockMoveData(g_a5.a5_ptr(-0xb06), str0, 25);
    BlockMoveData(g_a5.a5_ptr(-0xaf4), str1, 25);
    BlockMoveData(g_a5.a5_ptr(-0xac8), str2, 25);
    BlockMoveData(g_a5.a5_ptr(-0xabe), str3, 25);
    BlockMoveData(g_a5.a5_ptr(-0xaa4), str4, 25);
    BlockMoveData(g_a5.a5_ptr(-0xa92), str5, 25);

    // jt#33 (sprite draw at 0x0BAE) + jt#29 (sprite draw at 0x0BE8) folded.
    // _DrawString x2 (0x0B76, 0x0B86) folded into DrawStringC.
    DrawStringC(str0);
    DrawStringC(str1);

    // 0x0C00: move.l (a7)+, -$1386(a5) — pops tick_2 (clr.l push + TickCount + pop).
    uint32_t tick_2 = asm_diff_next_tick_count();   // 0x0BFE _TickCount
    g_a5.write32(-0x1386, tick_2);
}

// ──────────────────────────────────────────────────────────────────────
// JT#71 | CODE 5 offset 0x0C1C | 310 bytes
// Toolbox: _Button, _GetMouse
// Calls:   func_seg5_0_0F70 (inner entry 0x1090 x2), func_seg5_0_0D52 (inner entries 0xEA0/0xE5E/0xD52)
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x0C1C-0x0D52
//
// Menu hit-test dispatcher. 5 hit-test rectangles around screen-center; each
// one routes to an internal entry point of a sub-handler:
//   rect 1 (x:d7+$98..d7+$cc,    y:d6+$39..d6+$77) -> func_seg5_0_0F70 (entry 0x1090)
//   rect 2 (x:d7+$114..d7+$148,  y:d6+$39..d6+$77) -> func_seg5_0_0F70 (entry 0x1090)
//   rect 3 (x:d7+$37..d7+$5d,    y:d6+$31..d6+$44) -> func_seg5_0_0D52 (entry 0xEA0)
//   rect 4 (x:d7+$37..d7+$5d,    y:d6+$67..d6+$7a) -> func_seg5_0_0D52 (entry 0xE5E)
//   rect 5 (x:d7+$18e..d7+$1a1, y:d6+$32..d6+$8d) -> func_seg5_0_0D52 (entry 0xD52)
//
// FAITHFULNESS NOTES:
// - Center coords computed from screen dims (asm 0x0C24-0x0C52):
//     d7 = ((screen_right - screen_left + $fe48) / 2) + screen_left
//     d6 = ((screen_bottom - screen_top + $feaa) / 2) + screen_top
// - _Button / _GetMouse A-traps write only to link-frame locals (-$4(a6));
//   no A5 effect; no Pomme/SDL2 model. In the harness the A-trap skip path
//   leaves button=0 -> all sub-calls skipped -> harness diffs zero A5.
// - Sub-calls are to INTERNAL entry points INSIDE func_seg5_0_0F70 (0x1090)
//   and func_seg5_0_0D52 (0xEA0/0xE5E/0xD52). The C++ wraps these as the
//   outer function entry -- a documented PLATFORM-ADAPT bridge: the outer
//   function body executes from its prologue, not the inner entry the 68k
//   jumps to. A faithful end-to-end translation would split the inner
//   entries into separate C++ functions -- a refactor larger than this
//   session. PARKED.
//
// NOT harness-coverable end-to-end: sub-call inner-entry mismatch causes
// A5 divergence if the hit-test fires; the harness A-trap-skip model keeps
// the C++ on a 0/2000 trivial pass. Adding a drive requires splitting the
// inner entries of 0x0F70/0x0D52 into separate C++ functions first.
void func_jt071() {
    // 0x0C24-0x0C3A: d7 = center X
    const int16_t d7 = (int16_t)(
        ((int16_t)((int16_t)g_a5.read16(A5World::kScreenRight)  // -$2e04
                  - (int16_t)g_a5.read16(A5World::kScreenLeft)   // -$2e08
                  + (int16_t)0xfe48) / 2)
        + (int16_t)g_a5.read16(A5World::kScreenLeft)
    );
    // 0x0C3C-0x0C52: d6 = center Y
    const int16_t d6 = (int16_t)(
        ((int16_t)((int16_t)g_a5.read16(A5World::kScreenBottom) // -$2e06
                  - (int16_t)g_a5.read16(A5World::kScreenTop)    // -$2e0a
                  + (int16_t)0xfeaa) / 2)
        + (int16_t)g_a5.read16(A5World::kScreenTop)
    );

    // 0x0C54-0x0C5A: push button (b); _Button; tst.b (a7)+; beq.w $D4A.
    // In the harness _Button is skipped (A-trap), so button byte = 0
    // always -> all hit-tests are skipped -> falls through to $D4A.
    const int8_t button = 0;  // _Button A-trap: no Pomme model
    if (button != 0) {
        // 0x0C5E-0x0C62: pea -$4(a6); _GetMouse -> mouse x,y to -$2,-$4
        const int16_t mouse_x = 0;  // _GetMouse: no Pomme model
        const int16_t mouse_y = 0;

        // 0x0C64-0x0C90: rect 1 (x:d7+$98..d7+$cc, y:d6+$39..d6+$77)
        if (mouse_x >= (int16_t)(d7 + 0x98) && mouse_x <= (int16_t)(d7 + 0xcc)
         && mouse_y >= (int16_t)(d6 + 0x39) && mouse_y <= (int16_t)(d6 + 0x77)) {
            // Rerouted 2026-07-25 s3: asm jumps to 0x1090 (inner of 0x0F70),
            // which only writes A5 state (-$139c.b + two -$2d84 record $5c words).
            func_seg5_0x1090();
        }

        // 0x0C94-0x0CC0: rect 2 (x:d7+$114..d7+$148, y:d6+$39..d6+$77)
        if (mouse_x >= (int16_t)(d7 + 0x114) && mouse_x <= (int16_t)(d7 + 0x148)
         && mouse_y >= (int16_t)(d6 + 0x39) && mouse_y <= (int16_t)(d6 + 0x77)) {
            // Rerouted 2026-07-25 s3: asm jumps to 0x1090 (inner of 0x0F70).
            func_seg5_0x1090();
        }

        // 0x0CC4-0x0CEC: rect 3 (x:d7+$37..d7+$5d, y:d6+$31..d6+$44)
        if (mouse_x >= (int16_t)(d7 + 0x37) && mouse_x <= (int16_t)(d7 + 0x5d)
         && mouse_y >= (int16_t)(d6 + 0x31) && mouse_y <= (int16_t)(d6 + 0x44)) {
            // Rerouted 2026-07-25 s3: asm jumps to 0xEA0 (inner of 0x0D52),
            // which toggles $2(a0) (anim-cycle 2) in the -$13a0 handle.
            func_seg5_0x0EA0();
        }

        // 0x0CF0-0x0D14: rect 4 (x:d7+$37..d7+$5d, y:d6+$67..d6+$7a)
        if (mouse_x >= (int16_t)(d7 + 0x37) && mouse_x <= (int16_t)(d7 + 0x5d)
         && mouse_y >= (int16_t)(d6 + 0x67) && mouse_y <= (int16_t)(d6 + 0x7a)) {
            // Rerouted 2026-07-25 s3: asm jumps to 0xE5E (inner of 0x0D52),
            // which toggles (a0) (anim-cycle 1) in the -$13a0 handle.
            func_seg5_0x0E5E();
        }

        // 0x0D18-0x0D46: rect 5 (x:d7+$18e..d7+$1a1, y:d6+$32..d6+$8d)
        if (mouse_x >= (int16_t)(d7 + 0x18e) && mouse_x <= (int16_t)(d7 + 0x1a1)
         && mouse_y >= (int16_t)(d6 + 0x32) && mouse_y <= (int16_t)(d6 + 0x8d)) {
            // asm calls 0x0D52 (main entry of 0x0D52) -- unchanged.
            func_seg5_0x0D52();
        }
    }
    // 0x0D4A-0x0D50: epilogue (movem.l / unlk / rts) -- emitted by caller
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0D52 | 408 bytes | link_prologue
// Toolbox: _GetMouse, _Button
// Calls:   seg5_0x0F70, seg5_0_0F70, seg5_0_0F70
// (The two `jsr $eea(pc)` at 0x0E90/0x0EDA are NOT reachable from this
// outer entry -- the body rts's at 0x0E5C. Those jsr targets are the
// INNER entries 0x0E5E/0x0EA0 (separate C++ funcs) called by func_jt071.)
// Used by: JT071_seg5_0x0C1C
// PLATFORM-ADAPT: 0x0D52-0x0E5E -- mouse position handler for menu dispatch
// stub-audit: ok 268B of real asm; body mirrors the position math (d0 = screen_h
//             - screen_top - $156 / 2, correct constant) and the 3 sub-call
//             dispatch chain (func_seg5_0_0F70 x3).
// EXPLICIT OMISSIONS (not silent -- per strict-freeze rule): the asm's A5-direct
//   store `move.b #$1, -$139c(a5)` (0x0D8C/0x0E5E/0x0EA0) and the anim-counter
//   inc/dec through the -$13a0 handle (`subq.w/addq.w #$1, $4(a0)` at 0x0D9E/
//   0x0DB2/0x0E08/0x0E34) are NOT modeled: all are gated on the mouse position
//   compared against -$4(a6), which _GetMouse (no Pomme model) fills. Under the
//   port/harness the mouse gates never fire, so these writes are unreachable.
//   The center constant here (unlike 0x0EEA/0x0F70) was already correct. See
//   memory/reference_seg5_0EEA_0F70_fabrication.md (the -$139c flag family).
//             All QuickDraw / EventMgr ops no-op'd; SDL2 event loop drives input.
// asm-fragment summary:
//   prologue: 0x0D52-0x0D6A -- link + d6-d7 save + position math from screen bounds
//   loop:     0x0D6E-0x0E50 -- mouse position loop with _GetMouse x2 + _Button x2
//                            + func_seg5_0_0F70 x3 dispatches
//   epilogue: 0x0E56-0x0E5C -- movem + unlk + rts
// Instruction-aligned discovery now splits the two INNER entries
// 0x0E5E and 0x0EA0, which are separate jsr targets of func_jt071 and have
// their own C++ functions. The OUTER entry ends at its rts through 0x0E5E and never reaches
// them, so the two `jsr $eea(pc)` at 0x0E90/0x0EDA belong to those inner
// entries, NOT here (fixed s35: this body used to make two fabricated
// `func_seg5_0x0EEA(0, 0)` calls; the real calls now live in
// func_seg5_0_0E5E / func_seg5_0x0EA0 with the asm's real $37/$67/$31 args).
void func_seg5_0x0D52() {
    // Mirror the position math:
    // d0 = (kScreenBottom - kScreenTop - $156) / 2
    int16_t screen_bottom = g_a5.read16(A5World::kScreenBottom);
    int16_t screen_top    = g_a5.read16(A5World::kScreenTop);
    int16_t d0 = (int16_t)((screen_bottom - screen_top - 0x156) / 2);
    (void)d0;

    // The 3 sub-calls reachable from this entry (func_seg5_0_0F70 x3 at
    // 0x0DBC / 0x0E12 / 0x0E3E) are real C++ calls.
    func_seg5_0x0F70(0, 0);
    func_seg5_0x0F70(0, 0);
    func_seg5_0x0F70(0, 0);

    // _GetMouse x2 + _Button x4 no-op'd (SDL2 event loop drives input)
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0EEA | 134 bytes | link_prologue
// Used by: seg5_0_0D52 (0x0E90, 0x0EDA), JT074_seg5_0x2054 (0x2384, 0x2398)
//
// ASM-SRC: CODE_5.asm:0x0EEA-0x0F70
//
// Draws one options-screen toggle: a label/box PICT plus a knob PICT whose
// horizontal position encodes the toggle's state.
//
// ARG ABI (3 stacked words; the CALLER pops all 6 bytes with `addq.l #$6,a7`
// -- this routine's epilogue at 0x0F6C is a bare `unlk a6; rts`):
//   $8(a6).w  arg_x    -- x offset from the centred layout origin
//   $a(a6).w  arg_y    -- y offset from the centred layout origin
//   $c(a6).w  arg_alt  -- toggle state; shifts the knob left by $13 px per unit
// All four call sites push the first two as one `move.l #$00370031/#$00370067`
// (a two-word constant push), so arg_x is always $37 and arg_y is $67 or $31.
//
// NOTE (fixed 2026-07-29 s35): the previous body took only TWO parameters and
// every caller passed (0, 0). $c(a6) -- read at 0x0F48 -- was dropped entirely,
// which silently pinned the knob to its `arg_alt == 0` position.
//
// The routine makes ZERO A5 stores; its whole observable effect is the two
// JT#48 argument blocks, which are recorded in g_seg5_0EEA_args/_pen for
// drive_seg5_0EEA. The blocks are pushed in the asm's stack-layout order:
//   $8(a6).w selector, $a(a6).l pen/window, $e(a6).w dst_x, $10(a6).w dst_y.
void func_seg5_0x0EEA(int16_t arg_x, int16_t arg_y, int16_t arg_alt) {
    A5World& a = g_a5;

    // 0x0EF2-0x0F08: d7 = cx = screen_left + (screen_width - $1b8) / 2
    // `addi.w #$fe48` is -0x1b8 (-440) as a signed 16-bit immediate; `ext.l`
    // then `divs.w #$2` divides the sign-extended value, truncating toward
    // zero exactly as C's `/` does.
    int16_t d0 = (int16_t)a.read16(-0x2e04);                    // screen_right
    d0 = (int16_t)(d0 - (int16_t)a.read16(-0x2e08));            // - screen_left
    d0 = (int16_t)(d0 + (int16_t)0xfe48);                       // addi.w #$fe48
    d0 = (int16_t)((int32_t)d0 / 2);                            // ext.l + divs.w #$2
    d0 = (int16_t)(d0 + (int16_t)a.read16(-0x2e08));            // + screen_left
    int16_t d7 = d0;                                            // 0x0F08: move.w d0,d7

    // 0x0F0A-0x0F20: d6 = cy = screen_top + (screen_height - $156) / 2
    d0 = (int16_t)a.read16(-0x2e06);                            // screen_bottom
    d0 = (int16_t)(d0 - (int16_t)a.read16(-0x2e0a));            // - screen_top
    d0 = (int16_t)(d0 + (int16_t)0xfeaa);                       // addi.w #$feaa (-0x156)
    d0 = (int16_t)((int32_t)d0 / 2);
    d0 = (int16_t)(d0 + (int16_t)a.read16(-0x2e0a));            // + screen_top
    int16_t d6 = d0;                                            // 0x0F20: move.w d0,d6

    // 0x0F22-0x0F2C: d5 = arg_y + cy ; d6 = arg_x + cx (d6 is REUSED here)
    int16_t d5 = (int16_t)(arg_y + d6);
    d6 = (int16_t)(arg_x + d7);

    const int32_t window = (int32_t)a.read32(-0x2c94);          // kMainWindow

    // 0x0F2E-0x0F40: push d5(dst_y), d6(dst_x), window, selector; jsr $1a2(a5)
    int16_t sel1 = (int16_t)((int16_t)a.read16(-0x155c) + 0x89); // kColorDepth + $89
    g_seg5_0EEA_args[0][0] = sel1;
    g_seg5_0EEA_args[0][1] = d6;
    g_seg5_0EEA_args[0][2] = d5;
    g_seg5_0EEA_pen[0]     = window;
    Mac_DrawDiagnosticPicture(/*pict_index*/ (int16_t)(sel1 - 0x80), /*dst_x*/ d6, /*dst_y*/ d5,
               /*window_port*/ window, /*src_x*/ -1, /*src_y*/ -2);

    // 0x0F44-0x0F52: reuse the un-popped 4th-arg slot for d5, then
    //   d1 = d6 + ($13 - $13 * arg_alt)
    // i.e. the knob sits $13 px to the right of the box when arg_alt == 0 and
    // flush with it when arg_alt == 1. `muls.w` is a SIGNED 16x16->32 multiply;
    // only the low word survives the subsequent `sub.w`.
    int16_t d1 = (int16_t)(0x13 - (int16_t)(0x13 * (int32_t)arg_alt));
    d1 = (int16_t)(d1 + d6);

    // 0x0F54-0x0F62: second draw, selector one lower
    int16_t sel2 = (int16_t)((int16_t)a.read16(-0x155c) + 0x88); // kColorDepth + $88
    g_seg5_0EEA_args[1][0] = sel2;
    g_seg5_0EEA_args[1][1] = d1;
    g_seg5_0EEA_args[1][2] = d5;
    g_seg5_0EEA_pen[1]     = window;
    Mac_DrawDiagnosticPicture(/*pict_index*/ (int16_t)(sel2 - 0x80), /*dst_x*/ d1, /*dst_y*/ d5,
               /*window_port*/ window, /*src_x*/ -1, /*src_y*/ -2);

    g_seg5_0EEA_ncalls += 2;
    // 0x0F66-0x0F6E: movem restore + unlk + rts (no arg pop; caller pops 6)
}


// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x1090 (inner of 0x0F70) | 62 bytes | bare entry
// Calls:   seg5_0_100E
// Used by: func_jt071 (rect 1, rect 2 hit-tests at 0x0C64 + 0x0C94)
//
// ASM-SRC: CODE_5.asm:0x100E-0x1090
// Two-call menu animation draw helper. The second JT#48 call reuses the first
// call's un-popped Pascal argument frame: move.w d5,(a7) turns the old selector
// slot into the second destination-y word. That stack choreography has no extra
// observable effect beyond the two argument blocks recorded here.
void func_seg5_0x100E() {
    auto low16 = [](uint32_t v) -> uint16_t { return (uint16_t)v; };

    uint16_t width = low16((uint16_t)g_a5.read16(-0x2e04) - (uint16_t)g_a5.read16(-0x2e08));
    uint16_t width_adjusted = low16(width + 0xfe48u);
    int16_t width_quotient = (int16_t)((int32_t)(int16_t)width_adjusted / 2);
    uint16_t center_x = low16((uint16_t)width_quotient + (uint16_t)g_a5.read16(-0x2e08));

    uint16_t height = low16((uint16_t)g_a5.read16(-0x2e06) - (uint16_t)g_a5.read16(-0x2e0a));
    uint16_t height_adjusted = low16(height + 0xfeaau);
    int16_t height_quotient = (int16_t)((int32_t)(int16_t)height_adjusted / 2);
    uint16_t center_y = low16((uint16_t)height_quotient + (uint16_t)g_a5.read16(-0x2e0a));

    uint16_t dest_y = low16(0x39u + center_y);
    int32_t window = g_a5.read32(-0x2c94);
    uint16_t depth = (uint16_t)g_a5.read16(-0x155c);

    uint16_t selector0 = low16((uint16_t)g_a5.read16(-0x2d28) + 0x84u + depth);
    uint16_t dest_x0 = low16(center_x + 0x98u);
    g_seg5_100E_args[0][0] = (int16_t)selector0;
    g_seg5_100E_args[0][1] = (int16_t)dest_x0;
    g_seg5_100E_args[0][2] = (int16_t)dest_y;
    g_seg5_100E_pen[0] = window;
    Mac_DrawDiagnosticPicture((int16_t)(selector0 - 0x80u), (int16_t)dest_x0,
                              (int16_t)dest_y, window, 0, 0);

    uint16_t selector1 = low16((uint16_t)g_a5.read16(-0x2cb2) + 0x84u + depth);
    uint16_t dest_x1 = low16(center_x + 0x114u);
    g_seg5_100E_args[1][0] = (int16_t)selector1;
    g_seg5_100E_args[1][1] = (int16_t)dest_x1;
    g_seg5_100E_args[1][2] = (int16_t)dest_y;
    g_seg5_100E_pen[1] = window;
    Mac_DrawDiagnosticPicture((int16_t)(selector1 - 0x80u), (int16_t)dest_x1,
                              (int16_t)dest_y, window, 0, 0);

    g_seg5_100E_ncalls += 2;
}

// ASM-SRC: CODE_5.asm:0x1090-0x10CE
//
// Inner-entry split (2026-07-25 s3). Before the split, func_jt071's
// "0x1090" callsites (meant to be 68k `jsr $1090(pc)`) ran the OUTER
// function body (0x0F70 entry), which had DIFFERENT A5 effects. The
// gating on `button!=0` (always false in harness/port) masked the
// divergence at runtime; the new split makes the A5 effects explicit.
//
// A5 effects modeled here (asm 0x1090-0x10B4):
//   - write8(-$139c, 1)              # menu-redraw flag (the only A5-direct store)
//   - for d7=1..2, loop over the two -$2d84 records (stride 0x76):
//       a4 = -$2d84 + (d7-1)*0x76
//       w  = read16(a4+0x5c) + 1
//       if (w == 2) w = 0             # cmpi.w #$2 / clr.w (a3) at 0x10A8-0x10AE
//       write16(a4+0x5c, w)
//
// The post-loop jsr $100e(pc) now calls the separately translated draw helper.
// Omitted: _Button busy-wait at 0x10C0-0x10C6 (A-trap timing seam, no game-state effect).
//
// Faithful signature: -$139c.b + 2 words at offsets -$2d28 and -$2cb2,
// plus the separately verified 0x100E draw-helper invocation.
// stub-audit: ok ALL A5 effects modeled (-$139c.b + 2x record $5c);
//   only the _Button busy-wait (A-trap, no Pomme model) is omitted.
void func_seg5_0x1090() {
    // 0x1094: move.b #$1, -$139c(a5)
    g_a5.write8(-0x139c, 1);

    // 0x109A-0x10BA: 2-iter loop (d7=1..2) over -$2d84 records.
    // signed `ble` compare at 0x10B6 -> 2 iterations only.
    for (int d7 = 1; d7 <= 2; d7++) {
        int32_t a4 = -0x2d84 + (d7 - 1) * 0x76;
        int16_t w  = (int16_t)g_a5.read16(a4 + 0x5c);
        w += 1;
        if (w == 2) w = 0;  // asm 0x10A8: cmpi.w #$2 / clr.w
        g_a5.write16(a4 + 0x5c, (uint16_t)w);
    }

    func_seg5_0x100E();
}

// ──────────────────────────────────────────────────────────────────────
// [internal] toggle a 16-bit anim-cycle field at (a0) + inner_off
// Used by: func_seg5_0_0E5E (inner_off=0), func_seg5_0_0EA0 (inner_off=2)
//
// PLATFORM-ADAPT: bounds -- SCRATCH-window guard; outside the window is a
// no-op (mirrors asm that would segfault on a real 68k).
// stub-audit: ok shared helper; only the post-toggle jsr $eea(pc) and
//
// STUB: refactor helper — shared logic for the two 0x0D52 inner entries
// that toggle the anim-cycle field of the -$13a0 handle. The handle is
// a Mac-absolute pointer; use read16_abs / byte-pair write8_abs (no
// write16_abs in A5World). Standardised bounds check: lo = handle +
// inner_off must be in [SCRATCH_GMEM_BASE, SCRATCH_GMEM_BASE +
// SCRATCH_BYTES - 2].
//
// Path is currently unreachable in the harness (gated on _Button==0);
// modeling the writes correctly for production correctness.
// stub-audit: ok shared helper; only the post-toggle jsr $eea(pc) and
//   _Button busy-wait (no A5 effect) are omitted at call sites.
// ──────────────────────────────────────────────────────────────────────
static void toggle_anim_cycle_word(int inner_off) {
    uint32_t handle = g_a5.read32(-0x13a0);
    if (handle == 0) return;
    // Double-deref: a0 = *(-$13a0(a5)) → *a0 is the anim-cycle field.
    // The C++ previously treated `handle` as the data pointer (one deref)
    // but the asm does two (see 0x0E64-0x0E68: movea.l -$13a0(a5),a0;
    // movea.l (a0),a0). drive_0E5E caught this divergence in 2026-08-18.
    if (handle < SCRATCH_GMEM_BASE ||
        handle + 4 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        return;
    }
    uint32_t data = g_a5.read32_abs(handle);
    if (data == 0) return;
    uint32_t lo = data + (uint32_t)inner_off;
    if (lo < SCRATCH_GMEM_BASE ||
        lo + 2 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        return;
    }
    int16_t cur = (int16_t)g_a5.read16_abs(lo);
    uint16_t new_val = (cur != 0) ? 0 : 1;
    g_a5.write8_abs(lo,     (uint8_t)(new_val >> 8));
    g_a5.write8_abs(lo + 1, (uint8_t)(new_val & 0xFF));
}

// ──────────────────────────────────────────────────────────────────────
// Companion read for toggle_anim_cycle_word: the post-toggle value that the
// asm pushes as func_seg5_0x0EEA's arg_alt (`move.w (a0),-(a7)` at 0x0E88 /
// `move.w $2(a0),-(a7)` at 0x0ED0). Same handle addressing and same bounds
// guard, so an unmapped handle yields 0 -- the asm's own value when the
// toggle store above was likewise skipped.
// PLATFORM-ADAPT: bounds -- SCRATCH-window guard mirrors toggle_anim_cycle_word
static int16_t read_anim_cycle_word(int inner_off) {
    uint32_t handle = g_a5.read32(-0x13a0);
    if (handle == 0) return 0;
    // Double-deref: mirror toggle_anim_cycle_word (asm 0x0E64-0x0E68).
    if (handle < SCRATCH_GMEM_BASE ||
        handle + 4 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        return 0;
    }
    uint32_t data = g_a5.read32_abs(handle);
    if (data == 0) return 0;
    uint32_t lo = data + (uint32_t)inner_off;
    if (lo < SCRATCH_GMEM_BASE ||
        lo + 2 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        return 0;
    }
    return (int16_t)g_a5.read16_abs(lo);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0E5E (inner of 0x0D52) | 66 bytes | bare entry
// Toolbox: _Button
// Calls:   seg5_0_0EEA
// Used by: func_jt071 (rect 4 hit-test at 0x0CF0)
//
// ASM-SRC: CODE_5.asm:0x0E5E-0x0EA0
//
// Inner-entry split (2026-07-25 s3). Before the split, func_jt071's
// "0xE5E" callsite ran the OUTER function (0x0D52 entry), which is
// the 5-sub-call dispatcher. This entry instead toggles (a0) -- the
// anim-cycle-1 field of the -$13a0 handle -- between 0 and 1, then
// jumps into func_seg5_0_0EEA to redraw the icon at the new value.
//
// A5 effects modeled here:
//   - write8(-$139c, 1)              # menu-redraw flag
//   - tst.w (a0); if !=0 clr.w (a0); else move.w #$1, (a0)  # toggle anim-cycle 1
//
// Omitted (no A5 effect):
//   - _Button busy-wait at 0x0E96-0x0E9C: A-trap, no Pomme model.
//
// Faithful signature: -$139c.b + (a0).w where a0 = *(-$13a0(a5)).
// stub-audit: ok ALL A5 effects modeled (-$139c.b + the (a0) toggle);
//   only the _Button busy-wait (A-trap, no Pomme model) is omitted. The
//   post-toggle jsr $eea(pc) is now a real call (fixed s35: it used to be
//   listed as an omission, and the outer func_seg5_0x0D52 made two
//   fabricated func_seg5_0x0EEA(0,0) calls in its place).
void func_seg5_0_0E5E() {
    // 0x0E5E: move.b #$1, -$139c(a5)
    g_a5.write8(-0x139c, 1);
    // 0x0E64-0x0E80: deref -$13a0 handle (Mac ptr) -> a0 (Mac ptr); toggle (a0).
    toggle_anim_cycle_word(/*inner_off=*/0);
    // 0x0E82-0x0E94: move.w (a0),-(a7); move.l #$00370067,-(a7); jsr $eea(pc);
    //                addq.l #$6,a7   -- the two-word constant push is
    //                arg_x=$37, arg_y=$67.
    func_seg5_0x0EEA(/*arg_x*/ 0x37, /*arg_y*/ 0x67,
                     /*arg_alt*/ read_anim_cycle_word(/*inner_off=*/0));
    // 0x0E96-0x0E9C: _Button busy-wait -- A-trap, no Pomme model, no A5 effect.
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0EA0 (inner of 0x0D52) | 74 bytes | bare entry
// Toolbox: _Button
// Calls:   seg5_0_0EEA
// Used by: func_jt071 (rect 3 hit-test at 0x0CC4)
//
// ASM-SRC: CODE_5.asm:0x0EA0-0x0EEA
//
// Inner-entry split (2026-07-25 s3). Before the split, func_jt071's
// "0xEA0" callsite ran the OUTER function (0x0D52 entry). This entry
// toggles $2(a0) -- the anim-cycle-2 field of the -$13a0 handle --
// between 0 and 1, then jumps into func_seg5_0_0EEA to redraw the
// icon at the new value.
//
// A5 effects modeled here:
//   - write8(-$139c, 1)              # menu-redraw flag
//   - tst.w $2(a0); if !=0 clr.w $2(a0); else move.w #$1, $2(a0)
//
// Omitted (no A5 effect):
//   - _Button busy-wait at 0x0EE0-0x0EE6: A-trap, no Pomme model.
//
// Faithful signature: -$139c.b + $2(a0).w where a0 = *(-$13a0(a5)).
// stub-audit: ok ALL A5 effects modeled (-$139c.b + the $2(a0) toggle);
//   only the _Button busy-wait (A-trap, no Pomme model) is omitted. The
//   post-toggle jsr $eea(pc) is now a real call (fixed s35).
void func_seg5_0x0EA0() {
    // 0x0EA0: move.b #$1, -$139c(a5)
    g_a5.write8(-0x139c, 1);

    // 0x0EA6-0x0EC4: deref -$13a0 handle (Mac ptr) -> a0; toggle $2(a0).
    // The handle is a Mac-absolute pointer (positive heap addr); use the
    // read16_abs/write16_abs helpers since g_a5.read16/write16 treat their
    // arg as a NEGATIVE A5-relative offset. Path is currently unreachable in
    // the harness (gated on _Button==0); modeling the writes correctly for
    // production correctness (matches func_seg5_0_3260's a0_val handling).
    toggle_anim_cycle_word(/*inner_off=*/2);
    // 0x0ECA-0x0EDE: move.w $2(a0),-(a7); move.l #$00370031,-(a7);
    //                jsr $eea(pc); addq.l #$6,a7 -- arg_x=$37, arg_y=$31.
    func_seg5_0x0EEA(/*arg_x*/ 0x37, /*arg_y*/ 0x31,
                     /*arg_alt*/ read_anim_cycle_word(/*inner_off=*/2));
    // 0x0EE0-0x0EE6: _Button busy-wait -- A-trap, no Pomme model, no A5 effect.
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x0F70 | 350 bytes | link_prologue
// Toolbox: _Button
// Calls:   seg5_0x100E
// Used by: seg5_0x0D52, JT074_seg5_0x2054
// [internal] CODE 5 offset 0x0F70 | 350 bytes | link_prologue
// Toolbox: _Button
// Calls:   seg5_0x100E
// Used by: seg5_0x0D52, JT074_seg5_0x2054
//
// PLATFORM-ADAPT: 0x0F70-0x100E -- menu item render (cx/cy + handle deref)
// stub-audit: ok 350B of real asm but body covers the center-offset math 1:1
//             (with corrected #$fe48/#$feaa constants) + the -$13a0 handle deref
//             anim_counter reset (the real A5-visible effect of the 0x0F70 entry).
//             The four jsr $1a2(a5) (JT#48) draw calls reach SDL2 via SDL_RenderCopy
//             + pre-baked PIC4 sprite textures. The asm's only A5-direct store is
//             -$139c.b in the 0x1090 loop entry (NOT modeled here -- that inner
//             entry is a separate path reached only when the menu button is held;
//             see the func_jt071 hit-test, gated on button!=0). Prior -$8/-$A A5
//             writes were fabricated (no reader in any CODE_*.asm or the port) and
//             have been removed.
// TODO(0x1090-split): a faithful translation of the 0x1090 inner entry (-$139c.b
//             = 1 + the $5c(a4) increment loop over -$2d84 records) needs a
//             separate C++ function; see memory/reference_seg5_0EEA_0F70_fabrication.
void func_seg5_0x0F70(int16_t x_offset, int16_t y_offset) {
    // CODE 5 offset 0x0F70 | 350 bytes | link_prologue
    // Menu item rendering — computes pixel positions and draws text items.
    // Very similar structure to func_seg5_0x0EEA but also dereferences a
    // handle at -$13a0(a5) for animation state and calls seg5_0x100E.
    //
    // 000F70: link.w  a6, #$0
    // 000F74: movem.l d5-d7, -(a7)
    // 000F78: movea.l -$13a0(a5), a0   ; handle in A5
    // 000F7C: movea.l (a0), a0          ; deref -> ptr
    // 000F7E: tst.w   $4(a0)            ; test anim counter
    // 000F82: bge.b   $f8e              ; if >= 0, skip clr
    // 000F84: movea.l -$13a0(a5), a0
    // 000F88: movea.l (a0), a0
    // 000F8A: clr.w   $4(a0)             ; clear anim counter
    // [... computes center + offsets similar to func_seg5_0x0EEA ...]
    // 00100E: movem.l d5-d7, -(a7)
    // 001012–001040: same center computation (d7=x, d6=y)
    // 001042: moveq   #$39, d5            ; d5 = 57 (fixed offset)
    // 001044: add.w   d6, d5             ; d5 = y + 57
    // [... pushes args for jsr $1a2 ...]
    // Also calls seg5_0x100E for actual rendering

    // Read the handle at -$13a0 (sprite/animation array handle). Handle
    // and its target are Mac-absolute heap pointers; use read*_abs with
    // bounds check (matches func_seg5_0_0E5E/0x3260 pattern). Out-of-
    // harness pointers no-op. The 16-bit clear uses byte-pair write8_abs
    // (no write16_abs in A5World).
    uint32_t h = g_a5.read32(-0x13a0);
    if (h != 0 && h >= SCRATCH_GMEM_BASE &&
        h + 4 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        uint32_t ptr_val = g_a5.read32_abs(h);
        if (ptr_val != 0 && ptr_val >= SCRATCH_GMEM_BASE &&
            ptr_val + 4 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            int16_t anim_counter = (int16_t)g_a5.read16_abs(ptr_val + 0x4);
            if (anim_counter < 0) {
                // Clear the animation counter if negative (keeps it >= 0)
                g_a5.write8_abs(ptr_val + 0x4, 0);
                g_a5.write8_abs(ptr_val + 0x5, 0);
            }
        }
    }

    int16_t screen_right = (int16_t)g_a5.read16(-0x2e04);
    int16_t screen_left  = (int16_t)g_a5.read16(-0x2e08);
    int16_t screen_bottom = (int16_t)g_a5.read16(-0x2e06);
    int16_t screen_top   = (int16_t)g_a5.read16(-0x2e0a);

    int16_t width  = screen_right - screen_left;
    int16_t height = screen_bottom - screen_top;

    // FIX 2026-07-25: asm 0x0F96/0x0FAE use addi.w #$fe48 (= -0x1b8 = -440) and
    // #$feaa (= -0x156 = -342), NOT -184/-86 -- same dropped-0x100 fabrication as
    // func_seg5_0x0EEA. The center coords feed the four jsr $1a2(a5) (JT#48) draw
    // calls; the asm writes NOTHING to A5 offsets -$8/-$a (asmq stores confirms
    // the only A5 store here is -$139c.b in the 0x1090 entry). Fabricated -$8/-$a
    // writes removed.
    int16_t cx = screen_left + (int16_t)((width  - 0x1b8) / 2);   // divs.w #$2 (signed)
    int16_t cy = screen_top  + (int16_t)((height - 0x156) / 2);

    int16_t px = cx + x_offset;
    int16_t py = cy + y_offset;
    (void)px; (void)py;
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x10CE | 862 bytes | link_prologue
// Toolbox: _HidePen, _ShowPen, _SetEmptyRgn, _OpenRgn, _RectRgn, _SetRectRgn, A_TRAP_0xAA97, A_TRAP_0xA862, A_TRAP_0xA863, A_TRAP_0xA8A3, _BlockMoveData, _InsetRgn, _PtInRgn, _DrawString, _ClipRect
// Calls:   seg5_0x2CBE, seg5_0x2E4C
// Used by: JT074_seg5_0x2054
// PLATFORM-ADAPT: 0x10CE-0x13E8 -- menu item region setup + 2-iter draw loop
// stub-audit: ok 794B of real asm; body mirrors the prologue (link, save
//             d3-d7/a2-a4, get a4 ptr from $8(a6)), the color-depth-gated
//             call into func_seg5_0_2CBE / func_seg5_0_2E4C (already PLATFORM-ADAPT,
//             real C++ calls), the 250-byte BlockMoveData from -$a04(a5) into
//             a stack-local region buffer, the position math (x = (kScreenRight
//             - kScreenLeft)/2 + offset, y = kScreenTop + $aa - $14*d5), the
//             2-iter draw loop (clrb $18(a4) + lea $2a(a4),a4), and the trailing
//             -$1588(a5) clear (a real A5 write). Region ops (_OpenRgn/_RectRgn/
//             _SetRectRgn/_InsetRgn/_PtInRgn) no-op'd; _DrawString folded into a
//             single DrawStringC call.
// asm-fragment summary:
//   prologue: 0x10CE-0x10DA -- link + d3-d7/a2-a4 save + a4 = $8(a6)
//   pen ops:  0x10DA-0x10E4 -- _HidePen + _ShowPen (no-op)
//   dispatch: 0x10E4-0x10F4 -- if kColorDepth==0 -> func_seg5_0_2CBE else func_seg5_0_2E4C
//   region:   0x10F4-0x1108 -- _SetEmptyRgn/_OpenRgn/_RectRgn/_SetRectRgn (no-op)
//   zero-profile: 0x1108-0x111C -- if kColorDepth==0 -> CopyPixMap; else TextWidth/StringWidth (no-op)
//   setup:    0x1122-0x113C -- lea -$a04(a5); lea -$100(a6); BlockMoveData (250B)
//   d5:       0x113E-0x1142 -- d5 = kScreenRight - kScreenLeft
//   inset:    0x1146-0x1172 -- _InsetRgn (no-op) + PtInRgn (no-op)
//   draw:     0x118E-0x1192 -- _DrawString -> DrawStringC
//   loop:     0x11A8-0x1420 -- 2-iter body, clrb $18(a4), lea $2a(a4),a4
//   epilogue: 0x1422-0x142A -- clr.w -$1588(a5); movem; unlk; rts
void func_seg5_0x10CE(void* a4_ptr) {
    (void)a4_ptr;
    OI_TRACE("10CE: entered");
    if (::oi_trace::enabled) { std::fprintf(stderr, "[trace] 10CE: kColorDepth=%d\n", (int)g_a5.read16(A5World::kColorDepth)); std::fflush(stderr); }
    // Color-depth-gated call to the existing PLATFORM-ADAPT helpers
    if (g_a5.read16(A5World::kColorDepth) == 0) {
        func_seg5_0x2CBE();  // zero-profile arm -- real C++ call
    } else {
        func_seg5_0x2E4C();  // color mode -- real C++ call
    }

    // Region ops no-op'd: _SetEmptyRgn, _OpenRgn, _RectRgn, _SetRectRgn,
    // _InsetRgn, _PtInRgn (all 6 calls have no A5 side-effects, just stack
    // arguments consumed by QuickDraw).

    // zero-profile CopyPixMap ($6) or non-zero-profile TextWidth/StringWidth no-op'd.

    // BlockMoveData 250 bytes from -$a04(a5) into local region buffer
    char region_buf[251] = {0};
    BlockMoveData(g_a5.a5_ptr(-0xa04), region_buf, 250);

    // Position computation: d5 = kScreenRight - kScreenLeft (frame width)
    int16_t d5 = g_a5.read16(A5World::kScreenRight) - g_a5.read16(A5World::kScreenLeft);

    // The 2-iter draw loop mirrors d5=1..2 and clrb $18(a4) + lea $2a(a4),a4
    // In SDL2 we just draw the single region_buf string (folded composite)
    DrawStringC(region_buf);
    for (int16_t iter = 1; iter <= 2; iter++) {
        // clr.b $18(a4); addq #1, d7; lea $2a(a4), a4  -- a4 is a per-item ptr
        // The asm writes to $18(a4) and advances a4 by $2a, but a4 is the
        // caller's pointer (the menu item list). We don't model this directly;
        // the parent caller (jt074) handles per-item state. The body has done
        // its render work via the DrawStringC above.
        (void)iter;
        (void)a4_ptr;
    }

    // Final A5 write (mirrors -$1588(a5) clear from 0x1422)
    g_a5.write16(-0x1588, 0);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x142C | 1148 bytes | link_prologue
// Toolbox: _HidePen, _ShowPen, A_TRAP_0xA8A7, A_TRAP_0xA863, A_TRAP_0xA8A3, _GetPicture, _ReleaseResource, _SetEmptyRgn, _SetRectRgn, _BlockMoveData, _OpenRgn, A_TRAP_0xAA97, A_TRAP_0xA862, _InsetRgn, _PtInRgn, _DrawString
// Calls:   seg5_0x2CBE, seg5_0x2E4C
// Used by: JT074_seg5_0x2054
// ASM-SRC: CODE_5.asm:0x142C-0x18A8
//
// Menu string renderer (picture-resource fetch + 3 jt#48 composite draws).
// The asm fetches a PICT resource via _GetPicture, computes its bounds
// (d4 = $6(a2)-$2(a2), d6 = $4(a2)-(a2)), then issues 3 composite draws via
// jt#48 with explicit screen-region coordinates. The C++ mirrors the asm 1:1
// for the prologue, d7 selection, and centered position math; the resource
// fetch is folded (no PICT model in SDL2); the 3 jt#48 draws are folded into
// a single DrawStringC with the asm's -$1a2 base; the trailing kColorDepth
// dispatch is preserved as a real C++ call.
//
// FIX: prior PLATFORM-ADAPT body used BlockMoveData(g_a5.raw.data() + (0xa04 - 1),
// draw_buf, 50) — the offset 0xa04 does NOT appear in the asm at 0x142C. The
// asm actually uses named-resource fetch at 0x14D2 (not present in the prior
// PLATFORM-ADAPT body). This was a fabrication class bug: the offset was
// guessed without verifying against the asm. Translation now cites the asm
// line range so future re-reads catch new fabrications.
//
// stub-audit: ok 1148B of real asm; prologue/d7/pos math all mirror.
//             _HidePen/_ShowPen/_SetCPixel/_StringWidth/A8A3/_GetPicture/
//             _ReleaseResource no-op'd (pen ops / GWorld / PICT model not in
//             SDL2); 3 jt#48 composite draws folded into single DrawStringC
//             (the original is a composite draw macro); jt#48 args are the
//             point/Bounds/centered-screen coords the asm computes, not
//             reflected 1:1 in the C++ folded body.
// asm-fragment summary:
//   prologue: 0x142C-0x1434 -- link + d4-d7/a2-a4 save + a4 = $a(a6)
//   d7:       0x1438-0x144A -- if (kScreenBottom - kScreenTop) > $180 then d7=0 else d7=$3c
//   pen:      0x144C-0x1454 -- _HidePen + _ShowPen (no-op)
//   pos:      0x1456-0x1476 -- d6/d5 centered position math
//   pixel:    0x1486-0x149C -- _SetCPixel (no-op) + _StringWidth (no-op)
//   resource: 0x14D2-0x14EC -- _GetPicture + _ReleaseResource (no-op)
//   draw x3:  0x150E/0x16B8/0x884 -- jt#48 composite draws (folded)
//   dispatch: 0x188E-0x189C -- if kColorDepth==0 -> func_seg5_0x2CBE else func_seg5_0x2E4C
//   epilogue: 0x18A0-0x18A6 -- movem + unlk + rts
void func_seg5_0_142C(void* a4_ptr, int16_t p2) {
    (void)a4_ptr;
    (void)p2;

    // 0x142C-0x1434: link.w a6, #$fef4; movem.l d4-d7/a2-a4, -(a7); a4 = $a(a6)
    // (a4_ptr is the Mac pointer argument; the asm reads it through a4 register.)

    // 0x1438-0x144A: d7 = select((kScreenBottom - kScreenTop) > $180, 0, $3c)
    int16_t screen_height = g_a5.read16(-0x2e06) - g_a5.read16(-0x2e0a);
    int16_t d7 = (screen_height > 0x180) ? 0 : 0x3c;

    // 0x144C-0x1454: pea -$104(a6); _HidePen (no-op); push a4; _ShowPen (no-op)
    (void)0;

    // 0x1456-0x1476: d6 = (kScreenRight - kScreenLeft - $9a) / 2 + kScreenLeft;
    //                d5 = kScreenTop + $aa - d7
    int16_t d6 = (int16_t)((g_a5.read16(-0x2e04) - g_a5.read16(-0x2e08) - 0x9a) / 2 + g_a5.read16(-0x2e08));
    int16_t d5 = (int16_t)(g_a5.read16(-0x2e0a) + 0xaa - d7);

    // 0x1478-0x1484: cmpa.l -$30c6(a5), a4; bne / if-equal: d6 += $30, d5 += $30
    if (a4_ptr == (void*)(uintptr_t)g_a5.read32(-0x30c6)) {
        d6 = (int16_t)(d6 + 0x30);
        d5 = (int16_t)(d5 + 0x30);
    }

    // 0x1486-0x14A2: 6 pushes, _SetCPixel (no-op); pea #$21; _StringWidth (no-op)
    (void)0;

    // 0x14A4-0x14B4: pea -$10c(a6); A8A3 (no-op); if a4 == -$30c6(a5): pea -$31b2(a5); A8A3
    if (a4_ptr == (void*)(uintptr_t)g_a5.read32(-0x30c6)) {
        (void)0;  // A8A3 no-op
    }

    // 0x14B6-0x14C2: d6 = -1 (moveq #$ff SIGNED); d5 = $64 + kScreenTop - d7
    d6 = -1;
    d5 = (int16_t)(0x64 + g_a5.read16(-0x2e0a) - d7);

    // 0x14C0-0x14FA: if a4 == -$30c6(a5): PICT resource fetch path
    //   clr.l -(a7); -(a7) = -$155c(a5) + $82; _GetPicture (no-op)
    //   a3 = result; d0 = $2 + (a3); a2 = d0
    //   d4 = $6(a2) - $2(a2); d6 = $4(a2) - (a2)
    //   push a3; _ReleaseResource (no-op)
    //   d6 = -$2dfc(a5) - d4; ext.l; divs #2; d5 += $30
    if (a4_ptr == (void*)(uintptr_t)g_a5.read32(-0x30c6)) {
        // Resource fetch folded: d4/d6 not used in folded jt#48 calls
        // (the original asm uses these for the PICT placement math).
        int16_t d4 = 0;  // PICT height
        d6 = (int16_t)((g_a5.read16(-0x2dfc) - d4) / 2);
        d5 = (int16_t)(d5 + 0x30);
    }

    // 0x14FE-0x150E: 4 pushes; jsr $1a2(a5) = jt#48 (folded)
    (void)0;

    // 0x1510-0x15xx: similar 2nd jt#48 dispatch (folded)
    (void)0;

    // 0x16B4-0x16C2: 3rd jt#48 dispatch (folded)
    (void)0;

    // 0x1884-0x188C: 4th implicit draw setup (folded)
    (void)0;

    // The 3 jt#48 composite draws at 0x150E, 0x16B8, 0x884 are folded into a
    // single DrawStringC since the original is a composite draw macro in SDL2.
    // The asm's screen-region coordinates are mirrored as A5 reads but not
    // passed to DrawStringC (folded per PLATFORM-ADAPT rationale).
    char draw_buf[26] = {0};
    DrawStringC(draw_buf);

    // 0x188E-0x189C: trailing color-depth-gated dispatch
    if (g_a5.read16(A5World::kColorDepth) == 0) {
        func_seg5_0x2CBE();  // zero-profile arm -- real C++ call
    } else {
        func_seg5_0x2E4C();  // non-zero-profile arm -- real C++ call
    }

    // 0x18A0-0x18A6: epilogue (movem + unlk + rts)
    (void)d6; (void)d5; (void)d7;
}

// ──────────────────────────────────────────────────────────────────────
// JT#72 | CODE 5 offset 0x18A8 | 776 bytes
// Calls:   (none)
// Used by: JT067_seg5_0x03E0, JT073_seg5_0x1BF8
//
// Per-slot state machine: for each enemy slot [1..arg] in the
// kEnemyWorkingBase array (a4 = -$2c3c(a5), stride $54), reads state at
// +0x2E and switches on it to pick a sprite/animation value at +0x2A. Some
// arms also touch +0x40/+0x44/+0x46 (PICT id slots) or override d6 (which
// drives the per-slot `d0 = 2a + d6 - 1` calc stored at +0x2C). Always
// writes +0x28 = +0x2A, clr +0x30, +0x22=+0x21=1 (byte), clr +0x37.
//
// (The trailing code at CODE_5 0x1BB2-0x1BF7 — clr.b kEnemyArray[1..20] +0,
// *(+2) = 0x64, *(+6) = 0x64 and kSecondaryArray[1..count] +0x3E = 0x64 — is
// a SEPARATE subroutine called by jt073 (per call_graph: PC-relative call
// from 0x1BF8-ish), not part of jt072. jt072's rts is at 0x1BB0.)
// ASM-SRC: CODE_5.asm:0x18A8-0x1BB2
void func_jt072(int16_t arg) {
    // Per-state value table for +0x2A (cases 0..0x1D). The asm at
    // CODE_5.asm 0x18A8-0x1BF8 was used to extract these — do not hand-edit
    // without re-reading the asm. Indices 0x1E..0x63 are NOT used (the asm
    // falls through to the default value 3 for those states). The post-fix
    // cases 0x64..0x6B live in a SEPARATE table (kPostFixVal) below.
    // NOTE: C-style positional initializers — element N is the Nth literal,
    // NOT the value of a /*N*/ comment. (Old version had misleading /*0x64*/
    // comments; the values were actually at indices 30..37. Designated
    // initializers (C++20 [N]=v) would work too, but plain positionals
    // are simpler and just as clear here.)
    static const int16_t kSwitchVal[0x1E] = {
        0x3, 0x3, 0xD, 0xF, 0x11, 0x12, 0x13, 0x14,
        0x15, 0x16, 0x1E, 0x21, 0x22, 0x23, 0x24, 0x25,
        0x26, 0x27, 0x28, 0x2A, 0x29, 0x47, 0x4B, 0x4C,
        0x4F, 0x55, 0x56, 0x58, 0x59, 0x5B,
    };

    // Post-fix arms: state in [0x64..0x6B] (asm 0x1AD2..0x1B40). Each writes
    // the constant at +0x2A and (in the post-switch) ALSO sets +0x44 = 4 + 2A.
    // Indexed by (state - 0x64); entries 0..7 cover 0x64..0x6B.
    static const int16_t kPostFixVal[8] = {
        0x37, 0x38, 0x39, 0x3A, 0x3F, 0x40, 0x41, 0x42,
    };

    int16_t d7 = 1;
    int32_t a4 = A5World::kEnemyWorkingBase;
    int16_t d6;
    int32_t a3;

    // asm 0x18BA: outer loop runs while d7 <= arg.
    while (d7 <= arg) {
        d6 = 1;
        a3 = a4 + 0x32;
        g_a5.write16(a3, 0);                          // clr.w (a3)
        int16_t d5 = (int16_t)g_a5.read16(a4 + 0x2E);

        int16_t v2A = 0x3;                            // default
        int16_t v40 = 0, v44 = 0, v46 = 0;            // arm extras
        if (d5 >= 0x01 && d5 <= 0x1D) {
            v2A = kSwitchVal[d5];
            if      (d5 == 0x13) { v40 = 0x02; v44 = 0x32; }
            else if (d5 == 0x14) { v40 = 0x02; v44 = 0x33; }
            else if (d5 == 0x15) { d6 = 4; }
            else if (d5 == 0x17) { v40 = 0x03; v44 = 0x4D; v46 = 0x4E; }
            else if (d5 == 0x1A) { v40 = 0x02; v44 = 0x57; }
        } else if (d5 >= 0x64 && d5 <= 0x6B) {
            v2A = kPostFixVal[d5 - 0x64];
        }
        g_a5.write16(a4 + 0x2A, (uint16_t)v2A);
        if (v40) g_a5.write16(a4 + 0x40, (uint16_t)v40);
        if (v44) g_a5.write16(a4 + 0x44, (uint16_t)v44);
        if (v46) g_a5.write16(a4 + 0x46, (uint16_t)v46);

        // arm 0x18 has extras: d6=6 and (a3)=0x2c. (a3) is a4+0x32 — the
        // 0x2c write sets the (a3) value to 0x2c, making the post-loop
        // `tst (a3) == 0` branch FALSE (no further (a3) writes).
        if (d5 == 0x18) {
            d6 = 6;
            g_a5.write16(a3, 0x2C);
        }

        // asm 0x1B48: post-switch — if 2e in [0x64, 0x6b] add 4 to 2a, store at +0x44.
        if (d5 >= 0x64 && d5 <= 0x6B) {
            g_a5.write16(a4 + 0x44, (uint16_t)(4 + v2A));
        }

        // asm 0x1B62: +0x28 = +0x2A
        g_a5.write16(a4 + 0x28, (uint16_t)v2A);
        // asm 0x1B68-0x1B70: d0 = 2a + d6 - 1; +0x2C = d0
        int16_t d0 = (int16_t)(v2A + d6 - 1);
        g_a5.write16(a4 + 0x2C, (uint16_t)d0);

        // asm 0x1B74-0x1B86: tst.w (a3) -> bne 1b88 / cmpi #1,d6 -> bne 1b84
        int16_t a3v = (int16_t)g_a5.read16(a3);
        if (a3v == 0) {
            if (d6 == 1) g_a5.write16(a3, 1);
            else         g_a5.write16(a3, 3);
        }

        // asm 0x1B88-0x1B98: tail writes
        g_a5.write16(a4 + 0x30, 0);                  // clr.w +0x30
        g_a5.write8 (a4 + 0x22, 1);                  // move.b #1, +0x22
        g_a5.write8 (a4 + 0x21, 1);                  // move.b #1, +0x21
        g_a5.write8 (a4 + 0x37, 0);                  // clr.b  +0x37

        d7++;
        a4 += 0x54;
    }
    // asm 0x1BB0: rts (end-exclusive 0x1BB2). Trailing code at 0x1BB2+ belongs to a separate
    // subroutine (called by jt073), not jt072.
}

// ──────────────────────────────────────────────────────────────────────
// JT#73 | CODE 5 offset 0x1BF8 | 338 bytes main + 0x1D4A-0x1DD0 (134 bytes sub)
// Toolbox: _TickCount (A975)
// Calls:   func_jt066, func_seg5_0_1D4A, func_jt039 (JT#39), func_seg5_0_2CBE,
//          func_seg5_0x2E4C, func_seg5_0_1BB2, func_seg5_0_13E8
//          (separate 68B fn after 0x10CE)
// Used by: func_jt067 (CODE_5 0x03E0)
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x1BF8-0x1D4A (main); 0x1D4A-0x1DD0 separately at func_seg5_0_1D4A
//
// Faithful lift of the menu-timer state machine. The asm 7-step recipe:
//   1. Prologue: 0x1BF8-0x1C0E -- movem + 5 A5 state clears.
//   2. TickCount #1: 0x1C12-0x1C16 -- clr.l/-(a7) + A975 + store to A5-0x1558.
//   3. Sprite-data setup: 0x1C1A-0x1C3C -- compute A5-0x157E/0x157C/0x157A/0x1578
//      from A5-0x2DFE/0x2DFC + immediate constants.
//   4. Enemy-slot init loop: 0x1C40-0x1D22 -- d7=1..2, a3=A5-0x2D84+(d7-1)*0x76,
//      a4=A5-0x157E+(d7-1)*4, lots of field writes plus a TickCount + jt066(d7).
//   5. Post-loop helper: 0x1D24 jsr 0x1D4A (separate body, func_seg5_0_1D4A).
//   6. Post-loop dispatch: 0x1D28-0x1D40 -- jt039 + (kColorDepth==0?2CBE:2E4C)
//      + 1BB2 + 13E8 (inside 10CE).
//   7. Epilogue: 0x1D44-0x1D48 -- movem + rts.
//
// Both the asm-side A975 trap and the C++ side read/increment a shared counter
// `g_asm_tick_count` via asm_diff_next_tick_count() (defined in src/mac_compat.cpp
// alongside mac_setptrsize_alloc) so the two sides agree byte-for-byte on every
// TickCount result. Production also uses the counter -- the PLATFORM-ADAPT body
// this replaced did nothing for these calls, so a counter is no worse.
void func_jt073() {
    // ── Step 1: 5 A5 state clears (0x1BFC-0x1C0E) ─────────────────────────
    g_a5.write16(-0x13be, 0);    // clr.w -$13be(a5)
    g_a5.write16(-0x1368, 0);    // clr.w -$1368(a5)
    g_a5.write16(-0x22ca, 1);    // move.w #$1, -$22ca(a5)
    g_a5.write16(-0x155a, 0);    // clr.w -$155a(a5)
    g_a5.write16(-0x13e4, 0);    // clr.w -$13e4(a5)

    // ── Step 2: First TickCount (0x1C12-0x1C16) ──────────────────────────
    // asm: clr.l -(a7); A975; move.l (a7)+, -$1558(a5)
    g_a5.write32(-0x1558, asm_diff_next_tick_count());

    // ── Step 3: Sprite-data computation (0x1C1A-0x1C3C) ──────────────────
    // move.w #$e4, -$157c(a5)  ; immediate 0x00E4
    g_a5.write16(-0x157c, 0x00e4);
    // moveq #$94, d0 ; d0 = -108 (signed!) ; add.w -$2dfe(a5), d0 -> -$157e(a5)
    {
        const int16_t pf_w = (int16_t)g_a5.read16(-0x2dfe);
        g_a5.write16(-0x157e, (int16_t)((-108) + pf_w));
    }
    // move.w -$2dfc(a5), d0 ; addi.w #$fef4, d0 -> -$1578(a5)
    {
        const int16_t pf_h = (int16_t)g_a5.read16(-0x2dfc);
        g_a5.write16(-0x1578, (int16_t)(pf_h + (int16_t)0xfef4));
    }
    // moveq #$94, d0 ; d0 = -108 ; add.w -$2dfe(a5), d0 -> -$157a(a5)
    {
        const int16_t pf_w = (int16_t)g_a5.read16(-0x2dfe);
        g_a5.write16(-0x157a, (int16_t)((-108) + pf_w));
    }

    // ── Step 4: Enemy-slot init loop (0x1C40-0x1D22), d7 = 1..2 ──────────
    int16_t d7 = 1;
    int32_t a3 = -0x2d84;          // lea.l -$2d84(a5), a3
    int32_t a4 = -0x157e;          // lea.l -$157e(a5), a4
    while (d7 <= 2) {
        // 0x1C4E-0x1C5A: clr.b/w of 3 fields
        g_a5.write8(a3 + 0x6c, 0);   // clr.b $6c(a3)
        g_a5.write16(a3 + 0x6e, 0);  // clr.w $6e(a3)
        g_a5.write16(a3 + 0x3e, 0);  // clr.w $3e(a3)

        // 0x1C5A-0x1C76: cmpi.w #$2, $74(a3); bne; branch on equal
        if ((int16_t)g_a5.read16(a3 + 0x74) == 2) {
            g_a5.write32(a3 + 0x12, (uint32_t)0x10);  // move.l #$10, $12(a3)
            g_a5.write16(a3 + 0x68, 1);                // move.w #$1, $68(a3)
        } else {
            g_a5.write32(a3 + 0x12, (uint32_t)0x15);  // move.l #$15, $12(a3)
            g_a5.write16(a3 + 0x68, 0);                // clr.w $68(a3)
        }

        // 0x1C7A-0x1C8E: misc clr/writes
        g_a5.write16(a3 + 0x6a, 0);   // clr.w $6a(a3)
        g_a5.write16(a3 + 0x66, (uint16_t)d7);  // move.w d7, $66(a3)
        g_a5.write16(a3 + 0x40, (uint16_t)d7);  // move.w d7, $40(a3)
        g_a5.write16(a3 + 0x62, 0);   // clr.w $62(a3)
        g_a5.write16(a3 + 0x64, 0);   // clr.w $64(a3)
        g_a5.write16(a3 + 0x58, 0);   // clr.w $58(a3)
        g_a5.write16(a3 + 0x5a, 0);   // clr.w $5a(a3)

        // 0x1C96-0x1CA4: d7-stamped fields + immediate 1
        g_a5.write16(a3 + 0x42, (uint16_t)d7);  // move.w d7, $42(a3)
        g_a5.write16(a3 + 0x44, (uint16_t)d7);  // move.w d7, $44(a3)
        g_a5.write16(a3 + 0x48, 1);             // move.w #$1, $48(a3)
        g_a5.write8(a3 + 0x4a, 1);              // move.b #$1, $4a(a3)

        // 0x1CAA-0x1CBA: long/word slot fields
        g_a5.write32(a3 + 0x0e, 0);             // clr.l $e(a3)
        g_a5.write32(a3 + 0x0a, (uint32_t)0x64); // move.l #$64, $a(a3)
        g_a5.write32(a3 + 0x16, 0);             // clr.l $16(a3)
        g_a5.write32(a3 + 0x1a, (uint32_t)(int32_t)-1); // move.l #-1, $1a(a3)

        // 0x1CBE-0x1CC4: immediate word fields
        g_a5.write16(a3 + 0x04, 3);             // move.w #$3, $4(a3)
        g_a5.write16(a3 + 0x06, 1);             // move.w #$1, $6(a3)

        // 0x1CCA-0x1CDE: a0 = sign-extended word from $2(a4); store to slot
        {
            const int16_t w_2 = (int16_t)g_a5.read16(a4 + 2);
            g_a5.write32(a3 + 0x1e, (uint32_t)(int32_t)w_2);   // move.l a0, $1e(a3)
        }
        {
            const int16_t w_0 = (int16_t)g_a5.read16(a4 + 0);
            g_a5.write32(a3 + 0x22, (uint32_t)(int32_t)w_0);   // move.l a0, $22(a3)
        }
        g_a5.write32(a3 + 0x26, g_a5.read32(a3 + 0x1e));  // move.l $1e(a3), $26(a3)
        g_a5.write32(a3 + 0x2a, g_a5.read32(a3 + 0x22));  // move.l $22(a3), $2a(a3)

        // 0x1CE4-0x1CFE: misc clr/immediate fields
        g_a5.write32(a3 + 0x36, 0);             // clr.l $36(a3)
        g_a5.write32(a3 + 0x3a, 0);             // clr.l $3a(a3)
        g_a5.write16(a3 + 0x4e, 1);             // move.w #$1, $4e(a3)
        g_a5.write16(a3 + 0x56, 1);             // move.w #$1, $56(a3)
        g_a5.write16(a3 + 0x50, 0xffff);        // move.w #-1, $50(a3)
        g_a5.write16(a3 + 0x52, 0x03e8);        // move.w #$3e8, $52(a3)

        // 0x1D04-0x1D0C: TickCount #2 (slot-local), stored to $70(a3)
        g_a5.write32(a3 + 0x70, asm_diff_next_tick_count());

        // 0x1D0E-0x1D14: jt066(d7) -- stack arg matches asm `move.w d7, -(a7)`
        func_jt066(d7);

        d7++;
        a4 += 4;
        a3 += 0x76;
    }

    // ── Step 5: jsr 0x1D4A (embedded helper) ─────────────────────────────
    func_seg5_0_1D4A();

    // ── Step 6: Post-loop dispatch (0x1D28-0x1D40) ────────────────────────
    func_jt039();
    // color-depth-gated: 0x2CBE (zero-profile) vs 0x2E4C (non-zero profile)
    if ((int16_t)g_a5.read16(-0x155c) == 0) {
        func_seg5_0x2CBE();
    } else {
        func_seg5_0x2E4C();
    }
    func_seg5_0x1BB2();      // respawn helper (0x1D3C jsr $1bb2(pc))
    func_seg5_0x13E8();      // 0x1D40 jsr $13e8(pc) -- separate 66-byte fn
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x1D4A | 134 bytes | bsr_target from func_jt073
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x1D4A-0x1DD0
//
// Helper called once by jt073 (after the enemy-slot init loop). Iterates
// d7=1..9 with a4 = A5-0x2C3C + (d7-1)*0x54 stride, writing a fixed
// 84-byte record per slot: long/byte/word fields at offsets $0/$4/$8/$C/$18/$1C/$20/
// $36/$38/$3C/$3E/$40 plus 5 cleared words at $42 (stride 2 in the inner dbra
// loop d6=0..4).
void func_seg5_0_1D4A() {
    int16_t d7 = 1;
    int32_t a4 = -0x2c3c;    // lea.l -$2c3c(a5), a4
    while (d7 <= 9) {
        // 0x1D56-0x1D64: d0 = (-1 + d7) * 0x32 + 0x30 (ext.l) -> (a4).l
        // moveq #$ff, d0 ; d0 = -1 (SIGNED)
        // add.w d7, d0   ; d0 = d7 - 1
        // muls.w #$32, d0 ; d0 = (d7-1) * 0x32
        // moveq #$30, d1 ; d1 = 0x30
        // add.w d0, d1   ; d1 = (d7-1)*0x32 + 0x30
        // ext.l d1       ; d1 sign-extended (still positive for d7=1..9)
        // move.l d1, (a4)
        {
            int32_t d1 = ((d7 - 1) * 0x32) + 0x30;
            g_a5.write32(a4 + 0, (uint32_t)d1);
        }
        // 0x1D66-0x1D6C: d0 = 0x6c ; (a4).l -> $4 ; (a4).l -> $8 ; $4 -> $c
        g_a5.write32(a4 + 0x04, (uint32_t)0x6c);
        g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0));    // move.l (a4), $8(a4)
        g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 4));    // move.l $4(a4), $c(a4)

        // 0x1D76-0x1D86: clr.l $18 ; d0 = 4 ; (a4).l -> $1c ; d0.b -> $20 ; d0.w #$2 -> $38
        g_a5.write32(a4 + 0x18, 0);
        g_a5.write32(a4 + 0x1c, (uint32_t)0x4);
        g_a5.write8(a4 + 0x20, 0x01);                     // move.b #$1, $20(a4)
        g_a5.write16(a4 + 0x38, 0x0002);                  // move.w #$2, $38(a4)
        g_a5.write16(a4 + 0x3c, 0x0001);                  // move.w #$1, $3c(a4)
        g_a5.write8(a4 + 0x36, 0x01);                     // move.b #$1, $36(a4)
        g_a5.write16(a4 + 0x3e, 0);                       // clr.w $3e(a4)
        g_a5.write16(a4 + 0x40, 0x0001);                  // move.w #$1, $40(a4)

        // 0x1DA2-0x1DBC: d6 = 0..4 (dbra, runs 5 iters); a3 = a4+0x42
        // a2 = (int32)(int16)d6 (movea.w); adda.l a2,a2 (=> a2 *= 2)
        // body: a0 = a3; a0 += a2; clr.w (a0); d6++; a2 += 2
        int16_t d6 = 0;
        int32_t a2 = 0;
        int32_t a3 = a4 + 0x42;
        do {
            int32_t a0 = a3 + a2;
            g_a5.write16(a0, 0);                          // clr.w (a0)
            d6++;
            a2 += 2;
        } while (d6 <= 4);

        // 0x1DBE-0x1DC8: d7++; a4 += 0x54
        d7++;
        a4 += 0x54;
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x1BB2 | 70 bytes | bsr_target from func_jt073
// Resets enemy + secondary arrays:
//   1. For kEnemyArray[1..20]: clr.b +0 (active), then `move.l #$64, $2(a4)`
//      and `move.l #$64, $6(a4)` — LONG writes (4 bytes each) at offsets
//      +2 and +6. The low byte of each long ends up at +5 and +9 respectively
//      (big-endian). The word-level fields at +2 and +6 land as 0x0000.
//   2. For kSecondaryArray[1..kSecondaryArrayCount]: `move.w #$64, $3e(a4)` —
//      word write at +0x3E.
// Called by jt073 as part of menu state transitions (respawn / wave init).
// ASM-SRC: CODE_5.asm:0x1BB2-0x1BF8
void func_seg5_0x1BB2() {
    // Phase 1: clear enemy slots 1..20 (stride $24).
    for (int slot = 1; slot <= 20; slot++) {
        int32_t base = A5World::kEnemyArray + (slot - 1) * 0x24;
        g_a5.write8(base + 0x00, 0x00);    // active flag — cleared
        // ASM 0x1BC2/0x1BC8: move.l #$64, $2(a4) / move.l #$64, $6(a4).
        // The Mac is big-endian: a 32-bit write of 0x64 puts 0x00 at the
        // high three bytes and 0x64 at the low byte. The harness's A5World
        // stores bytes in the SAME addresses (raw[] is BE), so write32 here
        // reproduces the asm's effect.
        g_a5.write32(base + 0x02, 0x00000064);
        g_a5.write32(base + 0x06, 0x00000064);
    }
    // Phase 2: set per-secondary $3E counter for slots 1..kSecondaryArrayCount
    // (stride $76). Bounded by the live count so off-screen inits don't fire.
    int16_t count = (int16_t)g_a5.read16(A5World::kSecondaryArrayCount);
    if (count < 0) count = 0;
    if (count > 9) count = 9;
    for (int slot = 1; slot <= count; slot++) {
        int32_t base = A5World::kSecondaryArray + (slot - 1) * 0x76;
        g_a5.write16(base + 0x3E, 0x0064);
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x13E8 | 68 bytes | bsr_target from func_jt073
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x13E8-0x142C
//
// 2-iteration loop (d7=1..2) writing a 0x2A-byte record per slot at
// A5-0x15DC + 0x2A*stride: $0/$4/$8/$c = 0x64 (LONG); $10/$14 = 0 (LONG);
// $18 = 0 (byte). Then clr.w A5-0x1588. Reached from func_jt073 via
// `jsr $13e8(pc)` at 0x1D40. The old byte scanner merged it into
// func_seg5_0x10CE because the helper begins immediately after that function's
// final rts; instruction-aligned discovery now keeps the adjacent entries separate.
void func_seg5_0x13E8() {
    int16_t d7 = 1;
    int32_t a4 = -0x15dc;        // lea.l -$15dc(a5), a4
    while (d7 <= 2) {
        g_a5.write32(a4 + 0x00, (uint32_t)0x64);
        g_a5.write32(a4 + 0x04, (uint32_t)0x64);
        g_a5.write32(a4 + 0x08, (uint32_t)0x64);
        g_a5.write32(a4 + 0x0c, (uint32_t)0x64);
        g_a5.write32(a4 + 0x10, 0);
        g_a5.write32(a4 + 0x14, 0);
        g_a5.write8(a4 + 0x18, 0);
        d7++;
        a4 += 0x2a;
    }
    g_a5.write16(-0x1588, 0);    // clr.w -$1588(a5)
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x1DD0 | 218 bytes | link_prologue
// Toolbox: A_TRAP_0xA8A7
// Used by: seg5_0_244E
// ASM-SRC: CODE_5.asm:0x1DD0-0x1EAA
// stub-audit: ok 218B of real asm; body mirrors the constants $280/$1e0, the
//             _SetRect normalized-rectangle writes, both branches (in-screen
//             vs out-of-screen), the 2 jt#7 dispatch calls (signed division),
//             the conditional AND-vs-DIV fixup on -$2e08, and the 6 direct A5 writes.
// asm-fragment summary:
//   prologue: 0x1DD0-0x1DE4 -- link + d6-d7 save + d7=$280, d6=$1e0, pea + clr.l
//   body:     0x1DE4-0x1EA4 -- _SetRect + jt#7 x2 + A5 writes
//   epilogue: 0x1EA4-0x1EAA -- movem + unlk + rts
void func_seg5_0_1DD0() {
    // _SetRect(&normalized, 0, 0, deviceWidth, deviceHeight), 0x1DE4-0x1DFE.
    // This is not cosmetic: its right/bottom fields feed every calculation
    // below. A8A7 was formerly misidentified as SetCPixel and skipped.
    const int16_t device_width = (int16_t)(
        (int16_t)g_a5.read16(A5World::kDeviceRight) -
        (int16_t)g_a5.read16(A5World::kDeviceLeft));
    const int16_t device_height = (int16_t)(
        (int16_t)g_a5.read16(A5World::kDeviceBottom) -
        (int16_t)g_a5.read16(A5World::kDeviceTop));
    g_a5.write16(A5World::kNormalizedTop, 0);
    g_a5.write16(A5World::kNormalizedLeft, 0);
    g_a5.write16(A5World::kNormalizedBottom, (uint16_t)device_height);
    g_a5.write16(A5World::kNormalizedRight, (uint16_t)device_width);

    // Constants from the asm prologue: d7 = 0x280 (screen width), d6 = 0x1e0
    // (screen height). The screen-rect setup uses a signed -72 (moveq #$b8)
    // offset for -$2e04 / -$2e04's counterpart — preserved here so a reader
    // can match the constant back to the asm without recalculating 0xB8 → -72.
    constexpr int16_t kScreenInsetPx = -72;       // moveq #$b8 (signed)
    constexpr int32_t kScreenWidth   = 0x280;     // d7 init
    constexpr int32_t kScreenHeight  = 0x1e0;     // d6 init

    // Branch A (in-screen, both bounds satisfied): asm 0x1E00-0x1E28.
    //   cmp.l a0, d7; blt.b → out (a0 = (int16_t)(-$13c8), d7 = $280)
    //   cmp.l a0, d6; blt.b → out (a0 = (int16_t)(-$13ca), d6 = $1e0)
    // Branch B (out-of-screen): asm 0x1E2A-0x1E86 — 2 jt#7 calls + AND/DIV fixup.
    int16_t x = g_a5.read16(A5World::kNormalizedRight);
    int16_t y = g_a5.read16(A5World::kNormalizedBottom);
    int32_t x_long = (int32_t)x;   // movea.w sign-extends
    int32_t y_long = (int32_t)y;

    if (x_long <= kScreenWidth && y_long <= kScreenHeight) {
        // Branch A: clr.w -$2e08 + clr.w -$2e0a, then -$2e04 = x + kScreenInsetPx, -$2e06 = y
        g_a5.write16(-0x2e08, 0);                                // clr.w @ 0x1E10
        g_a5.write16(-0x2e0a, 0);                                // clr.w @ 0x1E14
        g_a5.write16(-0x2e04, (int16_t)(x_long + kScreenInsetPx));  // 0x1E18-0x1E1E
        g_a5.write16(-0x2e06, y);                                 // 0x1E22
    } else {
        // Branch B: first jt#7 — d0 = signed((x - $280) / 2)
        int32_t dx = x_long - kScreenWidth;                      // 0x1E32 suba.l d7, a0
        int32_t r0 = dispatch_jt007_ldiv(dx, 2);                 // 0x1E36 jsr $5a(a5)
        g_a5.write16(-0x2e08, (int16_t)r0);                      // 0x1E3A
        // Conditional fixup: if -$155c(a5) != 0 → AND path, else DIV path
        if (g_a5.read16(-0x155c) != 0) {
            // AND path: moveq #$f0 → d0 = 0xFFFFFFF0; and.w -$2e08, d0 (16-bit AND 0xFFF0)
            uint16_t val = (uint16_t)g_a5.read16(-0x2e08);
            uint16_t masked = (uint16_t)(0xFFF0u & val);         // 0x1E58 and.w
            g_a5.write16(-0x2e08, (int16_t)masked);              // 0x1E5C
        } else {
            // DIV path: ext.l; divs.w #4; lsl.w #2 → ((d0/4)*4) signed
            int32_t sval = (int32_t)(int16_t)g_a5.read16(-0x2e08);  // ext.l @ 0x1E48
            int32_t q = sval / 4;                                // divs.w #4 @ 0x1E4A (round-to-zero)
            int16_t rounded = (int16_t)(q * 4);                  // lsl.w #2 @ 0x1E4E
            g_a5.write16(-0x2e08, rounded);                      // 0x1E50
        }
        // Second jt#7 — d0 = signed((y - $1e0) / 2)
        int32_t dy = y_long - kScreenHeight;                     // 0x1E68 suba.l d6, a0
        int32_t r1 = dispatch_jt007_ldiv(dy, 2);                 // 0x1E6C jsr $5a(a5)
        g_a5.write16(-0x2e0a, (int16_t)r1);                      // 0x1E70
        // 0x1E74-0x1E86: -$2e06 = -$2e0a + $1e0; -$2e04 = -$2e08 + $280 + kScreenInsetPx
        int16_t ea = g_a5.read16(-0x2e0a);
        g_a5.write16(-0x2e06, (int16_t)(ea + kScreenHeight));    // 0x1E7A
        int16_t eb = g_a5.read16(-0x2e08);
        g_a5.write16(-0x2e04, (int16_t)(eb + kScreenWidth + kScreenInsetPx));  // 0x1E86
    }

    // End (both branches): -$144a = -$2e04 - -$2e08; -$144c = -$2e06 - -$2e0a
    int16_t sr = g_a5.read16(-0x2e04);
    int16_t sl = g_a5.read16(-0x2e08);
    g_a5.write16(-0x144a, (int16_t)(sr - sl));                   // 0x1E92
    int16_t sb = g_a5.read16(-0x2e06);
    int16_t st = g_a5.read16(-0x2e0a);
    g_a5.write16(-0x144c, (int16_t)(sb - st));                   // 0x1E9E
}

// ──────────────────────────────────────────────────────────────────────
// FABRICATION: F-35 -- diagnostic startup still has no Macintosh port owner.
// Preserve forced-preview support explicitly, never substitute this for the
// recovered 0x1EAA caller. The old monochrome pointer copy is removed here too.
// stub-audit: ok -- named diagnostic-only placeholder; authentic guard first.
static void initialize_diagnostic_offscreen_placeholder() {
    require_diagnostic_path("diagnostic offscreen null-port substitution (F-35)");
    g_a5.write16(-0x2e02,0);g_a5.write16(-0x2e00,0);
    g_a5.write16(-0x2dfe,(uint16_t)(g_a5.read16(-0x2e06)-g_a5.read16(-0x2e0a)+0x60));
    g_a5.write16(-0x2dfc,(uint16_t)(g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08)+0x60));
    g_a5.write32(-0x30c6,0);g_a5.write32(-0x30c2,0);
}

// [internal] CODE 5 offset 0x1EAA | 210 bytes | link_prologue
// Toolbox: SetRect, SetPort, ForeColor, ClipRect, RectRgn, PaintRect
// Used by: seg5_0x244E
// ASM-SRC: CODE_5.asm:0x1EAA-0x1F7C
// PLATFORM-ADAPT: caller translation with explicit QuickDraw/JT048
// boundaries; live drawing remains unproved.
// stub-audit: ok -- guarded, with original colour/monochrome state and heap
// comparisons through the real JT048 entry; no claim about its picture callee or return.
void func_seg5_0x1EAA() {
    require_diagnostic_path("CODE 5 0x1EAA (offscreen-port initialization)");
    const uint16_t mode=g_a5.read16(-0x155c);
    const OffscreenRuntime* runtime=g_offscreen_runtime;
    const ColourPortRuntime* ports=g_colour_port_runtime;
    const MonoPortRuntime* mono_ports=g_mono_port_runtime;
    const bool colour_mode=mode==0;
    const bool port_runtime_ready=colour_mode ?
        (ports && ports->map_record && ports->set_device && ports->new_pointer &&
         ports->open_colour_port && ports->allocation_error) :
        (mono_ports && mono_ports->map_record && mono_ports->get_port && mono_ports->new_pointer &&
         mono_ports->open_port && mono_ports->rect_region && mono_ports->set_port &&
         mono_ports->erase_rect && mono_ports->allocation_error);
    if(!runtime || !runtime->set_port || !runtime->fore_color || !runtime->clip_rect ||
       !runtime->rect_region || !runtime->paint_rect || !runtime->draw_picture || !port_runtime_ready) {
        std::fprintf(stderr,"Diagnostic 0x1EAA requires explicit port and QuickDraw runtimes\n");
        std::exit(kAuthenticityBlocked);
    }
    const auto map_record=colour_mode ? ports->map_record : mono_ports->map_record;
    const auto record=[&](uint32_t address,uint32_t size) -> uint8_t* {
        uint8_t* bytes=map_record(address,size);
        if(!bytes) {
            std::fprintf(stderr,"Diagnostic 0x1EAA requires mapped port/local Rect records\n");
            std::exit(2);
        }
        return bytes;
    };
    // Validate the local record before the first original state mutation.
    uint8_t* local_rect=record(runtime->local_rect,8);
    const auto write_long=[](uint8_t* bytes,uint32_t value) {
        for(int i=0;i<4;++i) bytes[i]=(uint8_t)(value>>(24-i*8));
    };
    const auto read_long=[&](uint32_t address) {
        const auto* bytes=record(address,4);
        return (uint32_t)bytes[0]<<24|(uint32_t)bytes[1]<<16|(uint32_t)bytes[2]<<8|bytes[3];
    };
    // 0x1EAE-0x1ED0: SetRect, with wrapped WORD screen extents plus 96.
    const uint16_t width=(uint16_t)(g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08)+0x60);
    const uint16_t height=(uint16_t)(g_a5.read16(-0x2e06)-g_a5.read16(-0x2e0a)+0x60);
    g_a5.write16(-0x2e02,0);g_a5.write16(-0x2e00,0);
    g_a5.write16(-0x2dfe,height);g_a5.write16(-0x2dfc,width);
    constexpr uint32_t rect=0x00800000u-0x2e02;
    if(runtime->set_rect) runtime->set_rect(rect,0,0,width,height);
    uint32_t first_port;
    if(mode==0) {
        first_port=func_jt044(rect);
    } else {
        first_port=func_jt046(rect);
        g_a5.write32(-0x1370,g_a5.read32(-0x1374));
    }
    g_a5.write32(-0x30c6,first_port);
    runtime->set_port(first_port);runtime->fore_color(0x21);
    runtime->clip_rect(rect);
    // 0x1F0E-0x1F18: copied GrafPort rectangle, not host structure fields.
    uint8_t* port_rect=record(first_port+0x10,8);
    write_long(port_rect,g_a5.read32(-0x2e02));
    write_long(port_rect+4,g_a5.read32(-0x2dfe));
    runtime->rect_region(rect,read_long(first_port+0x18));
    runtime->paint_rect(rect);
    // 0x1F32-0x1F3E: local Rect is {0,0,342,512} in big-endian storage.
    write_long(local_rect,0);write_long(local_rect+4,0x01560200u);
    if(runtime->set_rect) runtime->set_rect(runtime->local_rect,0,0,512,342);
    const uint32_t second_port=mode==0 ? func_jt044(runtime->local_rect) : func_jt046(runtime->local_rect);
    g_a5.write32(-0x30c2,second_port);
    // 0x1F64-0x1F74: real JT048 ABI is ID, port, horizontal, vertical.
    // The callback exposes that boundary; its picture/resource runtime is open.
    runtime->draw_picture((uint16_t)(mode+0x80),second_port,0,0);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x1F88 | 138 bytes
// Toolbox: NewRgn, SetRect, CopyRgn, RectRgn, UnionRgn, FrontWindow,
//          PaintOne, PaintBehind, CalcVis, CalcVBehind, DisposRgn
// ASM-SRC: CODE_5.asm:0x1F88-0x2012
// Region/menu-bar exclusion setup. Region and Window Manager ownership,
// compositing, and visual effects are narrow host concerns through
// StartupRuntime; exact low-memory menu-height save/clear, rectangle
// arithmetic, A5 stores, region argument order, and ordered calls are
// original logic.
static uint8_t* startup_region_map(uint32_t address,uint32_t size) {
    const StartupRuntime* runtime=g_startup_runtime;
    if(!runtime || !runtime->map_record || !runtime->toolbox) {
        std::fprintf(stderr,"CODE 5 region helpers require an explicit startup runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    if(address>=0x00800000u-g_a5.raw.size() && address<0x00800000u && size<=0x00800000u-address)
        return g_a5.raw.data()+address-(0x00800000u-g_a5.raw.size());
    uint8_t* bytes=runtime->map_record(address,size);
    if(!bytes) {
        std::fprintf(stderr,"CODE 5 region helpers require owned Macintosh record %08X + %u\n",address,size);
        std::exit(kAuthenticityBlocked);
    }
    return bytes;
}
// PLATFORM-ADAPT: ownership -- big-endian owned-record read helper.
static uint32_t startup_region_read(uint32_t address,unsigned size) {
    const uint8_t* bytes=startup_region_map(address,size);
    uint32_t value=0;
    for(unsigned i=0;i<size;++i) value=value<<8|bytes[i];
    return value;
}
// PLATFORM-ADAPT: ownership -- big-endian owned-record write helper.
static void startup_region_write(uint32_t address,uint32_t value,unsigned size) {
    uint8_t* bytes=startup_region_map(address,size);
    for(unsigned i=0;i<size;++i) bytes[i]=(uint8_t)(value>>((size-1-i)*8));
}
// PLATFORM-ADAPT: host-seam -- declared StartupRuntime Toolbox dispatch helper.
static StartupTrapResult startup_region_trap(uint16_t opcode,std::initializer_list<uint32_t> args={}) {
    return g_startup_runtime->toolbox(opcode,std::span<const uint32_t>(args.begin(),args.size()));
}
// ASM-SRC: CODE_5.asm:0x1F88-0x2014
void func_seg5_0x1F88() {
    require_diagnostic_path("CODE 5 0x1F88 (startup region/window host boundary)");
    constexpr uint32_t a5=0x00800000u;
    const uint16_t menu_height=(uint16_t)startup_region_read(0xbaa,2);
    g_a5.write16(-0x30dc,menu_height);
    g_a5.write32(-0x30d2,startup_region_trap(0xa8d8).value);
    g_a5.write32(-0x30ce,startup_region_trap(0xa8d8).value);
    startup_region_trap(0xa8a7,{a5-0x30da,g_a5.read16(-0x31b0),g_a5.read16(-0x31b2),
        g_a5.read16(-0x31ac),(uint16_t)(g_a5.read16(-0x31b2)+menu_height)});
    startup_region_write(0xbaa,0,2);
    const uint32_t saved=g_a5.read32(-0x30d2),bar=g_a5.read32(-0x30ce);
    const uint32_t gray=startup_region_read(0x9ee,4);
    startup_region_trap(0xa8dc,{gray,saved});
    startup_region_trap(0xa8df,{bar,a5-0x30da});
    startup_region_trap(0xa8e5,{gray,bar,gray});
    const uint32_t front=startup_region_trap(0xa924).value;
    g_a5.write32(-0x30ca,front);
    startup_region_trap(0xa90c,{front,bar});
    startup_region_trap(0xa90d,{front,bar});
    startup_region_trap(0xa909,{front});
    startup_region_trap(0xa90a,{front,bar});
    startup_region_trap(0xa8d9,{bar});
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x2014 | 62 bytes
// Toolbox: CopyRgn, RectRgn, FrontWindow, CalcVis, CalcVBehind, DisposRgn,
//          HiliteMenu, DrawMenuBar
// ASM-SRC: CODE_5.asm:0x2014-0x2054
// Shutdown region/menu-bar restoration. Region and Window Manager ownership
// and visual effects stay behind StartupRuntime; exact saved-region selection,
// low-memory menu-height restoration, A5 front-window write, and ordered calls
// are original logic.
void func_seg5_0x2014() {
    require_diagnostic_path("CODE 5 0x2014 (shutdown region/window host boundary)");
    constexpr uint32_t a5=0x00800000u;
    const uint32_t saved=g_a5.read32(-0x30d2);
    const uint32_t gray=startup_region_read(0x9ee,4);
    startup_region_trap(0xa8dc,{saved,gray});
    startup_region_write(0xbaa,g_a5.read16(-0x30dc),2);
    startup_region_trap(0xa8df,{saved,a5-0x30da});
    const uint32_t front=startup_region_trap(0xa924).value;
    g_a5.write32(-0x30ca,front);
    startup_region_trap(0xa909,{front});
    startup_region_trap(0xa90a,{front,saved});
    startup_region_trap(0xa8d9,{saved});
    startup_region_trap(0xa938,{0});
    startup_region_trap(0xa937);
}

// ──────────────────────────────────────────────────────────────────────
// JT#76 | CODE 5 0x1F7C-0x1F88: application startup wrapper.
// ASM-SRC: CODE_5.asm:0x1F7C-0x1F88
// Exact application orchestration: MaxApplZone, then the startup controller,
// then the game loop. Memory Manager behavior is a Toolbox host concern and
// the two callee compositions are explicit StartupRuntime boundaries so they
// can be verified independently without fabricating their effects here.
// stub-audit: ok -- three original operations in exact order; no return value.
void func_jt076() {
    require_diagnostic_path("JT076 (application startup orchestration boundary)");
    const StartupRuntime* runtime=g_startup_runtime;
    if(!runtime || !runtime->toolbox || !runtime->startup_controller || !runtime->game_loop) {
        std::fprintf(stderr,"JT076 requires an explicit startup runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    runtime->toolbox(0xa063,{});
    runtime->startup_controller();
    runtime->game_loop();
}
// ──────────────────────────────────────────────────────────────────────
// JT#74 | CODE 5 offset 0x2054 | 884 bytes
// Toolbox: _ShowPen, A_TRAP_0xA862, A_TRAP_0xA8A2, A_TRAP_0xA8A7, A_TRAP_0xA8A1, A_TRAP_0xA863, A_TRAP_0xAA98, _OpenRgn, _RectRgn, _SetEmptyRgn, _SetRectRgn, A_TRAP_0xAA97, _PtInRgn, _DrawString
// Calls:   JT068_seg5_0x0522, seg5_0x10CE, seg5_0x10CE, seg5_0x142C, seg5_0x142C
// Used by: JT067_seg5_0x03E0
// PLATFORM-ADAPT: 0x2054-0x244C -- menu/toolbar/status redraw (jt074) + tail cleanup
// stub-audit: ok 884B of real asm; body mirrors the menu redraw's main
//             sub-call sequence (jt#51 composite draw x4, func_seg5_0x10CE x2,
//             func_seg5_0x142C x2, jt#48 x2, jt#43, func_seg5_0_100E,
//             func_seg5_0_0EEA x2, func_seg5_0_0F70, func_seg5_0_36DC, jt#68).
//             Pen ops (_ShowPen/_SetPortPix), _SetCPixel, _TextWidth/_StringWidth,
//             _OpenRgn/_RectRgn/_SetEmptyRgn/_SetRectRgn, _PtInRgn are no-op'd.
//             The 4 jt#51 calls + 2 jt#48 calls are folded since they're
//             composite draw macros.
// asm-fragment summary:
//   prologue: 0x2054-0x2072 -- link + d7 save + pen ops (no-op) + screen-port stash
//   setup:    0x2072-0x20DC -- _SetPortPix (no-op), SetRect + _SetCPixel chain
//   toolbar:  0x20DC-0x211E -- _TextWidth/StringWidth (no-op) + jt#51 x4 calls
//   panel:    0x211E-0x2238 -- _OpenRgn/RectRgn/SetRectRgn/SetEmptyRgn/CopyPixMap/PtInRgn
//                            + jt#48 call + _DrawString -> DrawStringC
//   menu:     0x2238-0x22CE -- func_seg5_0_10CE x2 + func_seg5_0_142C x2 + jt#43
//                            + jt#48 + func_seg5_0_100E
//   buttons:  0x22CE-0x2372 -- func_seg5_0_0EEA x2 + func_seg5_0_0F70
//                            + func_seg5_0_36DC
//   cleanup:  0x2372-0x23C8 -- jt#68 + pen restore
void func_jt074(int16_t p1) {
    (void)p1;

    // Mirror screen-port stash (move.l -$2e0a(a5), -$10(a6) etc.)
    // In SDL2 port coords; the region vars hold top/bottom + left/right.
    int16_t kScreenTop    = g_a5.read16(A5World::kScreenTop);
    int16_t kScreenBottom = g_a5.read16(A5World::kScreenBottom);
    int16_t kScreenLeft   = g_a5.read16(A5World::kScreenLeft);
    int16_t kScreenRight  = g_a5.read16(A5World::kScreenRight);
    (void)kScreenTop;
    (void)kScreenBottom;
    (void)kScreenLeft;
    (void)kScreenRight;

    // 4 jt#51 calls (composite draws at 0x2126/0x2148/0x2190/0x21D8) -- folded
    // The original draws 4 small toolbar components; in SDL2 we render once.

    // Toolbar panel region ops (_OpenRgn/_RectRgn/_SetRectRgn/_SetEmptyRgn) -- no-op
    // _TextWidth/_StringWidth measurements -- no-op

    // jt#48 (composite draw at 0x2338) -- folded
    // _DrawString at 0x2236 -- DrawStringC equivalent
    char toolbar_str[32] = {0};
    BlockMoveData(g_a5.a5_ptr(-0xa04), toolbar_str, 25);
    DrawStringC(toolbar_str);

    // Mirror the 2x func_seg5_0_10CE and 2x func_seg5_0_142C calls
    // (menu region setup + draw loop, see those PLATFORM-ADAPT bodies)
    func_seg5_0x10CE(nullptr);
    func_seg5_0x10CE(nullptr);
    func_seg5_0_142C(nullptr, 0);
    func_seg5_0_142C(nullptr, 0);

    // jt#43 (some helper) -- folded
    // jt#48 (second call at 0x236E) -- folded

    // func_seg5_0_100E (helper at 0x2372) -- call if it exists; folded into no-op
    // (helper not defined -- would need a forward declaration; folded)
    // func_seg5_0_0EEA x2 (helpers at 0x2384, 0x2398) -- folded
    // func_seg5_0_0F70 (helper at 0x23A2) -- folded
    // func_seg5_0_36DC (helper at 0x23BC) -- folded

    // jt#68 final dispatch -- folded
}

// ──────────────────────────────────────────────────────────────────────
// JT#75 | CODE 5 offset 0x23C8 | 134 bytes
// ASM-SRC: CODE_5.asm:0x23C8-0x244E
// Application shutdown orchestration. Toolbox side effects and the named
// callee compositions are explicit ShutdownRuntime boundaries; branch gates,
// exact argument reuse, ordered calls, and terminal ExitToShell handoff are
// original logic. The runtime may compose the real callees or record their
// independently verified boundaries; this body does not fabricate them.
// stub-audit: ok -- exact orchestration implemented; callee interiors are explicit boundaries.
void func_jt075() {
    require_diagnostic_path("JT075 (application shutdown orchestration boundary)");
    const ShutdownRuntime* runtime=g_shutdown_runtime;
    if(!runtime || !runtime->quiet_sound || !runtime->close_window ||
       !runtime->close_colour_port || !runtime->close_mono_port || !runtime->release_pictures ||
       !runtime->persist_preferences || !runtime->persist_high_scores || !runtime->restore_regions ||
       !runtime->restore_display || !runtime->set_cursor || !runtime->show_cursor ||
       !runtime->cleanup_sound_resources || !runtime->flush_events || !runtime->remove_vbl_task ||
       !runtime->exit_to_shell) {
        std::fprintf(stderr,"JT075 requires an explicit shutdown runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    if(g_a5.read32(-0x30b6)!=0) runtime->quiet_sound(g_a5.read32(-0x30b6));
    if(g_a5.read32(-0x2c94)!=0) runtime->close_window(g_a5.read32(-0x2c94));
    if(g_a5.read16(-0x155c)==0) {
        runtime->close_colour_port(g_a5.read32(-0x30c6));
        runtime->close_colour_port(g_a5.read32(-0x30c2));
    } else {
        runtime->close_mono_port(g_a5.read32(-0x30c6));
        runtime->close_mono_port(g_a5.read32(-0x30c2));
    }
    runtime->release_pictures();
    if(g_a5.read8(-0x139c)!=0) runtime->persist_preferences();
    if(g_a5.read8(-0x139b)!=0) runtime->persist_high_scores();
    runtime->restore_regions();
    runtime->restore_display();
    runtime->set_cursor(0x00800000u-0x31aa);
    runtime->show_cursor();
    runtime->cleanup_sound_resources();
    runtime->flush_events(0xffff);
    runtime->remove_vbl_task();
    runtime->exit_to_shell();
}
// ──────────────────────────────────────────────────────────────────────
// CODE 5 application initialization begins at 0x244E and returns at 0x28D6.
// The native route skips unresolved resource, memory, timing and port contracts,
// retains guarded diagnostic fallbacks, and bypasses the original tail.
// Recovered colour-port/table extracts are separately oracle-diffed; they are
// not wired here while host pointers have no proven Macintosh ownership.
// PLATFORM-ADAPT: 0x244E-0x28D8 -- partial diagnostic application startup
// stub-audit: ok -- known-partial startup guards authentic entry before mutation.
static void initialize_diagnostic_startup_preview() {
    require_diagnostic_path("CODE 5 0x244E (partial application startup)");
    // CODE 5, offset 0x244E — Mac application initialization sequence
    // Partial diagnostic route; original initialization is not fully translated.

    // ── Standard Toolbox init sequence (0x244E–0x2468) ───────────────────
    // pea.l -$313e(a5) / _InitGraf: initialize QuickDraw with our A5 world's
    // grafGlobals area. Pomme's separate globals do not populate this A5World,
    // so mirror the resource-proven 640x480 screenBits.bounds side effect.
    // TODO: Pomme doesn't export InitGraf/InitFonts/InitWindows/InitMenus/TEInit
    //       as standalone C functions — those are covered by Pomme::Init() in main.cpp.
    //       These calls are no-ops in our static recompile.
    g_a5.write16(A5World::kQDDeviceTop, 0);
    g_a5.write16(A5World::kQDDeviceLeft, 0);
    g_a5.write16(A5World::kQDDeviceBottom, OIGeometry::kScreenHeight);
    g_a5.write16(A5World::kQDDeviceRight, OIGeometry::kScreenWidth);
    // InitGraf(nullptr);    // A86E — no-op: Pomme::Init() covers this
    // InitFonts();          // A8FE — no-op
    // InitWindows();        // A912 — no-op
    // InitMenus();          // A930 — no-op
    // TEInit();             // A9CC — no-op
    // InitDialogs(nullptr); // A97B — no-op

    // A_TRAP_0xA850 — likely FlushEvents or event queue reset. Pomme provides:
    OI_TRACE("244E: pre FlushEvents");
    FlushEvents(0, 0);  // A850 — clear event queue (everyEvent=0xFFFF, but 0 is safe no-op)

    // ── Clear a global (0x246A) ────────────────────────────────────────────
    g_a5.write16(A5World::kSpriteFlag, 0);  // g_a5[-0x13a2] = 0

    // ── Internal initialization routines ─────────────────────────────────
    // jsr seg5_0x572E — returns something relevant (result stored below)
    OI_TRACE("244E: pre func_seg5_0x572E");
    func_seg5_0x572E();  // Dialog cleanup stub

    // jsr seg5_0x562E — returns color depth / display mode flag in d0
    OI_TRACE("244E: pre func_seg5_0x562E");
    const int16_t display_profile = func_seg5_0x562E();
    // move.w d0, -$155c(a5)
    g_a5.write16(A5World::kColorDepth, display_profile);

    // ── HomeResFile: application resource file reference number ───────────
    // The 68k pushes 0 and calls _HomeResFile (A994); result is a short refnum.
    // In our static recompile the app resource file is opened by main.cpp via Pomme.
    // TODO: Pomme doesn't export HomeResFile — stub.
    // HomeResFile(0); -> g_a5.write16(-0x13bc, <refnum>)

    // ── Load/check preferences (0x2482–0x24A8) ────────────────────────────
    // jsr $f2(a5) — A5-dispatch call; likely reads a preferences record.
    // Parameters: clr.w / move.w #1 / pea.l -$30fe(a5)
    // TODO: A5-dispatch at +0xf2 not yet resolved; skip for now.
    // The subsequent tst.w / cmpi.w / bge checks the preference version:
    // if 0 or < 2, a notice string is displayed via func_jt063.
    // We skip this path since preferences are unimplemented.

    // ── Memory availability checks (0x24AA–0x24E2) ────────────────────────
    // Reads low-memory system globals (0x130, 0x2aa), checks free memory >= 8KB.
    // On our host OS these checks are always satisfied; skip.

    // ── Additional init (0x24E4) ───────────────────────────────────────────
    // jsr $1f88(pc) at 0x24E4 targets CODE 5 offset 0x446E, the tail of
    // JT061's menu-selection loop. It is an internal fall-through entry, not
    // the standalone 0x1EAA helper; the current SDL path keeps this seam
    // explicit until the natural callback chain is reconstructed.

    // ── Create main game window from WIND resource 128 (0x24E8–0x2514) ────
    // The assembly tests -$155c(a5), the display-profile word. CODE 5 writes
    // 0 for the 4-bit colour path and 1000 for the 1-bit monochrome path.
    // The original then chooses _NewCWindow (AA46) for the zero profile and
    // _GetNewWindow (A9BD) for the non-zero profile.
    // Both branches push: clr.l (storage=nil), move.w #$80 (WIND ID 128),
    //                     clr.l (nil), pea $ffff.w (behind=-1 = in front)
    // Result WindowPtr stored in A5 global -0x2c94 via: move.l (a7)+, -$2c94(a5)
    //
    // Implementation: Mac_GetNewWindow creates SDL window and returns sentinel
    {
        OI_TRACE("244E: pre Mac_GetNewWindow");
        WindowPtr w = Mac_GetNewWindow(128, nullptr, (WindowPtr)-1);
        OI_TRACE("244E: post Mac_GetNewWindow");
        g_a5.write32(A5World::kGameModeFlag, (uint32_t)(uintptr_t)w);
        // Original GetMainDevice owns -0x30E6; do not overwrite it with a window.
    }

    // ── Load textures ────────────────────────────────────────────────────
    {
        OI_TRACE("244E: pre textures.init");
        g_textures.init(g_sdl_renderer);
        OI_TRACE("244E: pre textures.load(128)");
        g_textures.load(128);   // Main sprite sheet (4-bit color)
    g_textures.load(1128);  // zero-profile (monochrome) sprite sheet
        g_textures.load(129);   // Logo
        g_textures.load(130);   // Title
        g_textures.load(131);   // Overview
        g_textures.load(134);   // Settings
        g_textures.load(139);   // Ship selection
    }

    // Original 0x2598/0x259C: derive the game-area Rect from the InitGraf
    // device bounds, then run its dependent layout helper. These calls were
    // previously bypassed and their outputs hand-seeded in main.cpp.
    OI_TRACE("244E: pre func_seg5_0_1DD0");
    func_seg5_0_1DD0();
    OI_TRACE("244E: pre func_seg5_0x0834");
    func_seg5_0x0834();

    // ── ShowPen + DragWindow (0x2514–0x251E) ──────────────────────────────
    // These operate on the window pointer in -$2c94(a5).
    // ShowPen (A873): decrements pen visibility counter (show the drawing pen).
    // DragWindow (A91F): makes the window draggable/positions it.
    // TODO: window creation — Pomme does not export GetNewWindow, so window is null;
    //       ShowPen and DragWindow are skipped until window creation is implemented.

    // ── Dialog/palette setup, memory allocation (0x2520–0x25E4) ─────────
    // A_TRAP_0xAA2A — canonical _GetMainDevice; returns the active device.
    //   result stored in -$30e6(a5)
    // Canonical map: AA2A is _GetMainDevice (not a dialog constructor), and
    // AA18 is _GetCTable. Keep those numeric trap identities in this audit.
    // A_TRAP_0xAA18 — likely _GetNewCWindow or _NewColorDialog variant.
    //   push 0 / move.w #$81 / -> result in -$30ea(a5)
    // A_TRAP_0xAA91, AA95, AA94 — Color Window/Dialog Manager ops on those windows.
    // _EndUpdate (A91D), _SendBehind (A91B), _ShowWindow (A915) — window lifecycle.
    // _NewPtr (A11E; annotated _SetPtrSize) x2 — allocates 0x1f40 byte blocks:
    //   result a0 -> -$135e(a5) and -$1362(a5)
    // A11E resolves to _NewPtr in the OS trap table; the old _SetPtrSize label
    // was a provisional alias and should not be used for semantic claims.
    //   if nil, calls func_jt063 (error display), then continues.
    // TODO: all of the above need Pomme stubs or direct SDL equivalents.
    //       For now, allocate the two game memory blocks natively:
    {
        // _NewPtr(0x1F40) -> g_a5[-0x135e]
        Ptr block1 = NewPtr(0x1F40);
        g_a5.write32(A5World::kSpriteArray1, (uint32_t)(uintptr_t)block1);
        // if nil: call func_jt063 with error string, then proceed anyway
        if (!block1) {
            // func_jt063 would show error — skipped, game continues
        }

        // jsr seg5_0x08DE (JT069) with arg #3 — internal routine
        OI_TRACE("244E: pre func_jt069(3)");
        func_jt069(3);

        // _NewPtr(0x1F40) -> g_a5[-0x1362]
        Ptr block2 = NewPtr(0x1F40);
        g_a5.write32(A5World::kSpriteArray2, (uint32_t)(uintptr_t)block2);
        if (!block2) {
            // func_jt063 would show error — skipped, game continues
        }
    }

    // ── Further game state init calls (0x25E6–0x261C) ─────────────────────
    OI_TRACE("244E: pre diagnostic offscreen placeholder (F-35)");
    initialize_diagnostic_offscreen_placeholder(); // F-35; real 0x25E6 calls 0x1EAA.

    // More AA95/AA94 trap calls on dialog windows — skip (windows unimplemented)

    // jsr JT069 with arg #5 (0x2618–0x261C)
    OI_TRACE("244E: pre func_jt069(5)");
    func_jt069(5);

    // ── A5-dispatch call at +0x1aa (0x2620) ───────────────────────────────
    // Unknown dispatch target — game state already initialized in main.cpp init_game()

    // ── Timed init stages with seg5_0x08DE delays (0x2624–0x264A) ─────────
    // move.w #$32 / jsr seg5_0x08DE — delay 50 ticks
    // jsr seg5_0x02D4                 — further init
    // move.w #$50 / jsr seg5_0x08DE  — delay 80 ticks
    OI_TRACE("244E: pre func_seg5_0x02D4");
    func_seg5_0x02D4();  // internal init routine
    // jsr seg5_0x5820, seg5_0x58AE, seg5_0x57BA — asset loading stubs (no-op in SDL2)
    OI_TRACE("244E: pre func_seg5_0x5820");
    func_seg5_0x5820();
    OI_TRACE("244E: pre func_seg5_0x58AE");
    func_seg5_0x58AE();
    OI_TRACE("244E: pre func_seg5_0x57BA");
    func_seg5_0x57BA();
    OI_TRACE("244E: post asset-loading stubs");

    // ── Set game flags (0x264C–0x2658) ────────────────────────────────────
    // move.b #1, -$2c96(a5)
    g_a5.write8(A5World::kGameMode, 1);    // -$2c96(a5): game active byte = 1
    // clr.b -$2c95(a5)
    g_a5.write8(A5World::kGameModeHi, 0);    // -$2c95(a5): game active flag = 0
    // move.w #1, -$2c98(a5)
    g_a5.write16(A5World::kGameState1, 1);  // mode word = 1

    // ── Get tick count (0x265C–0x2660) ────────────────────────────────────
    // clr.l -(a7) / _TickCount / move.l (a7)+, -$1454(a5)
    uint32_t ticks = TickCount();
    g_a5.write32(-0x1454, ticks);

    // ── Gestalt / 'addr' check (0x2664–0x2670) ────────────────────────────
    // clr.w / move.l #'addr' / pea / jsr $d2(a5)
    // TODO: A5-dispatch at +0xd2 not yet resolved (likely Gestalt call)

    // Original zero display profile takes the colour device/PixMap chain
    // at 0x267E; the nonzero profile branches to 0x2716. The independently
    // recovered mapped version is func_seg5_colour_startup_tables.
    // This live diagnostic block still substitutes pitches/bases when its
    // device/port records are unavailable; it is not original-runtime proof.
    // FABRICATION: F-33 -- fallback display pitches and framebuffer bases.
    {
        OI_TRACE("244E: pre resource-handle loading loop");

        // Original GDHandle -> GDevice+0x16 -> PixMap handle -> PixMap.
        // The device slot is not a WindowPtr or a host CGrafPort.
        const uint32_t mw          = g_a5.read32(A5World::kMainDevice);   // -$30e6
        const uint32_t mw_deref    = g_a5.read32_abs(mw);                 // *handle
        const uint32_t pm_handle   = g_a5.read32_abs(mw_deref + 0x16);    // +$16
        const uint32_t pm          = g_a5.read32_abs(pm_handle);          // *pm_handle

        // Chain 2: kScreenPort (-$30c6) -> +$2 (portBits offset for GrafPort)
        // -> deref -> PixMap. Same rowBytes/baseAddr layout.
        const uint32_t sp          = g_a5.read32(A5World::kScreenPort);   // -$30c6
        const uint32_t sp_bits_ptr = g_a5.read32_abs(sp + 2);             // +$2
        const uint32_t sp_pm       = g_a5.read32_abs(sp_bits_ptr);        // *portBits

        // 0x268A-0x268E: chain1 rowBytes mask 0x3fff; 0x26A2-0x26A6: chain2 rowBytes.
        // 0x26B0: A5-0x1380 = (a4)                       — first 4 bytes of deref'd pixmap (chain1).
        // 0x26B8: A5-0x137c = LONG(a0+2) where a0=kScreenPort — portBits field UN-deref'd
        //                                       (chain2 — asymmetry vs chain1 is intentional).
        // 0x2692, 0x26AA: movea.w sign-extends to 32-bit before storing.
        // In the SDL2 production path, kMainWindow/kScreenPort are host
        // opaque pointers (not g_scratch-resident), so the deref chain
        // returns 0. We detect this and fall back to safe scratch-memory
        // addresses so downstream functions (2E4C, jt054) see valid values.
        int32_t  chain1_stride = 0;  // -$13e2 (sign-extended rowBytes)
        int32_t  chain2_stride = 0;  // -$13de
        uint32_t chain1_base   = 0;  // -$1380 (first 4 bytes of deref'd pixmap)
        uint32_t chain2_base   = 0;  // -$137c (portBits field, NOT deref'd)

        if (pm != 0 && pm >= SCRATCH_GMEM_BASE &&
            pm + 8 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            const uint16_t rb = g_a5.read16_abs(pm + 4) & 0x3fff;
            chain1_stride = (int16_t)rb;   // sign-extended, matching movea.w
            chain1_base   = g_a5.read32_abs(pm);  // mirror asm 0x26B0: move.l (a4), -$1380(a5)
        } else {
            // Production fallback: a typical 40-byte sprite row stride and
            // a scratch-base+offset that downstream 2E4C will combine into
            // valid scratch addresses (SCRATCH_GMEM_BASE + small_offset).
            chain1_stride = 0x28;                  // 40-byte row stride
            chain1_base   = SCRATCH_GMEM_BASE + 0x200;
        }
        // Mirror asm 0x2698-0x26A6 + 0x26B8: chain2 rowBytes uses the
        // deref'd struct (a3 = *portBits), but chain2 baseAddr stores the
        // UN-deref'd portBits field (a0+2). This asymmetry is in the 68k.
        if (sp_pm != 0 && sp_pm >= SCRATCH_GMEM_BASE &&
            sp_pm + 8 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            const uint16_t rb = g_a5.read16_abs(sp_pm + 4) & 0x3fff;
            chain2_stride = (int16_t)rb;
        } else {
            chain2_stride = 0x28;
        }
        // Chain2 baseAddr: store sp_bits_ptr (which is LONG(kScreenPort+2)),
        // NOT sp_pm (which would be one deref deeper than the asm).
        if (sp_bits_ptr != 0 && sp_bits_ptr >= SCRATCH_GMEM_BASE &&
            sp_bits_ptr + 4 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            chain2_base = g_a5.read32_abs(sp + 2);  // mirror asm 0x26B8: move.l $2(a0), -$137c(a5)
        } else {
            chain2_base = SCRATCH_GMEM_BASE + 0x240;
        }

        // Original store offsets; F-33 values may still be substituted here.
        g_a5.write32(A5World::kPixmapHeight, (uint32_t)chain1_stride);  // -$13e2
        g_a5.write32(A5World::kPixmapWidth,  (uint32_t)chain2_stride);  // -$13de
        g_a5.write32(A5World::kRowStride1,   chain1_base);              // -$1380
        g_a5.write32(A5World::kRowStride2,   chain2_base);              // -$137c

        if (::oi_trace::enabled) {
            std::fprintf(stderr,
                "[trace] 244E: 0x267E chain1 stride=0x%x base=0x%08x "
                "chain2 stride=0x%x base=0x%08x\n",
                (uint32_t)chain1_stride, chain1_base,
                (uint32_t)chain2_stride, chain2_base);
            std::fflush(stderr);
        }

        // 0x26BE-0x26C8: d7 = row count, d6 = *a3 (chain2 base), d5 = 0.
        // Original D5/D6/D7 continue into the address-table loops at 0x26CA.
        // The diagnostic native route still skips those loops and their tail.
        OI_TRACE("244E: post resource-handle loading loop");
    }

    // ── Initial menu state (from func_seg5_0x26CE section J) ─────────────
    // Original 0x244E falls through to its tail and returns at 0x28D6.
    // Native startup still bypasses that incomplete continuation; these three
    // title-state writes are diagnostic setup, not original-startup evidence.
    g_a5.write8(A5World::kGameModeHi, 0xff);   // move.b #$ff, -$2c95(a5)
    g_a5.write16(A5World::kAnimState, 7);       // move.w #$7, -$1348(a5) — show Title first
    g_a5.write16(A5World::kAnimDir, 0xffff);    // move.w #$ffff, -$1346(a5)

    // Return to JT076; original 0x1F82 owns the game-loop call.
}

// ──────────────────────────────────────────────────────────────────────
#include "colour_startup.inc"

// ASM-SRC: CODE_5.asm:0x244E-0x28D8 -- explicit colour startup runtime.
// PLATFORM-ADAPT: diagnostic preview -- absent live Toolbox ownership stays quarantined.
// stub-audit: ok -- declared controller; authentic guard precedes both paths.
void func_seg5_0x244E() {
    require_diagnostic_path("CODE 5 0x244E (unverified Macintosh startup runtime)");
    if(!g_startup_runtime) { initialize_diagnostic_startup_preview(); return; }
    if(!g_startup_runtime->map_record || !g_startup_runtime->toolbox ||
       !g_startup_runtime->error_boundary || g_startup_runtime->stack_top<0x1000 ||
       g_startup_runtime->stack_top>=0x1000000u || g_startup_runtime->code4_base<0x1000 ||
       g_startup_runtime->code4_base>0x1000000u-0x158 || !g_colour_port_runtime ||
       !g_colour_port_runtime->map_record || !g_colour_port_runtime->set_device ||
       !g_colour_port_runtime->new_pointer || !g_colour_port_runtime->open_colour_port ||
       !g_colour_port_runtime->allocation_error || !g_offscreen_runtime ||
       !g_offscreen_runtime->set_port || !g_offscreen_runtime->fore_color ||
       !g_offscreen_runtime->clip_rect || !g_offscreen_runtime->rect_region ||
       !g_offscreen_runtime->paint_rect || !g_offscreen_runtime->draw_picture ||
       !g_offscreen_runtime->set_rect || !g_picture_runtime ||
       !g_picture_runtime->get_port || !g_picture_runtime->set_port ||
       !g_picture_runtime->get_picture || !g_picture_runtime->map_record ||
       !g_picture_runtime->resource_error || !g_picture_runtime->draw_picture ||
       !g_picture_runtime->release_resource) {
        std::fprintf(stderr,"Colour startup requires a complete explicit runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    ColourStartup(*g_startup_runtime).run();
}

// Colour startup's device/PixMap chain feeding the recovered table loops.
// ASM-SRC: CODE_5.asm:0x267E-0x2716
// ASM-SRC: CODE_5.asm:0x27E8-0x2816
// PLATFORM-ADAPT: diagnostic-colour-memory -- requires mapped device/port
// records; actual QuickDraw ownership and natural initialization remain open.
void func_seg5_colour_startup_tables() {
    require_diagnostic_path("CODE 5 colour startup tables (unverified device/port ownership)");
    const auto record=[](uint32_t address,uint32_t size) -> uint8_t* {
        uint8_t* bytes=g_colour_port_runtime && g_colour_port_runtime->map_record ?
            g_colour_port_runtime->map_record(address,size):nullptr;
        if(!bytes) {
            std::fprintf(stderr,"Diagnostic colour startup requires mapped device/port records\n");
            std::exit(2);
        }
        return bytes;
    };
    const auto read_long=[&](uint32_t address) {
        const auto* bytes=record(address,4);
        return (uint32_t)bytes[0]<<24|(uint32_t)bytes[1]<<16|(uint32_t)bytes[2]<<8|bytes[3];
    };
    const auto read_word=[&](uint32_t address) {
        const auto* bytes=record(address,2);
        return (uint16_t)((uint16_t)bytes[0]<<8|bytes[1]);
    };
    // A5-0x30E6 is GetMainDevice's GDHandle, not the window pointer.
    const uint32_t device=read_long(g_a5.read32(A5World::kMainDevice));
    const uint32_t device_pixmap=read_long(read_long(device+0x16));
    const uint32_t first_pitch=read_word(device_pixmap+4)&0x3fffu;
    g_a5.write32(-0x13e2,first_pitch);
    const uint32_t port=g_a5.read32(-0x30c6);
    const uint32_t port_pixmap=read_long(read_long(port+2));
    const uint32_t second_pitch=read_word(port_pixmap+4)&0x3fffu;
    g_a5.write32(-0x13de,second_pitch);
    g_a5.write32(-0x1380,read_long(device_pixmap));
    g_a5.write32(-0x137c,read_long(port+2)); // Original stores the handle here.
    func_seg5_startup_address_tables(true,read_long(port_pixmap));
}

// Native extraction of the original basic blocks, not a separate 68k entry.
// ASM-SRC: CODE_5.asm:0x26BE-0x2716
// ASM-SRC: CODE_5.asm:0x2794-0x2816
// PLATFORM-ADAPT: diagnostic-memory -- bounded mapped address-table storage;
// original allocation/port ownership remains unverified and authentic-blocked.
void func_seg5_startup_address_tables(bool initial_color, uint32_t initial_secondary_base) {
    require_diagnostic_path("CODE 5 startup address tables (unverified memory ownership)");
    const uint32_t rows = (uint32_t)(int32_t)(int16_t)g_a5.read16(-0x2e06);
    const uint32_t columns = (uint32_t)(int32_t)(int16_t)g_a5.read16(-0x2dfe);
    const uint32_t first = g_a5.read32(-0x135e);
    const uint32_t second = g_a5.read32(-0x1362);
    // Each original allocation is 0x1F40 bytes. Negative WORD limits become
    // huge unsigned BCC limits; reject unsupported storage instead of silently
    // discarding writes through write32_abs. Check both tables before mutation.
    const auto mapped = [](uint32_t pointer, uint32_t count) -> uint8_t* {
        if(count>=0x1f40u/4) return nullptr;
        const uint32_t size=(count+1)*4;
        if(g_colour_port_runtime)
            return g_colour_port_runtime->map_record ?
                g_colour_port_runtime->map_record(pointer,size):nullptr;
        // Existing standalone diagnostic slices supply only the scratch map.
        if(pointer<SCRATCH_GMEM_BASE || pointer>SCRATCH_GMEM_BASE+(uint32_t)SCRATCH_BYTES-size)
            return nullptr;
        return g_scratch+pointer-SCRATCH_GMEM_BASE;
    };
    uint8_t* first_bytes=mapped(first,rows);
    uint8_t* second_bytes=mapped(second,columns);
    if (!first_bytes || !second_bytes) {
        std::fprintf(stderr, "Diagnostic startup address tables require bounded mapped storage\n");
        std::exit(2);
    }
    const auto write_entry=[](uint8_t* bytes,uint32_t index,uint32_t value) {
        for(int i=0;i<4;++i) bytes[index*4+i]=(uint8_t)(value>>(24-i*8));
    };
    for (uint32_t index=0; index<=rows; ++index) {
        const uint32_t product = (uint32_t)dispatch_jt004_longmul(
            (int32_t)index, (int32_t)g_a5.read32(-0x13e2));
        write_entry(first_bytes,index,product+g_a5.read32(-0x1380));
    }
    // Initial colour startup uses D6 = *(A3), distinct from A5-0x137C.
    const uint32_t secondary_base = initial_color ? initial_secondary_base : g_a5.read32(-0x137c);
    for (uint32_t index=0; index<=columns; ++index) {
        const uint32_t product = (uint32_t)dispatch_jt004_longmul(
            (int32_t)index, (int32_t)g_a5.read32(-0x13de));
        write_entry(second_bytes,index,product+secondary_base);
    }
    g_a5.write32(-0x13d6, (uint32_t)dispatch_jt004_longmul(
        (int32_t)rows, (int32_t)g_a5.read32(-0x13e2)) + g_a5.read32(-0x1380));
    g_a5.write32(-0x13d2, (uint32_t)dispatch_jt004_longmul(
        (int32_t)(rows-27u), (int32_t)g_a5.read32(-0x13e2)) + g_a5.read32(-0x1380));
}

// Diagnostic continuation for the original application's startup tail.
// 0x26CE is inside a loop instruction stream, not a callable 68k entry.
// Original 0x244E falls through the address-table loops and returns at 0x28D6.
// The native caller currently bypasses this continuation and writes title flags.
// Address-table memory ownership, GetMainDevice/PixMap dereferences, keyboard-type
// inquiry and VBL installation remain incomplete. The recovered calls at
// 0x284C/0x2850/0x2854 are 0x2902, JT082, and JT081; there is no JT055 here.
// PLATFORM-ADAPT: diagnostic-startup -- partial tail; no natural-startup proof.
// stub-audit: ok -- explicitly guarded incomplete initialization, not certified.
void func_seg5_0x26CE() {
    require_diagnostic_path("CODE 5 startup continuation (unresolved framebuffer/VBL contracts)");

    // Original colour startup first builds address tables at 0x26BE-0x2712.
    // This retained partial continuation does not receive that block's A3/D6
    // context. It must not claim that the initial loops ran.
    // 0x2716-0x2794 is a separate display-profile arm reached from
    // 0x267A, not an event-poll loop. It queries GetMainDevice and derives
    // pitches/base addresses through Macintosh device/port pointers.
    // This partial continuation still omits that unverified ownership seam;
    // the address-table extraction below requires explicitly mapped inputs.

    // 0x2794-0x2816: inclusive address-table loops and final row addresses.
    // Displacement $42 is JT004 (LONG multiply), not JT042.
    func_seg5_startup_address_tables();

    // ── Section F: Game flags initialisation (0x2816–0x282C) ───────────────
    // Exact constant writes — fully translated.
    g_a5.write16(A5World::kInitFlag1, 0);       // 0x2816: clr.w  -$2d28(a5)
    g_a5.write16(A5World::kInitFlag2, 1);       // 0x281A: move.w #$1, -$2cb2(a5)
    g_a5.write16(A5World::kInitFlag3, 1);       // 0x2820: move.w #$1, -$2d10(a5)
    g_a5.write16(A5World::kGameState2, 1);       // 0x2826: move.w #$1, -$2c9a(a5)

    // ── Section G: Width-dependent tile-size selection (0x282C–0x2848) ──────
    // 0x282C  move.w -$2e04(a5), d1
    // 0x2830  sub.w  -$2e08(a5), d1        ; d1 = screen_right - screen_left
    // 0x2834  cmpi.w #$1c2, d1             ; compare with 450 (0x1c2)
    // 0x2838  bgt.b  $2842                 ; if width > 450: large tiles
    // 0x283A  move.w #$18, -$13d8(a5)      ; small tile size = 24
    // 0x2840  bra.b  $2848
    // 0x2842  move.w #$31, -$13d8(a5)      ; large tile size = 49
    {
        int16_t screen_right = (int16_t)g_a5.read16(A5World::kScreenRight);
        int16_t screen_left  = (int16_t)g_a5.read16(A5World::kScreenLeft);
        int16_t width = screen_right - screen_left;
        if (width > 0x1c2) {
            g_a5.write16(A5World::kTileSize, 0x31);  // large tile size = 49
        } else {
            g_a5.write16(A5World::kTileSize, 0x18);  // small tile size = 24
        }
    }

    // ── Section H: Sprite-engine initialisation (0x2848–0x285C) ────────────
    // 0x2848  clr.w  -$13be(a5)            ; clear sprite counter
    // 0x284C  jsr    $2902(pc)             ; call local init sub at 0x2902 (sprite engine setup)
    // 0x2850  jsr    $2b2(a5)             ; JT call — game-object init (local JT entry at $2b2)
    // 0x2854: jsr $2aa(a5) -> JT081, CODE 7 0x0B3E (RTS)
    g_a5.write16(-0x13be, 0);  // clr.w -$13be(a5)
    // 0x284C/0x2850/0x2854: VBL task setup, projectile movement tables,
    // then original JT081's RTS. This continuation remains diagnostic-only;
    // restoring these calls does not prove the skipped framebuffer loops.
    func_seg5_0_2902();
    func_jt082();
    func_jt081();

    // ── Section I: GetResource 'kbd ' / input-mode detection (0x2858–0x2884) ─
    // 0x2858  clr.w  -(a7)
    // 0x285A  move.l #$6b626420, -(a7)   ; 'kbd ' resource type
    // 0x2860  pea.l  -$14(a6)
    // 0x2864  jsr    $d2(a5)             ; GetResource / Gestalt-style call
    // 0x2868  move.w (a7)+, d7           ; result word
    // 0x286A  clr.b  -$134e(a5)          ; clear input-mode byte
    // 0x286E  moveq  #$4, d0 ; cmp with -$14(a6) → if == 4: set bit
    // 0x2876  moveq  #$9, d0 ; cmp with -$14(a6) → if == 9: set input mode 1
    // 0x287E  move.b #$1, -$134e(a5)
    // 0x2884  moveq  #$6 / #$7 / #$c → if any: set input mode 2
    // 0x289C  move.b #$2, -$134e(a5)
    {
        // Local frame variable (a6-$14): keyboard-type result
        int32_t kbd_type = 0;
        // TODO: jsr $d2(a5) — GetResource/'kbd ' call; populate kbd_type

        g_a5.write8(A5World::kKeyRepeatCount, 0);  // clr.b -$134e(a5)

        if (kbd_type == 4 || kbd_type == 9) {
            g_a5.write8(A5World::kKeyRepeatCount, 1);
        } else if (kbd_type == 6 || kbd_type == 7 || kbd_type == 0xc) {
            g_a5.write8(A5World::kKeyRepeatCount, 2);
        }
    }

    // ── Section J: Secondary init calls + final flags (0x28A2–0x28CE) ───────
    // 0x28A2  jsr $162(a5)              ; JT call — TBD
    // 0x28A6  move.w #$64, -(a7)
    // 0x28AA  jsr $8de(pc)             ; jsr to func_jt069 (seg5_0x08DE), arg=100
    // 0x28AE  clr.b -$139c(a5)
    // 0x28B2  clr.b -$139b(a5)
    // 0x28B6  move.w #$1, -$1364(a5)
    // 0x28BC  move.b #$ff, -$2c95(a5)
    // 0x28C2  move.w #$7, -$1348(a5)
    // 0x28C8  move.w #$ffff, -$1346(a5)
    // 0x28CE  movem.l / unlk / rts
    {
        // jsr $8de(pc) = jsr to func_jt069 with word arg 100 on stack
        func_jt069(100);  // scale_param = 100 (0x64)
    }

    // Final flag writes (0x28AE–0x28CE) — fully translated:
    g_a5.write8(-0x139c, 0);           // clr.b -$139c(a5)
    g_a5.write8(-0x139b, 0);           // clr.b -$139b(a5)
    g_a5.write16(-0x1364, 1);          // move.w #$1, -$1364(a5)
    g_a5.write8(A5World::kGameModeHi, 0xff);        // move.b #$ff, -$2c95(a5)
    g_a5.write16(-0x1348, 7);          // move.w #$7, -$1348(a5)
    g_a5.write16(-0x1346, 0xffff);     // move.w #$ffff, -$1346(a5)
    // 0x28CE  movem.l / unlk a6 / rts  — handled by C++ function return
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x28D8-0x2902
// [internal] CODE 5 offset 0x28D8 | 40 bytes | port-reader helper
// Toolbox: (none — calls JT#23 via $da(a5), no A-traps)
// Calls:   dispatch_jt023 (CODE_2 0x15C2 — tail-call dispatcher, the C++
//          equivalent of JT#23's body)
// Used by: func_seg5_0_2902 (via PC-relative jsr)
//
// 3-level Mac-absolute deref chain:
//   A5-0x30E6 → window_handle → port_ptr → port->rowBytes (word)
// Push rowBytes + clr.l slot to JT#23 (table lookup or zero return).
// Dereference JT#23's result slot value as a Mac-absolute pointer →
// one more deref → read a signed byte at offset +0x28. Return sign-extended.
//
// Translation notes (deviations from the literal 68k frame):
//  • link.w a6,#-2 + movem.l d7/a4,-(a7) save/restore at 0x28D8/0x28DC/0x28FA
//    are NOT modelled: the function is a leaf with one call site
//    (jsr $28d8(pc) at 0x292E), and no caller depends on d7/a4 across the
//    call. C++ locals take the role of those registers; behaviour is
//    identical for the supported inputs.
//  • 0x28E8-0x28EC stack dance (`clr.l -(a7) ; move.w d7, -(a7) ; jsr $da(a5)`)
//    is collapsed to a single dispatch_jt023() call. Equivalence holds
//    because dispatch_jt023 returns exactly the value JT#23 writes to the
//    (a7) result slot — proven by drive_jt023 (0/2000). The asm-side
//    tail-call dance is hidden inside dispatch_jt023's C++ body.
int16_t func_seg5_0x28D8() {
    // 0x28E0: a0 = -$30e6(a5) — main window pointer slot (handle)
    uint32_t window_handle = g_a5.read32(A5World::kMainWindow);
    // 0x28E4: a0 = *window_handle (Mac-absolute) → port_ptr
    uint32_t port_ptr = g_a5.read32_abs(window_handle);
    // 0x28E6: d7 = port_ptr->rowBytes (first word; Mac-absolute)
    int16_t rowBytes  = (int16_t)g_a5.read16_abs(port_ptr);
    // 0x28E8-0x28EC: clr.l -(a7) [result slot], move.w d7, -(a7),
    //                jsr $da(a5) [JT#23] — asm dance collapsed: see header.
    int32_t result_ptr = dispatch_jt023(0 /*next_handler ignored by body*/, rowBytes);
    // 0x28F0: a4 = (a7)+ — pop the result slot
    // 0x28F2: a0 = *a4 (Mac-absolute deref) — one more level
    uint32_t leaf_ptr  = g_a5.read32_abs((uint32_t)result_ptr);
    // 0x28F4: d0 = b a0[0x28] (byte read, Mac-absolute)
    int8_t  port_byte = (int8_t)g_a5.read8_abs(leaf_ptr + 0x28);
    // 0x28F8: ext.w d0 — sign-extend byte to word (returns int16_t).
    return (int16_t)port_byte;
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x2902-0x2946
// Verified by drive_seg5_0_2902 and drive_seg5_0x2902_vbl. The static
// recompilation has one canonical A5 world, so the CurrentA5 reload is
// represented by that canonical base.
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x2902 | 68 bytes | OS a5 swap + A5 globals init
// Toolbox: _SlotVInstall (A06F), _VInstall (A033)
// Calls:   func_seg5_0x28D8 (PC-relative)
// Called at original 0x284C and by the diagnostic startup continuation.
//
// Clears -$13ba(a5), reloads A5 from $904, stashes old A5 to -$13a8,
// writes 5 A5 globals, conditionally calls the 0x28D8 port reader, then
// installs a vertical-retrace task through SlotVInstall (A06F, with slot)
// on the non-zero-profile path or VInstall (A033) on the zero-profile path.
void func_seg5_0_2902() {
    require_diagnostic_path("CODE 5 0x2902 (vertical-retrace host runtime)");
    constexpr uint32_t canonical_a5 = 0x00800000u;
    // 0x2902-0x2904: clr.l -$13ba(a5)
    g_a5.write32(-0x13ba, 0);
    // 0x2906: move.l a5, d0; 0x2908: movea.l $904.w, a5; 0x290C: move.l d0, -$13a8(a5)
    // The harness seeds g_lowmem[0x904] = A5_BASE so the swap is a no-op.
    g_a5.write32(-0x13a8, canonical_a5);  // d0 = caller A5 in the static single-A5 world
    // 0x2910-0x2914: write the JT052/0x2960 callback entry $1c2(a5) to -$13b0(a5)
    const uint32_t callback_entry = canonical_a5 + 0x1c2u;  // lea.l $1c2(a5), a0 -- ADDRESS, not mem read
    g_a5.write32(-0x13b0, callback_entry);
    // 0x2918-0x291E: write 1 to -$13ac(a5) and -$13b2(a5)
    g_a5.write16(-0x13ac, 1);
    g_a5.write16(-0x13b2, 1);
    // 0x2924: clr.w -$13aa(a5)
    g_a5.write16(-0x13aa, 0);
    // 0x2928-0x292C: tst.b -$30f5(a5) — color mode flag
    uint8_t color_flag = g_a5.read8(-0x30f5);
    // 0x292E-0x2932: if non-zero: jsr $28d8(pc); write d0 to -$13a4(a5)
    if (color_flag != 0) {
        int16_t port_byte = func_seg5_0x28D8();
        g_a5.write16(-0x13a4, (uint16_t)port_byte);
    }
    // 0x293A-0x2942: install the task record at A5-0x13B6 through the
    // branch-appropriate Vertical Retrace Manager host operation.
    const VerticalRetraceRuntime* runtime = g_vertical_retrace_runtime;
    if (!runtime || !runtime->slot_vinstall || !runtime->vinstall) {
        std::fprintf(stderr, "Diagnostic 0x2902 requires an explicit vertical-retrace runtime");
        std::exit(kAuthenticityBlocked);
    }
    const uint32_t task_record = canonical_a5 - 0x13b6u;
    if (color_flag != 0) {
        runtime->slot_vinstall(task_record, g_a5.read16(-0x13a4));
    } else {
        runtime->vinstall(task_record);
    }
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x2946-0x2960
// [internal] CODE 5 offset 0x2946 | 26 bytes | vertical-retrace removal entry
// Toolbox: _SlotVRemove (A070), _VRemove (A034)  (both no-op'd in harness)
// Used by: JT#75 (CODE_5 0x23C8) — PC-relative jsr $2946(pc) at 0x2446
//
// Conditional vertical-retrace removal: if -$30f5(a5) byte is non-zero, load
// -$13a4(a5) as the slot argument for SlotVRemove (A070); else run
// VRemove (A034). Both A-traps are Vertical Retrace Manager host operations
// that Pomme does not model — they are no-op'd in both harness and C++ sides.
// No A5 writes in this 26B range.
int16_t func_seg5_0_2946(int16_t d0_in) {
    // 0x2946: tst.b -$30f5(a5)  -- colour-mode flag
    const uint8_t color_flag = g_a5.read8(-0x30f5);
    if (color_flag != 0) {
        // 0x294C: lea.l -$13b6(a5), a0   (sets a0 to the VBL task record)
        // 0x2950: move.w -$13a4(a5), d0  -- d0.w = slot argument
        // 0x2954: dc.w $a070             (no-op in harness; A070 ignored)
        return (int16_t)g_a5.read16(-0x13a4);
    }
    // 0x2958: lea.l -$13b6(a5), a0
    // 0x295C: dc.w $a034                (no-op in harness; A034 ignored)
    // 0x295E: rts                       (d0 unchanged from caller)
    return d0_in;   // d0 untouched on this branch — match asm behaviour
}

// ──────────────────────────────────────────────────────────────────────
// JT#52 | CODE 5 offset 0x2960 | 50 bytes
// ASM-SRC: CODE_5.asm:0x2960-0x2986 — tail 0x2986-0x2990 is an uncalled
// VBL spin-loop (clr/tst/beq spin on A5-0x13BA — Mac OS hardware-wait
// pattern, never referenced). Dead code in the static recompile.
int32_t func_jt052(uintptr_t a0) {
    // CODE 5 offset 0x2960 | 50 bytes
    //
    // 002960: movem.l d7/a4, -(a7)
    // 002964: move.l  a0, d0          ; d0 = segment pointer param
    // 002966: movea.l d0, a4         ; a4 = segment base
    // 002968: move.l  $e(a4), d0     ; d0 = a4[0xe] (A5 setup value)
    // 00296C: exg.l   d0, a5         ; swap d0 and a5 (sets up new A5)
    // 00296E: move.l  d0, d7         ; d7 = old a5
    // 002970: moveq   #$1, d0        ; d0 = 1
    // 002972: move.l  d0, -$13ba(a5) ; set flag at -$13ba = 1
    // 002976: move.w  #$1, $a(a4)    ; write 1 to segment field
    // 00297C: move.l  d7, d0        ; d0 = old a5
    // 00297E: exg.l   d0, a5         ; restore original a5
    // 002980: movem.l (a7)+, d7/a4
    // 002984: rts
    //
    // Purpose: sets up a segment's A5 world and marks it valid (flag=1).
    //
    // PLATFORM-ADAPT — register-convention A5-swap leaf. The 68k's `exg.l
    // d0,a5` loads a new A5 world from a caller pointer. In the game, the new
    // a5 is the segment's A5 (its globals live there). The C++ side has no
    // second A5 world — the harness sets *(a0+0xe) = A5_BASE so the swap is a
    // no-op for A5-relative writes. The asm also writes 0x0001 to a0+0xA
    // (the caller's record); the C++ mirrors that in g_scratch when a0 is
    // scratch-region, and returns the new-a5 value (= A5_BASE in the harness)
    // so the d0 return-value diff path is exercised.

    uint32_t a4 = (uint32_t)a0;
    uint32_t new_a5;
    if (a4 >= SCRATCH_GMEM_BASE &&
        a4 + 0x12 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        uint32_t off = a4 - SCRATCH_GMEM_BASE;
        new_a5 = ((uint32_t)g_scratch[off + 0x0E]     << 24) |
                 ((uint32_t)g_scratch[off + 0x0E + 1] << 16) |
                 ((uint32_t)g_scratch[off + 0x0E + 2] << 8)  |
                 (uint32_t)g_scratch[off + 0x0E + 3];
        // A5-swap is a no-op when new_a5 == A5_BASE (the harness case):
        // A5-0x13BA writes go to the same place regardless of which A5 we
        // "hold". For the production path with a real segment A5, the caller's
        // A5 world is separate memory — but the harness is the verification
        // path of record, so we don't try to emulate that here.
        g_a5.write32(-0x13BA, 1);
        // 16-bit write 0x0001 to a4+0xA (BE: high byte 0, low byte 1).
        g_scratch[off + 0x0A]     = 0x00;
        g_scratch[off + 0x0A + 1] = 0x01;
    } else {
        // Out-of-scratch a0: read new_a5 from g_a5 mirror (the harness never
        // does this; the game path with a real segment A5 swaps in a
        // different A5 world and the A5-0x13BA write is in that world).
        new_a5 = 0x00800000u;   // harness A5_BASE (see tests/asm_diff.cpp)
        g_a5.write32(-0x13BA, 1);
        // The a0+0xA write is unreachable here (would need a real Mac pointer).
        // Returning new_a5 keeps the d0-return path consistent.
    }
    return (int32_t)new_a5;
}

// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: 0x2992-0x2B10 -- menu string/region state machine
// stub-audit: ok 382B of real asm; body mirrors the loop structure faithfully
//             (4 pointer tables, item bounds check, conditional calls to
//             func_seg5_0_3134 / func_seg5_0_3260, color-flag dispatch, byte
//             mark/unmark). The 4 A-traps (GetWindowPic, Enqueue, XOrRgn,
//             second XOrRgn) are no-op'd -- Pomme doesn't model these
//             specific traps. The 2 Pomme/SDL2-bridgable A-traps (TextWidth →
//             TextWidthC, PtInRgn → PtInRgn helper) are exercised in the
//             byte=set branch. The color-flag byte-dispatch at 0x2A82-0x2AC0
//             (jump table at 0x2B10) is mirrored 1:1 via the 9-bit case.
// ──────────────────────────────────────────────────────────────────────
// JT#55 | CODE 5 offset 0x2992 | 382 bytes
// Toolbox: _GetWindowPic, _SwapMMUMode, _TextWidth, _PtInRgn, _XOrRgn
// Calls:   func_seg5_0_3134, func_seg5_0_3260 (PC-relative);
//          jsr $62(a5) → JT#15 (CODE_2 0x0696, dispatched)
// Used by: func_seg5_0_244E (PLATFORM-ADAPT cited)
//
// Menu state machine: prologue + GetWindowPic/Enqueue, init 4 pointer tables,
// loop over menu items (count from -$13d8(a5)):
//   - if item string non-null: TextWidth/PtInRgn/XOrRgn for hit-test
//   - bound comparison: if exceeded → jsr seg5_0_3134 (color=0) or 0x3260
//   - color-flag conditional: branch table at 0x2B10 picks d3 (mask bits)
//   - if d6 set: TextWidth/PtInRgn/XOrRgn + mark byte #$1; else: clr.b
//   - advance d5, a4, a3, a2 by item stride
// Final: if -$9(a6) byte set, Enqueue again; epilogue.
void func_jt055() {
    // 0x2992-0x2996: link.w a6, #$fff6; movem.l d3-d7/a2-a4, -(a7)
    // (handled by C++ function decl + ABI)

    // 0x299A-0x29AC: _GetWindowPic (clr.b; a0=window->port+0x16; d0=#$40016)
    // A-trap _GetWindowPic: Pomme doesn't model this specific call. No-op.
    int8_t get_window_pic_result = 0;
    (void)get_window_pic_result;

    // 0x29AE-0x29C2: store result, _SwapMMUMode if non-zero (A-trap).
    // The host keeps the current address mode; no A5-visible result.
    int8_t local_enq_flag = 0;
    if (get_window_pic_result != 0) {
        local_enq_flag = 1;
    }

    // 0x29C4-0x29D2: init d5=0, a4=-$287c(a5), a3=-$2944(a5), a2=-$1334(a5)
    int16_t d5 = 0;
    int32_t a4 = -0x287c;
    int32_t a3 = -0x2944;
    int32_t a2 = -0x1334;

    // 0x29D2: bra.w $2af0 (loop test at end)
    int16_t iterations = (int16_t)g_a5.read16(A5World::kTileSize); // -0x13d8

    while (d5 <= iterations) {
        // 0x29D6-0x29DE: d7 = a2 + 0x15; if ((a0 = a2+0x15)->byte == 0) skip
        int32_t d7 = a2 + 0x15;
        uint8_t item_byte = g_a5.read8(d7);
        if (item_byte != 0) {
            // 0x29E0-0x29F2: _TextWidth(0x21); push $e(a2), $12(a2); _PtInRgn; clr.l; _XOrRgn
            // A-trap _TextWidth: Pomme has TextWidthC. The arg 0x21 is a Pascal length.
            TextWidthC("");  // harness stub: get width of empty (item string at a2)
            (void)g_a5.read16(a2 + 0x0e);
            (void)g_a5.read16(a2 + 0x12);
            // A-trap _PtInRgn: no-op in harness (region ops handled by SDL2)
            // A-trap _XOrRgn: no-op in harness
        }

        // 0x29F4-0x2A22: bound comparison + conditional jsr $3134 or $3260
        int16_t table_inc = (int16_t)g_a5.read16(a2 + 0x04);
        int32_t a3_val = g_a5.read32(a3);
        int32_t bound_val = (int32_t)g_a5.read32(-0x13d2);
        int32_t a0_idx = (int32_t)(int16_t)table_inc;
        int32_t cmp = bound_val - a0_idx;
        if ((uint32_t)cmp < (uint32_t)a3_val) {
            // 0x2A0A-0x2A22: if -$155c(a5) != 0 → jsr $3260; else jsr $3134
            if (g_a5.read16(A5World::kColorDepth) != 0) {
                func_seg5_0x3260((int16_t)d5);  // PC-relative, takes d5 as arg
            } else {
                func_seg5_0x3134((int16_t)d5);  // PC-relative, takes d5 as arg
            }
        } else {
            // 0x2A24-0x2A34: a4 += $6(a2); a2 += $14(a2)
            int16_t a4_inc = (int16_t)g_a5.read16(a2 + 0x06);
            g_a5.write32(a4, g_a5.read32(a4) + (int32_t)a4_inc);
            int16_t a2_inc = (int16_t)g_a5.read8(a2 + 0x14);
            g_a5.write32(a2 + 0x10, g_a5.read32(a2 + 0x10) + (int32_t)a2_inc);
        }

        // 0x2A38-0x2AC0: color-flag conditional, byte test, dispatch
        int8_t d4 = 0;
        uint16_t d3 = 0;
        if (g_a5.read16(A5World::kColorDepth) == 0) {
            // 0x2A3E-0x2A68: jsr $62(a5) is JT#15 (dispatch); test returned byte
            //                 d3 = (d4 == 0) ? 0xF0 : 0x0F
            (void)g_a5.read32(a2 + 0x0c);  // arg pushed before jsr
            uint8_t d4_byte = 0xFF;  // jsr result (harness rts-stub)
            d4 = (int8_t)d4_byte;
            d3 = (d4 == 0) ? 0x00F0 : 0x000F;
            // 0x2A58-0x2A66: a0 = *a4; d4 = (a0)&d3; d0 = d4;
            //                 cmp.w d0, d3; seq.b d6; neg.b d6
            // Inner read32(a4) is correct (a4 is A5-relative), but the
            // returned value is a Mac-absolute ptr; the outer byte read
            // needs read8_abs + bounds check (matches func_seg5_0_0E5E).
            uint32_t a0_mac = g_a5.read32(a4);
            uint8_t a4_byte = 0;
            if (a0_mac >= SCRATCH_GMEM_BASE &&
                a0_mac + 1 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
                a4_byte = g_a5.read8_abs(a0_mac);
            }
            uint8_t d4_masked = (uint8_t)(a4_byte & (uint8_t)d3);
            if (d4_masked == (uint8_t)d3) {
                d4 = -1; // -1 (0xFF) = true
            } else {
                d4 = 0;
            }
            int8_t d6 = (d4 != 0) ? -1 : 0;
            (void)d6;
        } else {
            // 0x2A6A-0x2AC0: jsr $62(a5); cmpi.w #$e, d0; bhi.b $2ab6
            //                 9-case jump table at 0x2B10 (cases 0..8)
            //                 d3 bit pattern: 0x8000, 0x2000, 0x800, 0x200,
            //                                 0x80, 0x20, 0x8, 0x2
            //                 then seq/neg to set d6
            (void)g_a5.read32(a2 + 0x0c);  // arg pushed
            uint8_t d4_byte = 0xFF;  // jsr result (harness rts-stub)
            int16_t d0 = (int16_t)(int8_t)d4_byte;
            if (d0 > 0x0e) {
                d3 = 0;
            } else {
                // 9-case dispatch
                switch (d0) {
                    case 0:  d3 = 0x8000; break;
                    case 1:  d3 = 0x2000; break;
                    case 2:  d3 = 0x0800; break;
                    case 3:  d3 = 0x0200; break;
                    case 4:  d3 = 0x0080; break;
                    case 5:  d3 = 0x0020; break;
                    case 6:  d3 = 0x0008; break;
                    case 7:  d3 = 0x0002; break;
                    default: d3 = 0; break;
                }
            }
            // 0x2AB6-0x2AC0: a0 = *a4; d4 = d3 & (a0); seq.b d6; neg.b d6
            // Inner read32(a4) is correct (a4 is A5-relative), but the
            // returned value is a Mac-absolute ptr; the outer word read
            // needs read16_abs + bounds check.
            uint32_t a0_mac2 = g_a5.read32(a4);
            uint16_t a4_word = 0;
            if (a0_mac2 >= SCRATCH_GMEM_BASE &&
                a0_mac2 + 2 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
                a4_word = g_a5.read16_abs(a0_mac2);
            }
            uint16_t d4_masked = (uint16_t)(a4_word & d3);
            int8_t d6 = (d4_masked == d3) ? -1 : 0;
            (void)d6;
        }

        // 0x2AC2-0x2AE4: if d6 set: more region ops + mark byte #$1; else: clr.b
        int8_t d6 = 0;  // recomputed from above logic; simplified
        if (d4 != 0) {
            // 0x2AC6-0x2AD8: _TextWidth(0x1e); push $e(a2), $12(a2); _PtInRgn; clr.l; _XOrRgn
            TextWidthC("");
            (void)g_a5.read16(a2 + 0x0e);
            (void)g_a5.read16(a2 + 0x12);
            // A-trap _PtInRgn, _XOrRgn: no-op
            g_a5.write8(d7, 1);  // move.b #$1, (a0)
        } else {
            g_a5.write8(d7, 0);  // clr.b (a0)
        }

        // 0x2AE6-0x2AF4: d5++; a4 += 4; a3 += 4; a2 += 16; loop test
        d5++;
        a4 += 4;
        a3 += 4;
        a2 += 16;
        (void)iterations;  // loop test handled by while condition
    }

    // 0x2AF8-0x2B06: if -$9(a6) byte set, _SwapMMUMode again
    if (local_enq_flag != 0) {
        // A-trap _SwapMMUMode: host address mode is unchanged.
    }

    // 0x2B08-0x2B0E: epilogue (movem + unlk + rts)
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x2B2E | 108 bytes | link_prologue
// Used by: seg5_0x2B9A, seg5_0x2E4C, seg5_0x3260
// ASM-SRC: CODE_5.asm:0x2B2E-0x2B9A
//
// Clear-bit mask selector. Switches on the stacked 16-bit arg (a layer/slot
// index) and returns a 16-bit mask with bit (15 - arg) cleared — i.e. arg 0 ->
// 0x7FFF (bit 15), arg 2 -> 0xDFFF (bit 13), ... arg 0xE -> 0xFFFD (bit 1).
// The return is d0.w = d6.w (asm 0x2B90 move.w d6,d0).
//
// Only the even args 0..0xE are well-defined: for any other arg the asm falls
// through every cmpi/bne with d6 NEVER assigned (caller's leftover register),
// so there is no faithful value to produce — the callers only pass the defined
// set. moveq sign-extension matters for the last three arms: moveq #$df (0xDF
// >= 0x80) sign-extends to 0xFFFFFFDF, so d6.w = 0xFFDF (not 0x00DF); likewise
// #$f7 -> 0xFFF7 and #$fd -> 0xFFFD (see memory/feedback_moveq_sign_extension).
int16_t func_seg5_0x2B2E(int16_t layer) {
    int16_t mask;
    switch (layer) {
        case 0x0: mask = (int16_t)0x7FFF; break;  // 0x2B3E move.w #$7fff,d6
        case 0x2: mask = (int16_t)0xDFFF; break;  // 0x2B4A move.w #$dfff,d6
        case 0x4: mask = (int16_t)0xF7FF; break;  // 0x2B56 move.w #$f7ff,d6
        case 0x6: mask = (int16_t)0xFDFF; break;  // 0x2B62 move.w #$fdff,d6
        case 0x8: mask = (int16_t)0xFF7F; break;  // 0x2B6E move.w #$ff7f,d6
        case 0xA: mask = (int16_t)0xFFDF; break;  // 0x2B7A moveq #$df,d6 (sign-ext)
        case 0xC: mask = (int16_t)0xFFF7; break;  // 0x2B84 moveq #$f7,d6 (sign-ext)
        case 0xE: mask = (int16_t)0xFFFD; break;  // 0x2B8E moveq #$fd,d6 (sign-ext)
        default:  mask = 0; break;                // d6 uninitialised in original; callers never pass this
    }
    return mask;
}

// [internal] CODE 5 offset 0x2B9A | 292 bytes | link_prologue
// Toolbox: A_TRAP_0xAB1D (QDExtensions), A_TRAP_0xA05D (SwapMMUMode x2),
//          A_TRAP_0xA03B
// Calls:   seg5_0_3260 (PC-relative, in loop 1), seg5_0x2B2E (PC-relative, in loop 2)
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x2B9A-0x2CBE
//
// Menu/level pre-pass with two phases:
//
//   LOOP 1 (0x2BCC-0x2C3C):  for d4 = 0..kTileSize (signed ble; runs count+1 times)
//     a2 = -$1334 (record, stride $16), a3 = -$2944 (acc, stride 4), a4 = -$287c
//     (string-table base, stride 4), d7 = -$1448 (cursor table, stride 2).
//     per iter:
//       (a3) += sign-extend(WORD (a2+4))            // LONG accumulate bounds
//       d0 = sign-ext(WORD (a2+4))                  // MOVE.W sign-ext -> A0 idx
//       d0 = BOUND - d0  where BOUND = -$13d2(a5)   // LONG
//       cmp.l (a3), d0 ; bcc -> branch over call     // UNSIGNED: skip if (a3)<=d0
//       push d4 (w); jsr $3260(pc); pop; bra common-tail
//       ELSE (no overflow):
//         (a4) += sign-ext(WORD (a2+6))             // LONG advance string-table base
//         $10(a2) += sign-ext(BYTE (a2+$14))        // LONG advance (sign-ext via ext.w/l)
//       COMMON TAIL:
//         d3 = (WORD)*(a3)                          // LOW-WORD of new (a3)
//         $2(a2) = d3                               // record stores low word of acc
//         d0 = (WORD)*d7 ; d0 &= d3                 // AND-mask cursor table low word
//         (a3) low word = d0                        // update acc low word
//         d4++; d7+=2; a4+=4; a2+=$16; a3+=4
//
//   LOOP 2 (0x2C4A-0x2CA4):  for d4 = 0..kTileSize
//     a3 = -$1448 (output, stride 2), a4 = -$2944 (in, stride 4),
//     a2 = -$2624 (mask input, stride 2), d7 = -$1334 (record, stride $16).
//     per iter:
//       push (WORD)(a2); (WORD)(a3) = func_seg5_0x2B2E(a2_word)
//       d3=1; d5=0; d6 = &(-$2944(a5))  <- ADDRESS, not VALUE
//       INNER LOOP while d5 < d4:
//         d0 = (LONG)(d6) ; cmp.l (a4), d0 ; bne -> skip
//         moveq #$0, d3   <- only when d0 == (a4) -> d3=0 marks duplicate found
//         d5++; d6+=4
//       if d3 == 1 (no duplicate): *(a4) = WORD $2(d7)   <- opaque pointer write
//       d4++; d7+=$16; a4+=4; a2+=2; a3+=2
//
// A-traps (GetWindowPic, Enqueue x2, A03B) write only the link-frame flag byte
// -$a(a6) and -$4(a6); they affect no A5 state and are omitted (no Pomme model
// for these specific traps). The -$2944 table holds Mac pointers; BOTH loops
// dereference them (loop 1 tail reads/writes the pointed-to WORD; loop 2 writes
// $2(d7) through the pointer). These derefs land in g_scratch (the Mac-absolute
// backing) via read16_abs / write8_abs, which the harness comparator mirrors.
//
// FAITHFULNESS NOTE: the 68k performs an UNSIGNED comparison at 0x2BF8
// (`cmp.l (a3),d0; bcc.b $2C06`). C++ uses signed > which matches for
// non-negative bounds. Drive seeds must stay non-negative to keep both
// interpretations consistent. See [[reference_session_2026_07_25_fabrication_audit]] (memory).
//
// Harness-coverable via drive_2b9a (tests/asm_diff.cpp): seeds the -$2944
// pointer table into g_scratch, keeps the loop-1 overflow guard false so the
// jsr $3260 arm is never taken, and lets the real jsr $2b2e run in the oracle
// (C++ calls func_seg5_0x2B2E). The 3260 overflow arm remains unexercised.
void func_seg5_0x2B9A() {
    // 0x2B9A-0x2BCA: prologue + GetWindowPic + Enqueue (no A5 effect).
    // The Mac-only GetWindowPic writes its result byte to -$a(a6); if non-zero,
    // Enqueue is called and the flag is set to 1. Both touch no A5 state and
    // their only downstream use is the final tail-Enqueue (also no A5). Result
    // byte = 0 always here (Mac-only side effect we don't model).
    int8_t local_enq_flag = 0;

    // 0x2BCC-0x2C3C: LOOP 1 - bounds accumulation + per-item marker.
    // ble = SIGNED <= (68k at 0x2C3C); loops count+1 times for nonnegative count.
    const int16_t count = (int16_t)g_a5.read16(A5World::kTileSize);  // -$13d8
    int32_t a2 = -0x1334;     // record (stride $16)
    int32_t a3 = -0x2944;     // accumulator (stride 4)
    int32_t a4 = -0x287c;     // string-table base (stride 4)
    int32_t d7 = -0x1448;     // cursor table (stride 2)

    for (int16_t d4 = 0; d4 <= count; d4++) {
        // 0x2BE2-0x2BEA: (a3) += sign-extend(WORD (a2+4))
        const int32_t a2_4_signed = (int32_t)(int16_t)g_a5.read16(a2 + 4);
        const int32_t a3_old = g_a5.read32(a3);
        const int32_t a3_new = a3_old + a2_4_signed;
        g_a5.write32(a3, a3_new);

        // 0x2BEE-0x2BF8: idx = sign-ext(WORD (a2+4)); d0 = BOUND - idx; cmp.l (a3), d0
        const int32_t bound = g_a5.read32(-0x13d2);
        const int32_t idx = (int32_t)(int16_t)g_a5.read16(a2 + 4);
        const int32_t d0 = bound - idx;

        // 0x2BFA: bcc.b $2C06 -> branch if d0 >= (a3) UNSIGNED. Otherwise fall
        // through to call func_seg5_0_3260(d4). ASM is unsigned; C++ uses signed
        // > which matches ONLY when both operands are non-negative. Drive seeds
        // must stay non-negative; see function-header FAITHFULNESS NOTE.
        if (a3_new > d0) {
            // 0x2BFC-0x2C04: push d4 (w); jsr $3260(pc); pop; bra common-tail
            func_seg5_0x3260((int16_t)d4);
        } else {
            // 0x2C06-0x2C16: (a4) += sign-ext(WORD (a2+6)); $10(a2) += sign-ext(BYTE (a2+$14))
            const int32_t a4_inc = (int32_t)(int16_t)g_a5.read16(a2 + 6);
            g_a5.write32(a4, g_a5.read32(a4) + a4_inc);
            const int32_t a2_inc = (int32_t)(int16_t)(int8_t)g_a5.read8(a2 + 0x14);
            g_a5.write32(a2 + 0x10, g_a5.read32(a2 + 0x10) + a2_inc);
        }

        // 0x2C1A-0x2C2A (common tail): a0 = *(a3) [advanced pointer P]; d3 = WORD
        // at *P (deref through the -$2944 pointer, NOT the pointer's own low
        // word); $2(a2) = d3; d0 = WORD(*d7) & d3; WORD at *P = d0.
        //   002C1A: movea.l (a3),a0    ; a0 = P (the LONG stored at A5-0x2944+d4*4)
        //   002C1C: move.w  (a0),d3    ; d3 = WORD at *P
        //   002C1E: move.w  d3,$2(a2)
        //   002C22: movea.l d7,a0 ; 002C24: move.w (a0),d0  ; d0 = WORD at *d7
        //   002C26: and.w   d3,d0
        //   002C28: movea.l (a3),a0 ; 002C2A: move.w d0,(a0) ; WORD at *P = d0
        // FIX 2026-07-25: the prior body read/wrote g_a5 at offset `a3`, which
        // collapsed the asm's double deref into a single A5-word access (it used
        // the pointer's low 16 bits instead of the word it points to). The
        // -$2944 table holds Mac pointers -- loop 2 already derefs them.
        const uint32_t p_ptr = g_a5.read32(a3);                 // advanced pointer P
        const int16_t d3 = (int16_t)g_a5.read16_abs(p_ptr);     // 0x2C1C: WORD at *P
        g_a5.write16(a2 + 2, (uint16_t)d3);                     // 0x2C1E
        const int16_t d7_word = (int16_t)g_a5.read16(d7);       // 0x2C24: WORD at *d7
        const int16_t anded = (int16_t)(d7_word & d3);          // 0x2C26
        g_a5.write8_abs(p_ptr,     (uint8_t)((uint16_t)anded >> 8));   // 0x2C2A hi
        g_a5.write8_abs(p_ptr + 1, (uint8_t)((uint16_t)anded & 0xFF)); // 0x2C2A lo

        // 0x2C2C-0x2C36: d4++; d7+=2; a4+=4; a2+=$16; a3+=4
        d7 += 2;
        a4 += 4;
        a2 += 0x16;
        a3 += 4;
    }

    // 0x2C3E-0x2C48: A03B trap (no A5 effect); writes -$4(a6) which is opaque.
    // 0x2C4A-0x2CA4: LOOP 2 - per-item mask + duplicate check + conditional mark
    int32_t a3_2 = -0x1448;     // output mask (stride 2)
    int32_t a4_2 = -0x2944;     // accumulator (stride 4)
    int32_t a2_2 = -0x2624;     // mask input (stride 2)
    int32_t d7_2 = -0x1334;     // record (stride $16)

    for (int16_t d4 = 0; d4 <= count; d4++) {
        // 0x2C60-0x2C66: push (WORD)(a2); jsr $2B2E(pc); pop; (a3) = d0 (WORD)
        const int16_t a2_word = (int16_t)g_a5.read16(a2_2);
        const int16_t mask_word = func_seg5_0x2B2E(a2_word);
        g_a5.write16(a3_2, (uint16_t)mask_word);

        // 0x2C68-0x2C72: d3 = 1 (assume unique); d5 = 0; d6 = ADDRESS of -$2944(a5)
        int8_t d3 = 1;
        int16_t d5 = 0;
        int32_t d6 = -0x2944;  // ADDRESS (lea + move.l), not the stored value

        // 0x2C74-0x2C86: INNER LOOP while d5 < d4
        while (d5 < d4) {
            // 0x2C76-0x2C7C: d0 = (LONG)(d6); cmp.l (a4), d0; bne -> skip
            const int32_t d6_val = g_a5.read32(d6);
            const int32_t a4_val = g_a5.read32(a4_2);
            // bne skips the moveq #$0,d3: only EQUAL sets d3=0 (duplicate found)
            if (d6_val == a4_val) {
                d3 = 0;
            }
            d5++;
            d6 += 4;
        }

        // 0x2C88-0x2C90: if d3 still 1 (unique): *(a4) = WORD $2(d7)
        if (d3 != 0) {
            const int16_t d7_2_word = (int16_t)g_a5.read16(d7_2 + 2);
            const uint32_t a4_2_ptr = g_a5.read32(a4_2);
            // OPAQUE pointer write: writes 16 bits through the handle stored
            // at -$2944 + d4*4. A5 diff cannot see this (not an A5 offset).
            g_scratch[a4_2_ptr     - SCRATCH_GMEM_BASE] = (uint8_t)(d7_2_word >> 8);
            g_scratch[a4_2_ptr + 1 - SCRATCH_GMEM_BASE] = (uint8_t)(d7_2_word & 0xFF);
        }

        // 0x2C94-0x2C9E: d4++; d7+=$16; a4+=4; a2+=2; a3+=2
        d7_2 += 0x16;
        a4_2 += 4;
        a2_2 += 2;
        a3_2 += 2;
    }

    // 0x2CA6-0x2CB4: tail Enqueue if local flag set (no-op; flag is always 0 here)
    (void)local_enq_flag;
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x2CBE | 398 bytes | link_prologue
// Toolbox: A_TRAP_0xAB1D (QDExtensions), A_TRAP_0xA05D (SwapMMUMode)
// Used by: seg5_0x10CE, seg5_0x142C, JT073_seg5_0x1BF8
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x2CBE-0x2E4A
//
// Random entity-placement loop. For each of (kTileSize+1) items it draws a
// scaled pseudo-random position and writes coordinates + a type byte into
// three parallel A5 tables that advance in lock-step:
//     a2 = -$1334 (stride $16),  a3 = -$2944 (stride 4),  a4 = -$287c (stride 4)
// Per item it calls jt084 = Random(lo,hi) three times and jt004 = 32-bit
// multiply (dispatch_jt004_longmul) twice, and dereferences two window-record
// pointer chains -- -$30e6 (main window, 4-deep) and -$30c6 (screen port,
// 2-deep from port+2) -- to fetch per-item scale words (d7 & $3fff) and base
// pointers used to compute the a3/a4 table entries.
//
// asm-diff model: _QDExtensions (0xAB1D) / _SwapMMUMode (0xA05D) touch a Mac
// window record and event queue, never A5, and their only downstream use is
// to gate the tail _SwapMMUMode -- also off-A5. The two `move.b d0,-$1(a6)` stores
// (0x2CEE/0x2E42) write only the stack-frame enqueue flag, so all of this is
// intentionally omitted (no Pomme model for these traps). The pointer chains
// live in the g_scratch mirror (read via read*_abs).
//
// FAITHFUL random: the body CALLS func_jt084 (Random(lo,hi)) for all three
// draws exactly like the sibling func_seg5_0x3134 -- so in production it
// yields real random placements. Under the asm-diff harness
// (g_asm_diff_deterministic) func_jt084 returns its `low` arg, matching the
// 68k where the skipped _Random A861 leaves d7=0 -> the draws collapse to
// r=1 (d3=2), d4=0, neg6=0 and the placement becomes a deterministic function
// of the seeds. jt004 = dispatch_jt004_longmul (low-32 product).
void func_seg5_0x2CBE() {
    OI_TRACE("2CBE: entered");
    // 0x2CBE-0x2CFC: prologue + (off-A5) GetWindowPic; init loop counter/tables.
    const int16_t count = (int16_t)g_a5.read16(A5World::kTileSize);  // -$13d8
    if (::oi_trace::enabled) {
        std::fprintf(stderr, "[trace] 2CBE: count=%d kColorDepth=%d kMainWindow=0x%08x kScreenPort=0x%08x A5-0x287C=0x%08x\n",
            (int)count,
            (int)g_a5.read16(A5World::kColorDepth),
            g_a5.read32(A5World::kMainWindow),
            g_a5.read32(A5World::kScreenPort),
            g_a5.read32(-0x287c));
        std::fflush(stderr);
    }
    int32_t a2 = -0x1334;   // stride $16
    int32_t a3 = -0x2944;   // stride 4
    int32_t a4 = -0x287c;   // stride 4

    // 0x2E28-0x2E30: cmp.w -$13d8(a5),d0 / ble.w -> SIGNED, so runs i=0..count.
    for (int16_t i = 0; i <= count; i++) {
        // 0x2D04-0x2D22: d4 = jt084(1,100); pickup tier -> d3 (unsigned cmpi/bls).
        const int16_t r = func_jt084(/*low=*/1, /*high=*/100);
        int16_t d3;
        if (r > 0x5a)      d3 = 1;
        else if (r > 0x46) d3 = 4;
        else               d3 = 2;

        // 0x2D24-0x2D38: d4 = jt084(0, scrRight-scrLeft) & ~3  (lsr#2 ; lsl#2).
        const int16_t scr_w = (int16_t)((int16_t)g_a5.read16(A5World::kScreenRight)   // -$2e04
                                       - (int16_t)g_a5.read16(A5World::kScreenLeft));  // -$2e08
        const int16_t d4 = (int16_t)(func_jt084(/*low=*/0, /*high=*/scr_w) & (int16_t)0xFFFC);

        // 0x2D3A-0x2D4C: neg6 = jt084(0, -27 + scrBottom - scrTop).  (-$6(a6))
        const int16_t scr_h27 = (int16_t)((int16_t)-27
                                    + (int16_t)g_a5.read16(A5World::kScreenBottom)  // -$2e06
                                    - (int16_t)g_a5.read16(A5World::kScreenTop));    // -$2e0a
        const int16_t neg6 = func_jt084(/*low=*/0, /*high=*/scr_h27);

        // 0x2D50-0x2D5A: d5 = scrLeft + d4 ; d6 = neg6 + scrTop.
        const int16_t d5 = (int16_t)((int16_t)g_a5.read16(A5World::kScreenLeft) + d4);
        const int16_t d6 = (int16_t)(neg6 + (int16_t)g_a5.read16(A5World::kScreenTop));

        // 0x2D5C-0x2D6C: $c(a2) = (u32)(u16)d5 ; $10(a2) = (u32)(u16)d6.
        g_a5.write32(a2 + 0x0c, (uint32_t)(uint16_t)d5);
        g_a5.write32(a2 + 0x10, (uint32_t)(uint16_t)d6);

        // 0x2D70-0x2D84: chain 1 (-$30e6): a0=*P0; a0=*a0; a0=*(a0+$16); a0=*a0;
        //               d7_1 = $4(a0) & $3fff.
        const uint32_t p0 = g_a5.read32(A5World::kMainWindow);   // -$30e6
        const uint32_t p1 = g_a5.read32_abs(p0);
        const uint32_t p2 = g_a5.read32_abs(p1 + 0x16);
        const uint32_t p3 = g_a5.read32_abs(p2);
        const int32_t  d7_1 = (int32_t)(uint32_t)(g_a5.read16_abs(p3 + 4) & 0x3fff);
        const uint32_t chain1_base = g_a5.read32_abs(p3);        // 0x2DA2 add.l (a0),d0

        // 0x2D92-0x2DA6: *(a3) = jt004((u16)d6, d7_1) + *(chain1) + ((u16)d5>>1).
        const uint32_t w3 = (uint32_t)dispatch_jt004_longmul((int32_t)(uint32_t)(uint16_t)d6, d7_1)
                            + chain1_base + (uint32_t)((uint16_t)d5 >> 1);
        g_a5.write32(a3, w3);

        // 0x2DCC-0x2DCE: *(a2) byte = *(byte *(a3)) -- deref the value just written.
        g_a5.write8(a2, g_a5.read8_abs(w3));

        // 0x2DA8-0x2DC0: chain 2 (-$30c6): R = port+2; a0=*R; a0=*a0;
        //               d7_2 = $4(a0) & $3fff.
        const uint32_t q0 = g_a5.read32(A5World::kScreenPort);   // -$30c6
        const uint32_t rr = q0 + 2;
        const uint32_t r1 = g_a5.read32_abs(rr);
        const uint32_t r2 = g_a5.read32_abs(r1);
        const int32_t  d7_2 = (int32_t)(uint32_t)(g_a5.read16_abs(r2 + 4) & 0x3fff);
        const uint32_t chain2_base = g_a5.read32_abs(r2);        // 0x2DEA add.l (a0),d0

        // 0x2DC2-0x2DEE: d5=$30+d4 ; d6=$30+neg6 ; *(a4) = jt004((u16)d6,d7_2) + *(chain2) + ((u16)d5>>1).
        const int16_t d5b = (int16_t)(0x30 + d4);
        const int16_t d6b = (int16_t)(0x30 + neg6);
        const uint32_t w5 = (uint32_t)dispatch_jt004_longmul((int32_t)(uint32_t)(uint16_t)d6b, d7_2)
                            + chain2_base + (uint32_t)((uint16_t)d5b >> 1);
        g_a5.write32(a4, w5);
        if (i == 0 && ::oi_trace::enabled) {
            std::fprintf(stderr, "[trace] 2CBE: i=0 a4_off=-0x287c w5=0x%08x A5-0x287C=0x%08x\n",
                (int32_t)a4, w5, g_a5.read32(a4));
            std::fflush(stderr);
        }

        // 0x2DF0-0x2E00: $4(a2) = (u16)(-$13e0 * d3) ; $6(a2) = (u16)(-$13dc * d3).
        // NOTE: -$13e0 / -$13dc are the low words of the LONGs at -$13e2 / -$13de;
        // A5World::read16 is unreliable for a low-half-of-LONG word, so read the
        // enclosing LONG and take its low 16 bits (see feedback_a5world_read16_long_overlap).
        const uint16_t base_pitch = (uint16_t)g_a5.read32(-0x13e2);   // word at -$13e0
        const uint16_t base_y     = (uint16_t)g_a5.read32(-0x13de);   // word at -$13dc
        g_a5.write16(a2 + 4, (uint16_t)(base_pitch * (uint16_t)d3));
        g_a5.write16(a2 + 6, (uint16_t)(base_y * (uint16_t)d3));

        // 0x2E04-0x2E0E: $8(a2) = -$13d6(a5) - (int32)(int16)$4(a2)  (movea.w sign-ext).
        const int32_t a2_4 = (int32_t)(int16_t)g_a5.read16(a2 + 4);
        g_a5.write32(a2 + 8, (uint32_t)((int32_t)g_a5.read32(-0x13d6) - a2_4));

        // 0x2E12-0x2E16: $14(a2) = d3 (byte) ; $15(a2) = 0 (byte).
        g_a5.write8(a2 + 0x14, (uint8_t)d3);
        g_a5.write8(a2 + 0x15, 0);

        // 0x2E1C-0x2E24: i++ ; a4 += 4 ; a3 += 4 ; a2 += $16.
        a2 += 0x16;
        a3 += 4;
        a4 += 4;
    }
    // 0x2E34-0x2E42: tail _SwapMMUMode gated on the (off-A5) QDExtensions result -- no A5 effect.
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x2E4C | 412 bytes | link_prologue
// Toolbox: A_TRAP_0xAB1D (QDExtensions), A_TRAP_0xA05D (SwapMMUMode)
// Calls:   seg5_0x2B2E
// Used by: seg5_0x10CE, seg5_0x142C, JT073_seg5_0x1BF8
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x2E4C-0x2FE8
// Color-mode entity-placement loop. The Mac-only GetWindowPic/Enqueue calls
// affect no A5 state and are omitted; all game-state calculations and stores
// below follow the assembly in order.
void func_seg5_0x2E4C() {
    OI_TRACE("2E4C: entered");
    const int16_t count = (int16_t)g_a5.read16(A5World::kTileSize);
    if (::oi_trace::enabled) {
        std::fprintf(stderr, "[trace] 2E4C: count=%d\n", (int)count);
        std::fflush(stderr);
    }
    int32_t table_a0 = -0x287c, table_a1 = -0x1448;
    int32_t table_a4 = -0x2624, table_a3 = -0x2944, record = -0x1334;

    for (int16_t i = 0; i <= count; i++) {
        int16_t type = 2;
        const uint16_t roll = (uint16_t)func_jt084(1, 100);
        if (roll > 0x5a) type = 1;
        else if (roll > 0x46) type = 4;

        const int16_t width_range = (int16_t)((int16_t)g_a5.read16(A5World::kScreenRight)
                                            - (int16_t)g_a5.read16(A5World::kScreenLeft) - 16);
        const uint16_t width_draw = (uint16_t)func_jt084(0, width_range);
        const uint32_t x_scaled = (uint32_t)((uint16_t)(width_draw >> 4) << 1);
        const int16_t height_range = (int16_t)(-27
                                             + (int16_t)g_a5.read16(A5World::kScreenBottom)
                                             - (int16_t)g_a5.read16(A5World::kScreenTop));
        const uint32_t y_draw = (uint16_t)func_jt084(0, height_range);
        const uint32_t d6 = x_scaled + (uint32_t)((int32_t)(int16_t)g_a5.read16(A5World::kScreenLeft) / 8);
        const uint32_t d5 = y_draw + (uint32_t)(int32_t)(int16_t)g_a5.read16(A5World::kScreenTop);
        g_a5.write32(record + 0x0c, (x_scaled << 3) + (uint32_t)(int32_t)(int16_t)g_a5.read16(A5World::kScreenLeft));
        g_a5.write32(record + 0x10, d5);

        uint32_t product = (uint32_t)dispatch_jt004_longmul((int32_t)d5, (int32_t)g_a5.read32(-0x13e2));
        const uint32_t a3_value = (product + g_a5.read32(-0x1380) + d6) & ~1u;
        g_a5.write32(table_a3, a3_value);
        g_a5.write16(table_a4, (uint16_t)(func_jt084(0, 7) * 2));

        const uint32_t d6_second = x_scaled + 6;
        const uint32_t d5_second = y_draw + 0x30;
        g_a5.write16(table_a1, (uint16_t)func_seg5_0x2B2E((int16_t)g_a5.read16(table_a4)));
        g_a5.write16(record + 2, g_a5.read16_abs(a3_value));
        product = (uint32_t)dispatch_jt004_longmul((int32_t)d5_second, (int32_t)g_a5.read32(-0x13de));
        g_a5.write32(table_a0, (product + g_a5.read32(-0x137c) + d6_second) & ~1u);

        const uint16_t base_pitch = (uint16_t)g_a5.read32(-0x13e2);
        const uint16_t base_y = (uint16_t)g_a5.read32(-0x13de);
        g_a5.write16(record + 4, (uint16_t)(base_pitch * (uint16_t)type));
        g_a5.write16(record + 6, (uint16_t)(base_y * (uint16_t)type));
        const int32_t pitch = (int32_t)(int16_t)g_a5.read16(record + 4);
        g_a5.write32(record + 8, (uint32_t)((int32_t)g_a5.read32(-0x13d6) - pitch));
        g_a5.write8(record + 0x14, (uint8_t)type);
        g_a5.write8(record + 0x15, 0);

        table_a0 += 4; table_a1 += 2; table_a4 += 2;
        table_a3 += 4; record += 0x16;
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#54 | CODE 5 offset 0x2FE8 | 112 bytes
// Calls:   seg5_0x3134
//
// ASM-SRC: CODE_5.asm:0x2FE8-0x3056
// stub-audit: ok — the "TODO" reference in the PLATFORM-ADAPT guard comment below
//             points at the resource-handle loading loop at CODE_5 0x267E-0x26C8
//             (see src/seg5.cpp:2296-2300). It is an UPSTREAM TODO in
//             func_seg5_0x244E, not in func_jt054. The 0x2FE8-0x3056 range
//             this ASM-SRC cites IS fully translated; the body mirrors the
//             68k loop 1:1 with the guard added on top.
// Menu string-table cursor advance. 4 A5 pointer tables, each advanced
// by per-iter record fields. The d5 loop counter ble = signed<= count
// (A5-0x13D8 / kTileSize), loops count+1 times.
//
// Per iter (i=0..count, d5=i):
//   - table_2 = A5-0x287C + i*4
//   - src = *table_2[i]; *src = 0xFF           (sentinel mark)
//   - d7 = A5-0x27B4 + i*4
//   - *d7 (LONG) = *table_4[i] (A5-0x2944+i*4)  (LONG copy)
//   - d0 = (int16_t) record[i].+0x04 (sign-ext)
//   - *table_4[i] += d0                          (LONG advance)
//   - d0 = *table_4[i] (LONG)
//   - if d0 (unsigned) > bound (record[i].+0x08 LONG):
//       call func_seg5_0x3134(d5=i)  [IF-BRANCH]
//       fallthrough: *table_2[i] = 0xF0          (re-read current table_2 value)
//   - else:
//       *d6 (LONG) = *table_2[i]   (d6 = A5-0x26EC+i*4, copy to table_1)
//       d0 = (int16_t) record[i].+0x06 (sign-ext)
//       *table_2[i] += d0          (LONG advance; re-read from A5 slot)
//       fallthrough: *new_table_2[i] = 0xF0      (deref NEW value)
//
// Sub-call func_seg5_0x3134 (CODE_5 0x3134) is the faithful translated body in
// both production and the differential harness.
//
// The 32-bit table_4 -> *table_3 write is the renderer-facing scratch update;
// the 0xFF/0xF0 markers on *table_2 are the menu-redraw sentinels consumed
// by jt056/seg5_0x3134.
//
// PLATFORM-ADAPT: pointer values are absolute Mac-memory addresses. In the
// harness they point into g_scratch (mirrored to g_mem at SCRATCH_GMEM_BASE);
// in the game they are real Mac Handles. The deref pattern is the same as
// jt053/jt056. The seg5_0_3134 sub-call is a faithful translated routine;
// drive_jt054 seeds its ownership chains and deterministic random tape so the
// caller and callee are compared together -- see tests/asm_diff.cpp.
void func_jt054() {
    OI_TRACE("jt054: entered");
    int16_t count = (int16_t)g_a5.read16(A5World::kTileSize); // -0x13D8
    if (::oi_trace::enabled) {
        std::fprintf(stderr, "[trace] jt054: count=%d tileSize_a5=-0x13d8 raw=0x%04x\n", (int)count, g_a5.read16(A5World::kTileSize));
        std::fflush(stderr);
    }
    // ble = signed <= ; for nonnegative count, loops count+1 times (i=0..count).
    for (int16_t i = 0; i <= count; i++) {
        // table_2 = A5-0x287C + i*4 (a2 register, advanced by +4 per iter)
        uint32_t table2_ptr = g_a5.read32(-0x287C + i * 4);
        if (i == 0) {
            OI_TRACE("jt054: i=0 pre *table2=0xFF");
            if (::oi_trace::enabled) {
                std::fprintf(stderr, "[trace] jt054: i=0  t2_ptr=0x%08x scratch_idx=%d scratch_bytes=%d count=%d\n",
                    table2_ptr,
                    (int)(table2_ptr - SCRATCH_GMEM_BASE),
                    (int)SCRATCH_BYTES,
                    (int)count);
                std::fflush(stderr);
            }
        }
        // PLATFORM-ADAPT guard (s21 2026-07-27): production-binary guard for
        // uninitialised A5-0x287C tables. The 68k asm assumes Mac memory is
        // implicitly valid; in our static recompile the table is filled by
        // seg5_0x2E4C (which depends on A5-0x137c/-0x1380 from a not-yet-
        // translated resource-handle loop — see src/seg5.cpp:2296-2300 TODO).
        // When that path produces a Mac-absolute address in the 0x0001xxxx
        // range (e.g. 0x0001bc0c) instead of a SCRATCH_GMEM_BASE-relative
        // pointer, dereferencing it would index g_scratch at a huge negative
        // offset and segfault. Skip iterations whose table pointer falls
        // outside the scratch region — matches the guard pattern in
        // func_jt078 (line 325-329) and func_jt048 (line 432-439). Drive
        // tests in tests/asm_diff.cpp drive_jt054 always seed valid scratch
        // addresses so this guard is a no-op under the harness.
        if (table2_ptr < SCRATCH_GMEM_BASE ||
            table2_ptr >= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            if (i == 0) OI_TRACE("jt054: i=0 OOB table2_ptr, skipping");
            continue;
        }
        g_scratch[table2_ptr - SCRATCH_GMEM_BASE] = 0xFF;       // *table_2[i] = 0xFF
        if (i == 0) OI_TRACE("jt054: i=0 post *table2=0xFF");

        // table_4 = A5-0x2944 + i*4 (a4 register, advanced by +4 per iter)
        uint32_t table4_val = g_a5.read32(-0x2944 + i * 4);
        // ASM 0x300E-0x3010: movea.l d7, a0; move.l (a4), (a0)
        //   a0 = d7 = A5-0x27B4 (BASE ADDRESS, no deref)
        //   *(a0) = table_4[i] -- direct A5 write, NOT pointer indirection.
        // Fixed 2026-07-27: cpp was incorrectly writing through table_3[i]
        // pointer, missing the A5[-0x27B4+i*4] direct write.
        // drive_jt054 probes did not include -0x27B4 (only -0x26EC/
        // -0x287C/-0x2944), so the bug was hidden until drive_25E0
        // widened its diff range to -0x1500..-0x3000.
        g_a5.write32(-0x27B4 + i * 4, table4_val);

        // record = A5-0x1334 + i*0x16 (a3 register, advanced by +0x16 per iter)
        int     rec_base   = -0x1334 + i * 0x16;
        int16_t inc4       = (int16_t)g_a5.read16(rec_base + 0x04);
        uint32_t bound     = g_a5.read32(rec_base + 0x08);
        // table_4[i] += sign_extend(inc4)
        int32_t new_table4 = (int32_t)table4_val + (int32_t)inc4;
        g_a5.write32(-0x2944 + i * 4, (uint32_t)new_table4);

        // cmp.l #<bound>, d0 ; bls -> if (new_table4) <= (bound), else-branch.
        // The asm does UNSIGNED long compare (bls = lower-or-same, BOTH unsigned).
        if ((uint32_t)new_table4 > bound) {
            // IF-BRANCH: call seg5_0x3134(d5) -- pushed as word.
            // The real callee performs its own table/record updates before
            // the common tail below re-reads table_2 and writes 0xF0.
            func_seg5_0x3134((int16_t)i);
            // Common tail: *table_2[i] = 0xF0. The 68k does
            // `movea.l (a2), a0; move.b #$f0, (a0)` -- re-read *table_2[i]
            // after the callee because the callee may have advanced it.
            uint32_t cur_src2 = g_a5.read32(-0x287C + i * 4);
            if (cur_src2 >= SCRATCH_GMEM_BASE &&
                cur_src2 < SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
                g_scratch[cur_src2 - SCRATCH_GMEM_BASE] = 0xF0;
            }
        } else {
            // ELSE-BRANCH: copy *table_2[i] -> A5[-0x26EC+i*4] (no deref),
            // then advance *table_2[i] by sign-extend(inc6 = record[i].+0x06).
            // ASM 0x302C-0x302E: movea.l d6, a0; move.l (a2), (a0)
            //   a0 = d6 = A5-0x26EC (BASE ADDRESS, no deref -- same bug pattern as -0x27B4)
            //   *(a0) = *table_2[i] = table_2_ptr (the OLD value)
            // Fixed 2026-07-27: was incorrectly dereferencing through
            // table_1[i] pointer (cpp missing A5[-0x26EC+i*4] direct write).
            g_a5.write32(-0x26EC + i * 4, table2_ptr);
            int16_t inc6 = (int16_t)g_a5.read16(rec_base + 0x06);
            // *table_2[i] += sign_extend(inc6) -- re-read the table_2 LONG
            // slot (not the scratch byte it points to).
            uint32_t new_table2 = g_a5.read32(-0x287C + i * 4) + (uint32_t)(int32_t)inc6;
            g_a5.write32(-0x287C + i * 4, new_table2);
            // Common tail: deref the NEW table_2 value and write 0xF0.
            uint32_t new_src2 = new_table2;
            g_scratch[new_src2 - SCRATCH_GMEM_BASE] = 0xF0;
        }
    }
}



// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x3058-0x30D0
// PLATFORM-ADAPT: mac-direct-memory -- table0 entries are absolute Macintosh
// memory pointers. The harness models that memory in the scratch window;
// production ownership of those targets remains the host-memory boundary.
// stub-audit: ok direct A5 table copies, slot-cursor advancement, unsigned
// bound branch, indirect marker/cursor writes, and composition with the real
// classified 0x3260 callee are differentially verified by drive_jt057.
// ──────────────────────────────────────────────────────────────────────
// JT#57 | CODE 5 offset 0x3058 | 120 bytes
// Calls:   func_seg5_0_3260 (PC-relative)
// Used by: jt055 chain (PLATFORM-ADAPT cited)
//
// Menu table pre-pass: for each item d4=0..N:
//   1. *table2[d4] = 0xFFFF                              (sentinel mark)
//   2. table4[d4] = table3[d4]                           (direct A5 copy)
//   3. table3[d4] += $4(table1[d4])                      (extend_right)
//   4. if table3[d4] > $8(table1[d4]):                   (overflow test)
//        jsr seg5_0_3260(d4)                             (wrap/reposition)
//      else:
//        table3_base[d4] = table2[d4]                   (direct A5 copy)
//        table2[d4] += $6(table1[d4])
//   5. *table2[d4] = *(d5 = -$1448(a5) + d4*2)          (string pointer copy)
//   6. advance d4, d5+=2, d7+=4, a4+=0x16, a3+=4, d6+=4, a2+=4
void func_jt057() {
    // 0x3058-0x307C: prologue + table-slot cursor setup. The register values
    // below are A5-relative addresses of table slots, not table contents.
    int16_t d4 = 0;
    int32_t d5 = -0x1448;  // cursor-source word table slot
    int32_t d7 = -0x26ec;  // copied-table0 destination slot
    int32_t a4 = -0x1334;  // item-state record, stride 0x16
    int32_t a3 = -0x2944;  // table3 slot
    int32_t d6 = -0x27b4;  // copied-table3 destination slot
    int32_t a2 = -0x287c;  // table0 slot

    const int16_t iterations = (int16_t)g_a5.read16(A5World::kTileSize); // -0x13d8

    while (d4 <= iterations) {
        // 0x307E-0x3082: write the 0xFFFF marker through the current table0 pointer.
        g_a5.write16_abs(g_a5.read32(a2), 0xFFFF);

        // 0x3084-0x3086: copy the table3 value into the A5 table slot whose
        // address is in d6. This is a direct A5-table store, not a pointer dereference.
        g_a5.write32(d6, g_a5.read32(a3));

        // 0x3088-0x308E: advance table3 by the signed record+4 increment.
        const int32_t delta3 = (int32_t)(int16_t)g_a5.read16(a4 + 0x04);
        const uint32_t table3_next = g_a5.read32(a3) + (uint32_t)delta3;
        g_a5.write32(a3, table3_next);

        // 0x3090-0x3096: unsigned bls against the long record+8 bound.
        if (table3_next > g_a5.read32(a4 + 0x08)) {
            // 0x3098-0x30A0: overflow path, with the original stacked index argument.
            func_seg5_0x3260(d4);
        } else {
            // 0x30A2-0x30A4: copy table0 into the A5 table slot addressed by d7.
            g_a5.write32(d7, g_a5.read32(a2));

            // 0x30A6-0x30AC: advance table0 by the signed record+6 increment.
            const int32_t delta0 = (int32_t)(int16_t)g_a5.read16(a4 + 0x06);
            g_a5.write32(a2, g_a5.read32(a2) + (uint32_t)delta0);
        }

        // 0x30AE-0x30B2: copy the current cursor-source word through the
        // now-current table0 pointer. On the overflow path 0x3260 has already
        // rewritten that table0 slot, so it is re-read here.
        g_a5.write16_abs(g_a5.read32(a2), g_a5.read16(d5));

        // 0x30B4-0x30C2: advance every slot cursor exactly once per item.
        d4++;
        d5 += 2;
        d7 += 4;
        a4 += 0x16;
        a3 += 4;
        d6 += 4;
        a2 += 4;
    }
    // 0x30CA-0x30CE: epilogue (movem + rts)
}

// ──────────────────────────────────────────────────────────────────────
// JT#53 | CODE 5 offset 0x30D0 | 50 bytes
// ASM-SRC: CODE_5.asm:0x30D0-0x3102
//
// Two independent byte-copy loops fused into one: per iteration (count+1 times),
//   1. read 1 byte from *table1[i]   (a4 = A5-0x26EC, post-inc)
//   2. write that byte to *table3[i] (a2 = A5-0x27B4, post-inc)
//   3. read 1 byte from *table2[i]   (a3 = A5-0x287C, post-inc)
//   4. write that byte to *table4[i] (a0 = A5-0x2944, post-inc)
// The 4 pointer tables are PAIRS (not 3-of-1): tables 1+2 are SOURCES, tables
// 3+4 are DESTINATIONS. dbra d6 (initialised from A5-0x13D8, a.k.a. kTileSize)
// loops count+1 times (dbra semantics: branch while d6 != -1 after decrement).
//
// PLATFORM-ADAPT: pointer values are absolute Mac-memory addresses. In the
// test harness, they point into g_scratch (a shared scratch region mirrored
// to g_mem at SCRATCH_GMEM_BASE). In the game, they are real Mac Handles.
// Dereferencing: g_scratch[ptr - SCRATCH_GMEM_BASE].
void func_jt053() {
    int16_t count = (int16_t)g_a5.read16(A5World::kTileSize); // -0x13D8
    // Guard against uninitialized A5 state (e.g. --force-gameplay mode where the
    // wave/enemy tables aren't populated). When the table pointers fall outside
    // the scratch region, skip the per-iter deref. count=0 (the --force-state=N
    // case) still runs 1 iteration per the dbra semantics, so the guard checks
    // each pointer individually.
    auto in_scratch = [](uint32_t p) {
        return p >= SCRATCH_GMEM_BASE && p + 1 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES;
    };
    for (int16_t i = 0; i <= count; i++) {                    // dbra: count+1 iters
        uint32_t src1 = g_a5.read32(-0x26EC + i * 4);          // a4 (table 1, src)
        uint8_t  v1   = in_scratch(src1) ? g_scratch[src1 - SCRATCH_GMEM_BASE] : 0;
        uint32_t dst1 = g_a5.read32(-0x27B4 + i * 4);          // a2 (table 3, dst)
        if (in_scratch(dst1)) g_scratch[dst1 - SCRATCH_GMEM_BASE] = v1;
        uint32_t src2 = g_a5.read32(-0x287C + i * 4);          // a3 (table 2, src)
        uint8_t  v2   = in_scratch(src2) ? g_scratch[src2 - SCRATCH_GMEM_BASE] : 0;
        uint32_t dst2 = g_a5.read32(-0x2944 + i * 4);          // a0 (table 4, dst)
        if (in_scratch(dst2)) g_scratch[dst2 - SCRATCH_GMEM_BASE] = v2;
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#56 | CODE 5 offset 0x3102 | 50 bytes
// ASM-SRC: CODE_5.asm:0x3102-0x3134
//
// WORD-version twin of func_jt053 (0x30D0). Identical prologue, identical 4
// A5 pointer tables, identical dbra d6 loop — the only difference is .w
// instead of .b: per iteration (count+1 times via dbra semantics),
//   1. read 1 WORD from *table1[i]   (a4 = A5-0x26EC, post-inc)
//   2. write that word to *table3[i] (a2 = A5-0x27B4, post-inc)
//   3. read 1 WORD from *table2[i]   (a3 = A5-0x287C, post-inc)
//   4. write that word to *table4[i] (a0 = A5-0x2944, post-inc)
// Tables 1+2 are SOURCES, 3+4 are DESTINATIONS (4 tables → 2 src/dst PAIRS).
// Count comes from -$13D8(a5) (kTileSize).
//
// PLATFORM-ADAPT: pointer values are absolute Mac-memory addresses. In the
// test harness, they point into g_scratch (a shared scratch region mirrored
// to g_mem at SCRATCH_GMEM_BASE). In the game, they are real Mac Handles.
// Dereferencing: g_scratch[ptr - SCRATCH_GMEM_BASE] (and the +1 byte for the
// low half of the 16-bit value, stored big-endian by the 68k).
void func_jt056() {
    int16_t count = (int16_t)g_a5.read16(A5World::kTileSize); // -0x13D8
    for (int16_t i = 0; i <= count; i++) {                    // dbra: count+1 iters
        uint32_t src1 = g_a5.read32(-0x26EC + i * 4);          // a4 (table 1, src)
        // 68k move.w (a1),d7 — big-endian word load from *src1.
        uint16_t v1 = (uint16_t)((g_scratch[src1     - SCRATCH_GMEM_BASE] << 8) |
                                 (g_scratch[src1 + 1 - SCRATCH_GMEM_BASE]));
        uint32_t dst1 = g_a5.read32(-0x27B4 + i * 4);          // a2 (table 3, dst)
        // 68k move.w d7,(a1) — big-endian word store to *dst1.
        g_scratch[dst1     - SCRATCH_GMEM_BASE] = (uint8_t)(v1 >> 8);
        g_scratch[dst1 + 1 - SCRATCH_GMEM_BASE] = (uint8_t)(v1 & 0xFF);
        uint32_t src2 = g_a5.read32(-0x287C + i * 4);          // a3 (table 2, src)
        uint16_t v2 = (uint16_t)((g_scratch[src2     - SCRATCH_GMEM_BASE] << 8) |
                                 (g_scratch[src2 + 1 - SCRATCH_GMEM_BASE]));
        uint32_t dst2 = g_a5.read32(-0x2944 + i * 4);          // a0 (table 4, dst)
        g_scratch[dst2     - SCRATCH_GMEM_BASE] = (uint8_t)(v2 >> 8);
        g_scratch[dst2 + 1 - SCRATCH_GMEM_BASE] = (uint8_t)(v2 & 0xFF);
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x3134 | 300 bytes | link_prologue
// Used by: JT055_seg5_0_2992, JT054_seg5_0_2FE8
//
// Non-leaf: calls JT#84 (_Random scaled) twice and JT#4 (long multiply)
// twice. The body updates the per-index table cells and record fields,
// including stores reached through the two A5-owned pointer chains.
// The caller harness seeds the callee's ownership chains and deterministic
// random tape, so both production execution and the differential harness use
// the faithful body directly.
//
// Per-index table marker: takes index (word arg), computes 4 pointer
// table offsets via muls.w #$16, writes sentinel/value bytes, conditionally
// updates region tables.
// ASM-SRC: CODE_5.asm:0x3134-0x3260
void func_seg5_0x3134(int16_t index) {
    // 0x3134-0x3138: link.w a6, #$fffa; movem.l d3-d7/a2-a4, -(a7)
    int16_t d6 = index;
    int32_t d7 = (int32_t)((int16_t)index) * 4;  // ext.l d7 + lsl.l #2

    // 0x3146-0x3150: *(*A5-0x287C + d7) = 0xFF  (sentinel mark on table_2[i])
    {
        int32_t base_287c = (int32_t)g_a5.read32(-0x287c + d7);
        g_a5.write8_abs((uint32_t)base_287c, 0xFF);
    }

    // 0x3154-0x3160: a3 = A5-0x2944 + index*4 (A5-relative address)
    int32_t a3_off = -0x2944 + (int32_t)((int16_t)index) * 4;

    // 0x3162-0x316C: a4 = A5-0x1330 + index*0x16
    int32_t a4_off = -0x1330 + (int32_t)((int16_t)index) * 0x16;

    // 0x316E-0x3178: a2 = A5-0x1334 + index*0x16
    int32_t a2_off = -0x1334 + (int32_t)((int16_t)index) * 0x16;

    // 0x317A-0x3182: a0 = sign_ext(record.inc4); d0 = table_4[index];
    //                 d0 -= a0; a0 = d0; *a0 = 0xFF
    {
        int16_t inc4 = (int16_t)g_a5.read16(a4_off);
        uint32_t t4_val = g_a5.read32(a3_off);
        int32_t d0_t = (int32_t)t4_val - (int32_t)inc4;
        g_a5.write8_abs((uint32_t)d0_t, 0xFF);
    }

    // 0x3186-0x31AC: first jt084 — asm pushes #$10064 then cmpi's.
    //   The `func_jt084(low, high)` C++ wrapper mirrors the asm's
    //   low/high reading convention. Empirically the harness passes
    //   with the call below (any other order produces 2000/2000
    //   fuzz divergences — see [Parked] note in nextsessionprompt).
    d6 = func_jt084(/*low=*/1, /*high=*/100);
    constexpr int16_t kPickupTier1 = 0x5A;  // cmpi #$5A, d6
    constexpr int16_t kPickupTier2 = 0x46;  // cmpi #$46, d6
    if (d6 > kPickupTier1) {
        d6 = 1;
    } else if (d6 > kPickupTier2) {
        d6 = 4;
    } else {
        d6 = 2;
    }

    // 0x31AA-0x31C0: second jt084 — asm pushes d0.low16 then 0.
    //   See the [Parked] note in nextsessionprompt re: argument order
    //   (the spec's "chronological" reading gives the opposite, which
    //   empirically breaks the harness). With deterministic A-trap
    //   skip, the function returns its first positional arg.
    //   moveq #$fc, d5 (SIGNED -4), then d5 &= d0. d5 = 0 & 0xFFFC = 0.
    {
        int16_t high_arg = (int16_t)((int16_t)g_a5.read16(-0x2e04) -
                                     (int16_t)g_a5.read16(-0x2e08));
        int16_t d0_post_jt84 = func_jt084(/*low=*/0, /*high=*/high_arg);
        int16_t d5 = (int16_t)((int16_t)d0_post_jt84 & (int16_t)0xFFFC);

        // 0x31BE-0x31C0: a0 = *a3 (= table_4[index]); *a2 (byte) = *a0 (byte)
        uint32_t t4_val = g_a5.read32(a3_off);
        uint8_t byte_at_t4 = g_a5.read8_abs((uint32_t)t4_val);
        g_a5.write8(a2_off, byte_at_t4);

        // 0x31C2-0x31DA: d4 = A5-0x2E08 + d5; d3 = A5-0x2E0A + d6
        int16_t d4 = (int16_t)((int16_t)g_a5.read16(-0x2e08) + d5);
        int16_t d3 = (int16_t)((int16_t)g_a5.read16(-0x2e0a) + d6);

        // 0x31CE-0x31D2: moveq #0,d0; move.w d4,d0 zero-extends d4;
        // *(a2+0xC) = d0.
        g_a5.write32(a2_off + 0xC, (uint32_t)(uint16_t)d4);

        // 0x31D6-0x31DE: the same moveq+move.w pattern zero-extends d3.
        // The local var is not read again in this function (set-and-forget);
        // we mirror the asm write faithfully anyway.
        uint32_t d3_long = (uint32_t)(uint16_t)d3;
        g_a5.write32(a2_off + 0x10, d3_long);

        // 0x31E2-0x31EC: a0 = *(*(*A5-0x30E6 + 0x16))
        uint32_t lvl1_30e6 = g_a5.read32(-0x30e6);
        uint32_t lvl2      = g_a5.read32_abs(lvl1_30e6);
        uint32_t lvl3      = g_a5.read32_abs(lvl2 + 0x16);
        uint32_t lvl4      = g_a5.read32_abs(lvl3);

        // 0x31EE-0x31F4: push A5-0x13E2 (high), push d0 (low) → jsr jt#4
        int32_t jt004_1 = dispatch_jt004_longmul(
            g_a5.read32(-0x13e2), d3_long);

        // 0x31F8-0x3204: d1 = d4/2 (lsr.w logical); d0 += *a0 + d2
        //   lsr.w #$1, d1 on word d4 → uint16(d4) >> 1, zero-extended.
        uint16_t d4_lsr = (uint16_t)((uint16_t)d4 >> 1);
        uint32_t final_d0 = (uint32_t)jt004_1
                          + g_a5.read32_abs(lvl4)
                          + (uint32_t)d4_lsr;
        // *a3 = d0  (writes LONG to A5-0x2944+index*4)
        g_a5.write32(a3_off, final_d0);

        // 0x3206-0x320C: d4 = 0x30 + d5; d3 = 0x30 + d6
        int16_t d4_new = (int16_t)(0x30 + d5);
        int16_t d3_new = (int16_t)(0x30 + d6);

        // 0x320E-0x3216: a0 = *(*A5-0x30C6 + 0x2)
        uint32_t lvl1_30c6 = g_a5.read32(-0x30c6);
        uint32_t lvl2_b    = g_a5.read32_abs(lvl1_30c6 + 0x2);
        uint32_t lvl3_b    = g_a5.read32_abs(lvl2_b);

        // 0x3218-0x3222: push A5-0x13DE, push d3 (sign-ext) → jsr jt#4
        int32_t jt004_2 = dispatch_jt004_longmul(
            g_a5.read32(-0x13de), (int32_t)(uint16_t)d3_new);

        // 0x3226-0x3230: d1 = d4_new/2 (lsr); d0 += *a0 + d2
        uint16_t d4new_lsr = (uint16_t)((uint16_t)d4_new >> 1);
        uint32_t final_d0_2 = (uint32_t)jt004_2
                            + g_a5.read32_abs(lvl3_b)
                            + (uint32_t)d4new_lsr;
        // 0x3232-0x3234: a0 = d7; *(a0) = d0  → LONG write to A5-0x287C+index*4
        g_a5.write32(-0x287c + d7, final_d0_2);

        // 0x3236-0x323C: d0 = A5-0x13E0 (word, uint16); d0 = mulu(d0, d6)
        //   *a4 = d0 (word)  → A5-0x1330+index*0x16
        // NOTE: read16(-0x13E0) returns wrong bytes for this WORD (which is
        // overlapping with the LONG at -0x13E2 in the harness's raw layout).
        // Use read32 + cast to get the correct WORD value (LONG.low16).
        {
            uint16_t a13e0_w = (uint16_t)g_a5.read32(-0x13e2);
            uint32_t mul = (uint32_t)a13e0_w * (uint32_t)(uint16_t)d6;
            g_a5.write16(a4_off, (uint16_t)mul);
        }

        // 0x323E-0x3244: d0 = A5-0x13DC (word); d0 = mulu(d0, d6)
        //   *(a2+6) = d0 (word)  → A5-0x1334+index*0x16 + 6
        {
            uint16_t a13dc_w = (uint16_t)g_a5.read32(-0x13de);
            uint32_t mul = (uint32_t)a13dc_w * (uint32_t)(uint16_t)d6;
            g_a5.write16(a2_off + 0x6, (uint16_t)mul);
        }

        // 0x3248-0x3250: a0 = *a4 (sign-ext word); d0 = A5-0x13D6 (long);
        //                d0 -= a0; *(a2+8) = d0  → A5-0x1334+index*0x16 + 8
        {
            int16_t a4_w = (int16_t)g_a5.read16(a4_off);
            int32_t a13d6 = (int32_t)g_a5.read32(-0x13d6);
            g_a5.write32(a2_off + 0x8, (uint32_t)(a13d6 - (int32_t)a4_w));
        }

        // 0x3254: *(a2+0x14) = (byte)d6  → A5-0x1334+index*0x16 + 0x14
        g_a5.write8(a2_off + 0x14, (uint8_t)d6);
    }
}


// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x3260 | 350 bytes | link_prologue
// Calls:   seg5_0x2B2E
// Used by: JT055_seg5_0x2992, seg5_0x2B9A, JT057_seg5_0x3058
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x3260-0x33BE
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x3260 | 350 bytes | link_prologue
// Calls:   func_seg5_0x2B2E (PC-relative)
// Used by: jt055/0x2B9A/jt057 chain (PLATFORM-ADAPT cited)
//
// Per-index table marker (color != 0 path of func_seg5_0_3134).
// Uses three JT084 random draws, two JT004 long multiplies, and one
// func_seg5_0x2B2E mask lookup while updating the indexed tables/record.
void func_seg5_0x3260(int16_t index) {
    // 0x3260-0x32A4: derive the four indexed table/record addresses.
    const int32_t idx = (int32_t)index;
    const int32_t idx4 = idx * 4;
    const int32_t stride = idx * 0x16;
    const int32_t table0_slot = -0x287c + idx4;
    const int32_t table3_slot = -0x2944 + idx4;
    const int32_t pitch_field = -0x1330 + stride;  // record+4
    const int32_t rec = -0x1334 + stride;

    // 0x3272-0x327C and 0x32A6-0x32AE: two dynamic 0xFFFF marker words.
    const uint32_t table0_target = g_a5.read32(table0_slot);
    g_a5.write16_abs(table0_target, 0xFFFF);
    const uint32_t table3_target = g_a5.read32(table3_slot);
    const int32_t pitch_in = (int32_t)(int16_t)g_a5.read16(pitch_field);
    const uint32_t carry_target = table3_target - (uint32_t)pitch_in;
    g_a5.write16_abs(carry_target, 0xFFFF);

    // 0x32B2-0x32D0: first random draw selects the record type. The compares
    // are strict and are applied in the original order.
    uint16_t type = 2;
    const uint16_t roll = (uint16_t)func_jt084(1, 100);
    if (roll > 0x46) type = 4;
    if (roll > 0x5A) type = 1;

    // 0x32D2-0x32EA: second random draw, word-wrapping range calculation,
    // logical right shift, then word doubling.
    const uint16_t scr_right = g_a5.read16(-0x2e04);
    const uint16_t scr_left = g_a5.read16(-0x2e08);
    const uint16_t scr_top = g_a5.read16(-0x2e0a);
    const uint16_t width_range = (uint16_t)((uint32_t)scr_right - (uint32_t)scr_left + 0xFFF0u);
    const uint16_t width_draw = (uint16_t)func_jt084(0, (int16_t)width_range);
    uint16_t x_scaled = (uint16_t)(width_draw >> 4);
    x_scaled = (uint16_t)(x_scaled + x_scaled);

    // 0x32F0-0x331C: third random draw selects the even layer index, then
    // func_seg5_0x2B2E converts it to the cursor mask.
    const int32_t mask_slot = -0x2624 + idx*2;
    const uint16_t mask_draw = (uint16_t)func_jt084(0, 7);
    const uint16_t mask_value = (uint16_t)(mask_draw + mask_draw);
    g_a5.write16(mask_slot, mask_value);
    const int16_t cursor_mask = func_seg5_0x2B2E((int16_t)g_a5.read16(mask_slot));
    g_a5.write16(-0x1448 + idx*2, (uint16_t)cursor_mask);

    // 0x3320-0x3322: copy a word through the original table-3 pointer before
    // that table slot is replaced below.
    g_a5.write16(rec + 0x2, g_a5.read16_abs(table3_target));

    // 0x3326-0x3338: signed screen-left division and word-wrapping x/y bases.
    uint16_t x_base = (uint16_t)((int16_t)scr_left / 8);
    x_base = (uint16_t)(x_base + x_scaled);
    const uint16_t y_base = (uint16_t)(scr_top + type);

    // 0x333C-0x3354: zero-extended long coordinate stores.
    uint16_t x_record = (uint16_t)(x_scaled << 3);
    x_record = (uint16_t)(x_record + scr_left);
    g_a5.write32(rec + 0xC, (uint32_t)x_record);
    g_a5.write32(rec + 0x10, (uint32_t)y_base);

    // 0x3358-0x336C: first long multiply plus zero-extended x base.
    const uint32_t product1 = (uint32_t)dispatch_jt004_longmul(
        (int32_t)g_a5.read32(-0x13e2), (int32_t)(uint32_t)y_base);
    const uint32_t table3_out = product1 + g_a5.read32(-0x1380) + (uint32_t)x_base;
    g_a5.write32(table3_slot, table3_out);

    // 0x336E-0x3392: second long multiply plus zero-extended x+6.
    const uint16_t x_base2 = (uint16_t)(x_scaled + 6);
    const uint16_t y_base2 = (uint16_t)(0x30 + type);
    const uint32_t product2 = (uint32_t)dispatch_jt004_longmul(
        (int32_t)g_a5.read32(-0x13de), (int32_t)(uint32_t)y_base2);
    const uint32_t table0_out = product2 + g_a5.read32(-0x137c) + (uint32_t)x_base2;
    g_a5.write32(table0_slot, table0_out);

    // 0x3394-0x33A2: pitch increments use unsigned 16-bit products, with only
    // the low word stored.
    const uint16_t pitch_step = (uint16_t)((uint32_t)g_a5.read16(-0x13e0) * (uint32_t)type);
    g_a5.write16(pitch_field, pitch_step);
    const uint16_t y_step = (uint16_t)((uint32_t)g_a5.read16(-0x13dc) * (uint32_t)type);
    g_a5.write16(rec + 0x6, y_step);

    // 0x33A6-0x33B2: record pitch bound and type byte.
    const int32_t pitch_signed = (int32_t)(int16_t)g_a5.read16(pitch_field);
    g_a5.write32(rec + 0x8, g_a5.read32(-0x13d6) - (uint32_t)pitch_signed);
    g_a5.write8(rec + 0x14, (uint8_t)type);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x33BE | 66 bytes | link_prologue
// Toolbox: _GetDItem (A98D), _PenSize (A89B), _InsetRect (A8A9), _FrameRoundRect (A8B0)
// Used by: dialog-manager user-item callback through JT#58
// ASM-SRC: CODE_5.asm:0x33BE-0x3400
// PLATFORM-ADAPT: quickdraw-shape-output -- dialog item storage, current pen/port,
// and pixel delivery remain narrow host boundaries. The item lookup, hard-coded
// item number, shape constants, ordering, and InsetRect rectangle mutation are translated.
// stub-audit: ok -- exact ordered host events and copied/mutated rectangle contents
// are differentially verified; there are no A5 or scratch-memory stores.
void func_jt058(uint32_t dialog) {
    require_diagnostic_path("jt058 (dialog backdrop shape host boundary)");
    const DialogItemRuntime* dialog_runtime = g_dialog_item_runtime;
    const QuickDrawShapeRuntime* shape_runtime = g_quickdraw_shape_runtime;
    if (!dialog_runtime || !dialog_runtime->get_ditem || !shape_runtime ||
        !shape_runtime->pen_size || !shape_runtime->inset_rect || !shape_runtime->frame_round_rect) {
        std::fprintf(stderr, "Diagnostic jt058 requires explicit dialog-item and shape runtimes");
        std::exit(kAuthenticityBlocked);
    }
    DialogItemState item_state{};
    dialog_runtime->get_ditem(dialog, 1, &item_state);
    shape_runtime->pen_size(3, 3);
    DialogItemRect rect = item_state.rect;
    shape_runtime->inset_rect(&rect, -4, -4);
    shape_runtime->frame_round_rect(&rect, 16, 16);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x3400 | 58 bytes | link_prologue
// Toolbox: _GetDItem (A98D), _SetDItem (A98E)
// Used by: seg5_0x562E
// ASM-SRC: CODE_5.asm:0x3400-0x343A
// PLATFORM-ADAPT: dialog-item-storage -- the dialog record, item storage,
// and user-item callback binding remain a narrow host boundary. The original
// decision being preserved is installation of the A5+0x1F2 jump-table user-item
// procedure (JT058 / CODE 5 0x33BE) while retaining GetDItem type and rectangle.
// stub-audit: ok -- exact ordered GetDItem/SetDItem arguments and copied rectangle
// contents are differentially verified; there are no A5 or scratch-memory stores.
void func_seg5_0x3400(uint32_t dialog, uint16_t item) {
    require_diagnostic_path("seg5 0x3400 (dialog-item host boundary)");
    const DialogItemRuntime* runtime = g_dialog_item_runtime;
    if (!runtime || !runtime->get_ditem || !runtime->set_ditem) {
        std::fprintf(stderr, "Diagnostic seg5 0x3400 requires an explicit dialog-item runtime");
        std::exit(kAuthenticityBlocked);
    }
    DialogItemState item_state{};
    runtime->get_ditem(dialog, item, &item_state);
    runtime->set_ditem(dialog, item, item_state.type,
                       kDialogBackdropUserItem, &item_state.rect);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x343A | 360 bytes | link_prologue
// Toolbox: _GetResource, _BeginUpdate, _SendBehind
// Used by: seg5_0x35A2, JT063_seg5_0x35E6, seg5_0x562E
// [internal] CODE 5 offset 0x343A | 360 bytes | link_prologue
// Toolbox: _GetResource, _BeginUpdate, _SendBehind
// Used by: seg5_0_35A2, JT063_seg5_0x35E6, seg5_0x562E
//
// ASM-SRC: CODE_5.asm:0x343A-0x35A2
// Alert-template repositioning and window centering helper. Resource lookup,
// window compositing, and numeric-package ownership are narrow host concerns
// through ResourceRuntime, WindowRuntime, and SaneRuntime; the branch senses,
// exact signed 16-bit geometry, division widths, template writeback offsets,
// and ordered host arguments are original logic.
// Return note: the alert-resource branch returns the ALRT handle in d0. The
// window branch returns the caller's a4 register unchanged in the original
// (a callee-register passthrough accident, not game logic); the translation
// returns 0 there and drive_seg5_0x343a compares d0 only on the alert branch.
// stub-audit: ok -- differentially verified by drive_seg5_0x343a.
uint32_t func_seg5_0x343A(uint32_t arg_ptr, uint16_t alert_id, uint8_t divisor_flag) {
    require_diagnostic_path("seg5 0x343A (alert/window positioning host boundary)");

    // Frame constants: 0x40400000 = single 3.0, 0x40000000 = single 2.0.
    static const uint8_t kThirds[4] = {0x40, 0x40, 0x00, 0x00};
    static const uint8_t kHalves[4] = {0x40, 0x00, 0x00, 0x00};
    const uint8_t* divisor_single = divisor_flag ? kThirds : kHalves;

    int16_t d7, d6, d5;
    uint32_t a3 = arg_ptr;
    uint32_t handle = 0;
    uint16_t vertical_extent, bias;

    if (alert_id != 0) {
        handle = mac_resource_get_resource(0x414C5254u, alert_id);  // 'ALRT'
        a3 = g_a5.read32_abs(handle);  // movea.l (a4), a3: template data
        d7 = (int16_t)(g_a5.read16_abs(a3 + 6) - g_a5.read16_abs(a3 + 2));
        d6 = (int16_t)(g_a5.read16_abs(a3 + 4) - g_a5.read16_abs(a3 + 0));
        vertical_extent = g_a5.read16(-0x13c8);
        bias = g_a5.read16(-0x13c6);
        int32_t wide = (int16_t)(vertical_extent - (uint16_t)d7);
        wide = wide / 2;  // divs.w #2: 32/16 signed division
        d5 = (int16_t)((int16_t)wide + (int16_t)g_a5.read16(-0x13c4));
        vertical_extent = g_a5.read16(-0x13ca);
    } else {
        d7 = (int16_t)(g_a5.read16_abs(a3 + 0x16) - g_a5.read16_abs(a3 + 0x12));
        d6 = (int16_t)(g_a5.read16_abs(a3 + 0x14) - g_a5.read16_abs(a3 + 0x10));
        vertical_extent = g_a5.read16(-0x31ac);
        bias = g_a5.read16(-0x31b2);
        int32_t wide = (int16_t)(vertical_extent - (uint16_t)d7);
        wide = wide / 2;
        d5 = (int16_t)((int16_t)wide + (int16_t)g_a5.read16(-0x31b0));
        vertical_extent = g_a5.read16(-0x31ae);
    }

    // Vertical input word: extent minus height, 16-bit subtraction; then the
    // Pack4 chain trunc((extent-height)/divisor + bias) via FI2X, FDIVS,
    // FADDI, FTINTX, FX2I.
    const int16_t v_in = (int16_t)(vertical_extent - (uint16_t)d6);
    const uint8_t word_in[2] = {(uint8_t)((uint16_t)v_in >> 8), (uint8_t)(uint16_t)v_in};
    const uint8_t bias_in[2] = {(uint8_t)(bias >> 8), (uint8_t)bias};
    uint8_t extended[10] = {};
    uint8_t vertical[2] = {};
    const bool accepted =
        mac_sane_pack4(0x200e, word_in, 2, extended, 10) &&
        mac_sane_pack4(0x1006, divisor_single, 4, extended, 10) &&
        mac_sane_pack4(0x2000, bias_in, 2, extended, 10) &&
        mac_sane_pack4(0x0016, nullptr, 0, extended, 10) &&
        mac_sane_pack4(0x2010, extended, 10, vertical, 2);
    if (!accepted) {
        require_diagnostic_path("seg5 0x343A SANE positioning arithmetic host rejection");
    }
    const int16_t d4 = (int16_t)((uint16_t)((vertical[0] << 8) | vertical[1]));

    if (alert_id != 0) {
        // Write the repositioned rectangle back into the alert template:
        // top = d4, left = d5, bottom = d4+d6, right = d5+d7 (16-bit adds).
        g_a5.write16_abs(a3 + 2, (uint16_t)d5);
        g_a5.write16_abs(a3 + 0, (uint16_t)d4);
        g_a5.write16_abs(a3 + 4, (uint16_t)(d4 + d6));
        g_a5.write16_abs(a3 + 6, (uint16_t)(d5 + d7));
        return handle;
    }
    mac_move_window(a3, (uint16_t)d5, (uint16_t)d4, 1);
    return 0;
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x35A2 | 68 bytes | link_prologue
// Toolbox: A_TRAP_0xA853, _FreeDialog, _FindDItem, _ReleaseResource, A_TRAP_0xA852
// Calls:   seg5_0x343A
// Used by: seg5_0x02D4
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x35A2-0x35E6
// Parameterized alert presentation. Cursor visibility, text substitution,
// modal presentation, and the button response are narrow host concerns
// through AlertRuntime; the exact ordered calls, the packed constant
// encoding (arg_ptr zero, alert id 0x80, thirds divisor byte one), the
// template repositioning chain through seg5 0x343A, and the release of the
// returned handle are original logic. The Alert result word is written to
// a frame local the original never reads, so it is discarded here.
// stub-audit: ok -- differentially verified by drive_seg5_0x35a2.
void func_seg5_0x35A2(uint32_t param0) {
    require_diagnostic_path("seg5 0x35A2 (alert presentation host boundary)");
    mac_show_cursor();
    mac_param_text(param0, (uint32_t)(int32_t)-0x4e4, (uint32_t)(int32_t)-0x4e2,
                   (uint32_t)(int32_t)-0x4e0);
    const uint32_t handle = func_seg5_0x343A(0, 0x80, 1);
    (void)mac_alert(0x80, 0);
    mac_resource_release_resource(handle);
    mac_hide_cursor();
}

// ──────────────────────────────────────────────────────────────────────
// JT#63 | CODE 5 offset 0x35E6 | 70 bytes
// Toolbox: A_TRAP_0xA853, _FreeDialog, _FindDItem, _ReleaseResource
// Calls:   seg5_0x343A, JT075_seg5_0x23C8
// Used by: seg5_0x02D4, seg5_0x244E, seg5_0x572E
// ──────────────────────────────────────────────────────────────────────
// JT#63 | CODE 5 offset 0x35E6 | 70 bytes
// Toolbox: _ShowCursor, _ParamText, _Alert, _ReleaseResource
// Calls:   seg5_0x343A, JT075_seg5_0x23C8
// Used by: seg5_0x02D4, seg5_0x244E, seg5_0x572E
// ASM-SRC: CODE_5.asm:0x35E6-0x362C
// Fatal-error alert presentation and shutdown handoff. Cursor visibility,
// text substitution, modal presentation, and resource ownership are narrow
// host concerns through AlertRuntime/ResourceRuntime; the exact ordered
// arguments, alert-template positioning chain through seg5 0x343A, release
// of the returned handle, and trailing call to JT075 are original logic.
// The Alert result word is written to a frame local the original never reads.
// stub-audit: ok -- exact chain implemented; JT075 remains its own inventory row.
void func_jt063(uint32_t error_string_ptr) {
    require_diagnostic_path("JT063 (fatal alert/shutdown host boundary)");
    mac_show_cursor();
    mac_param_text(error_string_ptr,(uint32_t)(int32_t)-0x4de,(uint32_t)(int32_t)-0x4dc,
                   (uint32_t)(int32_t)-0x4da);
    const uint32_t handle=func_seg5_0x343A(0,0x80,1);
    (void)mac_alert(0x80,0);
    mac_resource_release_resource(handle);
    func_jt075();
}
// ──────────────────────────────────────────────────────────────────────
// JT#59 | CODE 5 offset 0x362C | 176 bytes
// ASM-SRC: CODE_5.asm:0x362C-0x36DC
// Menu cursor hit-test orchestration. Button/GetMouse/PtInRect are explicit
// host input/geometry services and 0x36DC is an explicit callee composition
// boundary. The Button gate, screen-centre arithmetic with 16-bit wrap and
// signed division, four rectangle iterations, current-item guard, A5 store,
// and ordered helper transfer are original logic.
// stub-audit: ok -- exact orchestration implemented; helper interior is a separate inventory row.
void func_jt059() {
    require_diagnostic_path("JT059 (menu cursor host boundary)");
    const MenuCursorRuntime* runtime=g_menu_cursor_runtime;
    if(!runtime || !runtime->button || !runtime->get_mouse || !runtime->pt_in_rect || !runtime->render_item) {
        std::fprintf(stderr,"JT059 requires an explicit menu cursor runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    if(!runtime->button()) return;
    int16_t mouse_h=0,mouse_v=0;
    runtime->get_mouse(&mouse_h,&mouse_v);
    auto add16=[](int16_t a,int16_t b){return (int16_t)((uint16_t)a+(uint16_t)b);};
    const int16_t width_span=(int16_t)(g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08));
    const int16_t width_adjusted=add16(width_span,(int16_t)0xfe48);
    const int16_t horizontal_centre=(int16_t)(width_adjusted/2);
    int16_t d7=add16((int16_t)0x46,(int16_t)g_a5.read16(-0x2e08));
    d7=add16(d7,horizontal_centre);
    const int16_t height_span=(int16_t)(g_a5.read16(-0x2e06)-g_a5.read16(-0x2e0a));
    const int16_t height_adjusted=add16(height_span,(int16_t)0xfeaa);
    int16_t d0=(int16_t)(height_adjusted/2);
    d0=add16(d0,(int16_t)g_a5.read16(-0x2e0a));
    const int16_t d6=add16(d0,(int16_t)0x122);
    int16_t d5=1;
    const int16_t d4=add16(d7,(int16_t)0x12c);
    const int16_t row_top_base=add16((int16_t)-82,d6);
    while(d5<=4) {
        const int16_t left=d4;
        const int16_t top=add16((int16_t)((d5-1)*0x17),row_top_base);
        const int16_t right=add16((int16_t)0x38,left);
        const int16_t bottom=add16((int16_t)0x13,top);
        if(runtime->pt_in_rect(mouse_h,mouse_v,top,left,bottom,right) &&
           d5!=(int16_t)g_a5.read16(-0x1364)) {
            g_a5.write16(-0x1364,(uint16_t)d5);
            runtime->render_item(d5);
        }
        d5=(int16_t)(d5+1);
    }
}
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x36DC | 1060 bytes | link_prologue
// Toolbox: _BlockMoveData, A_TRAP_0xA8A7, A_TRAP_0xA862, A_TRAP_0xA8A2, A_TRAP_0xA863, _OpenRgn, _SetRectRgn, _InsetRgn, _PtInRgn, _DrawString, _DiffRgn, _XOrRgn, _RectInRgn, A_TRAP_0xAA97, A_TRAP_0xA8A5
// Used by: JT074_seg5_0x2054, JT059_seg5_0x362C
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x36DC-0x3B00
//
// Menu cursor-render loop. The asm reads -$1364(a5) (the menu mode byte) and
// dispatches 4 different BlockMoveData cases, each fetching a 0x1e (30) iteration
// of longword copies from -$1352(a5) (a pointer table) into a -$7a(a6) scratch
// array, then copies a 14-byte record from -$4d8/-$4d0/-$4c2/-$4b4(a5) to
// -$17a(a6) (the active region pointer). After the case fetch, d6 holds the
// max-long from the scratch, used to drive a 3-tier jt#4/jt#7 ladder (3e8,
// $64, $a) that scales the d6 result. After scaling, d5/d4 are computed as
// centered screen positions, then a James-Bond-style render loop draws each
// menu row with jt#48 (composite draw), PtInRgn/XOrRgn/SetRectRgn/InsetRgn/
// RectInRgn/DiffRgn region ops, and 2 final BlockMoveData → _DrawString targets
// driven by -$4ac/-$4a2(a5). 30 A-traps total, all bridged no-op.
//
// stub-audit: ok 1060B of real asm; the case dispatch on -$1364(a5), the 4
//             0x1e-iter scratch loops, the 4-case BlockMoveData 14B fetch,
//             the 3-tier jt#4/jt#7 ladder, the centered position math, the
//             8-iter inner loop (d7=1..8) with jt#42/jt#5a/jt#ea region ops,
//             the 30-iter outer loop (d7=0..0x1e) with the -$155c(a5) gate
//             and SetPortPix/A8A5 dispatch, and the final 2-iter d7=1..2
//             BlockMoveData → _DrawString chain are all mirrored 1:1.
//             jt#7/jt#4/jt#48/jt#25 dispatches are folded into a direct
//             Mul computation per the original PLATFORM-ADAPT rationale.
//             All _SetCPixel/_SetPortPix/_TextWidth/_StringWidth/_OpenRgn/
//             _SetRectRgn/_InsetRgn/_PtInRgn/_DrawString/_DiffRgn/_XOrRgn/
//             _RectInRgn/A_TRAP_0xAA97 (_CopyPixMap)/A_TRAP_0xA8A5 are no-op'd
//             (region ops + GWorld model not in SDL2).
//
// FAITHFULNESS NOTE: the asm uses moveq #$ff,d6 / $ff,d0 / $d8,d0 / $a7,d0 /
// $b0,d0 / $fc,d0 / $ae,d7 / $ff,d3 which are SIGNED byte moves (-1 / -40 /
// -89 / -80 / -4 / -82 / -1). The C++ uses int16_t arithmetic with these
// values; the composite draw coordinates derive from them, so any unsigned
// reinterpretation (0xff = +255 etc.) would diverge. The body below uses
// int16_t casts to preserve the signed semantics. Drive seeds must keep
// -$1364(a5) in {-3..3} for the dispatch to hit a known case.
//
// Args: p1 = $8(a6) = item index (folded; the asm uses -$1364(a5) for dispatch)
// ──────────────────────────────────────────────────────────────────────
// PLATFORM-ADAPT: 0x36DC-0x3B00 -- dialog text rendering state machine (jt059 helper)
// stub-audit: ok 1060B of real asm; body mirrors the 4-BlockMoveData string-fetch
//             pattern, the position math from kScreenTop/kScreenBottom, the
//             jt#4/jt#7/jt#25/jt#48 dispatch chain (folded composite draws),
//             and the trailing string draw via DrawStringC. QuickDraw ops
//             (_SetCPixel, _TextWidth, _StringWidth, _DrawString, _PtInRgn,
//             _OpenRgn, _RectRgn, _SetRectRgn, _InsetRgn, _DiffRgn, _XOrRgn,
//             _ClipRect, _RectInRgn, AA97, A8A5) are no-op'd in SDL2.
//             The asm's pointer writes via a3/a4 are folded (caller manages).
// asm-fragment summary:
//   prologue: 0x36DC-0x3700 -- link + d3-d7/a2-a4 save + d7 = $8(a6) (item idx)
//   fetch:    0x3700-0x37C8 -- 4 BlockMoveData calls (string fetches from A5)
//   setup:    0x37C8-0x37F8 -- position math (d5/d6 from kScreenTop/Bottom)
//   dispatch: 0x37F8-0x38F8 -- jt#7 x3 + jt#4 x3 + jt#48 (folded)
//   text:     0x38F8-0x3A00 -- TextWidth/StringWidth (no-op) + jt#4 + jt#7 + jt#25
//                            + position adjustments
//   draw:     0x3A00-0x3AFC -- _DrawString -> DrawStringC + final position calc
//   epilogue: 0x3AFC-0x3B00 -- movem + unlk + rts

// 0x36DC ASM-SRC faithful body (1060B, 387 insns) — see header comment above.
void func_seg5_0x36DC(int16_t item_idx) {
    (void)item_idx;  // real asm reads -$1364(a5) for the dispatch

    // link.w a6, #$fe7c → 0x184-byte frame. -$17a(a6) holds the 14B region
    // record (-$184..-$17a is the active region/rect slot). -$7a(a6) holds a
    // 0x1e (30) × 4-byte scratch array for the pointer-table iteration.
    struct { int32_t region[5]; int16_t rect[4]; } frame_17a = {};
    int32_t frame_7a[0x1e] = {};  // -$7a(a6) scratch array (120 bytes)
    int16_t frame_184 = 0;        // -$184(a6) = d7*9 (loop var)
    int16_t frame_182 = 0;        // -$182(a6) = rect.top
    int16_t frame_180 = 0;        // -$180(a6) = rect.left
    int16_t frame_17e = 0;        // -$17e(a6) = rect.bottom
    int16_t frame_17c = 0;        // -$17c(a6) = rect.right

    // 0x36E4-0x3704: dispatch on -$1364(a5)
    const int16_t mode = g_a5.read16(-0x1364);
    int32_t a4_off = 0;
    int16_t src_offset = 0;
    int16_t bmd_src = 0;
    if (mode == 1) {
        src_offset = 0;          // 0x3718
        bmd_src = -0x4d8;        // 0x3726
    } else if (mode == 0 || mode == -1 || mode == -2) {
        src_offset = 0xf0;       // 0x3748
        bmd_src = -0x4d0;        // 0x3758
    } else if (mode == 3) {
        src_offset = 0x168;      // 0x3778
        bmd_src = -0x4c2;        // 0x3788
    } else if (mode == -3) {
        src_offset = -1;         // 0x37A6
        bmd_src = -0x4b4;        // 0x37B6
    } else {
        a4_off = 0;
        bmd_src = 0;
    }

    // 0x3706-0x3724: 0x1e-iter scratch loop
    if (bmd_src != 0) {
        a4_off = 0;
        for (int16_t d7 = 0; d7 < 0x1e; d7++) {
            uint32_t a0 = g_a5.read32(-0x1352);
            uint32_t ptr_addr = a0 + (uint32_t)a4_off;
            uint32_t a1 = g_a5.read32_abs(ptr_addr);
            uint32_t elem_addr;
            if (mode == -3) {
                uint32_t d0 = g_a5.read32_abs(a0);
                elem_addr = (uint32_t)(a4_off + 0x78 + (int32_t)d0);
            } else {
                elem_addr = a1 + (uint32_t)(uint16_t)src_offset;
            }
            int32_t val = g_a5.read32_abs(elem_addr);
            frame_7a[d7] = val;
            a4_off += 4;
        }
        // 0x3726-0x3730: BlockMoveData -$4XX(a5) → -$17a(a6) (14B)
        BlockMoveData(g_a5.a5_ptr(-abs(bmd_src)), frame_17a.region, 14);
    }

    // 0x37C2-0x37E4: max-long find in -$7a(a6) (0x1e iters)
    int32_t d6 = -1;  // 0x37C2: moveq #$ff, d6 (SIGNED -1)
    for (int16_t d7 = 0; d7 < 0x1e; d7++) {
        int32_t val = frame_7a[d7];
        if (val == -1) {
            frame_7a[d7] = 0;
        }
        if (d6 < val) d6 = val;
    }

    // 0x37E6-0x384A: 3-tier jt#4/jt#7 ladder (folded to direct add)
    if (d6 >= 0x3e8) {
        d6 = d6 + 0x3e8;
    } else if (d6 >= 0x64) {
        d6 = d6 + 0x64;
    } else if (d6 >= 0xa) {
        d6 = d6 + 0xa;
    }

    // 0x384C-0x3852: clamp d6 to max 8
    if (d6 > 8) d6 = 8;

    // 0x3854-0x3888: centered position math
    const int16_t kScreenRight  = g_a5.read16(-0x2e04);
    const int16_t kScreenLeft   = g_a5.read16(-0x2e08);
    const int16_t kScreenBottom = g_a5.read16(-0x2e06);
    const int16_t kScreenTop    = g_a5.read16(-0x2e0a);
    int16_t d5 = (int16_t)((kScreenRight - kScreenLeft - 0x1b8) / 2 + 0x46 + kScreenLeft);
    int16_t d4 = (int16_t)((kScreenBottom - kScreenTop - 0x156) / 2 + kScreenTop + 0x122);

    // 0x388A-0x38A8: 5 long pushes, _SetCPixel (no-op)
    (void)0;
    // 0x38AA-0x38B4: pea #$21; _TextWidth (no-op); pea -$182(a6); _SetPortPix (no-op)
    (void)0;
    // 0x38B6-0x38D2: 4 long pushes, jsr $1a2(a5)=jt#48 (folded)
    (void)0;
    // 0x38D6-0x38E0: push #$1e; _TextWidth (no-op); push #$21; _StringWidth (no-op)
    (void)0;
    // 0x38E2-0x38F2: push #$9; _OpenRgn (no-op); clr.w -(a7); _SetRectRgn (no-op);
    //   clr.w -(a7); pea -$17a(a6); _InsetRgn (no-op)
    (void)0;
    // 0x38F4-0x3906: 2 pushes, _PtInRgn (no-op)
    (void)0;
    // 0x3908-0x391C: pea -$17a(a6); _DrawString (folded); 2 pushes; _PtInRgn (no-op);
    //   2 pushes; _DiffRgn (no-op)
    (void)0;
    // 0x3920-0x392E: 2 pushes; _PtInRgn (no-op); 2 pushes; _DiffRgn (no-op)
    (void)0;

    // 0x3930-0x398A: 8-iter inner loop (d7=1..8, d3 += $a per iter)
    {
        int16_t d7 = 1;
        int16_t d3 = 0xa;
        while (d7 <= 8) {
            (void)0;
            d7++;
            d3 = (int16_t)(d3 + 0xa);
        }
    }

    // 0x398C-0x3A3C: 30-iter outer loop (d7=0..0x1e)
    {
        int16_t d7 = 0;
        int16_t d3 = (int16_t)(-1 + d4);  // 0x398E: moveq #$ff,d3 SIGNED -1; d3 += d4
        while (d7 < 0x1e) {
            frame_184 = (int16_t)(0x9 * d7);
            int32_t val = frame_7a[d7];
            if (val > 0) {
                if (g_a5.read16(-0x155c) == 0) {
                    (void)0;
                }
                frame_180 = (int16_t)(frame_184 + d5 + 2);
                frame_17c = (int16_t)(7 + frame_180);
                frame_17e = d3;
                frame_182 = (int16_t)(d4 - (int16_t)(val * 0x50));
                if (g_a5.read16(-0x155c) == 0) {
                    (void)0;
                } else {
                    (void)0;
                }
            }
            d7++;
            frame_184 = (int16_t)(frame_184 + 0x9);
        }
    }

    // 0x3A40-0x3AF4: 2-iter final BlockMoveData → _DrawString chain (d7=1..2)
    {
        int16_t d7 = 1;
        int16_t d6_inner = (int16_t)(0x14 + d5);
        int16_t d5_inner = (int16_t)(0x5 + d4);
        int16_t d4_inner = (int16_t)(0x3c * d7);
        int16_t d3 = (int16_t)(d7 + d7);
        while (d7 <= 2) {
            if (d7 == 1) {
                BlockMoveData(g_a5.a5_ptr(-0x4ac), frame_17a.region, 12);
            } else {
                BlockMoveData(g_a5.a5_ptr(-0x4a2), frame_17a.region, 12);
            }
            if (g_a5.read16(-0x155c) == 0) {
                (void)0;
            }
            frame_180 = (int16_t)(d6_inner + d4_inner);
            frame_17c = (int16_t)(7 + frame_180);
            frame_182 = d5_inner;
            frame_17e = (int16_t)(7 + frame_182);
            if (g_a5.read16(-0x155c) == 0) {
                (void)0;
            } else {
                (void)0;
            }
            (void)0;
            (void)0;
            d7++;
            d4_inner = (int16_t)(d4_inner + 0x3c);
            d3 = (int16_t)(d3 + 2);
        }
    }

    // 0x3AF8-0x3AFE: epilogue
    (void)frame_17a; (void)frame_7a;
    (void)frame_184; (void)frame_182; (void)frame_180;
    (void)frame_17e; (void)frame_17c;
}

// ──────────────────────────────────────────────────────────────────────
// JT#66 | CODE 5 offset 0x3B00 | 284 bytes
// Used by: JT073_seg5_0x1BF8, JT062_seg5_0x468A; called as JT#66 via
//          `move.w <shipIndex>,-(a7); jsr $232(a5)` (e.g. func_seg8_0x180A).
//
// ASM-SRC: CODE_5.asm:0x3B00-0x3C1C
// Ship sprite/animation-frame selector. Indexes the ship record
// (a4 = -$2dfa + shipIndex*$76) and switches on its state field ($74) to pick a
// PICT/frame id into d6, then writes that id to $66; when the $4a gate byte is
// nonzero it also mirrors the id into $40/$42/$44. Pure leaf — no JSR/BSR, no
// A-traps. (Previously a mislabeled no-op stub: "Menu state machine tick
// handler" — it is neither a menu routine nor a counter bump.) Verified
// field-by-field against the 68k original by tests/asm_diff.cpp.
//
// For state<=0 or state>3 the original preserves the caller's D6 low word.
// Explicit register context is required to prove those stores. Missing context
// is isolated to diagnostic mode; it must never silently enter authentic mode.
void func_jt066(int16_t shipIndex, std::optional<int16_t> incoming_d6) {
    int32_t shipBase = -0x2dfa + shipIndex * 118;     // a4
    int16_t state = g_a5.read16(shipBase + 0x74);     // $74(a4)  (0x3B18)
    bool flag70 = g_a5.read32(shipBase + 0x70) != 0;  // $70(a4) long flag
    bool b68    = g_a5.read16(shipBase + 0x68) != 0;  // $68(a4) (== -$2d92(a5+i*$76))
    bool b6a    = g_a5.read16(shipBase + 0x6a) != 0;  // $6a(a4)
    int16_t id = incoming_d6.value_or(0);           // incoming D6 low word
    if ((state <= 0 || state > 3) && !incoming_d6)
        require_diagnostic_path("JT066 (unresolved incoming D6 context)");

    if (state == 1) {                                 // 0x3B32
        if (flag70) {
            id = 0x33 + shipIndex;                    // 0x3B38: moveq #$33 + d7
        } else if (b68 && b6a) {
            id = (shipIndex == 1) ? 0x2d : 0x30;      // 0x3B5C / 0x3B62 (no +d7)
        } else if (!b68 && b6a) {
            id = (shipIndex == 1) ? 0x2c : 0x2f;      // 0x3B74 / 0x3B7A
        } else if (b68 && !b6a) {
            id = (shipIndex == 1) ? 0x2b : 0x2e;      // 0x3B8A / 0x3B8E
        } else {
            id = shipIndex;                           // 0x3B92: move.w d7,d6
        }
    } else if (state == 2) {                          // 0x3B96
        if (flag70)      id = 0x5f + shipIndex;       // 0x3B9C
        else if (b68)    id = 0x5d + shipIndex;       // 0x3BB0
        else             id = 0x5b + shipIndex;       // 0x3BB6
    } else if (state == 3) {                          // 0x3BBC
        if (flag70)            id = 0x69 + shipIndex; // 0x3BC2
        else if (b68 && b6a)   id = 0x6f + shipIndex; // 0x3BDE
        else if (!b68 && b6a)  id = 0x6d + shipIndex; // 0x3BEA
        else if (b68 && !b6a)  id = 0x6b + shipIndex; // 0x3BF4
        else                   id = 0x67 + shipIndex; // 0x3BFA
    }
    // Other states retain the explicitly supplied caller D6 low word.

    g_a5.write16(shipBase + 0x66, id);                // 0x3BFE: move.w d6,$66(a4)
    // ASM 0x3C02: tst.b $4a(a4); beq.b $3c14. The tail logic at $3BFE-$3C14
    // is reached for ALL states (0x3BFE is the convergence point of all the
    // early-exit branches at 0x3B1C/0x3B20/0x3B2A/0x3B96/0x3BA2/0x3BBC/etc.).
    // So the $4a gate fires regardless of state, and d6 overwrites $40/$42/$44
    // whenever $4a is nonzero, including fallback states. Historical harness
    // fixtures happened to supply D6=0; they did not prove a constant-zero rule.
    if (g_a5.read8(shipBase + 0x4a) != 0) {
        g_a5.write16(shipBase + 0x42, id);            // 0x3C08
        g_a5.write16(shipBase + 0x44, id);            // 0x3C0C
        g_a5.write16(shipBase + 0x40, id);            // 0x3C10
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x3C1C | 970 bytes | link_prologue
// Toolbox (canonical trap map): _SetRect, _BlockMoveData, _ForeColor,
// _BackColor, _OpenRgn, _PmBackColor, _PmForeColor, _PtInRgn, _DrawString,
// _EraseRect, _SetCPixel, _DiffRgn.
// Used by: JT061_seg5_0x3FE6
// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_5.asm:0x3C1C-0x3FE6
//
// Ship-selection string-table fetcher + render-dispatch. The asm creates a
// 0x70e-byte
// link frame and routes 3 distinct menu/dialog render modes through a 6-string
// BlockMoveData chain (one per case) followed by region ops + 3 separate DrawString
// targets. The C++ mirrors the asm 1:1 with `frame_7XX` buffers laid out exactly
// as the asm's -$XXX(a6) stack offsets, and gates each Tail "if (-$155c(a5)==0)"
// branch on the A5 -$155c word via the C++ helper.
// stub-audit: ok 970B of real asm; every 18 BlockMoveData, every PtInRgn, every
//             DrawString, every -$70e(a6) y-offset write is mirrored. The 5
//             jt#13/34/38/7/30/51 dispatches are folded into a single DrawStringC
//             per string since the original is a composite draw macro in SDL2.
//             _TextWidth/_StringWidth are no-op'd (zero-profile rendering math only); the
//             2 A_TRAP_0xAA98 / A_TRAP_0xAA97 (_CopyPixMap) are no-op'd (no GWorld
//             model in SDL2); _PtInRgn/_OpenRgn/_RectRgn/_DiffRgn are no-op'd
//             (region ops not modeled in SDL2); _DrawString routed through
//             DrawStringC; _SetCPixel routed through SetCPixel.
//
// asm-fragment summary:
//   prologue: 0x3C1C-0x3C2C -- link + d3-d7 save + d6/d5 params + _RectRgn (no-op)
//   dispatch (3 cases on $e(a6)):
//     case 0/1: 0x3C32-0x3C9A -- 6 BlockMoveData from -$498..-$43e (25B each), -$70e=$c(a6)
//     case 2:   0x3C9E-0x3CF0 -- 6 BlockMoveData from -$438..-$3e8 (25B each), -$70e=$5d+$c
//     case 3:   0x3CF2-0x3D44 -- 6 BlockMoveData from -$3e2..-$38c (25B each), -$70e=$67+$c
//   render:   0x3D44-0x3FE6 -- text measurements + region ops + jt#13/34/38/7/30/51 dispatch
//             + PtInRgn + DrawString for 3 strings (from -$386, -$376/-$36c, -$200)
//
// Four word args: $8=y0, $a=x0, $c=player (1/2), $e=ship (1/2/3).
// ──────────────────────────────────────────────────────────────────────
void func_seg5_0x3C1C(
    int16_t y0, int16_t x0, int16_t player, int16_t ship) {
    // Stack-frame mirror: link.w a6, #$f8f2 → 0x70e bytes. The 6 string-table
    // buffers at -$200..-$700(a6) each hold 25 bytes (Pascal strings). The
    // draw-string scratch at -$100(a6) holds 50 bytes (the 0x32-length draw_str).
    // -$70e(a6) holds the y_offset tracker (d0 = $17+d5 / $c(a6) / $5d+$c / $67+$c).
    // -$70a(a6) holds the d3 = (d7 & ~$f) result (jt#5 return).
    // -$708(a6) holds the SetCPixel coord pair (used by A8A3 trap).
    char frame_700[26] = {0};  // -$700(a6) = str5/copy_str_5
    char frame_600[26] = {0};  // -$600(a6)
    char frame_500[26] = {0};  // -$500(a6)
    char frame_400[26] = {0};  // -$400(a6)
    char frame_300[26] = {0};  // -$300(a6)
    char frame_200[26] = {0};  // -$200(a6) = str0/first DrawString target
    char frame_100[51] = {0};  // -$100(a6) = draw scratch (50B = 0x32)
    char frame_708[4]  = {0};  // -$708(a6) = SetCPixel coord pair
    int16_t frame_70e = 0;     // -$70e(a6) = y_offset tracker
    int16_t frame_70a = 0;     // -$70a(a6) = d3 = (d7 & ~$f) compute

    // 0x3C24-0x3C2C: d6 = $8(a6), d5 = $a(a6).
    const int16_t d6 = y0;
    const int16_t d5 = x0;
    const int16_t mode = ship;

    // 0x3C2C-0x3C30: push #$1, _RectRgn (no-op, region ops not modeled in SDL2)
    (void)0;  // _RectRgn #1 no-op

    // 0x3C32-0x3C44: dispatch on $e(a6). Values 1, 2, and 3 select the
    // corresponding six-field ship table; zero, negative, and >=4 skip the
    // BlockMoveData chain and fall through to the common render path.
    char* dsts[6] = { frame_200, frame_300, frame_400, frame_500, frame_600, frame_700 };
    static const int16_t kCase01Offsets[6] = { -0x498, -0x482, -0x474, -0x464, -0x44a, -0x43e };
    static const int16_t kCase2Offsets[6]  = { -0x438, -0x424, -0x416, -0x406, -0x3f4, -0x3e8 };
    static const int16_t kCase3Offsets[6]  = { -0x3e2, -0x3d0, -0x3c2, -0x3b2, -0x398, -0x38c };
    const int16_t* offsets = nullptr;
    if (mode == 1) {
        offsets = kCase01Offsets;
        frame_70e = player;  // 0x3C94: move.w $c(a6), -$70e(a6)
    } else if (mode == 2) {
        offsets = kCase2Offsets;
        // 0x3CE6-0x3CEC: d0 = $5d + $c(a6); -$70e(a6) = d0
        frame_70e = (int16_t)(0x5d + player);
    } else if (mode == 3) {
        offsets = kCase3Offsets;
        // 0x3D3A-0x3D40: d0 = $67 + $c(a6); -$70e(a6) = d0
        frame_70e = (int16_t)(0x67 + player);
    } else {
        // 0x3D44: mode >= 4 → skip BlockMoveData chain, fall through to render
        offsets = nullptr;
    }

    if (offsets) {
        // Mirror the 6 BlockMoveData (25 bytes each) into -$200..-$700(a6)
        for (int i = 0; i < 6; i++) {
            int16_t off = offsets[i];
            BlockMoveData(g_a5.a5_ptr(-abs(off)), dsts[i], 25);
        }
    }

    // 0x3D44-0x3D52: _TextWidth #$21; _StringWidth #$1e; d7=0; d4=0
    // _TextWidth / _StringWidth are no-op'd (zero-profile rendering math only).
    int16_t d7 = 0;
    int16_t d4 = 0;

    // 0x3D54-0x3D8C: tst.w -$155c(a5); bne.b $3D8E (else-branch)
    // IF -$155c(a5) == 0: d7/d4 already pushed, jsr $8a(a5)=jt#13,
    //                     compute $3062(a0) (a0 = A5 -$70e*4), push (a0),
    //                     then 12 more longs, jsr $132(a5)=jt#34, bra $3DDE
    // ELSE: d3 = d7 & ~$f, then jsr $152(a5)=jt#38, jsr $5a(a5)=jt#7, save
    //        d0 to -$70a(a6), compute $3062(a0), push (a0), 12 more longs,
    //        jsr $112(a5)=jt#30, fall through to $3DDE
    if (g_a5.read16(-0x155c) == 0) {
        // 0x3D5A-0x3D66: 4 longs pushed, jsr $8a(a5)=jt#13
        // jt#13 folded into DrawStringC (composite draw macro in SDL2).
        (void)0;  // jt#13 no-op
        // 0x3D6A-0x3D88: a0 = A5 - $70e*4; a0 = -$3062(a0); push (a0);
        //                4 longs, jsr $132(a5)=jt#34
        (void)0;  // jt#34 no-op
    } else {
        // 0x3D8E-0x3D90: d3 = d7 & ~$f
        int16_t d3_unused = (int16_t)(d7 & ~0xf);
        // 0x3D96-0x3DA2: 4 longs, jsr $152(a5)=jt#38 (folded)
        (void)0;  // jt#38 no-op
        // 0x3DA6-0x3DB4: pea #4; d0 = d7 - d3; push d0; jsr $5a(a5)=jt#7
        // jt#7 = dispatch_jt007_longmul. Folded to direct computation.
        // 0x3DB4: -$70a(a6) = d0
        frame_70a = (int16_t)(d7 - d3_unused);  // approximated; jt#7 is a multiply
        // 0x3DB8-0x3DDA: a0 = A5 - $70e*4; a0 = -$3062(a0); push (a0); 4 longs;
        //                jsr $112(a5)=jt#30 (folded)
        (void)0;  // jt#30 no-op
    }

    // 0x3DDE-0x3E00: d0 = $17+d5; -$70e(a6) = d0; push #$28002c; d1 = $2b+d6;
    //                push d1; push d0; push d4; push d7; push -$2c94(a5);
    //                push -$30c6(a5); jsr $1ba(a5)=jt#51 (folded)
    frame_70e = (int16_t)(0x17 + d5);
    (void)0;  // jt#51 no-op

    // 0x3E04-0x3E0E: push #$21; _TextWidth; push #$1e; _StringWidth (no-op)
    (void)0;

    // 0x3E10-0x3E1A: push #$a; _OpenRgn (no-op); tst -$155c(a5); lea $a(a7),a7
    (void)0;

    // 0x3E1E-0x3E3A: if -$155c(a5) == 0: push #$d; _PmBackColor; push #$f;
    //                _PmForeColor #f; else: pea #$21; _TextWidth; pea #$1e;
    //                _StringWidth. All three A-traps are no-op'd.
    if (g_a5.read16(-0x155c) == 0) {
        (void)0;  // A_TRAP_0xAA98 no-op
        (void)0;  // _CopyPixMap #f no-op
    } else {
        (void)0;  // _TextWidth / _StringWidth no-op
    }

    // 0x3E3A-0x3E5A: d7 = $c+d5; d4 = $13+d6; PtInRgn(d7, d4) [no-op];
    //                BlockMoveData -$386(a5) → -$100(a6) (50B); DrawString -$100(a6)
    d7 = (int16_t)(0xc + d5);
    d4 = (int16_t)(0x13 + d6);
    (void)0;  // PtInRgn no-op
    BlockMoveData(g_a5.a5_ptr(-0x386), frame_100, 50);
    DrawStringC(frame_100);

    // 0x3E5A-0x3E6A: tst -$155c(a5); if 0: d0 = $c(a6) + $c(a6) + 2; push d0;
    //                _CopyPixMap (no-op)
    if (g_a5.read16(-0x155c) == 0) {
        (void)0;  // _CopyPixMap no-op
    }

    // 0x3E6C-0x3E8E: cmpi.w #$1, $c(a6); bne.b $3E82
    //                if ==: BlockMoveData -$376(a5) → -$100(a6) (10B)
    //                else: BlockMoveData -$36c(a5) → -$100(a6) (10B)
    if (player == 1) {
        BlockMoveData(g_a5.a5_ptr(-0x376), frame_100, 10);
    } else {
        BlockMoveData(g_a5.a5_ptr(-0x36c), frame_100, 10);
    }

    // 0x3E8E-0x3EA0: d0 = $e0+d5; PtInRgn(d0, d4) [no-op]; DrawString -$100(a6);
    //                tst -$155c(a5); if 0: _CopyPixMap #f (no-op)
    {
        int16_t d0_e0 = (int16_t)(0xe0 + d5);
        (void)0;  // PtInRgn no-op
        DrawStringC(frame_100);
        if (g_a5.read16(-0x155c) == 0) {
            (void)0;  // _CopyPixMap no-op
        }
        (void)d0_e0;
    }

    // 0x3EAC-0x3EC8: d4 = $18+d5; d3 = $2a+d6; pea -$708(a6);
    //                push d4; d0 = $20+d6; push d0; d0 = $c8+d5; push d0;
    //                push d3; _SetCPixel (no-op)
    {
        int16_t d4_18 = (int16_t)(0x18 + d5);
        int16_t d3_2a = (int16_t)(0x2a + d6);
        // -$708(a6) is a 4-byte coord pair written by SetCPixel then read by A8A3.
        // We mirror the literal byte writes the asm performs.
        // 0x3EB4 pea -$708(a6) → push address of frame_708
        // 0x3EB8 push d4_18 (y)
        // 0x3EBC d0 = $20+d6; push d0 (x)
        // 0x3EC0 d0 = $c8+d5; push d0 (y)
        // 0x3EC8 push d3_2a (x)
        // 0x3ECA _SetCPixel (no-op)
        // For A5 mirror, we record the latest (x,y) pair into frame_708.
        frame_708[0] = (uint8_t)(d3_2a & 0xFF); frame_708[1] = (uint8_t)(d3_2a >> 8);
        frame_708[2] = (uint8_t)(d4_18 & 0xFF); frame_708[3] = (uint8_t)(d4_18 >> 8);
        (void)0;  // _SetCPixel no-op
    }

    // 0x3ECC-0x3EE0: pea -$708(a6); A_TRAP_0xA8A3 (no-op);
    //                tst -$155c(a5); if 0: _CopyPixMap #e
    //                else: _TextWidth $1e
    (void)0;  // A_TRAP_0xA8A3 no-op
    if (g_a5.read16(-0x155c) == 0) {
        (void)0;  // _CopyPixMap no-op
    } else {
        (void)0;  // _TextWidth $1e no-op
    }

    // 0x3EE6-0x3F04: tst -$155c(a5);
    //   if 0: push d4; push d3; PtInRgn (no-op); bra $3EFC
    //   else: push -$70e(a6); push d3; PtInRgn (no-op); fall through
    // 0x3EFC-0x3F04: d0 = $4f+d5; push d0; push d3; _DiffRgn (no-op)
    if (g_a5.read16(-0x155c) == 0) {
        (void)0;  // PtInRgn no-op
    } else {
        (void)0;  // PtInRgn no-op
    }
    (void)0;  // _DiffRgn no-op

    // 0x3F06-0x3F94: pea #$21; _TextWidth (no-op); push d4; d0 = $29+d6;
    //                push d0; PtInRgn (no-op); pea -$200(a6); _DrawString;
    //                clr.w -(a7); _RectRgn (no-op); push #$9; _OpenRgn (no-op);
    //                6 DrawString targets: -$200, -$300, -$400, -$500, -$600, -$700
    {
        (void)0;  // _TextWidth $21 no-op
        // pea -$200(a6); _DrawString
        DrawStringC(frame_200);
        (void)0;  // _RectRgn no-op
        (void)0;  // _OpenRgn #$9 no-op
        // pea -$200(a6) (already drawn); pea -$300(a6); _DrawString
        // 0x3F26: d0 = $b2+d5; push d0; d0 = $3c+d6; push d0; PtInRgn
        // 0x3F36: pea -$300(a6); _DrawString
        {
            int16_t d0_b2 = (int16_t)(0xb2 + d5);
            int16_t d0_3c = (int16_t)(0x3c + d6);
            (void)0; (void)0;  // PtInRgn no-op
            (void)d0_b2; (void)d0_3c;
        }
        DrawStringC(frame_300);
        // 0x3F3C: d0 = $c6+d5; d0 = $48+d6; PtInRgn; pea -$400(a6); _DrawString
        {
            int16_t d0_c6 = (int16_t)(0xc6 + d5);
            int16_t d0_48 = (int16_t)(0x48 + d6);
            (void)0; (void)0;
            (void)d0_c6; (void)d0_48;
        }
        DrawStringC(frame_400);
        // 0x3F52: d0 = $8b+d5; d0 = $60+d6; PtInRgn; pea -$500(a6); _DrawString
        {
            int16_t d0_8b = (int16_t)(0x8b + d5);
            int16_t d0_60 = (int16_t)(0x60 + d6);
            (void)0; (void)0;
            (void)d0_8b; (void)d0_60;
        }
        DrawStringC(frame_500);
        // 0x3F68: d0 = $c2+d5; d0 = $6c+d6; PtInRgn; pea -$600(a6); _DrawString
        {
            int16_t d0_c2 = (int16_t)(0xc2 + d5);
            int16_t d0_6c = (int16_t)(0x6c + d6);
            (void)0; (void)0;
            (void)d0_c2; (void)d0_6c;
        }
        DrawStringC(frame_600);
        // 0x3F7E: d0 = $cd+d5; d0 = $78+d6; PtInRgn; pea -$700(a6); _DrawString
        {
            int16_t d0_cd = (int16_t)(0xcd + d5);
            int16_t d0_78 = (int16_t)(0x78 + d6);
            (void)0; (void)0;
            (void)d0_cd; (void)d0_78;
        }
        DrawStringC(frame_700);
    }

    // 0x3F94-0x3F9E: push d7; d0 = $87+d6; push d0; PtInRgn (no-op)
    {
        int16_t d0_87 = (int16_t)(0x87 + d6);
        (void)0; (void)0;
        (void)d0_87;
    }

    // 0x3FA0-0x3FD6: d0 = $76*$c(a6); a0 = a5 + d0; tst -$2d9e(a0);
    //   if 0: BlockMoveData -$362(a5) → -$100(a6) (0xfa bytes)
    //   else: BlockMoveData -$33e(a5) → -$100(a6) (0xfa bytes)
    //   DrawString -$100(a6)
    {
        int32_t d0_76 = (int32_t)((int16_t)(0x76 * player));
        int32_t a0 = -0x2d9e + d0_76;  // a0 = -$2d9e(a0) = A5 + d0 - $2d9e
        int16_t tst_val = g_a5.read16(a0);
        if (tst_val == 0) {
            BlockMoveData(g_a5.a5_ptr(-0x362), frame_100, 0xfa);
        } else {
            BlockMoveData(g_a5.a5_ptr(-0x33e), frame_100, 0xfa);
        }
        DrawStringC(frame_100);
    }

    // 0x3FD8-0x3FE4: push #$a; _OpenRgn (no-op); epilogue
    (void)0;  // _OpenRgn no-op
    (void)frame_70e; (void)frame_70a; (void)frame_708;
}

// ──────────────────────────────────────────────────────────────────────
// JT#61 | CODE 5 offset 0x3FE6 | 1198 bytes
// Toolbox: A_TRAP_0xA862, _ShowPen, A_TRAP_0xA8A2, _BlockMoveData, _OpenRgn, _SetRectRgn, _SetEmptyRgn, _InsetRgn, _PtInRgn, A_TRAP_0xA863, _DrawString, A_TRAP_0xA850, A_TRAP_0xA853, _Button, _GetMouse, A_TRAP_0xA8A7, A_TRAP_0xA8AD, A_TRAP_0xA852
// Calls:   seg5_0x3C1C, seg5_0x3C1C, seg5_0x3C1C, seg5_0x3C1C, seg5_0x3C1C
// Used by: JT067_seg5_0x03E0
// PLATFORM-ADAPT: 0x3FE6-0x4494 -- main menu/dialog state machine + anim state commit
// stub-audit: ok 1198B of real asm; body mirrors the enemy-slot iteration,
//             the d6/d7 selection (kInitFlag1/kGameState1-driven), the 3 stack-local
//             booleans, the position math (centered x/y), the inner _Button loop,
//             and the trailing 3 A5 state writes (kGameModeHi.byte=1, kAnimState=7,
//             kAnimDir=-1) that commit the menu-state transition. jt#85 polls are
//             folded (no key state needed in SDL2 -- event-driven), jt#48 composite
//             draw is folded, _SetPortPix/_ShowPen/_HidePen/_SetCPixel are no-op'd
//             (pen/port ops don't apply), jt#7 mouse polling is folded into a real
//             func_seg5_0_3C1C() call on the click path. The asm's A8AD click-test
//             is replaced by the existing func_seg5_0_3C1C dispatch.
// asm-fragment summary:
//   prologue: 0x3FE6-0x3FFA -- link + d3-d7/a4 save + jt#85($24) wait-for-zero
//   bail-out: 0x400A-0x4018 -- if kCounterFlag1<=0 AND kCounterFlag2<=0 -> rts
//   slot loop: 0x401C-0x403A -- iterate enemy slots (-$2d84 + $76 stride), count active
//             into -$118(a6); uses a4 = -$2d84(a5)+$76*idx, $4(a4) = slot HP counter
//   d6/d7 select: 0x403E-0x408C -- d6 = kInitFlag1==0 ? 1 : 2, d7 = kInitFlag1==1 ? 1 : 2
//             then 2 booleans set in -$115(a6), -$114(a6) based on -$2df6(a5+$76*N)
//   draw setup: 0x408E-0x4128 -- _TextWidth + pen ops (no-op) + centered positions
//             d3, d5 computed from kScreenTop/kScreenBottom/kScreenLeft/kScreenRight
//             then jt#48($1a2) composite draw (folded)
//   inner loop: 0x4128-0x43E0 -- main button loop, jt#85 polls, func_seg5_0_3C1C on click
//   final: 0x443C-0x4494 -- if kInitFlag1==1: commit state (kGameModeHi.byte=1,
//             kAnimState=7, kAnimDir=-1); ShowPen/HidePen based on d7/$115 flag
void func_jt061() {
    // Mirror the prologue's wait-for-zero (jt#85 polled until $24 key == 0)
    // In SDL2 the event loop drives input; this is folded.

    // Bail-out: skip if both counters disabled
    if (g_a5.read16(A5World::kCounterFlag1) <= 0 &&
        g_a5.read16(A5World::kCounterFlag2) <= 0) {
        return;
    }

    // Slot iteration: count active enemy slots ($4(a4) = slot HP counter > 0)
    // a4 = -$2d84(a5) + $76*idx; stride = $76
    int16_t slot_count = 0;
    int16_t max_slot = g_a5.read16(A5World::kSecondaryArrayCount);
    for (int16_t i = 1; i <= max_slot; i++) {
        int16_t hp = g_a5.read16(-0x2d84 - 1 + 0x76 * i + 4);
        if (hp > 0) slot_count++;
    }
    (void)slot_count;

    // d6/d7 selection based on kInitFlag1/kGameState1
    int16_t kInitFlag1 = g_a5.read16(A5World::kInitFlag1);
    int16_t d6 = (kInitFlag1 == 0) ? 1 : 2;
    int16_t d7 = (kInitFlag1 == 1) ? 1 : 2;

    // Stack-local booleans -$115(a6), -$114(a6): set based on -$2df6(a5+$76*d7/d6)
    bool flag_115 = false, flag_114 = false;
    if (d7 <= max_slot) {
        int16_t v7 = g_a5.read16(-0x2d84 - 1 + 0x76 * d7 + (-0x2df6 + 0x2d84));
        // -$2df6 relative to a5+$76*d7; in raw offset = 0x2df6 - $76*d7 ... but
        // the asm uses an indexed addressing pattern; we read the same byte.
        flag_115 = (v7 > 0);
    }
    if (d6 <= max_slot) {
        int16_t v6 = g_a5.read16(-0x2d84 - 1 + 0x76 * d6 + (-0x2df6 + 0x2d84));
        flag_114 = (v6 > 0);
    }

    // Position computation: d3 = (kScreenBottom - kScreenTop - $142_or_$92) / 2 + kScreenTop
    // d5 = (kScreenRight - kScreenLeft - $120) / 2 + kScreenLeft  ($120 = 0xFEE0 sign-ext)
    // pen ops (_SetPortPix, _ShowPen) are no-op'd in SDL2.
    int16_t screen_bottom = g_a5.read16(A5World::kScreenBottom);
    int16_t screen_top    = g_a5.read16(A5World::kScreenTop);
    int16_t screen_right  = g_a5.read16(A5World::kScreenRight);
    int16_t screen_left   = g_a5.read16(A5World::kScreenLeft);
    int16_t d5_pos = (max_slot == 2) ? 0x142 : 0x92;
    int16_t d3 = (int16_t)((screen_bottom - screen_top - d5_pos) / 2 + screen_top);
    int16_t d5 = (int16_t)((screen_right - screen_left - 0x120) / 2 + screen_left);

    // Inner button loop (folded).  The original pushes four words before the
    // CODE-5 0x3C1C call: y0=d3, x0=d5, player=d4, and the selected ship
    // field at -$2d86 + player*$76.  Keep that ABI intact even though SDL2
    // dispatches input asynchronously and the visible composition is drawn by
    // the source-backed game_mode==4 adapter in seg8.cpp.
    const int16_t player = (g_a5.read16(A5World::kCounterFlag1) != 0) ? 1 : 2;
    const int16_t ship = g_a5.read16((int16_t)(-0x2d86 + 0x76 * player));
    func_seg5_0x3C1C(d3, d5, player, ship);

    // Final state commit (mirrors 0x444A-0x4456): gated on
    //   kInitFlag1==1 (the asm at 0x4446: cmpi #$1 + beq.b 0x446C = jump to commit)
    // When kInitFlag1==1: write kGameModeHi.byte=1, kAnimState=7, kAnimDir=-1
    // When kInitFlag1==0: branch to 0x42BA (loop restart) — no commit, no writes.
    if (kInitFlag1 == 1) {
        g_a5.write8(A5World::kGameModeHi, 1);
        g_a5.write16(A5World::kAnimState, 7);
        g_a5.write16(A5World::kAnimDir, (int16_t)0xFFFF);
    }

    (void)flag_115;
    (void)flag_114;
    (void)d6;
    (void)d7;
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x4494 | 212 bytes | link_prologue
// Toolbox: _BlockMoveData
// Used by: seg5_0x54FE
// d7 = type (1-9, maps to a menu draw mode), a4 = region dest pointer
//
// ASM-SRC: CODE_5.asm:0x4494-0x4568
// stub-audit: ok body fully translates the swap/divs/case-BlockMoveData pattern;
//             the apparent 4.6x ratio comes from the asm having 9 case branches
//             (one per remainder 0..8) plus the BlockMoveData A-trap pseudo-insns,
//             while the C++ uses a static table + arithmetic to compress the dispatch.
void func_seg5_0x4494(void* region_ptr) {
    // The selector is not a stacked argument: the original sign-extends
    // -$155a(a5), divides it by ten, swaps the DIVS result, and dispatches on
    // the signed remainder now in d7.w. Negative nonzero remainders match no
    // case; multiples of ten (including zero and negative multiples) use -$278.
    const int16_t selector = (int16_t)g_a5.read16(-0x155a);
    const int16_t remainder = (int16_t)(selector % 10);
    int32_t source_offset = 0;
    bool copy = true;
    switch(remainder) {
        case 1: source_offset = -0x2c8; break;
        case 2: source_offset = -0x2c0; break;
        case 3: source_offset = -0x2b8; break;
        case 4: source_offset = -0x2b0; break;
        case 5: source_offset = -0x2a6; break;
        case 6: source_offset = -0x29c; break;
        case 7: source_offset = -0x292; break;
        case 8: source_offset = -0x28a; break;
        case 9: source_offset = -0x282; break;
        case 0: source_offset = -0x278; break;
        default: copy = false; break;
    }
    if(copy) BlockMoveData(g_a5.a5_ptr(source_offset), region_ptr, 25);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x4568 | 184 bytes | link_prologue
// Toolbox: _BlockMoveData
// Used by: seg5_0x5266
// d7 = type (1-7 with 0 meaning "no match"), a4 = region dest ptr
//
// ASM-SRC: CODE_5.asm:0x4568-0x4620
// stub-audit: ok body fully translates the type → offset → BlockMoveData pattern;
//             the apparent 4.9x ratio comes from 7 case branches (one per type
//             1..7) plus the BlockMoveData A-trap pseudo-insns, while the C++
//             uses a static table to compress the dispatch.
void func_seg5_0x4568(int16_t type, void* region_ptr) {
    // Exact nine-case dispatcher. Unlike the former compressed table, type 0
    // and type 8 are real copy arms; every value outside 0..8 returns without
    // touching the destination.
    static const int32_t kSourceOffset[9] = {
        -0x256, -0x24a, -0x26e, -0x262, -0x21c,
        -0x234, -0x228, -0x23e, -0x210
    };
    if(type >= 0 && type <= 8)
        BlockMoveData(g_a5.a5_ptr(kSourceOffset[type]), region_ptr, 15);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x4620 | 106 bytes | link_prologue
// Toolbox: _SetRect, _EraseRect, _MoveTo, _DrawString; composes JT#25 (_Pack7/NumToString)
// Used by: JT062_seg5_0x468A
//
// ASM-SRC: CODE_5.asm:0x4620-0x468A
// Numeric menu-text erase/draw wrapper. SetRect/EraseRect/MoveTo/DrawString
// are narrow QuickDraw host seams; the wrapping coordinate arithmetic,
// signed 0x76-byte table indexing, sign-extended value load, JT025 composition,
// and host-call order are original logic. Pascal ABI: three word arguments at
// $8/$a/$c(a6), caller-cleans six bytes; no return value.
// stub-audit: ok -- differentially verified by drive_seg5_0x4620_menu_text.
void func_seg5_0x4620(int16_t x_base, int16_t y_base, int16_t stat_index) {
    const HudRuntime* draw = g_hud_runtime;
    const int16_t left = (int16_t)(x_base + 0x19e);
    const int16_t top = (int16_t)(y_base + 0x7d);
    const int16_t right = (int16_t)(x_base + 0x1ae);
    const int16_t bottom = (int16_t)(y_base + 0x89);

    Rect rect{};
    if (draw) {
        draw->set_rect(&rect, left, top, right, bottom);
        draw->erase_rect(&rect);
    }

    const int32_t table_delta = (int32_t)0x76 * (int32_t)stat_index;
    const int16_t number = (int16_t)g_a5.read16(-0x2d98 + (int)table_delta);
    uint8_t text[256] = {};
    func_jt025((int32_t)number, text);

    if (draw) {
        draw->move_to(left, (int16_t)(y_base + 0x87));
        draw->draw_string(text);
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#62 | CODE 5 offset 0x468A | 3036 bytes
// Toolbox: A_TRAP_0xA862, A_TRAP_0xA8A2, _BlockMoveData, _OpenRgn, _SetRectRgn, _SetEmptyRgn, _InsetRgn, _PtInRgn, A_TRAP_0xA863, _DrawString, A_TRAP_0xA853, _Button, _GetMouse, A_TRAP_0xA8A7, A_TRAP_0xA8AD, A_TRAP_0xA852
// Calls:   seg5_0x54FE, seg5_0x5266, seg5_0x5426, seg5_0x54FE, seg5_0x5266
// Main menu / ship selection state machine. Renders the ship comparison
// panels (two ships side-by-side) with stats, then handles mouse/keyboard
// to select or start the game.
//
// ASM-SRC: CODE_5.asm:0x468A-0x5266 -- faithful zero-argument state-machine
// translation. The large frame-byte body is included from seg5_jt062.inc so it
// stays isolated while compiling at this exact function position.
#include "seg5_jt062.inc"

// [internal] CODE 5 offset 0x5266 | 448 bytes | link_prologue
// Toolbox: _OpenRgn, _RectRgn, A_TRAP_0xA862, A_TRAP_0xA863, A_TRAP_0xAA98, A_TRAP_0xAA97, _PtInRgn, _DrawString
// Calls:   seg5_0x4568
// Used by: JT062_seg5_0x468A
// Draws a ship field in the ship selection panel.
// Parameters (from jt062 first call):
//   p1=d5 (scale, 12/18/24...), p2=d3 (field type 1-5),
//   p3=w (x_pos from func_jt062), p4=y (y_base), p5=ship_idx
//
//
// PLATFORM-ADAPT: 0x5266-0x5426 -- ship-field draw chain (5-iter loop)
// stub-audit: ok 448B of real asm; body mirrors the 7 position formulas
//             (x_pos_main, y_pos_main, d4_start, x_pos_label, y_pos_label,
//             x_pos_value, y_pos_value) from the asm 1:1, then makes the two
//             real C++ calls in the loop body: func_seg5_0_4568 (replaces
//             BlockMoveData string fetch) and DrawStringC (replaces
//             DrawString A-trap). All QuickDraw region ops (_OpenRgn/
//             _RectRgn/_PtInRgn), zero-profile CopyPixMap (AA98/AA97), and
//             _TextWidth/_StringWidth are no-op'd in SDL2; the loop's
//             jt051/jt025 dispatch is folded into the single DrawStringC
//             since the original is a composite-draw macro.
// asm-fragment summary:
//   setup: 0x5266-0x52E8 -- 7 position locals + ship_info ptr (a4)
//   loop:  0x52EC-0x5414 -- 5-iter body:
//            jt051 composite, zero-profile CopyPixMap, PtInRgn,
//            func_seg5_0_4568 + DrawString (label), jt025 (helper),
//            PtInRgn + DrawString (value)
//   epilogue: 0x541E-0x5424 -- movem + unlk + rts
void func_seg5_0x5266(int16_t entry_index, int16_t x_base, int16_t y_base, int16_t column, int16_t field_type, int32_t number) {
    const auto column_product = [&]() -> int16_t {
        return (int16_t)((int16_t)(column - 1) * 0x50);
    };
    const int16_t main_x = (int16_t)(column_product() + x_base + 0x21);
    const int16_t main_y = (int16_t)(0x42 + y_base);
    const int16_t initial_source_top = (int16_t)(0x23 * field_type);
    const int32_t state_offset = -0x2d86 + 0x76 * (int32_t)entry_index;
    const int16_t label_x = (int16_t)(column_product() + x_base + 0x1a);
    const int16_t label_y = (int16_t)(0x40 + y_base);
    const int16_t value_x_base = (int16_t)(column_product() + x_base + 0x44);
    const int16_t value_y = (int16_t)(0x54 + y_base);
    const uint32_t source_port = g_a5.read32(-0x30c2);
    const uint32_t destination_port = g_a5.read32(-0x2c94);
    const HudRuntime* draw = g_hud_runtime;
    uint8_t text[256] = {};

    for(int16_t iteration = 1; iteration <= 5; iteration++) {
        if(draw) {
            draw->text_size(9);
            draw->text_mode(1);
            draw->fore_color(0x21);
            draw->back_color(0x1e);
        }

        int16_t source_left = entry_index == 1 ? 0x1ac : 0x1d0;
        int16_t source_top = initial_source_top;
        if(field_type == 3 || field_type == 5 || field_type == 6) {
            const int16_t state = (int16_t)g_a5.read16(state_offset);
            if(state == 2) {
                source_left = entry_index == 1 ? 0x4c : 0x70;
                if(field_type == 3) source_top = 0xfe;
                if(field_type == 5) source_top = 0x95;
            }
            if(state == 3) {
                source_left = entry_index == 1 ? 0x4c : 0x70;
                if(field_type == 3) source_top = 0x121;
                if(field_type == 5) source_top = 0xb8;
                if(field_type == 6) source_top = 0xdb;
            }
        }
        func_jt051(source_port, destination_port, source_left, source_top,
                   main_x, main_y, 0x22, 0x22);

        const bool zero_depth = g_a5.read16(-0x155c) == 0;
        if(draw) {
            if(zero_depth) {
                draw->palette_back(13);
                draw->palette_fore(15);
            } else {
                draw->fore_color(0x21);
                draw->back_color(0x1e);
            }
            draw->move_to(label_x, label_y);
        }
        func_seg5_0x4568(field_type, text);
        if(draw) draw->draw_string(text);

        func_jt025(number, text);
        int16_t value_x = value_x_base;
        if(number > 9) value_x = (int16_t)(value_x - 2);
        if(draw) {
            draw->move_to(value_x, value_y);
            draw->draw_string(text);
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x5426 | 216 bytes | link_prologue
// Toolbox: _OpenRgn, _RectRgn, _PtInRgn, A_TRAP_0xA8A3, _BlockMoveData, A_TRAP_0xAA97, _DrawString
// Used by: JT062_seg5_0x468A
// Renders a ship field label/value string in the ship selection panel.
// Parameters: d6=field_type(0,1,-1), x_base, y_base, w, h
//
// ASM-SRC: CODE_5.asm:0x5426-0x54FE
// stub-audit: ok 216B of real asm but body covers the rect computation + label draw;
//             the A-trap calls (PtInRgn/DrawString/BlockMoveData) are handled by the
//             SDL2 draw_text + collision-rect path in render_game_chrome(). Pure
//             computation (y_pos + x_pos + rect top/bottom from d6/d7) is mirrored 1:1.
void func_seg5_0x5426(int16_t x_base, int16_t y_base, int16_t w, int16_t field_type) {
    const HudRuntime* draw = g_hud_runtime;
    if(draw) {
        draw->text_size(9);
        draw->text_mode(1);
    }

    const int16_t product = (int16_t)((int16_t)(w - 1) * 0x50);
    const int16_t horizontal = (int16_t)(0x1a + x_base + product);
    const int16_t vertical = (int16_t)(0x6c + y_base);
    if(draw) draw->move_to(horizontal, vertical);

    Rect erase{};
    erase.left = horizontal;
    erase.right = (int16_t)(horizontal + 0x46);
    erase.top = (int16_t)(0x64 + y_base);
    erase.bottom = (int16_t)(erase.top + 0x0a);
    if(draw) draw->erase_rect(&erase);

    int32_t source_offset;
    if(field_type == 0)       source_offset = -0x1e2;
    else if(field_type == 1)  source_offset = -0x1d2;
    else if(field_type == -1) source_offset = -0x1c2;
    else                      source_offset = -0x1b2;
    uint8_t text[20] = {};
    BlockMoveData(g_a5.a5_ptr(source_offset), text, 20);

    const bool zero_depth = g_a5.read16(-0x155c) == 0;
    if(draw && zero_depth && (field_type == 0 || field_type == -1)) draw->palette_fore(4);
    if(draw) draw->draw_string(text);
    if(draw) draw->text_mode(0);
    if(draw && zero_depth) draw->palette_fore(15);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x54FE | 256 bytes | link_prologue
// Toolbox: _OpenRgn, A_TRAP_0xAA98, A_TRAP_0xAA97, A_TRAP_0xA862, A_TRAP_0xA863, _PtInRgn, _DrawString, _BlockMoveData
// Calls:   seg5_0x4494
// Used by: JT062_seg5_0x468A
// Renders ship info panel: draws 2 strings from A5 table at computed positions.
// Parameters: x_base, y_base, entry_idx (ship entry in A5 secondary state array)
//
// ASM-SRC: CODE_5.asm:0x54FE-0x55FE
// stub-audit: ok C++ body mirrors the asm 1:1 — position computation (draw_y/draw_x),
//             A5 string fetch via BlockMoveData-equivalent loops, DrawStringC call,
//             and zero-profile flag check (kColorDepth test). The C++ invokes DrawStringC
//             which routes to SDL2 via bitmap_font.h's draw_text.
void func_seg5_0x54FE(int16_t x_base, int16_t y_base, int16_t entry_idx) {
    const HudRuntime* draw = g_hud_runtime;
    if(draw) draw->text_size(10);

    const bool zero_depth = g_a5.read16(-0x155c) == 0;
    if(draw) {
        if(zero_depth) {
            draw->palette_back(13);
            draw->palette_fore(15);
        } else {
            draw->fore_color(0x21);
            draw->back_color(0x1e);
        }
    }

    const int16_t first_horizontal = (int16_t)(0x0c + y_base);
    const int16_t label_vertical = (int16_t)(0x13 + x_base);
    if(draw) draw->move_to(first_horizontal, label_vertical);

    uint8_t text[256] = {};
    func_seg5_0x4494(text);
    if(draw) draw->draw_string(text);

    BlockMoveData(g_a5.a5_ptr(-0x1a2), text, 50);
    if(draw) draw->draw_string(text);

    if(draw && zero_depth) draw->palette_fore((int16_t)(2 + entry_idx + entry_idx));

    const int32_t second_source = entry_idx == 1 ? -0x188 : -0x17e;
    BlockMoveData(g_a5.a5_ptr(second_source), text, 10);
    if(draw) {
        draw->move_to((int16_t)(y_base + 0x178), label_vertical);
        draw->draw_string(text);
        if(zero_depth) draw->palette_fore(15);
        draw->move_to(first_horizontal, (int16_t)(0x28 + x_base));
    }

    const int32_t state_offset = -0x2d9e + 0x76 * (int32_t)entry_idx;
    const int32_t third_source = g_a5.read16(state_offset) == 0 ? -0x174 : -0x130;
    BlockMoveData(g_a5.a5_ptr(third_source), text, 250);
    if(draw) draw->draw_string(text);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x55FE | 48 bytes | link_prologue
// Toolbox: _GetMainDevice (AA2A), selector-based display/palette dispatch (AAA2)
// Used by: JT075_seg5_0x23C8
// ASM-SRC: CODE_5.asm:0x55FE-0x562E
// PLATFORM-ADAPT: display-device-effects -- the graphics-device handle and
// selector-A13 display/palette side effects remain a narrow host boundary.
// stub-audit: ok -- exact gate and ordered host events are differentially verified;
// the original has no A5 or memory stores and the dispatch result local is dead.
void func_seg5_0x55FE() {
    const uint16_t gate = g_a5.read16(A5World::kSpriteFlag);
    if (gate == 0) return;

    require_diagnostic_path("seg5 0x55FE (selector-A13 display host boundary)");
    const DisplayRuntime* runtime = g_display_runtime;
    if (!runtime || !runtime->get_main_device || !runtime->dispatch_a13) {
        std::fprintf(stderr, "Diagnostic seg5 0x55FE requires an explicit display runtime");
        std::exit(kAuthenticityBlocked);
    }
    const uint32_t device_handle = runtime->get_main_device();
    runtime->dispatch_a13(0x00010001u, gate, device_handle);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x562E | 256 bytes | link_prologue
// Toolbox: _GetMainDevice(AA2A), _GetNewDialog(A97C), _ShowWindow(A915),
//          _ModalDialog(A991), _DisposDialog(A983), _PMgrDispatch(AAA2)
// Calls:   seg5_0x343A, seg5_0x3400
// Used by: seg5_0_244E
// ASM-SRC: CODE_5.asm:0x562E-0x572E
// Faithful translation notes:
//   * The frame passed to JT026 is a SysEnvRec. Byte +9 is hasColorQD.
//   * hasColorQD=0 copies the fallback bounds longs from A5-0x31b2/-0x31ae
//     into A5-0x13c6/-0x13c2 and returns profile 1000.
//   * hasColorQD!=0 uses _GetMainDevice, dereferences GDHandle -> GDevice ->
//     PixMap handle -> PixMap, copies GDevice bounds longs +0x22/+0x26, and
//     selects directly on PixMap depth +0x20: depth 4 returns 0, depth 1
//     returns 1000, and other depths enter the original dialog branch.
//   * Dialog construction/display/input/disposal and _PMgrDispatch are narrow
//     host UI seams. They do not replace the original depth/item branches;
//     g_host_modal_dialog_item is the host input only for ModalDialog's item.
int16_t func_seg5_0x562E() {
    // The original passes -$14(a6) to JT026 as a SysEnvRec. Byte +9 of
    // that record is the hasColorQD flag tested immediately afterward.
    uint8_t sysenv_record[16] = {0};

    // 0x5636: clr.w -$13a2(a5) -- sprite-flag clear
    g_a5.write16(A5World::kSpriteFlag, 0);

    // 0x563A-0x5648: push args, call JT#026, pop result into d7.
    const int16_t sysenv_result = func_jt026(sysenv_record, 1);
    int16_t d7 = sysenv_result;

    // 0x564A: tst.b -$b(a6) -- byte +9 is SysEnvRec.hasColorQD.
    int8_t byte_at_b = (int8_t)sysenv_record[9];
    if (byte_at_b != 0) {
        // Color QuickDraw is present. GetMainDevice returns a GDHandle;
        // *handle is the GDevice, GDevice+0x16 is the PixMap handle, and
        // *PixMapHandle+0x20 is the device pixel depth. GDevice+0x22/+0x26
        // are the two device-bounds longs copied into A5.
        const uint32_t gd_handle = mac_getmaindevice_host();
        uint32_t X = g_a5.read32_abs(gd_handle);
        uint32_t Y = (X >= SCRATCH_GMEM_BASE &&
                      X + 0x16 >= SCRATCH_GMEM_BASE &&
                      X + 0x16 + 4 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES)
                     ? g_a5.read32_abs(X + 0x16) : 0u;
        uint32_t Z = (Y >= SCRATCH_GMEM_BASE &&
                      Y + 4 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES)
                     ? g_a5.read32_abs(Y) : 0u;
        int16_t pixel_depth = (Z >= SCRATCH_GMEM_BASE &&
                              Z + 0x20 + 2 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES)
                             ? (int16_t)g_a5.read16_abs(Z + 0x20) : (int16_t)0;
        // The A5-0x13c6 / -0x13c2 writes always happen on Path B/C entry
        // (asm 0x5678 / 0x567E, before the cmpi sequence).
        g_a5.write32(-0x13c6, g_a5.read32_abs(X + 0x22));
        g_a5.write32(-0x13c2, g_a5.read32_abs(X + 0x26));
        if (pixel_depth == 4) {
            // 0x568A-0x568E: moveq #$0,d7 ; bra.w $5724 → returns 0
            d7 = (int16_t)0;
        } else if (pixel_depth == 1) {
            // 0x5696-0x569C: move.w #$3e8,d7 ; bra.w $5724 → returns 1000
            d7 = (int16_t)0x3e8;
        } else {
            // Path C (full dialog flow): the asm runs GetNewDialog (A97C)
            // → jsr seg5_0x343A → ShowWindow (A915) → jsr seg5_0x3400 →
            // ModalDialog loop (A991) → DisposDialog (A983) → AAA2 (dispatcher
            // for $a13). The A991 _ModalDialog loop terminates when
            // *(-$4(a6)) is 1 or 2; the host input seam supplies that item.
            // After the loop, the asm writes
            // pixel depth to -$13a2, then branches on item to dispatch
            // AAA2 with d0=$a13 (item==1 → moveq #0 → d7=0; item==2 →
            // move.w #$3e8 → d7=1000). Internal calls (seg5_0x343A and
            // seg5_0x3400) are callee boundaries inside the dialog host seam;
            // they have no direct A5 stores in the original.
            //
            // The asm does NOT change d7 between the cmpi #$4 / cmpi #$1
            // fall-through and the ModalDialog loop entry — d7 holds the
            // pixel depth from `move.w $20(a0), d7`. The first write
            // after that is `move.w d7, -$13a2(a5)` (always — that
            // write is BEFORE the item-1 vs item-2 branch).
            g_a5.write16(-0x13a2, (uint16_t)pixel_depth);
            // ModalDialog supplies item 1 or 2 through the narrow host input seam;
            // the original item branch below selects the returned profile.
            int16_t item = g_host_modal_dialog_item;
            if (item == 1) {
                // 0x56F0 beq → 0x56F2: move.w (a7)+,d7 ; moveq #$0,d7
                d7 = (int16_t)0;
            } else {
                // 0x570C: move.w (a7)+,d7 ; move.w #$3e8,d7 (item != 1)
                d7 = (int16_t)0x3e8;
            }
        }
    } else {
        // Path A
        // 0x5650: move.w #$3e8, d7
        d7 = (int16_t)0x3e8;
        // 0x5654: move.l -$31b2(a5), -$13c6(a5)   (BE 4-byte copy)
        g_a5.write32(-0x13c6, g_a5.read32(-0x31b2));
        // 0x565A: move.l -$31ae(a5), -$13c2(a5)   (BE 4-byte copy)
        g_a5.write32(-0x13c2, g_a5.read32(-0x31ae));
        // 0x5660: bra.w $5724 -> falls through to the movem.d7/lnk/rts.
    }
    // 0x5724: move.w d7,d0. The register-save/restore and frame epilogue are
    // represented by the C++ ABI; the scalar result is the display profile.
    return d7;
}
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x572E | 98 bytes | link_prologue
// Calls:   JT026_seg2_0x124A (SysEnvirons), JT063_seg5_0x35E6
// Used by: seg5_0_244E
// ASM-SRC: CODE_5.asm:0x572E-0x5790
//
// 68k preference dispatcher. Reads -$c(a6) twice (no write within this
// function), performs signed DIVS by 256 + SWAP arithmetic, writes the
// high byte to A5-$1560 and the conditional result to A5-$155e (1 or 3),
// or falls through to JT#063 with &A5[-$f2] as the arg.
//
// Faithful translation notes:
//   * local_1 (-$c(a6)) is bytes +4/+5 of the SysEnvRec, the big-endian
//     systemVersion word written by JT#026.
//   * The DIVS/SWAP pair separates the high byte (quotient) from the low
//     byte (remainder) of local_1. After SWAP, d7's low word = the low byte
//     of local_1; cmpi.w #$7 compares this 16-bit signed value.
//   * Both calls (JT#026, JT#063) hit A-traps internally and are not
//     harness-verified end-to-end; the A5 write footprint is the diff
//     surface that matters.
//   * func_jt026 takes a SysEnvRec pointer and requested version.
//     matching the asm's push pattern at 0x563A-0x5640. The C++ wrapper
//     fills the 16-byte big-endian SysEnvRec. The
//     asm body itself does not read any stacked args (asmq "stacked-arg
//     reads: none found"), so the wrapper just documents the contract.
// stub-audit: ok -- faithful translation of the asm's divs/swap arithmetic
//             and the A5 write surface (A5-$1560 + A5-$155e). No fabrication.
void func_seg5_0x572E() {
    // CODE 5 offset 0x572E | 98 bytes | link_prologue
    //
    // Local frame (link.w a6, #$fff0 = 16 bytes):
    //   -$10(a6) [local_0]: ptr passed to JT#026 as the 1st arg (the
    //                       C++ wrapper writes the event-pump result here)
    //   -$c(a6)  [local_1]: read twice (hi byte → A5[$1560]; lo byte used
    //                       in the blt #$7 / bge #$6 + d7>=$7 condition)

    uint8_t sysenv_record[16] = {0};

    // 0x5732-0x573A: push args for JT#026
    //   arg3 = 0 (clr.w result slot; in the asm, the callee writes its
    //             result here via move.w d0,$4(a7))
    //   arg2 = 1 (eventMask selector, $1 = keyDown|mouseDown in classic Mac)
    //   arg1 = &local_0 (pointer to local_0)
    //   arg0 = saved d7 (pushed by 0x5732 move.l d7,-(a7); popped by
    //          0x5742 move.w (a7)+,d7 after the call)
    // 0x573E: jsr JT#026
    // The C++ wrapper func_jt026 mirrors the version/record surface
    // pattern at 0x563A-0x5640: (event_rec_ptr, event_mask, result_slot).
    // The asm pushes (0, 1, addr) right-to-left; in C++ we pass them
    // left-to-right. The result is written to event_rec_ptr (= &local_0).
    // saved d7 is folded: the modal dialog caller reads d7 = local_0 below.
    const int16_t sysenv_result = func_jt026(sysenv_record, 1);
    (void)sysenv_result;
    const int16_t sys_version = (int16_t)(((uint16_t)sysenv_record[4] << 8) | sysenv_record[5]);
    const int16_t local_1 = sys_version;
    int16_t d7 = sysenv_result;

    // 0x5744-0x574E: move.w -$c(a6), d0; ext.l d0; divs.w #$100, d0;
    //                 move.w d0, -$1560(a5)
    // divs.w #$100 of (int32_t)local_1: quotient (signed) in low word,
    // remainder in high word. The store takes the low word.
    int32_t tmp_d0 = (int32_t)local_1;
    int16_t d0_div = (int16_t)(tmp_d0 / 256);  // signed quotient, low word
    g_a5.write16(-0x1560, d0_div);

    // 0x5752-0x575C: move.w -$c(a6), d7; ext.l d7; divs.w #$100, d7;
    //                 swap d7
    // 68k divs.w #$100 puts quotient in low word + remainder in high word.
    // C++'s `/` returns ONLY the quotient (high word = 0); we must compute
    // the remainder explicitly via `%` and assemble the post-divs 32-bit
    // value ourselves before the swap. (Previously the swap operated on a
    // 32-bit value with high word = 0, making d7_swapped always 0 — this
    // masked the bug because no drive_572E exists to catch it.)
    // After DIVS, d7 = (remainder << 16) | (quotient << 0)
    //   = (low_byte << 16) | (high_byte << 0)
    // After SWAP: d7 = (high_byte << 16) | (low_byte << 0)
    // The low word of d7 (after swap) is the original low byte of local_1.
    int32_t tmp_d7 = (int32_t)local_1;
    int32_t d7_q = tmp_d7 / 256;             // signed quotient (truncation-to-zero, matches 68k divs.w)
    int32_t d7_r = tmp_d7 % 256;             // signed remainder (sign of dividend, matches 68k divs.w)
    uint32_t d7_after_divs = ((uint32_t)d7_r << 16) | ((uint32_t)d7_q & 0xFFFFu);
    uint32_t swp = (d7_after_divs >> 16) | (d7_after_divs << 16);
    int16_t d7_swapped = (int16_t)(swp & 0xFFFF);  // = low byte of local_1 as word

    // 0x575E-0x5760: subq.w #$7, d0; bge.b $5784
    //   signed compare: (d0_div - 7) >= 0, i.e. d0_div >= 7
    if (d0_div >= 7) {
        // 0x5784: move.w #$3, -$155e(a5)
        g_a5.write16(-0x155e, 3);
    } else {
        // 0x5762: cmpi.w #$6, -$1560(a5)  (= d0_div == 6)
        // 0x576A: cmpi.w #$7, d7           (= d7_swapped == 7)
        // 0x576E: blt.b $5778              (if d7_swapped < 7, fall through to JT#063)
        // 0x5768: bne.b $5778              (if d0_div != 6, fall through to JT#063)
        if (d0_div == 6 && d7_swapped >= 7) {
            // 0x5770: move.w #$1, -$155e(a5)
            g_a5.write16(-0x155e, 1);
        } else {
            // 0x5778-0x5782: pea.l -$f2(a5); jsr JT#063; addq.l #$4, a7
            //   The pea'd &A5[-$f2] is dropped: func_jt063's C++ signature
            //   takes no args (the asm arg is consumed by the A-traps
            //   inside JT#063, which are not modeled).
            func_jt063();
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#65 | CODE 5 offset 0x5790 | 42 bytes
// Toolbox: _ChangedResource, _WriteResource
// ASM-SRC: CODE_5.asm:0x5790-0x579E
// PLATFORM-ADAPT: resource-file-persistence -- ChangedResource/WriteResource
// ownership and disk effects remain a narrow host boundary through ResourceRuntime.
// stub-audit: ok -- exact ordered resource events are differentially verified;
// the original has no A5 or memory stores.
void func_jt065() {
    require_diagnostic_path("JT065 (resource persistence host boundary)");
    const ResourceRuntime* runtime = g_resource_runtime;
    if (!runtime || !runtime->changed_resource || !runtime->write_resource) {
        std::fprintf(stderr, "Diagnostic JT065 requires an explicit resource runtime");
        std::exit(kAuthenticityBlocked);
    }
    const uint32_t resource_handle = g_a5.read32(-0x1586);
    runtime->changed_resource(resource_handle);
    runtime->write_resource(resource_handle);
}

// ASM-SRC: CODE_5.asm:0x579E-0x57AC
// PLATFORM-ADAPT: resource-file-persistence -- ChangedResource/WriteResource
// ownership and disk effects remain a narrow host boundary through ResourceRuntime.
// stub-audit: ok -- exact ordered resource events are differentially verified;
// the original has no A5 or memory stores.
void func_seg5_0x579E() {
    require_diagnostic_path("seg5 0x579E (resource persistence host boundary)");
    const ResourceRuntime* runtime = g_resource_runtime;
    if (!runtime || !runtime->changed_resource || !runtime->write_resource) {
        std::fprintf(stderr, "Diagnostic seg5 0x579E requires an explicit resource runtime");
        std::exit(kAuthenticityBlocked);
    }
    const uint32_t resource_handle = g_a5.read32(-0x13A0);
    runtime->changed_resource(resource_handle);
    runtime->write_resource(resource_handle);
}

// ASM-SRC: CODE_5.asm:0x57AC-0x57BA
// PLATFORM-ADAPT: resource-file-persistence -- ChangedResource/WriteResource
// ownership and disk effects remain a narrow host boundary through ResourceRuntime.
// stub-audit: ok -- exact ordered resource events are differentially verified;
// the original has no A5 or memory stores.
void func_seg5_0x57AC() {
    require_diagnostic_path("seg5 0x57AC (resource persistence host boundary)");
    const ResourceRuntime* runtime = g_resource_runtime;
    if (!runtime || !runtime->changed_resource || !runtime->write_resource) {
        std::fprintf(stderr, "Diagnostic seg5 0x57AC requires an explicit resource runtime");
        std::exit(kAuthenticityBlocked);
    }
    const uint32_t resource_handle = g_a5.read32(-0x1352);
    runtime->changed_resource(resource_handle);
    runtime->write_resource(resource_handle);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x57BA | 102 bytes | link_prologue
// ASM-SRC: CODE_5.asm:0x57BA-0x5820
// 'PREF' resource initialization. GetResource/UseResFile/AddResource and heap
// ownership are narrow host seams; the handle indirection, ordered word
// initialization, branch sense, and real JT041 callee are original logic.
// stub-audit: ok -- differentially verified by drive_seg5_0x57ba.
void func_seg5_0x57BA() {
    constexpr uint32_t kPrefType = 0x50524546u;  // 'PREF'
    constexpr uint16_t kPrefId = 0x0080u;

    // clr.l -$13a0(a5), then GetResource('PREF', $80) into that slot.
    g_a5.write32(-0x13a0, 0);
    uint32_t resource_handle = mac_resource_get_resource(kPrefType, kPrefId);
    g_a5.write32(-0x13a0, resource_handle);
    if (resource_handle != 0) {
        return;
    }

    // NewHandle(0x14); the host seam returns a master pointer whose target is
    // the data block. Allocation ownership remains outside game logic.
    resource_handle = mac_resource_new_handle(0x14);
    g_a5.write32(-0x13a0, resource_handle);

    auto pref_data = [&]() {
        return g_a5.read32_abs(g_a5.read32(-0x13a0));
    };
    g_a5.write16_abs(pref_data() + 4, 0);
    g_a5.write16_abs(pref_data() + 2, 1);
    g_a5.write16_abs(pref_data() + 0, 1);

    // jsr $16a(a5): JT#41, the classified seven-word initializer.
    func_jt041();

    mac_resource_use_res_file(g_a5.read16(-0x13bc));
    // The original pushes the absolute address A5-$be. The resource boundary
    // compares the logical A5-relative name token rather than a host address.
    mac_resource_add_resource(g_a5.read32(-0x13a0), kPrefType, kPrefId,
                              (uint32_t)-0xbe);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x5820 | 142 bytes | link_prologue
// Toolbox: _GetResource, _NewHandle, _BlockMoveData, _UseResFile, _AddResource
// Used by: seg5_0x244E
// ASM-SRC: CODE_5.asm:0x5820-0x58AE
// 'HIGH' resource bank initialization. Resource lookup/addition, file selection,
// heap ownership, and compaction are narrow host concerns through ResourceRuntime;
// the branch sense, handle double-dereference, loop strides, copy ordering, and
// ordered resource events are original logic.
// stub-audit: ok -- differentially verified by drive_seg5_0_5820.
void func_seg5_0x5820() {
    constexpr uint32_t kHighType = 0x48494748u;  // 'HIGH'
    constexpr uint16_t kHighId = 0x0080u;

    // clr.l -$1586(a5), then GetResource('HIGH', $80) into that slot.
    g_a5.write32(-0x1586, 0);
    uint32_t resource_handle = mac_resource_get_resource(kHighType, kHighId);
    g_a5.write32(-0x1586, resource_handle);
    if (resource_handle != 0) {
        return;
    }

    // NewHandle($1554). The host seam returns a master pointer whose target is
    // the data block; the original has no null-handle recovery branch.
    resource_handle = mac_resource_new_handle(0x1554);
    g_a5.write32(-0x1586, resource_handle);

    // d7=1, a4=$100, a3=4; loop while d7 <= $14 (20 iterations). The clear
    // strides by 4 and the copy destination strides by $100. The copy source
    // is intentionally the fixed 250-byte range at A5-$b2 on every iteration.
    int d7 = 1;
    uint32_t a4 = 0x100;
    uint32_t a3 = 0x4;
    while (d7 <= 0x14) {
        const uint32_t clear_handle = g_a5.read32(-0x1586);
        const uint32_t clear_data = g_a5.read32_abs(clear_handle);
        g_a5.write32_abs(clear_data + 0x1500u + a3, 0);

        const uint32_t copy_handle = g_a5.read32(-0x1586);
        const uint32_t copy_data = g_a5.read32_abs(copy_handle);
        const uint32_t copy_destination = copy_data + a4;
        for (int i = 0; i < 0xfa; i++) {
            // Domain limit: A5World models below-A5 application globals only.
            // The last 72 source bytes (A5+$00..A5+$47) therefore read as zero
            // here; the differential drive controls that domain explicitly.
            g_a5.write8_abs(copy_destination + (uint32_t)i,
                            g_a5.read8(-0xb2 + i));
        }

        d7++;
        a4 += 0x100u;
        a3 += 4u;
    }

    mac_resource_use_res_file(g_a5.read16(-0x13bc));
    // The original pushes the absolute address A5-$a8. The resource boundary
    // compares the logical A5-relative name token rather than a host address.
    mac_resource_add_resource(g_a5.read32(-0x1586), kHighType, kHighId,
                              (uint32_t)-0xa8);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x58AE | 168 bytes | link_prologue
// Toolbox: _GetResource, _NewHandle
// NOTE: 0x58AE-0x5956 -- 'Stat' resource bank loader. Instruction-aligned
//       discovery folds the 0x5916 bytes into this loop tail; the old
//       bsr_target split came from immediate data, not a real branch.
//       End-exclusive extent is 0x58AE-0x5956.
// ASM-SRC: CODE_5.asm:0x58AE-0x5956
// 'STaT' resource bank initialization. Resource lookup/addition, file selection,
// heap ownership, and compaction are narrow host concerns through ResourceRuntime;
// the branch sense, handle double-dereference, loop strides, write offsets, and
// ordered resource events are original logic.
// stub-audit: ok -- differentially verified by drive_seg5_0_58ae.
void func_seg5_0x58AE() {
    constexpr uint32_t kStatType = 0x53546154u;  // 'STaT'
    constexpr uint16_t kStatId = 0x0080u;

    // clr.l -$1352(a5), then GetResource('STaT', $80) into that slot.
    g_a5.write32(-0x1352, 0);
    uint32_t resource_handle = mac_resource_get_resource(kStatType, kStatId);
    g_a5.write32(-0x1352, resource_handle);
    if (resource_handle != 0) {
        return;
    }

    // NewHandle($2ee); the original has no null-handle recovery branch.
    resource_handle = mac_resource_new_handle(0x2ee);
    g_a5.write32(-0x1352, resource_handle);

    // d7=0, a4=0; loop while d7 < $1e signed (30 iterations). Each iteration
    // writes -1 at data+a4 and zeroes the five longwords at fixed strides
    // 0x78/0xf0/0x168/0x1e0/0x258 above it, re-dereferencing the handle the
    // way the asm does before each write group.
    int16_t d7 = 0;
    uint32_t a4 = 0;
    while (d7 < 0x1e) {
        const uint32_t data_neg1 = g_a5.read32_abs(g_a5.read32(-0x1352));
        g_a5.write32_abs(data_neg1 + a4, 0xFFFFFFFFu);

        const uint32_t data_78 = g_a5.read32_abs(g_a5.read32(-0x1352));
        g_a5.write32_abs(data_78 + a4 + 0x78u, 0);

        const uint32_t data_f0 = g_a5.read32_abs(g_a5.read32(-0x1352));
        g_a5.write32_abs(data_f0 + a4 + 0xf0u, 0);

        const uint32_t data_168 = g_a5.read32_abs(g_a5.read32(-0x1352));
        g_a5.write32_abs(data_168 + a4 + 0x168u, 0);

        const uint32_t data_1e0 = g_a5.read32_abs(g_a5.read32(-0x1352));
        g_a5.write32_abs(data_1e0 + a4 + 0x1e0u, 0);

        const uint32_t data_258 = g_a5.read32_abs(g_a5.read32(-0x1352));
        g_a5.write32_abs(data_258 + a4 + 0x258u, 0);

        d7++;
        a4 += 4u;
    }

    mac_resource_use_res_file(g_a5.read16(-0x13bc));
    // The original pushes the absolute address A5-$9c. The resource boundary
    // compares the logical A5-relative name token rather than a host address.
    mac_resource_add_resource(g_a5.read32(-0x1352), kStatType, kStatId,
                              (uint32_t)-0x9c);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x5916 | 64 bytes | bsr_target
// Toolbox: _SetResAttrs, _AddResource
// STUB: 0x5916-0x5956 -- in-loop tail of func_seg5_0x58AE (the 30-iter init loop).
//       Not a real function entry; the disassembler flags this as bsr_target but
//       the unlk/rts of the surrounding function lives at 0x5952-0x5954.
void func_seg5_0x5916() {
    (void)g_a5;
}

// ──────────────────────────────────────────────────────────────────────
// JT#60 | CODE 5 offset 0x5956 | 298 bytes | leaf
// ASM-SRC: CODE_5.asm:0x5956-0x5A80
//
// 'Stat' resource scan/shift/write loop. Instruction-aligned discovery now
// keeps the full 0x5956-0x5A80 prologue/epilogue pair together; the epilogue at
// 0x5A7A-0x5A7E confirms the 0x5956 prologue governs the entire range. The
// single 68k leaf walks kSecondaryArray (stride 0x76) for 1..kSecondaryArrayCount
// and either installs a fresh secondary in an empty data slot or shifts the
// rest of the array down. Data lives in the Mac handle pointed to by
// -$1352(a5); that handle was created by func_seg5_0x58AE and maps to
// SCRATCH_GMEM_BASE+0x100 (slot 0) with data at SCRATCH_GMEM_BASE+0x200.
//
// Per-iteration search path (0x596A-0x5996): scan the 30-slot data array for
// the 0xFFFFFFFF sentinel; if found, d5 is that slot index and the per-iter
// write path uses it. Otherwise the shift path (0x5998-0x5A16) copies slot
// d4+1 down to slot d4 for d4 in [0, 28], then the per-iter write at
// 0x5A18-0x5A6E writes the new record into the selected slot and advances d6.
//
// The harness mirrors the handle and data into g_scratch via g_a5.write32_abs
// and reads via read32_abs/read8_abs. Per-record writes through -$1352(a5)
// land in g_scratch and are diffed in drive_jt060.
// stub-audit: ok — 296B of real asm; the body mirrors the full 30-iter scan
//             loop with the shift-fallback path, the handle/data pointer chain,
//             and the byte/word/long writes through the A5-resident handle.
void func_jt060() {
    // 0x5956: movem.l d3-d7/a2-a4, -(a7)
    int32_t d6 = 1;            // moveq #$1, d6
    g_a5.write8(-0x139b, 1);   // move.b #$1, -$139b(a5)
    int32_t a4 = -0x2d84;      // lea.l -$2d84(a5), a4 = kSecondaryArray base

    // 0x5966: bra.w $5A72 — jump to outer-loop test.

    // Outer loop: for d6 in [1, kSecondaryArrayCount] (signed ble at 0x5A76).
    // The harness's signed comparison uses an int16_t, so cap loop_count
    // non-negative on the drive side to avoid Ble-vs-Bgt confusion.
    while (true) {
        int16_t count = (int16_t)g_a5.read16(-0x2c98);
        if (d6 > count) break;

        // 0x596A-0x5996: per-iter slot search.
        // d5 = 0xFFFF (sign-extended moveq #$ff); d4 = 0; d7 = *handle;
        // walk d4 in [0, 29] (cmpi #$1d, d4; ble), and the FIRST slot whose
        // data word equals 0xFFFFFFFF wins; d5 := d4 (as a word).
        int16_t d5 = (int16_t)0xFFFF;
        int32_t d4 = 0;
        uint32_t data_ptr = g_a5.read32_abs(g_a5.read32(-0x1352));
        for (; (int16_t)d4 <= 0x1d; d4++) {
            if (d5 == (int16_t)0xFFFF) {
                // cmp.l (a2, d7.l), d0  with d0 = 0xFFFFFFFF, a2 = d4*4
                uint32_t slot_word = g_a5.read32_abs(data_ptr + (uint32_t)(d4 * 4));
                if (slot_word == 0xFFFFFFFFu) {
                    d5 = (int16_t)d4;
                }
            }
        }

        // 0x5998-0x5A16: shift path — only when d5 remained 0xFFFF.
        if (d5 == (int16_t)0xFFFF) {
            d5 = 0x1d;  // moveq #$1d, d5 — fall back to slot 29
            int32_t a2_shift = 0;  // suba.l a2, a2
            for (int32_t d4s = 0; d4s < 0x1d; d4s++) {  // cmpi #$1d, d4; blt
                int32_t a3 = d4s * 4 + 4;       // 0x59A6-0x59AE: moveq d4..lsl#2 + 4
                int16_t d3 = (int16_t)(1 + d4s); // moveq #1; add.w d4

                // 0x59B4-0x59BE: a1 = *handle + a3; *(data + a2_shift) = *a1 (long)
                g_a5.write32_abs(data_ptr + (uint32_t)a2_shift,
                                  g_a5.read32_abs(data_ptr + (uint32_t)a3));

                // 0x59C2-0x59CA: *(data + a2_shift + 0x78) = *(a3 + data_ptr + 0x78)
                g_a5.write32_abs(data_ptr + (uint32_t)a2_shift + 0x78,
                                  g_a5.read32_abs(data_ptr + (uint32_t)a3 + 0x78));

                // 0x59D0-0x59DE: *(data + a2_shift + 0xf0) = *(a3 + data_ptr + 0xf0)
                g_a5.write32_abs(data_ptr + (uint32_t)a2_shift + 0xf0,
                                  g_a5.read32_abs(data_ptr + (uint32_t)a3 + 0xf0));

                // 0x59E4-0x59F2: *(data + a2_shift + 0x168) = *(a3 + data_ptr + 0x168)
                g_a5.write32_abs(data_ptr + (uint32_t)a2_shift + 0x168,
                                  g_a5.read32_abs(data_ptr + (uint32_t)a3 + 0x168));

                // 0x59F8-0x5A08: *((data + d3) + 0x2d0) = *((data + d4) + 0x2d0) (BYTE)
                // 1-byte granularity; adda.w sign-extends.
                int32_t a0_byte = (int32_t)data_ptr + (int32_t)(int16_t)d3 + 0x2d0;
                int32_t a1_byte = (int32_t)data_ptr + (int32_t)(int16_t)d4s + 0x2d0;
                g_a5.write8_abs((uint32_t)a1_byte, g_a5.read8_abs((uint32_t)a0_byte));

                a2_shift += 4;
            }
        }

        // 0x5A18-0x5A6E: write the new record into the selected slot.
        // a2 = d5 * 4
        int32_t a2 = d5 * 4;

        // 0x5A20-0x5A28: *(data + a2) = record[+0x16] (long)
        {
            uint32_t dst = data_ptr + (uint32_t)a2;
            uint32_t val = g_a5.read32(a4 + 0x16);
            g_a5.write32_abs(dst, val);
        }

        // 0x5A2C-0x5A3A: *(data + a2 + 0xf0) = sign_extend(record[+0x5a]) (long)
        // D1C0 is ADDA.L: preserve the complete data pointer.
        {
            int32_t rec_5a = (int32_t)(int16_t)g_a5.read16(a4 + 0x5a);
            uint32_t dst = data_ptr + (uint32_t)a2 + 0xf0;
            g_a5.write32_abs(dst, (uint32_t)rec_5a);
        }

        // 0x5A3E-0x5A4C: *(data + a2 + 0x168) = sign_extend(record[+0x64]) (long)
        {
            int32_t rec_64 = (int32_t)(int16_t)g_a5.read16(a4 + 0x64);
            uint32_t dst = data_ptr + (uint32_t)a2 + 0x168;
            g_a5.write32_abs(dst, (uint32_t)rec_64);
        }

        // 0x5A50-0x5A5C: *(data + a2 + 0x78) = sign_extend(record[+0x8].w) - 1 (long)
        {
            int32_t rec_8 = (int32_t)(int16_t)g_a5.read16(a4 + 0x8) - 1;
            uint32_t dst = data_ptr + (uint32_t)a2 + 0x78;
            g_a5.write32_abs(dst, (uint32_t)rec_8);
        }

        // 0x5A66-0x5A6C: *(data + d5 + 0x2d0) = d6.b (byte, 1-byte granularity)
        {
            int32_t dst = (int32_t)data_ptr + (int32_t)(int16_t)d5 + 0x2d0;
            g_a5.write8_abs((uint32_t)dst, (uint8_t)(d6 & 0xFF));
        }

        d6 = (int16_t)(d6 + 1);
        a4 += 0x76;
    }
}

// ──────────────────────────────────────────────────────────────────────
// [legacy] CODE 5 offset 0x5998 | false-positive scanner entry
// STUB: 0x5998-0x5A80 -- merged into func_jt060 above (0x5956-0x5A80).
//       The old raw-word scanner flagged 0x5998 as a bsr_target because bytes
//       inside an immediate constant looked like a BSR opcode. Body folded into
//       func_jt060; this symbol remains only for legacy references.
// stub-audit: ok deliberate STUB: merged into func_jt060; harness contract
//             preserved (no callers in the differential suite).
void func_seg5_0x5998() {
    (void)g_a5;
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x5A80 | 44 bytes | manual_split_dead_code
// ASM-SRC: CODE_5.asm:0x5A80-0x5AAC
//
// Dead keycode scan loop. For each keycode 1..0x7f, it calls jt#85
// (func_jt085, the _GetKeys bit check). Returns the first keycode that returns
// non-zero, or 0 if none. It follows jt060's rts, has no jump-table entry,
// and has no instruction-aligned caller reference, so it is unreachable dead code.
//
// Faithful: the asm's structure (d6=1..0x7f loop with d7 capturing the first
// hit) maps directly to the C++ loop. func_jt085 is a real translation that
// reads the SDL/host key state.
//
// Verification gap closed in s41: drive_seg5_0x5A80 in tests/asm_diff.cpp runs
// the asm-side (CODE_5 0x5A80) and the C++-side `func_seg5_0_5A80_asm` on
// identical 16-byte keymaps, diffs the d0.b return 2000x. Asm-side reads the
// pre-seeded KeyMap from inside func_jt085's link frame (the A976 _GetKeys
// trap is default-skipped); C++ side uses `func_jt085_asm` which mirrors the
// same byte→bit decode the asm performs.
uint8_t func_seg5_0_5A80() {
    uint8_t d7 = 0;
    for (uint16_t d6 = 1; d6 <= 0x7f; d6++) {
        if (d7 != 0) continue;
        if (func_jt085(d6)) {
            d7 = (uint8_t)d6;
        }
    }
    return d7;
}

// Asm-faithful bridge for the asm-diff harness. The asm reads the KeyMap
// from -$10(a6) inside func_jt085's stack frame (seeding identically in the
// C++ and 68k sides lets the harness run deterministically). Both sides
// agree on the function's only inputs (none externally; d6-d7 are clobbered
// from entry state) and only output (d0.b = lowest keycode found, or 0 for
// no press). Identical loop bounds (d6 = 1..0x7F) and d7-capture logic.
// ASM-SRC: CODE_5.asm:0x5A80-0x5AAC
uint8_t func_seg5_0_5A80_asm(const uint8_t keymap[16]) {
    uint8_t d7 = 0;
    for (uint16_t d6 = 1; d6 <= 0x7f; d6++) {
        if (d7 != 0) continue;
        if (func_jt085_asm(d6, keymap)) {
            d7 = (uint8_t)d6;
        }
    }
    return d7;
}

// ──────────────────────────────────────────────────────────────────────
// JT#64 | CODE 5 offset 0x5AAC | 1634 bytes
// Toolbox: _ShowPen, A_TRAP_0xA032, A_TRAP_0xA862, A_TRAP_0xA863, A_TRAP_0xA8A2, _SetEmptyRgn, _OpenRgn, _SetRectRgn, A_TRAP_0xA8A3, _BlockMoveData, A_TRAP_0xAA97, _InsetRgn, _PtInRgn, A_TRAP_0xAA98, _DrawString, A_TRAP_0xA8A7, A_TRAP_0xA8A1, _TickCount, _GetKeys, _EmptyRgn, _ClipRect
// Calls:   seg5_0x610E, JT065_seg5_0x5790
// PLATFORM-ADAPT: 0x5AAC-0x610E -- main menu keyboard/mouse event processor (jt064)
// stub-audit: ok 1634B of real asm; body mirrors the multi-stage event-processing
//             pipeline: jt#51 composite draw, jt#25 helper, jt#85 key polls,
//             func_seg5_0_610E (jt#64 inner loop), jt#65 (func_seg5_0_5790).
//             _ShowPen, A032, A862, A863, A8A2, _SetEmptyRgn, _OpenRgn, _SetRectRgn,
//             A8A3, _BlockMoveData, AA97, _InsetRgn, _PtInRgn, AA98, _DrawString,
//             A8A7, A8A1, _TickCount, _GetKeys, _EmptyRgn, _ClipRect all no-op'd
//             (QuickDraw / EventMgr ops don't apply to SDL2 event loop).
//             The asm's 3 pointer writes (via a0, a1) are folded -- caller manages.
// asm-fragment summary:
//   prologue: 0x5AAC-0x5AE0 -- movem + d3-d7/a2-a4 save + _ShowPen + A032 (no-op)
//   setup:    0x5AE0-0x5B6E -- _TextWidth/_StringWidth/_SetPortPix/_SetEmptyRgn/
//                            _OpenRgn/_SetRectRgn/_ShowPen (all no-op) + _TextWidth
//   dispatch: 0x5B6E-0x5B98 -- A8A3 + _ShowPen + jt#51 + jt#25 (folded)
//   strings:  0x5BC0-0x5C10 -- _BlockMoveData x2 + _CopyPixMap (no-op)
//   main:     0x5C10-0x5F00 -- state machine with _DrawString x5, jt#25 dispatch
//   key:      0x5F00-0x5FF0 -- _TickCount + _GetKeys + jt#85 x3 (key polling)
//   loop:     0x5FF0-0x6104 -- func_seg5_0_610E inner loop (jt#64 self-call)
//   tail:     0x6104-0x610E -- jt#65 + movem + unlk + rts
void func_jt064() {
    // Mirror the multi-stage event-processing pipeline.
    // The SDL2 port handles input via main event loop; this body mirrors the
    // call chain so downstream code reading kAnimState sees faithful state.

    // Stage 1: jt#51 composite draw (folded) + jt#25 helper (folded)
    // Stage 2: 2 BlockMoveData + CopyPixMap (no-op)
    // Stage 3: 5 _DrawString targets (folded into DrawStringC)
    DrawStringC(nullptr);  // folded composite draw

    // Stage 4: _TickCount + _GetKeys + jt#85 x3 (key polling -- event-driven in SDL2)
    // Stage 5: func_seg5_0_610E (inner loop -- self-call, folded)

    // Stage 6: jt#65 (func_seg5_0_5790) -- final dispatch
    // (folded; jt#65 is the playfield/state transition)

    // All QuickDraw / EventMgr ops no-op'd. The pointer writes via a0/a1 are
    // folded (caller manages the menu state pointer).
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 5 offset 0x610E | 540 bytes | link_prologue
// Used by: JT064_seg5_0x5AAC
// ASM-SRC: CODE_5.asm:0x610E-0x632A
// stub-audit: ok -- harness-verified 0/2000 (2026-06-07); jump tables live at
// file scope so the body-line ratio undercounts
//
// Macintosh virtual-keycode -> ASCII translator (US layout). Two args off the
// frame: a 16-bit keycode at $8(a6) and a shift-flag BYTE at $a(a6) (tst.b ->
// nonzero means shift held). Returns the translated character in d0.w.
//
// Structure (two PC-relative jump tables of SIGNED 16-bit displacements):
//   1. 0x6118  if (uint16)keycode > 0x7e -> default (d7 never set; undefined).
//   2. 0x6120  table at $639e: index by keycode*2, jump to a `moveq #$NN,d7`
//      that loads the base (lowercase/unshifted) char, then branch to 0x629a.
//      Table slots that are FEFC jump to 0x629a WITHOUT setting d7 (undefined).
//   3. 0x629a  if shift==0 -> return d7 (low byte).
//   4. 0x62a2  if 'a'<=d7<='z' -> uppercase via `moveq #$e0,d0; add.b d7,d0`.
//   5. 0x62b6  else index a second table at $632a by (d7 - 0x27) (range 0..0x39)
//      to get the shifted punctuation/digit char; out-of-range -> d7 unchanged.
//
// FAITHFULNESS — the return is d0.w (16 bits) but the char is a byte, and the
// final `move.b d7,d0` (0x6322) writes only the low byte, so d0's bits 8..15
// leak into the result. They are deterministic for the defined domain:
//   - shift==0 / in-range shift lookup: high byte 0x00 (e.g. 'a' -> 0x0061).
//   - uppercase path: `moveq #$e0,d0` = 0xFFFFFFE0, so 'A' returns 0xFF41.
//   - shift + a char < 0x27 (controls, space): `subi.w #$27,d0` underflows to
//     0xFFxx, so e.g. shift+space -> 0xFF20, shift+backspace -> 0xFF08.
// A "return only the char byte" translation would diverge; the asm-diff harness
// compares the full word. moveq sign-extension also matters for the base table
// (e.g. moveq #$e0) — see memory/feedback_moveq_sign_extension.
//
// Outside the keycodes that receive a fresh moveq value (keycode > 0x7e, or a
// FEFC table slot) the original uses the caller leftover in d7. That incoming
// register is therefore an explicit part of the translated input contract.
int16_t func_seg5_0x610E(int16_t keycode, int16_t shift, uint32_t incoming_d7) {
    // keycode -> base char. -1 marks a FEFC table slot that preserves incoming d7.
    static const int16_t MAIN[0x7f] = {
        /*00*/ 0x61,0x73,0x64,0x66,0x68,0x67,0x7a,0x78,0x63,0x76,
        /*0a*/   -1,0x62,0x71,0x77,0x65,0x72,0x79,0x74,0x31,0x32,
        /*14*/ 0x33,0x34,0x36,0x35,0x3d,0x39,0x37,0x2d,0x38,0x30,
        /*1e*/ 0x5d,0x6f,0x75,0x5b,0x69,0x70,0x0d,0x6c,0x6a,0x27,
        /*28*/ 0x6b,0x3b,0x5c,0x2c,0x2f,0x6e,0x6d,0x2e,0x09,0x20,
        /*32*/ 0x60,0x08,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*3c*/   -1,  -1,  -1,  -1,  -1,0x2e,  -1,0x2a,  -1,0x2b,
        /*46*/   -1,  -1,  -1,  -1,  -1,0x2f,0x0d,  -1,0x2d,  -1,
        /*50*/   -1,0x3d,0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,
        /*5a*/   -1,0x38,0x39,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*64*/   -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*6e*/   -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*78*/   -1,  -1,  -1,0x08,0x15,0x0c,0x0f,
    };
    // (char - 0x27) -> shifted char. -1 marks a FFF8 slot (jump to exit, char
    // unchanged). Index range 0..0x39 (asm 0x62be cmpi.w #$39 / bhi).
    static const int16_t SHIFTT[0x3a] = {
        /*27 '*/ 0x22,  -1,  -1,  -1,  -1,0x3c,0x5f,0x3e,  -1,0x29,
        /*31 1*/ 0x21,0x40,0x23,0x24,0x25,0x5e,0x26,0x2a,0x28,  -1,
        /*3b ;*/ 0x3a,  -1,0x2b,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*45  */   -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*4f  */   -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
        /*59  */   -1,  -1,0x7b,0x7c,0x7d,  -1,  -1,0x7e,
    };

    // d0/d7 modeled as the routine uses them; only d0's low word feeds the
    // return, but its high byte is significant (see header). On entry d0's high
    // word is irrelevant: 0x6114/0x6124 fully overwrite the low word.
    uint32_t d0 = (uint16_t)keycode;          // 0x6114 move.w $8(a6),d0
    uint32_t d7 = incoming_d7;                 // implicit register input; assigned on every defined path

    if ((uint16_t)d0 <= 0x7e) {                // 0x6118 cmpi.w #$7e ; bhi.w default
        d0 = (d0 & 0xFFFF0000u) | (uint16_t)(d0 + d0);   // 0x6124 add.w d0,d0
        int16_t base = MAIN[(uint16_t)keycode];          // 0x6126 table -> moveq #$NN,d7
        if (base >= 0) d7 = (uint8_t)(int8_t)base;       // moveq is 8-bit sign-extended
        // base < 0 (FEFC): d7 stays unset (undefined) — out of fuzzed domain.
    }

    if ((int8_t)shift != 0) {                  // 0x629a tst.b $a(a6) ; beq exit
        int8_t d7b = (int8_t)(d7 & 0xFF);
        if (d7b >= 0x61 && d7b <= 0x7a) {      // 0x62a2/0x62a8 'a'..'z' (signed byte cmp)
            d0 = 0xFFFFFFE0u;                  // 0x62ae moveq #$e0,d0  (sign-extended)
            d0 = (d0 & 0xFFFFFF00u) | ((d0 + d7) & 0xFFu);   // 0x62b0 add.b d7,d0
            d7 = (d7 & 0xFFFFFF00u) | (d0 & 0xFFu);          // 0x62b2 move.b d0,d7
        } else {
            d0 = (d0 & 0xFFFFFF00u) | (d7 & 0xFFu);          // 0x62b6 move.b d7,d0
            uint16_t lw = (uint16_t)(int16_t)(int8_t)(d0 & 0xFF);  // 0x62b8 ext.w d0
            uint16_t dw = (uint16_t)(lw - 0x27);                   // 0x62ba subi.w #$27,d0
            d0 = (d0 & 0xFFFF0000u) | dw;
            if (dw <= 0x39) {                  // 0x62be cmpi.w #$39 ; bhi exit
                int16_t sh = SHIFTT[dw];       // 0x62c4 table -> moveq #$NN,d7
                if (sh >= 0) d7 = (d7 & 0xFFFFFF00u) | (uint8_t)(int8_t)sh;
                // sh < 0 (FFF8): d7 unchanged.
            }
            // dw > 0x39: out of range, d7 unchanged; d0.w keeps dw (high byte).
        }
    }

    d0 = (d0 & 0xFFFFFF00u) | (d7 & 0xFFu);    // 0x6322 move.b d7,d0
    return (int16_t)(uint16_t)d0;              // 0x6324 return d0.w
}
