// main.cpp — Operation Intercept entry point
//
// Static recompilation of Operation Intercept (Mac System 6/7 shooter)
// Original platform: 68000 Macintosh
// Native diagnostic startup route:
//   main -> JT000 (A5 fixture loading) -> JT076 -> application init -> JT087.
// Original JT076 is CODE 5 0x1F7C-0x1F86: MaxApplZone, jsr 0x244E,
// then jsr A5+$2DA (JT087). Initialization falls through address-table loops
// and its tail at 0x26CE, returning at 0x28D6. 0x26CE is not a subroutine.
// At 0x284C/0x2850/0x2854 it calls VBL setup, JT082 motion-table setup and
// JT081 (RTS). Native init still bypasses this partial continuation.
// No original boot/navigation proof is claimed. Authentic mode rejects before
// startup; direct partial entries also guard before host access or mutation.

#include <SDL.h>
#include <Pomme.h>
#include <PommeInit.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <vector>

#include "functions.h"
#include "globals.h"
#include "mac_compat.h"
#include "resource_runtime.h"
#include "boot_runtime.h"
#include "execution_profile.h"
#include "mac_resources.h"
#include <cstring>

// Singleton A5 World (Mac global variable area)
A5World g_a5{};

// ── DATA resource 0 loader ────────────────────────────────────────────────────
// Loads the dumped DATA 0 fork (3804 bytes) from assets/data_resource_0.bin.
// Strings live as length-prefixed Pascal strings at fixed offsets — see
// scripts/dump_data_resource.py for the dump producer.
static std::vector<uint8_t> g_data_resource;
static std::vector<uint8_t> g_zero_resource;

static bool load_resource_bytes(const char* path, std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
            "Startup resource missing: %s. Run scripts/dump_data_resource.py.", path);
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) {
        std::fclose(f);
        return false;
    }
    bytes.resize((size_t)n);
    size_t got = std::fread(bytes.data(), 1, (size_t)n, f);
    std::fclose(f);
    return got == (size_t)n;
}

// Faithful lift of CODE 1 0x44-0x7A. DATA contributes one word per loop;
// every zero word consumes one big-endian ZERO count and DBRA clears exactly
// that many additional bytes. The resulting bytes map directly to raw[0..].
static bool load_a5_startup_image() {
    if (!load_resource_bytes("assets/data_resource_0.bin", g_data_resource) ||
        !load_resource_bytes("assets/zero_resource_0.bin", g_zero_resource)) {
        return false;
    }
    if ((g_data_resource.size() & 1u) != 0 ||
        (g_zero_resource.size() & 1u) != 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
            "DATA/ZERO resources must contain whole big-endian words.");
        return false;
    }

    size_t destination = 0;
    size_t zero_cursor = 0;
    for (size_t source = 0; source < g_data_resource.size(); source += 2) {
        if (destination + 2 > g_a5.raw.size()) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                "DATA/ZERO expansion exceeds the %zu-byte A5 world.", g_a5.raw.size());
            return false;
        }
        const uint8_t high = g_data_resource[source];
        const uint8_t low = g_data_resource[source + 1];
        g_a5.raw[destination++] = high;
        g_a5.raw[destination++] = low;
        if (high == 0 && low == 0) {
            if (zero_cursor + 2 > g_zero_resource.size()) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                    "DATA contains more zero runs than ZERO describes.");
                return false;
            }
            const uint16_t count = (uint16_t)(
                (uint16_t(g_zero_resource[zero_cursor]) << 8) |
                uint16_t(g_zero_resource[zero_cursor + 1]));
            zero_cursor += 2;
            if (destination + count > g_a5.raw.size()) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                    "ZERO run exceeds the %zu-byte A5 world.", g_a5.raw.size());
                return false;
            }
            std::memset(g_a5.raw.data() + destination, 0, count);
            destination += count;
        }
    }

    if (destination != g_a5.raw.size() || zero_cursor != g_zero_resource.size()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
            "DATA/ZERO expanded to %zu bytes using %zu ZERO bytes; expected %zu/%zu.",
            destination, zero_cursor, g_a5.raw.size(), g_zero_resource.size());
        return false;
    }
    return true;
}

// The complete image above is authoritative. Do not repopulate selected
// strings afterwards: doing so previously corrupted unrelated startup data.

// ── Bootstrap resource/boot runtimes ──────────────────────────────────────
// Boot-time resource ownership persists for the process lifetime; release is
// a documented no-op host policy. The empty production DREL stream is served
// as a one-byte backing allocation whose reported handle size is zero.
static uint32_t boot_alloc_backed(const uint8_t* bytes, uint32_t size) {
    const uint32_t handle = mac_setptrsize_alloc(4);
    const uint32_t data = mac_setptrsize_alloc(size ? (int32_t)size : 1);
    if (!handle || !data) return 0;
    g_a5.write32_abs(handle, data);
    for (uint32_t i = 0; i < size; ++i) g_a5.write8_abs(data + i, bytes[i]);
    return handle;
}
static uint32_t boot_zero_handle = 0, boot_data_handle = 0, boot_drel_handle = 0;
static uint32_t boot_get_resource(uint32_t type, uint16_t resource_id) {
    if (resource_id != 0) return 0;
    if (type == 0x5A45524Fu) {  // 'ZERO'
        if (!boot_zero_handle)
            boot_zero_handle = boot_alloc_backed(g_zero_resource.data(), (uint32_t)g_zero_resource.size());
        return boot_zero_handle;
    }
    if (type == 0x44415441u) {  // 'DATA'
        if (!boot_data_handle)
            boot_data_handle = boot_alloc_backed(g_data_resource.data(), (uint32_t)g_data_resource.size());
        return boot_data_handle;
    }
    if (type == 0x4452454Cu) {  // 'DREL' — empty in production
        if (!boot_drel_handle) boot_drel_handle = boot_alloc_backed(nullptr, 0);
        return boot_drel_handle;
    }
    return 0;
}
static uint32_t boot_get_handle_size(uint32_t resource_handle) {
    if (resource_handle == boot_zero_handle) return (uint32_t)g_zero_resource.size();
    if (resource_handle == boot_data_handle) return (uint32_t)g_data_resource.size();
    if (resource_handle == boot_drel_handle) return 0;
    return 0;
}
static void boot_noop_handle(uint32_t) {}
static void boot_noop_u16(uint16_t) {}
static void boot_noop_add(uint32_t, uint32_t, uint16_t, uint32_t) {}
static const ResourceRuntime kBootResourceRuntime{
    boot_noop_handle, boot_noop_handle, boot_noop_handle,
    boot_get_resource, boot_get_handle_size, mac_newhandle_host,
    boot_noop_u16, boot_noop_add, boot_noop_handle};
// The only jump-table transfer the bootstrap makes in production is entry 76
// (a5+0x282), which the static recompilation resolves to the translated
// func_jt076. It returns only when the game is quitting; the final vector and
// terminal shell exit then fall through to the normal SDL cleanup in main.
static void boot_jump_table_call(int16_t a5_offset) {
    if (a5_offset == 0x282) {
        func_jt076();
        return;
    }
    std::fprintf(stderr, "bootstrap: unresolved jump-table transfer a5%+d\n",
                 (int)a5_offset);
    std::abort();
}
static void boot_noop_void() {}
static const BootRuntime kBootRuntimeImpl{
    boot_jump_table_call, boot_noop_void, boot_noop_void};
static void install_boot_runtimes() {
    g_resource_runtime = &kBootResourceRuntime;
    g_boot_runtime = &kBootRuntimeImpl;
}
// Force gameplay mode for screenshot capture (skips title/ship selection)
bool g_screenshot_mode = false;
const char* g_screenshot_path = nullptr;

// Optional evidence hook. When supplied, write the canonical DATA/ZERO
// expansion before any translated startup routine mutates A5. This lets the
// native executable participate in the same byte-for-byte startup check as
// the Python resource test without making the dump part of normal gameplay.
const char* g_a5_dump_path = nullptr;

// Global flag for debug state dumper
bool g_debug_state = false;

// Force gameplay mode for screenshot capture (skips title/ship selection)
bool g_force_gameplay = false;

// Force a specific UI state for screenshot capture (set via --force-state=NAME).
// NAME is one of: opening, title, shipselection, shipselection2, shipselection3,
// highscores, overview, settings, keybindings, setkeybindings.
// When non-empty, the engine initializes A5 globals (game_mode, kAnimState,
// kAnimDir, kGameModeHi) to drive the game into the named state without
// needing keyboard input. Falls back to natural state progression if NAME is
// not recognized.
const char* g_force_state = "";

// ── Startup trace ────────────────────────────────────────────────────────────
// OI_TRACE is defined in mac_compat.{h,cpp}. Set OI_TRACE=1 to enable.

int main(int argc, char* argv[]) {
    const char* resource_dump=nullptr;
    OI_TRACE("main entered");
    // Parse command-line arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--profile") == 0 ||
            strncmp(argv[i], "--profile=", 10) == 0) {
            const char* name = nullptr;
            if (argv[i][9] == '=') {
                name = argv[i] + 10;
            } else if (i + 1 < argc) {
                name = argv[++i];
            }
            if (!name || !set_execution_profile(name)) {
                std::fprintf(stderr, "--profile requires authentic or diagnostic.\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--screenshot") == 0) {
            g_screenshot_mode = true;
            if (i + 1 < argc) {
                g_screenshot_path = argv[i + 1];
                i++;
            } else {
                g_screenshot_path = "/tmp/screenshot.bmp";
            }
        } else if (strncmp(argv[i], "--screenshot=", 13) == 0) {
            g_screenshot_mode = true;
            g_screenshot_path = argv[i] + 13;
        } else if (strcmp(argv[i], "--dump-a5") == 0 && i + 1 < argc) {
            g_a5_dump_path = argv[i + 1];
            i++;
        } else if (strncmp(argv[i], "--dump-a5=", 10) == 0) {
            g_a5_dump_path = argv[i] + 10;
        } else if (strcmp(argv[i], "--dump-resource-bank") == 0 && i + 1 < argc) {
            resource_dump=argv[++i];
        } else if (strcmp(argv[i], "--debug-state") == 0) {
            g_debug_state = true;
        } else if (strcmp(argv[i], "--force-gameplay") == 0) {
            g_force_gameplay = true;
        } else if (strcmp(argv[i], "--force-state") == 0 && i + 1 < argc) {
            g_force_state = argv[i + 1];
            i++;
        } else if (strncmp(argv[i], "--force-state=", 14) == 0) {
            g_force_state = argv[i] + 14;
        }
    }

    // ── Mac low-memory globals ─────────────────────────────────────────────
    // Neither the native startup route nor JT087 has an authentic replacement.
    // Block before SDL, A5 mutations, persistence, and forced-state overrides.
    require_diagnostic_path("native startup/gameplay (JT087, CODE 8 0x22A2)");
    if(resource_dump) {
        try {return OIResources::dump_bank(resource_dump);}
        catch(const std::exception& error) {std::fprintf(stderr,"Resource loading rejected: %s\n",error.what());return 1;}
    }

    // The 68k code asks the host machine about itself through Mac low-memory
    // globals (CODE_2 0x13B4's Gestalt-compatibility shim). Declare what we
    // are before any translated code can read them. See mac_compat.cpp.
    mac_describe_host_machine();

    // ── SDL2 initialization ────────────────────────────────────────────────
    OI_TRACE("pre SDL_Init");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // ── Pomme initialization ───────────────────────────────────────────────
    // Pomme provides Mac Toolbox API shims (QuickDraw, Sound Manager, etc.)
    // Pomme supplies Toolbox compatibility; SDL owns the resource-proven
    // 640x480 game window (WIND 128).
    OI_TRACE("pre Pomme::Init");
    Pomme::Init();
    OI_TRACE("post Pomme::Init");

    // ── Initialize playfield dimensions ────────────────────────────────────
    // CODE 5's restored InitGraf -> 0x562E -> 0x1DD0 -> 0x1EAA chain is
    // the sole authority for screen and offscreen Rects. Do not seed its
    // derived outputs here: doing so previously masked a missing call chain.

    // ── Reconstruct the original A5 startup image ───────────────────────────
    OI_TRACE("pre load_a5_startup_image");
    if (!load_a5_startup_image()) {
        fprintf(stderr, "Failed to expand DATA/ZERO into the A5 startup image\n");
        return 1;
    }

    if (g_a5_dump_path != nullptr) {
        FILE* dump = std::fopen(g_a5_dump_path, "wb");
        if (dump == nullptr) {
            std::fprintf(stderr, "Failed to open A5 dump %s: %s\n",
                         g_a5_dump_path, std::strerror(errno));
            return 1;
        }
        const size_t written = std::fwrite(
            g_a5.raw.data(), 1, g_a5.raw.size(), dump);
        const int close_result = std::fclose(dump);
        if (written != g_a5.raw.size() || close_result != 0) {
            std::fprintf(stderr, "Failed to write complete A5 dump %s\n",
                         g_a5_dump_path);
            return 1;
        }
        OI_TRACE("wrote canonical A5 startup dump");
    }

    // The expanded DATA/ZERO image already contains the original menu and
    // ship-selection Pascal strings. Do not synthesize or overwrite them.
    OI_TRACE("pre func_jt000");

    // ── Bootstrap runtime installation ─────────────────────────────────────
    // func_jt000 performs the original expansion itself: it reads the ZERO/DATA
    // resource streams and the expansion destination from lowmem $908, exactly
    // like the original. Seed the destination and serve the production streams
    // from scratch-backed handles. The pre-expansion above stays because the
    // canonical A5 dump is taken before entry; repeating the copy is
    // byte-identical, and the relocation pass is a no-op because production
    // DREL is empty (a non-empty DREL would make a second pass non-idempotent).
    g_a5.write32_abs(0x908, MAC_A5_BASE - (uint32_t)A5World::A5_SIZE);
    install_boot_runtimes();

    // ── Enter game (Mac application entry point) ───────────────────────────
    // func_jt000 is CODE 1, entry 0 — the Mac application startup function.
    // It calls _InitGraf, loads 'ZERO'/'DATA' resources, then the event loop.
    func_jt000();

    // ── Cleanup ────────────────────────────────────────────────────────────
    Audio_Shutdown();
    Pomme::Shutdown();
    SDL_Quit();
    return 0;
}
