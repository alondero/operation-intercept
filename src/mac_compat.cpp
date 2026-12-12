// =============================================================================
// mac_compat.cpp — SDL2-based Mac Toolbox function shims
// =============================================================================

#include "mac_compat.h"
#include "game_geometry.h"
#include "pause_runtime.h"
#include "draw_commands.h"
#include "sound_events.h"
#include "hud_runtime.h"
#include "random_runtime.h"
#include "rect_draw_runtime.h"
#include "colour_port_runtime.h"
#include "offscreen_runtime.h"
#include "picture_runtime.h"
#include "resource_runtime.h"
#include "sane_runtime.h"
#include "window_runtime.h"
#include "alert_runtime.h"
#include "shutdown_runtime.h"
#include "menu_cursor_runtime.h"
#include "port_runtime.h"
#include "display_runtime.h"
#include "dialog_item_runtime.h"
#include "quickdraw_shape_runtime.h"
#include "quickdraw_erase_runtime.h"
#include "mono_port_runtime.h"
#include "vertical_retrace_runtime.h"
#include "startup_runtime.h"
#include "boot_runtime.h"
#include "keyboard_runtime.h"
#include "execution_profile.h"
#include "globals.h"
#include "texture_manager.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>

// ── Startup trace (diagnostic) ────────────────────────────────────────────
// OI_TRACE is gated on the OI_TRACE env var; default is silent.
namespace oi_trace { bool enabled = (std::getenv("OI_TRACE") != nullptr); }

// PLATFORM-ADAPT: diagnostic -- flushed progress marker, see mac_compat.h.
void emit_trace(const char* msg) {
    std::fprintf(stderr, "[trace] %s\n", msg);
    std::fflush(stderr);
}

// ── Global SDL state ──────────────────────────────────────────────────────
SDL_Window* g_sdl_window = nullptr;
SDL_Renderer* g_sdl_renderer = nullptr;
bool g_quit_requested = false;

const GameplayInputTraps* g_gameplay_input_traps = nullptr;
const PauseRuntime* g_pause_runtime = nullptr;
void (*g_copybits_sink)(const CopyBitsCommand&) = nullptr;
const SoundRuntime* g_sound_runtime = nullptr;
const HudRuntime* g_hud_runtime = nullptr;
const RectDrawRuntime* g_rect_draw_runtime = nullptr;
const ColourPortRuntime* g_colour_port_runtime = nullptr;
const OffscreenRuntime* g_offscreen_runtime = nullptr;
const PictureRuntime* g_picture_runtime = nullptr;
const ResourceRuntime* g_resource_runtime = nullptr;
const BootRuntime* g_boot_runtime = nullptr;
const StartupRuntime* g_startup_runtime = nullptr;
const PortRuntime* g_port_runtime = nullptr;
const DisplayRuntime* g_display_runtime = nullptr;
const DialogItemRuntime* g_dialog_item_runtime = nullptr;
const QuickDrawShapeRuntime* g_quickdraw_shape_runtime = nullptr;
const QuickDrawEraseRuntime* g_quickdraw_erase_runtime = nullptr;
const MonoPortRuntime* g_mono_port_runtime = nullptr;
const VerticalRetraceRuntime* g_vertical_retrace_runtime = nullptr;
uint16_t (*g_random_word_source)() = nullptr;
const uint8_t* (*g_keyboard_state_source)(int*) = nullptr;

// PLATFORM-ADAPT: Random trap -- explicit oracle WORD source or quarantined
// diagnostic host RNG. Neither proves the original seed/stream progression.
uint16_t Mac_RandomWord() {
    require_diagnostic_path("JT084 Random trap (unverified seed/stream runtime)");
    if (g_random_word_source) return g_random_word_source();
    // Retain the existing development RNG only in the diagnostic profile.
    if (g_asm_diff_deterministic) return 0;
    return (uint16_t)std::rand();
}


// PLATFORM-ADAPT: input trap -- deterministic oracle hook or host button state.
bool Mac_GameplayButton() {
    require_diagnostic_path("gameplay Button (unverified host input/port runtime)");
    if (g_gameplay_input_traps) return g_gameplay_input_traps->button();
    return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
}

// PLATFORM-ADAPT: input port -- the diagnostic SDL renderer has one port.
// Full Mac-port origin/clipping semantics are unresolved, so this adapter
// cannot be used as authentic runtime evidence. Oracle hooks check the arg.
void Mac_GameplaySetPort(uint32_t mac_port) {
    require_diagnostic_path("gameplay SetPort (unverified host input/port runtime)");
    if (g_gameplay_input_traps) g_gameplay_input_traps->set_port(mac_port);
}

// PLATFORM-ADAPT: current port -- the diagnostic renderer has one port; the
// oracle hook supplies the exact token needed to verify GetPort/restore order.
uint32_t Mac_GameplayGetPort() {
    require_diagnostic_path("gameplay GetPort (unverified host port runtime)");
    if (g_gameplay_input_traps && g_gameplay_input_traps->get_port) {
        return g_gameplay_input_traps->get_port();
    }
    return 0;
}

// PLATFORM-ADAPT: input Point -- SDL window coordinates are diagnostic only;
// the original oracle supplies a signed, port-local QuickDraw Point.
Point Mac_GameplayGetMouse() {
    require_diagnostic_path("gameplay GetMouse (unverified host input/port runtime)");
    if (g_gameplay_input_traps) return g_gameplay_input_traps->get_mouse();
    int h = 0, v = 0;
    SDL_GetMouseState(&h, &v);
    return Point{(int16_t)v, (int16_t)h};
}

// asm-diff harness flag: when set, deterministic C++ paths (e.g. func_jt084)
// return their LOW arg instead of std::rand()-sampled values. The 68k oracle
// uses an A-trap skip in the M68K_ILLG handler (CODE_8 jt084's A861 _Random
// trap is skipped, leaving d7=0 from the preceding clr.w -(a7), so jt084
// collapses to `min + (range * 0) / $10000 = min`). The C++ side mirrors
// this by returning the LOW arg when this flag is set.
// Set ONLY by tests/asm_diff.cpp; production callers leave this false.
bool g_asm_diff_deterministic = false;


// PLATFORM-ADAPT: shared scratch region for pointer-dereferencing functions
// (func_jt053/func_jt056). In the game, the pointer values stored in A5 are
// real Mac memory addresses — they index into g_scratch as a Mac-memory proxy.
// In the test harness, the test sets the pointer values to SCRATCH_GMEM_BASE
// + offsets and seeds g_mem[SCRATCH_GMEM_BASE..] + g_scratch[] identically,
// so the 68k (which dereferences pointers as g_mem addresses) and the C++
// (which dereferences as g_scratch offsets) stay in sync byte-for-byte.
// 64 KB is generous; the largest table is the 4 pointer arrays × ~16 entries.
const uint32_t SCRATCH_GMEM_BASE = 0x00F00000u;
const uint32_t MAC_A5_BASE       = 0x00800000u;  // canonical single-A5-world base (matches tests/asm_diff.cpp A5_BASE)  // distinct from any CODE/A5 range
const int      SCRATCH_BYTES     = 0x10000;     // 64 KB
uint8_t        g_scratch[SCRATCH_BYTES] = {};   // zero-init; game fills as needed

// PLATFORM-ADAPT: mac-lowmem -- Classic Mac low-memory globals window.
// See globals.h for the rationale and the named kLowMem* offsets. The
// asm-diff harness mirrors this array into g_mem[0x0000..] so the 68k's
// absolute-short reads (`move.w $15a.w, d0`) see identical bytes.
const int LOWMEM_BYTES = 0x1000;
uint8_t   g_lowmem[LOWMEM_BYTES] = {};

// PLATFORM-ADAPT: mac-lowmem -- synthetic trap dispatch table.
// mac_ngettrapaddress maps a trap number to a distinct address inside this
// range: OS traps (8-bit number) at TRAP_TABLE_BASE + n*4, tool traps (9-bit
// number) at TRAP_TABLE_BASE + 0x800 + n*4. Traps flagged in the bitmaps
// below resolve to _Unimplemented's address instead, which is exactly how a
// real Mac reports "this trap does not exist on this machine".
const uint32_t TRAP_TABLE_BASE = 0x00E00000u;
uint8_t g_trap_unimpl_os[32]   = {};   // 256 OS trap numbers, 1 bit each
uint8_t g_trap_unimpl_tool[64] = {};   // 512 tool trap numbers, 1 bit each

// Tool trap 0x09F is _Unimplemented itself; it always resolves to its own
// slot (never redirected), which is what makes the comparison idiom work.
static const uint16_t kToolTrapUnimplemented = 0x09F;

uint32_t mac_unimplemented_addr() {
    return TRAP_TABLE_BASE + 0x800u + (uint32_t)kToolTrapUnimplemented * 4u;
}

uint32_t mac_ngettrapaddress(bool tool_trap, uint32_t d0) {
    // Real NGetTrapAddress masks D0 down to the dispatch-table index: 9 bits
    // for the Toolbox table, 8 for the OS table. Callers pass either the bare
    // number (`move.w #$9f, d0`) or the whole trap word (`move.l #$a89f, d0`);
    // masking makes both forms agree, which is why CODE_2 can mix them.
    const uint16_t idx = tool_trap ? (uint16_t)(d0 & 0x1FFu)
                                   : (uint16_t)(d0 & 0x0FFu);
    if (tool_trap && idx == kToolTrapUnimplemented) return mac_unimplemented_addr();
    const uint8_t* bitmap = tool_trap ? g_trap_unimpl_tool : g_trap_unimpl_os;
    if (bitmap[idx >> 3] & (uint8_t)(1u << (idx & 7))) return mac_unimplemented_addr();
    return TRAP_TABLE_BASE + (tool_trap ? 0x800u : 0u) + (uint32_t)idx * 4u;
}

void mac_lowmem_init() {
    for (int i = 0; i < LOWMEM_BYTES; ++i) g_lowmem[i] = 0;
    for (int i = 0; i < 32; ++i) g_trap_unimpl_os[i]   = 0;
    for (int i = 0; i < 64; ++i) g_trap_unimpl_tool[i] = 0;
}

// PLATFORM-ADAPT: mac-lowmem -- see globals.h for both of these.
uint16_t g_fpu_state_frame_format = 0;
uint32_t g_osdispatch_ram_size    = 0;

// PLATFORM-ADAPT: mac-lowmem -- the machine this port claims to be.
//
// The 68k code queries the host machine through Mac low-memory globals (see
// the Gestalt-compatibility shim at CODE_2 0x13B4). A static recompilation has
// no ROM and no System file to read those from, so we have to declare an
// answer. We describe a Macintosh II-class machine running System 7.0 with
// Color QuickDraw and no FPU or MMU -- the configuration the game was written
// against, and the one whose code paths are therefore best tested.
//
// mac_lowmem_init() must run first; this only fills in the fields.
static void lowmem_put8 (uint32_t a, uint8_t v){ g_lowmem[a] = v; }
static void lowmem_put16(uint32_t a, uint16_t v){
    g_lowmem[a] = (uint8_t)(v >> 8); g_lowmem[a + 1] = (uint8_t)v;
}
static void lowmem_put32(uint32_t a, uint32_t v){
    lowmem_put16(a, (uint16_t)(v >> 16)); lowmem_put16(a + 2, (uint16_t)v);
}

static void sysenv_put16(uint8_t* rec, int off, uint16_t value) {
    rec[off] = (uint8_t)(value >> 8);
    rec[off + 1] = (uint8_t)value;
}

uint16_t g_mac_host_system_version = 0x0700;
uint8_t g_mac_host_has_color_qd = 1;

int16_t mac_sysenvirons_host(uint8_t out16[16], int16_t version_requested) {
    std::memset(out16, 0, 16);
    int16_t record_version = version_requested;
    if (record_version > 2) record_version = 2;
    if (record_version <= 0) record_version = 1;
    sysenv_put16(out16, 0, (uint16_t)record_version);
    sysenv_put16(out16, 2, 4);        // envMacII
    sysenv_put16(out16, 4, g_mac_host_system_version);
    sysenv_put16(out16, 6, 3);        // env68020
    out16[8] = 0;                     // no FPU
    out16[9] = g_mac_host_has_color_qd;
    sysenv_put16(out16, 10, 4);       // Apple Extended Keyboard
    sysenv_put16(out16, 12, 0);
    sysenv_put16(out16, 14, 0);
    if (version_requested <= 0) return (int16_t)-5501; // envBadVers
    if (version_requested > 2)  return (int16_t)-5502; // envVersTooBig
    return 0;
}

static void pb_put16(uint8_t* pb, int off, uint16_t value) {
    pb[off] = (uint8_t)(value >> 8);
    pb[off + 1] = (uint8_t)value;
}
static void pb_put32(uint8_t* pb, int off, uint32_t value) {
    pb_put16(pb, off, (uint16_t)(value >> 16));
    pb_put16(pb, off + 2, (uint16_t)value);
}

int16_t mac_hfs_dispatch_host(uint8_t parameter_block[122], int16_t selector) {
    if (selector == 8) pb_put16(parameter_block, 0x34, 0x2468);
    if (selector == 1) pb_put16(parameter_block, 0x16, 0x1357);
    return 0;
}

int16_t mac_getvolinfo_host(uint8_t parameter_block[122]) {
    pb_put32(parameter_block, 0x5A, 0x11223344u);
    return 0;
}

void mac_describe_host_machine() {
    mac_lowmem_init();

    lowmem_put8 (kLowMemCPUFlag,     2);            // 68020
    lowmem_put16(kLowMemSysVersion,  0x0700);       // System 7.0
    lowmem_put16(kLowMemROM85,       0x3FFF);       // 256K ROM, Color QD era
    lowmem_put16(kLowMemHWCfgFlags,  0x0000);       // bit 12 clear: no FPU
    lowmem_put8 (kLowMemMMUType,     0);            // no PMMU
    lowmem_put8 (kLowMemKbdType,     0x02);         // Apple Extended Keyboard
    lowmem_put8 (kLowMemPortBUse,    0x80);         // serial port B unavailable
    lowmem_put8 (kLowMemSPConfig,    0x00);         // ⇒ 'atlk' answers "no AppleTalk"
    lowmem_put32(kLowMemMemTop,      0x00800000u);  // 8 MB
    lowmem_put8 (kLowMemROMVerExtra, 0x00);
    // ROMBase and ABusVars stay NULL: there is no ROM image and no AppleTalk
    // stack to point at. The handlers that dereference them ('mach', 'atlk')
    // read through A5World::read*_abs, which returns 0 for unmapped addresses,
    // so they degrade to their "unknown machine" answers rather than crashing.

    // _Gestalt does not exist here, which is what makes the 68k code use the
    // table above instead of trapping into a Toolbox we do not implement.
    g_trap_unimpl_os[0xAD >> 3] |= (uint8_t)(1u << (0xAD & 7));
    // _OSDispatch does not exist either, so 'ram ' answers with MemTop.
    g_trap_unimpl_tool[0x08F >> 3] |= (uint8_t)(1u << (0x08F & 7));
    // $AB03 DOES exist: we render in colour, so Color QuickDraw is present
    // and the 'qd  ' selector should answer 0x0200 rather than 0x0100.

    g_osdispatch_ram_size    = 0x00800000u;
    g_fpu_state_frame_format = 0;                   // no coprocessor
}

// Persistent _SetPtrSize (A11E) alloc offset for func_jt046 (CODE_4 0x022C).
// Starts at 0xC000 and advances per A11E call, matching the scratch region's
// 0xC000..0xFC00 reservation for jt046. The asm-diff harness reads/writes the
// same global from the A-trap handler so the 68k and C++ sides stay in sync.
uint32_t g_jt046_next_alloc = 0xC000u;

// Persistent _TickCount (A975) counter for jt073 (CODE_5 0x1BF8). Starts at
// 0x12345678 so the very first call produces a recognisable non-zero value,
// and advances per A975 call. The asm-diff harness's A975 trap handler and
// the C++ func_jt073 translation both read/increment this counter, so the
// 68k oracle and the C++ translation agree byte-for-byte on every value
// written to A5-0x1558 / A5-0x2D84-1+0x70 (= $2D84+76+0x70 = A5-0x2CFE).
// Production uses the counter too — the existing PLATFORM-ADAPT func_jt073
// body did nothing for these calls, so a counter is no worse, and the asm
// itself stores _TickCount's return value to A5 (the original A5 side-effect
// was lost in PLATFORM-ADAPT). See drive_jt073 in tests/asm_diff.cpp.
uint32_t g_asm_tick_count = 0x12345678u;

extern "C" uint32_t asm_diff_next_tick_count(void) {
    return g_asm_tick_count++;
}

// PLATFORM-ADAPT: mac-memory -- _SetPtrSize (A11E) allocation surrogate.
//
// There is no Mac Memory Manager here, so A11E's "resize this pointer" has to
// resolve to SOME address. This is the single source of truth for that answer:
// both the C++ translations and the asm-diff harness's A11E trap handler call
// it, which is what keeps the 68k oracle and the translation agreeing on every
// returned pointer. See globals.h for the contract.
uint32_t mac_setptrsize_alloc(int32_t byte_count) {
    constexpr uint32_t kAllocEnd = 0xFC00u;
    // The 68k passes the size in d0 as a signed long; clamp to at least 1 byte
    // so a zero/negative request still yields a distinct address.
    const uint32_t n = (byte_count <= 0) ? 1u : (uint32_t)byte_count;
    const uint32_t off = (g_jt046_next_alloc + 3u) & ~3u;   // 4-byte align
    if (off + n > kAllocEnd || n > kAllocEnd - off) {
        return 0;                                           // out of scratch
    }
    g_jt046_next_alloc = off + n;
    return SCRATCH_GMEM_BASE + off;
}

// PLATFORM-ADAPT: mac-memory -- narrow _NewHandle surrogate shared by the
// translation and the differential oracle. The handle is a four-byte master
// pointer followed by a separately allocated data block; allocation ownership
// and heap compaction remain host memory behavior.
uint32_t mac_newhandle_host(uint32_t byte_count) {
    const uint32_t handle = mac_setptrsize_alloc(4);
    const uint32_t data = mac_setptrsize_alloc((int32_t)byte_count);
    if (!handle || !data) return 0;
    g_a5.write32_abs(handle, data);
    return handle;
}

uint32_t mac_resource_get_resource(uint32_t type, uint16_t resource_id) {
    if (g_resource_runtime && g_resource_runtime->get_resource) {
        return g_resource_runtime->get_resource(type, resource_id);
    }
    return 0;
}

uint32_t mac_resource_get_handle_size(uint32_t resource_handle) {
    if (g_resource_runtime && g_resource_runtime->get_handle_size) {
        return g_resource_runtime->get_handle_size(resource_handle);
    }
    return 0;
}

uint32_t mac_resource_new_handle(uint32_t byte_count) {
    if (g_resource_runtime && g_resource_runtime->new_handle) {
        return g_resource_runtime->new_handle(byte_count);
    }
    return mac_newhandle_host(byte_count);
}

void mac_resource_use_res_file(uint16_t reference) {
    if (g_resource_runtime && g_resource_runtime->use_res_file) {
        g_resource_runtime->use_res_file(reference);
    }
}

void mac_resource_add_resource(uint32_t resource_handle, uint32_t type,
                               uint16_t resource_id, uint32_t name_address) {
    if (g_resource_runtime && g_resource_runtime->add_resource) {
        g_resource_runtime->add_resource(resource_handle, type, resource_id, name_address);
    }
}

void mac_resource_release_resource(uint32_t resource_handle) {
    if (g_resource_runtime && g_resource_runtime->release_resource) {
        g_resource_runtime->release_resource(resource_handle);
    }
}

void mac_resource_hlock(uint32_t resource_handle) {
    if (g_resource_runtime && g_resource_runtime->hlock) {
        g_resource_runtime->hlock(resource_handle);
    }
}

const AlertRuntime* g_alert_runtime = nullptr;
const ShutdownRuntime* g_shutdown_runtime = nullptr;
const MenuCursorRuntime* g_menu_cursor_runtime = nullptr;

void mac_show_cursor() {
    if (g_alert_runtime && g_alert_runtime->show_cursor) g_alert_runtime->show_cursor();
}
void mac_hide_cursor() {
    if (g_alert_runtime && g_alert_runtime->hide_cursor) g_alert_runtime->hide_cursor();
}
void mac_param_text(uint32_t param0, uint32_t param1, uint32_t param2, uint32_t param3) {
    if (g_alert_runtime && g_alert_runtime->param_text) g_alert_runtime->param_text(param0, param1, param2, param3);
}
uint16_t mac_alert(uint16_t alert_id, uint32_t filter_proc) {
    if (g_alert_runtime && g_alert_runtime->alert) return g_alert_runtime->alert(alert_id, filter_proc);
    return 0;
}

const WindowRuntime* g_window_runtime = nullptr;

void mac_move_window(uint32_t window, uint16_t horizontal, uint16_t vertical,
                     uint8_t bring_to_front) {
    if (g_window_runtime && g_window_runtime->move_window) {
        g_window_runtime->move_window(window, horizontal, vertical, bring_to_front);
    }
}

const SaneRuntime* g_sane_runtime = nullptr;

bool mac_sane_pack4(uint16_t selector, const uint8_t* source, unsigned source_width,
                    uint8_t* destination, unsigned destination_width) {
    if (g_sane_runtime && g_sane_runtime->pack4) {
        return g_sane_runtime->pack4(selector, source, source_width, destination, destination_width);
    }
    return false;
}

// func_seg5_0x0EEA records the argument block of each of its two JT#48 draw
// calls here (the function makes no A5 stores, so this is the only surface
// drive_seg5_0EEA can diff against the 68k oracle).
int16_t g_seg5_0EEA_args[2][3] = {{0, 0, 0}, {0, 0, 0}};
int32_t g_seg5_0EEA_pen[2]     = {0, 0};
int32_t g_seg5_0EEA_ncalls     = 0;

int16_t g_seg5_100E_args[2][3] = {{0, 0, 0}, {0, 0, 0}};
int32_t g_seg5_100E_pen[2]     = {0, 0};
int32_t g_seg5_100E_ncalls     = 0;

// Active-device handle supplied to the narrow _GetMainDevice host seam.
// The default lands in the scratch-memory window used by the differential
// harness. Production keeps the same explicit device input rather than
// hiding device branching inside a platform adapter.
uint32_t g_mac_main_device_handle = 0x00F00100u;

uint32_t mac_getmaindevice_host() {
    return g_mac_main_device_handle;
}

uint32_t g_mac_purgespace_total = 0x00100000u;
uint32_t g_mac_purgespace_contig = 0x00080000u;

void mac_purgespace_host(uint32_t* total, uint32_t* contig) {
    *total = g_mac_purgespace_total;
    *contig = g_mac_purgespace_contig;
}

// Host input seam for the ModalDialog item selected in func_seg5_0x562E.
int16_t g_host_modal_dialog_item = 1;

// PLATFORM-ADAPT: scratch storage for the -$2(a6) stack-local in
// func_seg8_0_0454 (CODE_8 0x0454). See globals.h for context.
int16_t        g_seg8_0454_local_x = 0;

// asm-diff harness's A1AD return value for drive_jt022. Default lands
// in SCRATCH_GMEM_BASE+0x700 (well within the 64 KB scratch region).
// Reset to this default by the harness's reset_cpp().
uint32_t g_jt022_a1ad_return = 0x00F00700u;

// ── Mac keycode to SDL scancode mapping table ─────────────────────────────
// Maps Mac keycodes (16-bit, used by GetKeys and WaitNextEvent) to SDL scancodes.
// Table is sparse; unmapped entries use SDL_SCANCODE_UNKNOWN.
struct MacToSDL {
    int mac_keycode;
    SDL_Scancode sdl_scancode;
};

static const MacToSDL g_mac_to_sdl[] = {
    { 0x00, SDL_SCANCODE_A },      // A
    { 0x01, SDL_SCANCODE_S },      // S
    { 0x04, SDL_SCANCODE_H },      // H
    { 0x09, SDL_SCANCODE_V },      // V
    { 0x0E, SDL_SCANCODE_E },      // E
    { 0x0F, SDL_SCANCODE_R },      // R
    { 0x24, SDL_SCANCODE_RETURN }, // Return
    { 0x2D, SDL_SCANCODE_N },      // N
    { 0x31, SDL_SCANCODE_SPACE },  // Space
    { 0x35, SDL_SCANCODE_ESCAPE }, // Escape
    { 0x7B, SDL_SCANCODE_LEFT },   // Left arrow
    { 0x7C, SDL_SCANCODE_RIGHT },  // Right arrow
    { 0x7D, SDL_SCANCODE_DOWN },   // Down arrow
    { 0x7E, SDL_SCANCODE_UP },     // Up arrow
};

static constexpr size_t MAC_TO_SDL_SIZE = sizeof(g_mac_to_sdl) / sizeof(g_mac_to_sdl[0]);

// Convert SDL scancode back to Mac keycode (for WaitNextEvent).
// Returns Mac keycode, or -1 if unmapped.
static int SDL_ScancodToMacKeycode(SDL_Scancode scancode) {
    for (size_t i = 0; i < MAC_TO_SDL_SIZE; i++) {
        if (g_mac_to_sdl[i].sdl_scancode == scancode) {
            return g_mac_to_sdl[i].mac_keycode;
        }
    }
    return -1;
}

// Convert Mac keycode to SDL scancode.
// Returns SDL scancode, or SDL_SCANCODE_UNKNOWN if unmapped.
static SDL_Scancode MacKeycodeToSDL(int mac_keycode) {
    for (size_t i = 0; i < MAC_TO_SDL_SIZE; i++) {
        if (g_mac_to_sdl[i].mac_keycode == mac_keycode) {
            return g_mac_to_sdl[i].sdl_scancode;
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

// ── Window creation ───────────────────────────────────────────────────────

WindowPtr Mac_GetNewWindow(short windowID, Ptr wStorage, WindowPtr behind) {
    require_diagnostic_path("diagnostic SDL window substitution (GetNewCWindow/System ownership unresolved)");
    (void)windowID;   // unused
    (void)wStorage;   // unused (storage area for window record)
    (void)behind;     // unused (window order)

    if (g_sdl_window != nullptr) {
        return (WindowPtr)g_sdl_window;  // Already created
    }

    // WIND 128 declares a 640x480 QuickDraw content rectangle.  Keep the
    // renderer's output native-sized so screenshots are comparable 1:1.
    g_sdl_window = SDL_CreateWindow(
        "Operation Intercept",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        OIGeometry::kScreenWidth * OIGeometry::kWindowScale,
        OIGeometry::kScreenHeight * OIGeometry::kWindowScale,
        SDL_WINDOW_SHOWN | SDL_WINDOW_INPUT_FOCUS
    );

    if (g_sdl_window == nullptr) {
        SDL_Log("Failed to create SDL window: %s", SDL_GetError());
        return nullptr;
    }

    // Prefer the hardware renderer for interactive use, but SDL's dummy video
    // driver (used by deterministic capture/CI) only provides software output.
    g_sdl_renderer = SDL_CreateRenderer(
        g_sdl_window, -1,
        SDL_RENDERER_ACCELERATED  // Note: VSYNC removed — causes screenshot capture issues on some platforms
    );

    if (g_sdl_renderer == nullptr) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Accelerated SDL renderer unavailable (%s); trying software",
                    SDL_GetError());
        g_sdl_renderer = SDL_CreateRenderer(
            g_sdl_window, -1, SDL_RENDERER_SOFTWARE
        );
    }

    if (g_sdl_renderer == nullptr) {
        SDL_Log("Failed to create accelerated or software SDL renderer: %s", SDL_GetError());
        SDL_DestroyWindow(g_sdl_window);
        g_sdl_window = nullptr;
        return nullptr;
    }

    // Configure renderer for pixel-art scaling
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (SDL_RenderSetLogicalSize(g_sdl_renderer,
                                 OIGeometry::kScreenWidth,
                                 OIGeometry::kScreenHeight) != 0) {
        SDL_Log("Failed to set 640x480 logical renderer size: %s", SDL_GetError());
        SDL_DestroyRenderer(g_sdl_renderer);
        g_sdl_renderer = nullptr;
        SDL_DestroyWindow(g_sdl_window);
        g_sdl_window = nullptr;
        return nullptr;
    }

    // Set renderer clear color to black
    SDL_SetRenderDrawColor(g_sdl_renderer, 0, 0, 0, 255);

    // Return a non-null WindowPtr (game checks for null; content is ignored)
    return (WindowPtr)1;
}

// ── Window cleanup ────────────────────────────────────────────────────────

void Mac_CleanupWindow() {
    // Destroy starfield before renderer
    starfield_shutdown();

    // Destroy textures before renderer
    g_textures.shutdown();

    if (g_sdl_renderer != nullptr) {
        SDL_DestroyRenderer(g_sdl_renderer);
        g_sdl_renderer = nullptr;
    }
    if (g_sdl_window != nullptr) {
        SDL_DestroyWindow(g_sdl_window);
        g_sdl_window = nullptr;
    }
}

// ── Event handling ────────────────────────────────────────────────────────

Boolean Mac_WaitNextEvent(short eventMask, EventRecord* event,
                          unsigned long sleep, void* mouseRgn) {
    (void)eventMask;  // unused (event filter mask)
    (void)sleep;      // unused (timeout; SDL_PollEvent is non-blocking)
    (void)mouseRgn;   // unused (mouse region constraint)

    if (event == nullptr) {
        return false;
    }

    // Zero out the event record
    std::memset(event, 0, sizeof(EventRecord));

    // Set timestamp to current tick count
    event->when = TickCount();

    // Poll for next SDL event
    SDL_Event sdl_event;
    if (!SDL_PollEvent(&sdl_event)) {
        // No event pending
        event->what = 0;  // nullEvent
        return false;
    }

    // Map SDL event to Mac EventRecord
    switch (sdl_event.type) {
        case SDL_QUIT:
            g_quit_requested = true;
            event->what = 0;  // nullEvent
            return false;

        case SDL_KEYDOWN: {
            event->what = 3;  // keyDown
            SDL_Scancode scancode = sdl_event.key.keysym.scancode;
            int mac_keycode = SDL_ScancodToMacKeycode(scancode);
            if (mac_keycode >= 0) {
                // Encode Mac keycode in high byte of message
                event->message = (mac_keycode << 8);
            }
            return true;
        }

        case SDL_KEYUP: {
            event->what = 4;  // keyUp
            SDL_Scancode scancode = sdl_event.key.keysym.scancode;
            int mac_keycode = SDL_ScancodToMacKeycode(scancode);
            if (mac_keycode >= 0) {
                // Encode Mac keycode in high byte of message
                event->message = (mac_keycode << 8);
            }
            return true;
        }

        case SDL_MOUSEBUTTONDOWN:
            event->what = 1;  // mouseDown
            event->where.v = sdl_event.button.y;
            event->where.h = sdl_event.button.x;
            return true;

        case SDL_MOUSEBUTTONUP:
            event->what = 2;  // mouseUp
            event->where.v = sdl_event.button.y;
            event->where.h = sdl_event.button.x;
            return true;

        default:
            // Unhandled event; return null event
            event->what = 0;
            return false;
    }
}

// ── Screenshot capture ────────────────────────────────────────────────────

bool take_screenshot(const char* filepath) {
    if (g_sdl_renderer == nullptr) {
        return false;
    }

    // Ask SDL for one known pixel format and describe the surface with that
    // same format.  The previous implementation read an arbitrary renderer
    // format and then applied hard-coded BGRA masks; on Windows this swapped
    // red and blue in every validation screenshot.
    constexpr Uint32 kCaptureFormat = SDL_PIXELFORMAT_ARGB8888;

    // SDL_RenderReadPixels(rect=NULL) reads the renderer's ACTUAL output size in
    // pixels, not the logical size from SDL_RenderSetLogicalSize. With the window
    // at 512*SCALE × 342*SCALE the buffer must be sized to the output, or
    // SDL writes past the end and trips the Windows heap guard.
    int out_w = 0, out_h = 0;
    if (SDL_GetRendererOutputSize(g_sdl_renderer, &out_w, &out_h) != 0
        || out_w <= 0 || out_h <= 0) {
        SDL_Log("SDL_GetRendererOutputSize failed: %s", SDL_GetError());
        return false;
    }

    const size_t buf_w = (size_t)out_w;
    const size_t buf_h = (size_t)out_h;
    const size_t pitch = buf_w * 4;
    uint8_t* pixels = new uint8_t[pitch * buf_h];
    if (pixels == nullptr) {
        return false;
    }

    int read_result = SDL_RenderReadPixels(
        g_sdl_renderer,
        nullptr,
        kCaptureFormat,
        pixels,
        (int)pitch
    );

    if (read_result != 0) {
        SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
        delete[] pixels;
        return false;
    }

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        pixels, (int)buf_w, (int)buf_h, 32, (int)pitch, kCaptureFormat
    );

    if (surface == nullptr) {
        SDL_Log("SDL_CreateRGBSurfaceFrom failed: %s", SDL_GetError());
        delete[] pixels;
        return false;
    }

    // Write BMP file
    int write_result = SDL_SaveBMP(surface, filepath);

    SDL_FreeSurface(surface);
    delete[] pixels;

    if (write_result != 0) {
        return false;
    }

    return true;
}
