#!/usr/bin/env python3
"""
Generate a C++ project scaffold for the Operation Intercept static recompilation.

Creates:
  src/
    CMakeLists.txt        -- SDL2 + Pomme build configuration
    main.cpp              -- Entry point → calls func_jt000 (startup)
    globals.h             -- A5 World struct (12,808 bytes of Mac globals)
    resources.h           -- Mac resource ID → asset file path mapping
    functions.h           -- Forward declarations of all 88+ JT functions
    seg1.cpp              -- CODE 1 stubs (10 functions)
    seg2.cpp              -- CODE 2 stubs (29 functions)
    seg4.cpp              -- CODE 4 stubs (13 functions)
    seg5.cpp              -- CODE 5 stubs (29 functions)
    seg7.cpp              -- CODE 7 stubs (2 functions)
    seg8.cpp              -- CODE 8 stubs (5 functions)

Usage:
  python3 scripts/gen_scaffold.py
"""

import argparse
import json
import os

SEGMENTS = [1, 2, 4, 5, 7, 8]


def load_json(path: str):
    with open(path) as f:
        return json.load(f)


def func_name(jt_idx: int) -> str:
    return f"func_jt{jt_idx:03d}"


def generate_cmake(src_dir: str):
    content = """\
cmake_minimum_required(VERSION 3.16)
project(OperationIntercept CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── SDL2 ─────────────────────────────────────────────────────────────────────
find_package(SDL2 REQUIRED)

# ── Pomme (Mac Toolbox shim) ──────────────────────────────────────────────────
# Clone from: https://github.com/jorio/Pomme
# Set POMME_DIR if not found automatically.
option(POMME_DIR "" "Path to Pomme source directory")
if(POMME_DIR)
    add_subdirectory(${POMME_DIR} pomme_build)
else()
    message(WARNING "POMME_DIR not set — Toolbox shims will be missing. "
            "Clone https://github.com/jorio/Pomme and set -DPOMME_DIR=<path>")
    # Create a stub Pomme target so the build doesn't fail immediately
    add_library(Pomme INTERFACE)
endif()

# ── Game sources ──────────────────────────────────────────────────────────────
set(GAME_SOURCES
    main.cpp
    seg1.cpp
    seg2.cpp
    seg4.cpp
    seg5.cpp
    seg7.cpp
    seg8.cpp
)

add_executable(OperationIntercept ${GAME_SOURCES})

target_include_directories(OperationIntercept PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${SDL2_INCLUDE_DIRS}
)

target_link_libraries(OperationIntercept PRIVATE
    SDL2::SDL2
    SDL2::SDL2main
    Pomme
)

# ── Windows-specific ──────────────────────────────────────────────────────────
if(WIN32)
    # Use WinMain on Windows
    set_target_properties(OperationIntercept PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# ── Assets ───────────────────────────────────────────────────────────────────
# Copy assets next to the executable
add_custom_command(TARGET OperationIntercept POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/../assets $<TARGET_FILE_DIR:OperationIntercept>/assets
    COMMENT "Copying game assets"
)
"""
    path = os.path.join(src_dir, 'CMakeLists.txt')
    with open(path, 'w') as f:
        f.write(content)
    return path


def generate_globals_h(src_dir: str, below_a5: int, above_a5: int, jt_offset: int):
    """Generate the A5 World global struct."""
    content = f"""\
#pragma once
// =============================================================================
// globals.h — Operation Intercept A5 World (Mac global variable area)
//
// On Classic Mac, A5 points to a fixed memory region:
//   - BELOW A5: global variables ({below_a5} bytes)
//   - ABOVE A5: jump table (offset +{jt_offset}, size depends on segment count)
//
// In our static recompilation:
//   - All Mac globals are members of this struct
//   - A5-relative offsets (e.g. -0x1A(A5)) map to fields in this struct
//   - The jump table is replaced by direct C++ function calls
//
// TODO: As global variable usage is traced from the disassembly, replace
//       the raw byte array with named typed fields.
// =============================================================================
#include <cstdint>
#include <array>

// Raw A5 world — {below_a5} bytes of Mac global variable space.
// Replace raw bytes with named fields as the disassembly is understood.
struct A5World {{
    // ── Raw global storage (to be refactored into named fields) ────────────
    // Organized as a byte array for now; byte offset N below A5 is at index N-1.
    // Access: g.raw[abs(negative_a5_offset) - 1]
    std::array<uint8_t, {below_a5}> raw{{}};

    // ── Helpers (big-endian read/write, matching Mac byte order) ───────────
    uint16_t read16(int a5_offset) const {{
        // a5_offset is negative for globals (below A5)
        int idx = -a5_offset - 2;
        if (idx < 0 || idx + 1 >= (int)raw.size()) return 0;
        return (uint16_t(raw[idx]) << 8) | raw[idx + 1];
    }}
    uint32_t read32(int a5_offset) const {{
        int idx = -a5_offset - 4;
        if (idx < 0 || idx + 3 >= (int)raw.size()) return 0;
        return (uint32_t(raw[idx]) << 24) | (uint32_t(raw[idx+1]) << 16) |
               (uint32_t(raw[idx+2]) << 8)  | raw[idx+3];
    }}
    void write16(int a5_offset, uint16_t val) {{
        int idx = -a5_offset - 2;
        if (idx < 0 || idx + 1 >= (int)raw.size()) return;
        raw[idx]   = (val >> 8) & 0xFF;
        raw[idx+1] = val & 0xFF;
    }}
    void write32(int a5_offset, uint32_t val) {{
        int idx = -a5_offset - 4;
        if (idx < 0 || idx + 3 >= (int)raw.size()) return;
        raw[idx]   = (val >> 24) & 0xFF;
        raw[idx+1] = (val >> 16) & 0xFF;
        raw[idx+2] = (val >>  8) & 0xFF;
        raw[idx+3] =  val        & 0xFF;
    }}
}};

// Singleton global state — equivalent to the Mac A5 World
extern A5World g_a5;
"""
    path = os.path.join(src_dir, 'globals.h')
    with open(path, 'w') as f:
        f.write(content)
    return path


def generate_resources_h(src_dir: str):
    """Generate resource ID → asset path mappings."""
    content = """\
#pragma once
// =============================================================================
// resources.h — Mac resource ID → asset file path mapping
//
// Replaces Mac Resource Manager (_GetResource) calls with direct file loads.
// All assets were pre-converted during Phase 1 extraction:
//   - PICT/PIC4/PIC1 → assets/images/ID.name.png
//   - snd            → assets/audio/ID.name.wav
//
// Usage:
//   std::string path = resource_path(ResourceType::PICT, 130);
//   // → "assets/images/130.4-bitpictures.png"
// =============================================================================
#include <string>
#include <unordered_map>
#include <cstdint>
#include <stdexcept>

enum class ResourceType { PICT, PIC4, PIC1, SND, STR, DATA, UNKNOWN };

// ── Image resources ───────────────────────────────────────────────────────────
// PIC4 = 4-bit color sprites (gameplay sprites, enemies, powerups)
// PIC1 = 1-bit monochrome sprites (same set, B&W)
// PICT = full PICT screens (title, overview, UI backgrounds)
inline const std::unordered_map<int, std::string>& pic4_paths() {
    static const std::unordered_map<int, std::string> m = {
        {128, "assets/images/128.4-bitpictures.png"},
        {129, "assets/images/129.4-bitpictures.png"},
        {130, "assets/images/130.4-bitpictures.png"},
        {131, "assets/images/131.4-bitpictures.png"},
        {132, "assets/images/132.4-bitpictures.png"},
        {133, "assets/images/133.4-bitpictures.png"},
        {134, "assets/images/134.4-bitpictures.png"},
        {135, "assets/images/135.4-bitpictures.png"},
        {136, "assets/images/136.4-bitpictures.png"},
        {137, "assets/images/137.4-bitpictures.png"},
        {138, "assets/images/138.4-bitpictures.png"},
        {139, "assets/images/139.4-bitpictures.png"},
        {140, "assets/images/140.4-bitpictures.png"},
        {141, "assets/images/141.4-bitpictures.png"},
        {142, "assets/images/142.4-bitpictures.png"},
        {143, "assets/images/143.4-bitpictures.png"},
        {144, "assets/images/144.4-bitpictures.png"},
        {145, "assets/images/145.4-bitpictures.png"},
    };
    return m;
}

inline const std::unordered_map<int, std::string>& pic1_paths() {
    static const std::unordered_map<int, std::string> m = {
        {1128, "assets/images/1128.1-bitpictures.png"},
        {1129, "assets/images/1129.1-bitpictures.png"},
        {1130, "assets/images/1130.1-bitpictures.png"},
        {1131, "assets/images/1131.1-bitpictures.png"},
        {1132, "assets/images/1132.1-bitpictures.png"},
        {1133, "assets/images/1133.1-bitpictures.png"},
        {1134, "assets/images/1134.1-bitpictures.png"},
        {1135, "assets/images/1135.1-bitpictures.png"},
        {1136, "assets/images/1136.1-bitpictures.png"},
        {1137, "assets/images/1137.1-bitpictures.png"},
        {1138, "assets/images/1138.1-bitpictures.png"},
        {1139, "assets/images/1139.1-bitpictures.png"},
        {1140, "assets/images/1140.1-bitpictures.png"},
        {1141, "assets/images/1141.1-bitpictures.png"},
        {1142, "assets/images/1142.1-bitpictures.png"},
        {1143, "assets/images/1143.1-bitpictures.png"},
        {1144, "assets/images/1144.1-bitpictures.png"},
        {1145, "assets/images/1145.1-bitpictures.png"},
    };
    return m;
}

// ── Audio resources ───────────────────────────────────────────────────────────
inline const std::unordered_map<int, std::string>& snd_paths() {
    static const std::unordered_map<int, std::string> m = {
        {4096, "assets/audio/4096.enemykill.wav"},
        {4097, "assets/audio/4097.newlevel.wav"},
        {4098, "assets/audio/4098.lowfuel.wav"},
        {4099, "assets/audio/4099.pickup.wav"},
        {4100, "assets/audio/4100.playerkill.wav"},
        {4101, "assets/audio/4101.part1.wav"},
        {4102, "assets/audio/4102.part2.wav"},
        {4103, "assets/audio/4103.part3.wav"},
        {4104, "assets/audio/4104.transition.wav"},
        {4105, "assets/audio/4105.Shieldhit.wav"},
    };
    return m;
}

// ── Lookup helper ─────────────────────────────────────────────────────────────
inline std::string resource_path(ResourceType type, int resID) {
    switch (type) {
        case ResourceType::PIC4: {
            auto& m = pic4_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        case ResourceType::PIC1: {
            auto& m = pic1_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        case ResourceType::SND: {
            auto& m = snd_paths();
            auto it = m.find(resID);
            if (it != m.end()) return it->second;
            break;
        }
        default: break;
    }
    return "";  // Not found — caller should handle gracefully
}
"""
    path = os.path.join(src_dir, 'resources.h')
    with open(path, 'w') as f:
        f.write(content)
    return path


def generate_functions_h(src_dir: str, functions: list, graph: dict) -> str:
    """Generate forward declarations for all JT functions."""
    lines = []
    lines.append("#pragma once")
    lines.append("// =============================================================================")
    lines.append("// functions.h — Forward declarations for all Operation Intercept functions")
    lines.append("//")
    lines.append("// 88 jump-table functions + additional internal functions discovered")
    lines.append("// via disassembly. All functions use C calling convention.")
    lines.append("//")
    lines.append("// Naming: func_jt### = jump table entry ###")
    lines.append("//         func_segN_0xOFFSET = discovered internal function")
    lines.append("// =============================================================================")
    lines.append("")
    lines.append("#include <cstdint>")
    lines.append("")
    lines.append("// ── Jump Table Functions (88 entries) ────────────────────────────────────────")
    lines.append("")

    # JT functions by segment
    seg_funcs: dict[int, list] = {}
    for f in functions:
        seg = f['segment']
        if f['in_jump_table']:
            seg_funcs.setdefault(seg, []).append(f)

    for seg in sorted(seg_funcs.keys()):
        lines.append(f"// CODE {seg}")
        for f in sorted(seg_funcs[seg], key=lambda x: x.get('jt_index', 999)):
            jt = f['jt_index']
            name = func_name(jt)
            # Find graph node for trap hints
            trap_hint = ""
            for gkey, gval in graph.items():
                if gval['segment'] == seg and gval['start_offset'] == f['start_offset']:
                    traps = gval.get('traps_used', [])
                    if traps:
                        trap_hint = f"  // {', '.join(traps[:3])}"
                    break
            lines.append(f"void {name}();{trap_hint}")
        lines.append("")

    lines.append("// ── Internal Functions (discovered via BSR/LINK analysis) ─────────────────")
    lines.append("")
    for f in sorted(functions, key=lambda x: (x['segment'], x['start_offset'])):
        if not f['in_jump_table']:
            seg = f['segment']
            start = f['start_offset']
            name = f"func_seg{seg}_0x{start:04X}"
            lines.append(f"void {name}();")
    lines.append("")

    return "\n".join(lines)


def generate_segment_cpp(src_dir: str, seg_num: int, functions: list, graph: dict) -> str:
    """Generate a .cpp stub file for one CODE segment."""
    seg_funcs = [f for f in functions if f['segment'] == seg_num]
    seg_funcs.sort(key=lambda f: f['start_offset'])

    lines = []
    lines.append(f"// seg{seg_num}.cpp — CODE {seg_num} stub implementations")
    lines.append(f"// Operation Intercept static recompilation")
    lines.append(f"//")
    lines.append(f"// {len(seg_funcs)} functions ({sum(f['size_bytes'] for f in seg_funcs)} bytes of original 68k code)")
    lines.append(f"// TODO: Replace each stub with the translated C++ implementation.")
    lines.append(f"//       Refer to disassembly/annotated/CODE_{seg_num}.asm for the original code.")
    lines.append(f"")
    lines.append(f"#include \"functions.h\"")
    lines.append(f"#include \"globals.h\"")
    lines.append(f"#include \"resources.h\"")
    lines.append(f"")
    lines.append(f"// Mac Toolbox shims via Pomme")
    lines.append(f"#include <Pomme.h>")
    lines.append(f"")

    for f in seg_funcs:
        seg = f['segment']
        start = f['start_offset']
        size = f['size_bytes']
        jt = f.get('jt_index')

        if jt is not None:
            fname = func_name(jt)
        else:
            fname = f"func_seg{seg}_0x{start:04X}"

        # Build comment header
        lines.append(f"// {'─' * 70}")
        if jt is not None:
            lines.append(f"// JT#{jt} | CODE {seg} offset 0x{start:04X} | {size} bytes")
        else:
            lines.append(f"// [internal] CODE {seg} offset 0x{start:04X} | {size} bytes | {f['discovered_by']}")

        # Find graph node for annotation
        for gkey, gval in graph.items():
            if gval['segment'] == seg and gval['start_offset'] == start:
                traps = gval.get('traps_used', [])
                calls = gval.get('calls_made', [])
                callers = gval.get('called_by', [])
                if traps:
                    lines.append(f"// Toolbox: {', '.join(traps)}")
                if calls:
                    targets = [c['to'] for c in calls[:5]]
                    lines.append(f"// Calls:   {', '.join(targets)}")
                if callers:
                    refs = [c['from'] for c in callers[:4]]
                    lines.append(f"// Used by: {', '.join(refs)}")
                break

        lines.append(f"void {fname}() {{")
        lines.append(f"    // TODO: Translate from disassembly/annotated/CODE_{seg_num}.asm")
        lines.append(f"    // Original offset: 0x{start:04X}, size: {size} bytes")
        lines.append(f"}}")
        lines.append(f"")

    return "\n".join(lines)


def generate_main_cpp(src_dir: str):
    content = """\
// main.cpp — Operation Intercept entry point
//
// Static recompilation of Operation Intercept (Mac System 6/7 shooter)
// Original platform: 68000 Macintosh
// Target: Windows x86-64 via SDL2 + Pomme
//
// Startup sequence mirrors the original Mac launcher:
//   1. Initialize SDL2 (display, audio, input)
//   2. Initialize Pomme (Mac Toolbox shims)
//   3. Call func_jt000 (CODE 1, the Mac application entry point)
//      - func_jt000 calls _InitGraf, loads resources, enters event loop

#include <SDL.h>
#include <Pomme.h>
#include <cstdio>
#include <cstdlib>

#include "functions.h"
#include "globals.h"

// Singleton A5 World (Mac global variable area)
A5World g_a5{};

int main(int argc, char* argv[]) {
    // ── SDL2 initialization ────────────────────────────────────────────────
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\\n", SDL_GetError());
        return 1;
    }

    // ── Pomme initialization ───────────────────────────────────────────────
    // Pomme provides Mac Toolbox API shims (QuickDraw, Sound Manager, etc.)
    // TODO: Configure Pomme with correct window dimensions
    // Original game resolution: 512x342 (Mac Classic) or 640x480 (Mac II)
    Pomme::Init();

    // ── Enter game (Mac application entry point) ───────────────────────────
    // func_jt000 is CODE 1, entry 0 — the Mac application startup function.
    // It calls _InitGraf, loads 'ZERO'/'DATA' resources, then the event loop.
    func_jt000();

    // ── Cleanup ────────────────────────────────────────────────────────────
    Pomme::Shutdown();
    SDL_Quit();
    return 0;
}
"""
    path = os.path.join(src_dir, 'main.cpp')
    with open(path, 'w') as f:
        f.write(content)
    return path


def main():
    parser = argparse.ArgumentParser(description="Generate C++ recompilation scaffold")
    parser.add_argument('--functions', default='disassembly/functions.json')
    parser.add_argument('--call-graph', default='disassembly/call_graph.json')
    parser.add_argument('--jump-table', default='resources/code/CODE_0_jumptable.json')
    parser.add_argument('--out-dir', default='src')
    args = parser.parse_args()

    functions = load_json(args.functions)
    cg_data = load_json(args.call_graph)
    graph = cg_data['functions']
    jt_data = load_json(args.jump_table)
    jt_header = jt_data['header']

    os.makedirs(args.out_dir, exist_ok=True)

    # CMakeLists.txt
    p = generate_cmake(args.out_dir)
    print(f"  {p}")

    # globals.h
    p = generate_globals_h(args.out_dir, jt_header['below_a5'],
                           jt_header['above_a5'], jt_header['jt_offset'])
    print(f"  {p}")

    # resources.h
    p = generate_resources_h(args.out_dir)
    print(f"  {p}")

    # functions.h
    content = generate_functions_h(args.out_dir, functions, graph)
    p = os.path.join(args.out_dir, 'functions.h')
    with open(p, 'w') as f:
        f.write(content)
    print(f"  {p}")

    # main.cpp
    p = generate_main_cpp(args.out_dir)
    print(f"  {p}")

    # Per-segment stubs
    for seg_num in SEGMENTS:
        seg_funcs = [f for f in functions if f['segment'] == seg_num]
        if not seg_funcs:
            continue
        content = generate_segment_cpp(args.out_dir, seg_num, functions, graph)
        p = os.path.join(args.out_dir, f"seg{seg_num}.cpp")
        with open(p, 'w') as f:
            f.write(content)
        jt_count = sum(1 for f in seg_funcs if f['in_jump_table'])
        print(f"  {p}  ({jt_count} JT + {len(seg_funcs)-jt_count} internal stubs)")

    print(f"\nScaffold generated in {args.out_dir}/")
    print(f"  Total stub functions: {len(functions)}")
    print(f"  Jump table entries:   {sum(1 for f in functions if f['in_jump_table'])}")
    print(f"  Internal functions:   {sum(1 for f in functions if not f['in_jump_table'])}")
    print(f"\nNext steps:")
    print(f"  1. Install Pomme: git clone https://github.com/jorio/Pomme")
    print(f"  2. cmake -S src -B build -DPOMME_DIR=<path/to/Pomme>")
    print(f"  3. Start translating stubs from disassembly/annotated/CODE_N.asm")


if __name__ == '__main__':
    main()
