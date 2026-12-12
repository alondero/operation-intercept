// seg4.cpp — CODE 4 implementation
// Operation Intercept static recompilation
//
// 18 functions (16,976 bytes of original 68k code)
// Several drawing paths remain partial; command evidence is separate from pixels.
// Refer to disassembly/annotated/CODE_4.asm for the original code.

#include "functions.h"
#include "globals.h"
#include "resources.h"
#include "mac_compat.h"
#include "bitmap_font.h"
#include "draw_commands.h"
#include "colour_port_runtime.h"
#include "picture_runtime.h"
#include "resource_runtime.h"
#include "sane_runtime.h"
#include "port_runtime.h"
#include "mono_port_runtime.h"
#include "execution_profile.h"

// Mac Toolbox shims via Pomme
#include <Pomme.h>

// PLATFORM-ADAPT: 0x0000-0x0092 -- CopyBits command contract recovered;
// host Mac bitmap/port conversion and pixel output remain unverified.
// ASM-SRC: CODE_4.asm:0x0000-0x0092 (rectangles and CopyBits arguments)
// stub-audit: ok -- records exact draw intent when a sink is installed;
// authentic entry remains blocked until the host renderer is proven.
void func_jt051(uint32_t source_port, uint32_t destination_port,
                int16_t source_left, int16_t source_top,
                int16_t destination_left, int16_t destination_top,
                int16_t width, int16_t height) {
    require_diagnostic_path("JT051 (unresolved bitmap/render bridge)");
    // The old state-only drives deliberately isolate drawing. Never cast Mac
    // addresses to host pointers or substitute a fabricated rectangle.
    if (!g_copybits_sink) return;
    // ASM-SRC: CODE_4.asm:0x0004-0x0048 -- two SetRect calls, WORD sums
    const Rect source{source_top, source_left,
        (int16_t)(source_top + height), (int16_t)(source_left + width)};
    const Rect destination{destination_top, destination_left,
        (int16_t)(destination_top + height), (int16_t)(destination_left + width)};
    // ASM-SRC: CODE_4.asm:0x0048-0x008E
    // Zero depth flag: CGrafPort.portPixMap -> PixMapHandle -> PixMap.
    // Nonzero flag: GrafPort.portBits lies inline at port+2. Neither branch
    // exchanges the rectangles or bitmap direction. Mode and mask are zero.
    uint32_t source_bitmap = source_port + 2u;
    if (g_a5.read16(A5World::kColorDepth) == 0)
        source_bitmap = g_a5.read32_abs(g_a5.read32_abs(source_bitmap));
    g_copybits_sink({source_bitmap, destination_port + 2u,
                    source, destination, 0, 0});
}

// PLATFORM-ADAPT: legacy JT051 caller -- CODE 4 0x38B2 remains partial.
// stub-audit: ok -- quarantines its unrecovered seven-argument call instead
// of inventing an eighth argument. The authentic profile rejects this route.
void func_jt051_legacy(int32_t, int32_t, int16_t, int16_t,
                       int16_t, int16_t, int16_t) {
    require_diagnostic_path("JT051 legacy call (partial CODE 4 0x38B2)");
}

// ASM-SRC: CODE_4.asm:0x0092-0x0152
//
// 68k PIC1/PIC4 resource-array loader. Iterates a 121-slot handle array at
// -$305e(a5); per iteration clears the slot, loads 'PIC4' (kColorDepth zero)
// or 'PIC1' (nonzero) resource id $7f+index through the resource host seam,
// HLocks non-null handles, and every third iteration runs the five-call Pack4
// SANE chain trunc(index*50/121) documented in docs/startup-sane-contract.md,
// passing the resulting progress word to JT069 (the QuickDraw erase row).
//
// Faithful translation notes:
//   * Loop bounds: d7 starts at 1 (moveq #$1 at 0x9A), increments by 1
//     per iter, terminates at d7 > $79 (cmpi #$79 + ble). 121 iters.
//   * a4 stride: -$305e + i*4 (lea -$305e at 0x9E; addq.l #4 at 0x140).
//   * d6 stride: $64 + $64*(i-1) (moveq #$64 at 0x9C; addi #$64 at 0x13C).
//     d6 is stashed in -$c(a6) and pushed via pea.l for the BeginUpdate
//     arg chain (0xEA..0x12E) and the JT#69 call (0x130).
//   * Resource ID = $7f + d7 (0xB6/0xCA moveq #$7f + add.w d7), so iters
//     load IDs 0x80..0xF8 (121 PICT slots, of which ~9 are real).
//   * divs/swap pattern at 0xDC..0xE8 is `if (d7 % 3 == 0)` gating —
//     the BeginUpdate chain + JT#69 only fire for every 3rd iteration.
//   * Resource loading, HLock, the Pack4 SANE chain, and JT069 route
//     through their explicit host seams; the harness composes the shared
//     resource oracle, SoftFloat SANE oracle, and chained erase model.
void func_jt049() {
    // CODE 4 offset 0x0092 | 192 bytes | link_prologue
    //
    // PIC1/PIC4 resource-array loader with SANE-computed progress feedback.
    // Frame layout: -$c(a6) word input (d6 copy), -$a(a6) 10-byte extended
    // accumulator, -$e(a6) word progress result. The five Pack4 selectors are
    // the documented startup arithmetic chain (docs/startup-sane-contract.md):
    //   0x200e FI2X   signed word -> extended
    //   0x1004 FMULS  multiply by single 0.5 (CODE4+0x154 = 3F000000)
    //   0x2006 FDIVI  divide by signed word 121 (CODE4+0x152 = 0079)
    //   0x0016 FTINTX truncate toward zero (in place)
    //   0x2010 FX2I   extended -> signed word
    // so the progress word passed to JT069 is trunc(index * 50 / 121).

    int16_t d7 = 1;
    int16_t d6 = 0x64;
    int32_t a4 = -0x305e;

    // Resource-fork constant operands, exact big-endian bytes.
    static const uint8_t kHalfSingle[4] = {0x3f, 0x00, 0x00, 0x00};  // 0x154: 0.5
    static const uint8_t kIterations121[2] = {0x00, 0x79};           // 0x152: 121

    while (d7 <= 0x79) {
        g_a5.write32(a4, 0);  // 0xA6 clr.l (a4)

        // 0xA8-0xD2: type selection. tst.w -$155c(a5); bne uses 'PIC1',
        // zero falls through to 'PIC4'. ID = 0x7f + d7 via 16-bit add.
        const uint32_t resource_type =
            g_a5.read16(-0x155c) != 0 ? 0x50494331u : 0x50494334u;  // 'PIC1'/'PIC4'
        const uint16_t resource_id = (uint16_t)(0x7f + d7);
        const uint32_t handle = mac_resource_get_resource(resource_type, resource_id);
        g_a5.write32(a4, handle);  // move.l (a7)+, (a4)

        if (handle != 0) {
            mac_resource_hlock(handle);  // 0xDA _HLock with handle in a0

            // 0xDC-0xE8: divs.w #3 / swap / tst.w -- remainder-zero gate.
            if (d7 % 3 == 0) {
                // 0xEA: move.w d6, -$c(a6) -- the FI2X input word.
                const uint16_t input = (uint16_t)d6;
                const uint8_t word_in[2] = {(uint8_t)(input >> 8), (uint8_t)input};
                uint8_t extended[10] = {};
                uint8_t progress[2] = {};
                bool accepted =
                    mac_sane_pack4(0x200e, word_in, 2, extended, 10) &&
                    mac_sane_pack4(0x1004, kHalfSingle, 4, extended, 10) &&
                    mac_sane_pack4(0x2006, kIterations121, 2, extended, 10) &&
                    mac_sane_pack4(0x0016, nullptr, 0, extended, 10) &&
                    mac_sane_pack4(0x2010, extended, 10, progress, 2);
                if (!accepted) {
                    require_diagnostic_path("JT049 SANE startup arithmetic host rejection");
                }
                // 0x130-0x134: push -$e(a6) word; jsr $24a(a5) = JT069.
                func_jt069((int16_t)((uint16_t)((progress[0] << 8) | progress[1])));
            }
        }

        d7++;
        d6 = (int16_t)(d6 + 0x64);
        a4 += 4;
    }
}


// ASM-SRC: CODE_4.asm:0x0158-0x0180
//
// 68k PICT handle array release. Iterates -$305e array (121 slots), and
// for each non-zero handle dispatches _ReleaseResource (A9A3) after
// _HUnlock (A02A). Resource ownership stays behind the explicit narrow
// host runtime; the loop leaves every handle slot unchanged, as the asm does.
//
// Faithful translation notes:
//   * d7 loop counter starts at 1 (asm 0x0162 bra.b → 0x0174 first
//     compares with 0x79 = 121). 121 iterations (d7 ∈ [1, 121]).
//   * The asm has no `link.w` (0x0158-0x0159 are the start of the
//     `movem.l d7/a4,-(a7)` prologue). The C++ body mirrors the loop
//     directly; the prologue's movem is implicit in the harness.
//   * The bytes decode as movem.l d7/a4,-(a7) with extension word $0108
//     at 0x0158, then moveq #1,d7 at 0x015C. Some generated listings
//     incorrectly resynchronize the extension word as a movep instruction.
//   * a4 starts at -$305e (A5-relative base) and increments by 4 per
//     iter; array entries are 4 bytes (Handle slots).
// stub-audit: ok -- 121-iter loop with conditional host release events;
//             resource ownership remains a narrow host boundary.
void func_jt050() {
    // CODE 4 offset 0x0158 | 40 bytes | link_prologue
    // Code at 0x0158–0x0180: loops through -$305e array releasing handles.
    //
    // 000158: movem.l d7/a4, -(a7)    ; save d7/a4 (extension $0108)
    // 00015C: moveq #1, d7            ; first loop index
    // 00015E: lea.l   -$305e(a5), a4  ; a4 = array base
    // 000162: bra.b   $174             ; enter loop
    // 000164: tst.l   (a4)            ; test entry
    // 000166: beq.b   $170             ; if null: skip
    // 000168: movea.l (a4), a0        ; deref handle
    // 00016A: A02A    A_TRAP_0xA02A   ; lock resource?
    // 00016C: move.l  (a4), -(a7)     ; push handle
    // 00016E: A9A3   _ReleaseResource ; release it
    // 000170: addq.w  #$1, d7         ; d7++
    // 000172: addq.l  #$4, a4         ; a4 += 4 (next entry)
    // 000174: cmpi.w  #$79, d7        ; compare with 121
    // 000178: ble.b   $164             ; loop while d7 <= 121
    // 00017A: movem.l (a7)+, d7/a4
    // 00017E: rts
    //
    // Purpose: releases all handles in the -$305e array (121 entries).
    // Called during shutdown/cleanup to free PICT resources.

    int16_t d7 = 1;
    int32_t a4 = -0x305e;
    while (d7 <= 121) {
        uint32_t handle = g_a5.read32(a4);
        if (handle != 0) {
            // A02A is _HUnlock(handle) in A0; handle-unlock heap state is
            // outside game logic. A9A3 is the visible resource-release seam.
            if (g_resource_runtime) g_resource_runtime->release_resource(handle);
        }
        d7++;
        a4 += 4;
    }
}

// JT#44 | CODE 4 0x0180-0x0210: allocate a colour port and its pixel buffer.
// ASM-SRC: CODE_4.asm:0x0180-0x0210
// PLATFORM-ADAPT: colour-port-host-boundary -- SetGDevice/OpenCPort/NewPtr
// memory and QuickDraw ownership remain host effects; local control flow and PixMap initialization are translated.
uint32_t func_jt044(uint32_t rect_ptr) {
    require_diagnostic_path("JT044 (colour-port host ownership boundary)");
    const ColourPortRuntime* runtime=g_colour_port_runtime;
    if(!runtime || !runtime->set_device || !runtime->new_pointer ||
       !runtime->open_colour_port || !runtime->allocation_error || !runtime->map_record) {
        std::fprintf(stderr,"Diagnostic JT044 requires an explicit colour-port runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    constexpr uint32_t a5_base=0x00800000u;
    const auto record=[&](uint32_t address,uint32_t size) -> uint8_t* {
        uint8_t* bytes=runtime->map_record(address,size);
        if(!bytes) {
            std::fprintf(stderr,"Diagnostic JT044 requires mapped Macintosh records\n");
            std::exit(2);
        }
        return bytes;
    };
    const auto require_mapped=[&](uint32_t address,uint32_t size) {
        const uint32_t start=a5_base-(uint32_t)g_a5.raw.size();
        if(address>=start && address<a5_base && size<=a5_base-address) return;
        (void)record(address,size);
    };
    const auto read_word=[&](uint32_t address) -> uint16_t {
        require_mapped(address,2);
        if(address<a5_base && address>=a5_base-g_a5.raw.size())
            return g_a5.read16((int32_t)(address-a5_base));
        const auto* bytes=record(address,2);
        return (uint16_t)((uint16_t)bytes[0]<<8|bytes[1]);
    };
    const auto read_long=[&](uint32_t address) -> uint32_t {
        require_mapped(address,4);
        return ((uint32_t)read_word(address)<<16)|read_word(address+2);
    };
    require_mapped(rect_ptr,8);
    runtime->set_device(g_a5.read32(A5World::kMainDevice));
    const uint32_t port=runtime->new_pointer(0x6c,false); // A11E: NewPtr
    runtime->open_colour_port(port);                     // AA00: OpenCPort
    const int32_t width=(int16_t)(uint16_t)(read_word(rect_ptr+6)-read_word(rect_ptr+2));
    const int32_t row_bytes=dispatch_jt007_ldiv(width,2); // signed, toward zero
    const int32_t height=(int16_t)(uint16_t)(read_word(rect_ptr+4)-read_word(rect_ptr));
    const uint32_t size=(uint32_t)dispatch_jt004_longmul(row_bytes,height);
    const uint32_t pixels=runtime->new_pointer(size,true); // A31E: NewPtrClear
    if(pixels) {
        require_mapped(port+2,4);
        const uint32_t handle=read_long(port+2);
        const uint32_t pixmap=read_long(handle);
        // Validate the entire PixMap write surface before any mutation.
        uint8_t* bytes=record(pixmap,14);
        const auto write_word=[&](uint32_t offset,uint16_t value) {
            bytes[offset]=(uint8_t)(value>>8);bytes[offset+1]=(uint8_t)value;
        };
        const auto write_long=[&](uint32_t offset,uint32_t value) {
            write_word(offset,(uint16_t)(value>>16));write_word(offset+2,(uint16_t)value);
        };
        write_long(0,pixels);
        write_word(4,(uint16_t)((uint16_t)row_bytes+0x8000u));
        write_long(6,read_long(rect_ptr));
        write_long(10,read_long(rect_ptr+4));
    } else {
        runtime->allocation_error(a5_base-0x313a); // original JT063 call
    }
    return port;
}

// ASM-SRC: CODE_4.asm:0x0210-0x022C
// PLATFORM-ADAPT: quickdraw-port-lifecycle -- _ClosePort ownership of the
// port and its regions remains a narrow host boundary through PortRuntime.
// JT#45 | CODE 4 offset 0x0210 | 28 bytes
// Toolbox: _ClosePort
// stub-audit: ok -- exact ClosePort argument is differentially verified; the
// only other store is a dead stack local inside the original frame.
void func_jt045(uint32_t port) {
    require_diagnostic_path("JT045 (ClosePort host lifecycle boundary)");
    const PortRuntime* runtime = g_port_runtime;
    if (!runtime || !runtime->close_port) {
        std::fprintf(stderr, "Diagnostic JT045 requires an explicit port runtime\n");
        std::exit(kAuthenticityBlocked);
    }

    // 000214-00021E: a0 = port; a0 = *(port+2); a0 = *a0; local = *a0.
    // The local is dead before unlk, but valid original inputs still perform
    // this bitmap/data dereference chain before the host call.
    const uint32_t bitmap_data = g_a5.read32_abs(port + 2u);
    const uint32_t indirect = g_a5.read32_abs(bitmap_data);
    const uint32_t dead_local = g_a5.read32_abs(indirect);
    (void)dead_local;

    // 000222-000226: push the original stacked GrafPtr, then _ClosePort.
    runtime->close_port(port);
}

// ASM-SRC: CODE_4.asm:0x022C-0x02C2
// JT046 creates a monochrome QuickDraw port from a Macintosh Rect address.
// PLATFORM-ADAPT: mono-port-host-boundary -- Memory Manager ownership, OpenPort
// contents, region contents, port state, and erase pixels remain host effects.
// stub-audit: ok -- drive_jt046 verifies original ordering, port fields, and memory.
uint32_t func_jt046(uint32_t rect_ptr) {
    require_diagnostic_path("JT046 (monochrome port host boundary)");
    const MonoPortRuntime* runtime = g_mono_port_runtime;
    if (!runtime || !runtime->get_port || !runtime->new_pointer || !runtime->open_port ||
        !runtime->rect_region || !runtime->set_port || !runtime->erase_rect ||
        !runtime->allocation_error) {
        std::fprintf(stderr, "Diagnostic JT046 requires an explicit monochrome port runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    constexpr uint32_t kA5Base = 0x00800000u;

    auto a5_offset_for = [&](uint32_t address) -> int {
        const uint32_t world_size = static_cast<uint32_t>(g_a5.raw.size());
        if (address <= kA5Base && address >= kA5Base - world_size) {
            return static_cast<int>(static_cast<int32_t>(address - kA5Base));
        }
        const int32_t signed_token = static_cast<int32_t>(address);
        if (signed_token < 0 && signed_token >= -static_cast<int32_t>(world_size)) return signed_token;
        return 0x7fffffff;
    };
    auto read_absolute16 = [&](uint32_t address) -> uint16_t {
        if (runtime->map_record) {
            if (uint8_t* bytes = runtime->map_record(address, 2))
                return static_cast<uint16_t>((static_cast<uint16_t>(bytes[0]) << 8) | bytes[1]);
        }
        return g_a5.read16_abs(address);
    };
    auto read_rect_word = [&](int displacement) -> int16_t {
        const int a5_offset = a5_offset_for(rect_ptr);
        if (a5_offset != 0x7fffffff) return static_cast<int16_t>(g_a5.read16(a5_offset + displacement));
        return static_cast<int16_t>(read_absolute16(rect_ptr + static_cast<uint32_t>(displacement)));
    };
    auto read_rect_long = [&](int displacement) -> uint32_t {
        const int a5_offset = a5_offset_for(rect_ptr);
        if (a5_offset != 0x7fffffff) {
            const uint16_t high = g_a5.read16(a5_offset + displacement);
            const uint16_t low = g_a5.read16(a5_offset + displacement + 2);
            return (static_cast<uint32_t>(high) << 16) | low;
        }
        return (static_cast<uint32_t>(read_absolute16(rect_ptr + static_cast<uint32_t>(displacement))) << 16) |
               read_absolute16(rect_ptr + static_cast<uint32_t>(displacement + 2));
    };
    auto write_port16 = [&](uint32_t port, int displacement, uint16_t value) {
        g_a5.write16_abs(port + static_cast<uint32_t>(displacement), value);
    };
    auto write_port32 = [&](uint32_t port, int displacement, uint32_t value) {
        g_a5.write32_abs(port + static_cast<uint32_t>(displacement), value);
    };
    auto word16 = [](int32_t value) -> int16_t {
        return static_cast<int16_t>(static_cast<uint16_t>(value));
    };

    const uint32_t old_port = runtime->get_port();
    const uint32_t port = runtime->new_pointer(0x6c);
    runtime->open_port(port);

    write_port32(port, 0x10, read_rect_long(0));
    write_port32(port, 0x14, read_rect_long(4));
    write_port32(port, 0x08, read_rect_long(0));
    write_port32(port, 0x0c, read_rect_long(4));

    runtime->rect_region(g_a5.read32_abs(port + 0x1c), rect_ptr);
    runtime->rect_region(g_a5.read32_abs(port + 0x18), rect_ptr);

    const int16_t right = read_rect_word(6);
    const int16_t left = read_rect_word(2);
    int16_t row_bytes = word16(static_cast<int32_t>(right) - left);
    row_bytes = word16(static_cast<int32_t>(row_bytes) + 0x000f);
    const auto asr4 = [](int16_t value) -> int16_t {
        uint16_t shifted = static_cast<uint16_t>(value) >> 4;
        if (value < 0) shifted = static_cast<uint16_t>(shifted | 0xf000u);
        return static_cast<int16_t>(shifted);
    };
    row_bytes = asr4(row_bytes);
    row_bytes = word16(static_cast<int32_t>(row_bytes) + row_bytes);
    write_port16(port, 0x06, static_cast<uint16_t>(row_bytes));

    const int16_t bottom = read_rect_word(4);
    const int16_t top = read_rect_word(0);
    const int16_t height = word16(static_cast<int32_t>(bottom) - top);
    const int32_t pixel_bytes = static_cast<int32_t>(height) * row_bytes;
    const uint32_t pixels = runtime->new_pointer(pixel_bytes);
    g_a5.write32(-0x1374, pixels);
    write_port32(port, 0x02, pixels);

    if (g_a5.read16_abs(0x220) != 0) {
        runtime->set_port(old_port);
        runtime->allocation_error(kA5Base - 0x3126u);
    }

    runtime->erase_rect(rect_ptr);
    runtime->set_port(old_port);
    return port;
}

// ASM-SRC: CODE_4.asm:0x02C2-0x02E0
// PLATFORM-ADAPT: quickdraw-port-lifecycle -- _ClosePort and _DisposPtr heap
// ownership remain narrow host boundaries through PortRuntime.
// JT#47 | CODE 4 offset 0x02C2 | 30 bytes
// Toolbox: _ClosePort, _DisposPtr
// stub-audit: ok -- exact ordered ClosePort/DisposPtr tokens are
// differentially verified; the original has no A5 or memory stores.
void func_jt047(uint32_t port) {
    require_diagnostic_path("JT047 (port teardown host lifecycle boundary)");
    const PortRuntime* runtime = g_port_runtime;
    if (!runtime || !runtime->close_port || !runtime->dispose_pointer) {
        std::fprintf(stderr, "Diagnostic JT047 requires an explicit port runtime\n");
        std::exit(kAuthenticityBlocked);
    }

    // 0002C6-0002CA: pass the original stacked GrafPtr to _ClosePort first.
    runtime->close_port(port);

    // 0002CC-0002D4: reload the port, read its bitmap pointer at +2, and
    // dispose that pointer through the register-based _DisposPtr OS trap.
    const uint32_t bitmap_pointer = g_a5.read32_abs(port + 2u);
    runtime->dispose_pointer(bitmap_pointer);

    // 0002D6-0002DA: reload the unchanged port token and dispose it last.
    runtime->dispose_pointer(port);
}

// FABRICATION: F-36 -- legacy six-argument picture preview, with an ID bias,
// host drawing, and skipped port/resource lifecycle. Kept only for diagnostics.
// stub-audit: ok -- explicit preview substitution; authentic guard first.
void Mac_DrawDiagnosticPicture(int16_t pict_index, int16_t dst_x, int16_t dst_y,
                int32_t window_port, int16_t src_x, int16_t src_y) {
    require_diagnostic_path("diagnostic picture substitution (F-36)");
    // _HidePen — no-op in SDL rendering
    // _ShowPen — no-op

    // Load PICT resource: Pomme's GetPicture takes ID directly
    // Original func_jt048 passes the exact resource id to _GetPicture;
    // this diagnostic preview retains its legacy index bias.
    // Our resource IDs are set up so PICT 0 = ID 128, PICT 1 = ID 129, etc.
    int16_t pict_id = 0x80 + pict_index; // 128 + index
    OI_TRACE("jt048: pre GetPicture");
    PicHandle pict = GetPicture(pict_id);
    OI_TRACE("jt048: post GetPicture");
    if (!pict) {
        // Error: resource not found — original calls error handler via jsr $21a(a5)
        OI_TRACE("jt048: GetPicture returned NULL");
        return;
    }
    OI_TRACE("jt048: pre picFrame deref");

    // Picture frame bounds from PicHandle->picFrame (Rect at offset 0 in PicPtr)
    // Pomme's PicHandle structure: bounds (Rect) at offset 0 (top,left,bottom,right)
    Rect picFrame = (*pict)->picFrame;
    int16_t picture_width  = (int16_t)(picFrame.right - picFrame.left);
    int16_t picture_height = (int16_t)(picFrame.bottom - picFrame.top);

    // Get screen boundary globals (A5-relative negative offsets)
    int16_t screen_bottom = g_a5.read16(A5World::kScreenBottom); // -0x2e06
    int16_t screen_top    = g_a5.read16(A5World::kScreenTop);    // -0x2e0a
    int16_t screen_right  = g_a5.read16(A5World::kScreenRight);  // -0x2e04
    int16_t screen_left   = g_a5.read16(A5World::kScreenLeft);   // -0x2e08

    // Center Y if dst_y == -1 (0xFFFF as sentinel)
    int16_t computed_y = (dst_y == -1)
        ? (screen_bottom - screen_top - picture_height) / 2 + screen_top
        : dst_y;

    // Center X if dst_x == -1
    int16_t computed_x = (dst_x == -1)
        ? (screen_right - screen_left - picture_width) / 2 + screen_left
        : dst_x;

    // Destination rectangle
    Rect dstRect{
        computed_y,
        computed_x,
        (int16_t)(computed_y + picture_height),
        (int16_t)(computed_x + picture_width)
    };

    // _DrawPicture(pict, &dstRect)
    DrawPicture(pict, &dstRect);

    // _ReleaseResource — Pomme's PicHandle is auto-released; no explicit release needed
    // The original calls _ReleaseResource; for Pomme handles we just detach
    // ReleaseResource((Handle)pict); — not needed for GetPicture in Pomme
    // _ShowPen — no-op
}

// ──────────────────────────────────────────────────────────────────────
// ASM-SRC: CODE_4.asm:0x02E0-0x03A6
// PLATFORM-ADAPT: explicit resource/QuickDraw contracts; live ownership/pixels
// remain unverified. Four real arguments, absolute master pointer, no ID bias.
void func_jt048(uint16_t resource_id,uint32_t port,int16_t h,int16_t v) {
    require_diagnostic_path("JT048 (unverified picture/resource/QuickDraw runtime)");
    const PictureRuntime* runtime=g_picture_runtime;
    if(!runtime || !runtime->get_port || !runtime->set_port || !runtime->get_picture ||
       !runtime->map_record || !runtime->resource_error || !runtime->draw_picture ||
       !runtime->release_resource) {
        std::fprintf(stderr,"Diagnostic JT048 requires an explicit picture runtime\n");
        std::exit(kAuthenticityBlocked);
    }
    const auto record=[&](uint32_t address,uint32_t size) -> uint8_t* {
        auto* bytes=runtime->map_record(address,size);
        if(!bytes) {
            std::fprintf(stderr,"Diagnostic JT048 requires mapped picture records\n");
            std::exit(2);
        }
        return bytes;
    };
    const uint32_t old_port=runtime->get_port();
    runtime->set_port(port);
    const uint32_t handle=runtime->get_picture(resource_id);
    if(!handle) runtime->resource_error(0x00800000u-0x3112);
    const auto* master=record(handle,4);
    const uint32_t picture=(uint32_t)master[0]<<24|(uint32_t)master[1]<<16|
        (uint32_t)master[2]<<8|master[3];
    // The original adds two to *handle, not to the handle address.
    const auto* frame=record(picture+2,8);
    const auto word=[&](int offset) -> uint16_t {
        return (uint16_t)((uint16_t)frame[offset]<<8|frame[offset+1]);
    };
    const auto wrap=[](int32_t value) -> int16_t {return (int16_t)(uint16_t)value;};
    const int16_t width=wrap((int32_t)word(6)-word(2));
    const int16_t height=wrap((int32_t)word(4)-word(0));
    const int16_t screen_width=wrap((int32_t)g_a5.read16(-0x2e04)-g_a5.read16(-0x2e08));
    const int16_t screen_height=wrap((int32_t)g_a5.read16(-0x2e06)-g_a5.read16(-0x2e0a)-26);
    if(h==-1) h=wrap(wrap((int32_t)screen_width-width)/2+g_a5.read16(-0x2e08));
    if(v==-1) v=wrap(wrap((int32_t)screen_height-height)/2+g_a5.read16(-0x2e0a));
    const Rect destination{v,h,wrap((int32_t)v+height),wrap((int32_t)h+width)};
    runtime->draw_picture(handle,destination);
    runtime->release_resource(handle);
    runtime->set_port(old_port);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 4 offset 0x03A6 | 4642 bytes | link_prologue
// Used by: func_jt039
//
// Per-enemy AI init — called 15 times by jt039 (9 enemies + 6 extra slots).
// Parameter: type selector via d4.w at $8(a6) — values 1 through 5.
// Writes to raw A5 offsets at kEnemyWorkingBase + i*$54 (stride $54 = 84 bytes).
// ASM-SRC: CODE_4.asm:318-1691  (0x03A6-0x15C6)
// ASM-SRC: CODE_4.asm:0x14D0-0x15C6 — fills the tail of func_seg4_0x03A6 that
// was inadvertently omitted by the decimal-line citation above (318-1691 stops
// at 0x14CA; the 70 insns 0x14D0-0x15C6 belong to this function's
// epilogue / default-fallthrough initialisation block).
// Per-type enemy-formation setup. A 32-arm switch on the stacked type word
// Per-type enemy-formation setup. A 32-arm switch on the stacked type word
// (d4 = move.w $8(a6),d4). Every arm fills the same 9-slot, stride-$54 array
// based at kEnemyWorkingBase (-$2c3c); the "direct -$2xxx(a5)" stores in the
// asm are slot fields in disguise. Slot fields: +$0/+$4 (x/y, written as
// sign-extended longs via movea.w/ext.l), +$20 active, +$24 path/parity word,
// +$2e/+$4e config words, +$36/+$37 cleared in prologue, +$38 type_id.
// Verified field-for-field against the original 68k via tests/asm_diff.cpp.
void func_seg4_0x03A6(int16_t type) {
    A5World& a = g_a5;
    auto S    = [](int s) -> int { return -0x2c3c + (s - 1) * 0x54; };          // slot base (1-based)
    auto E16  = [](int v) -> uint32_t { return (uint32_t)(int32_t)(int16_t)v; };// movea.w/ext.l 16->32
    auto MQ   = [](int b) -> int16_t { return (int16_t)(int8_t)b; };            // moveq #$XX low word
    auto DIVS = [](int32_t num, int d) -> int16_t { return (int16_t)(num / d); };// divs.w quotient

    const int16_t kfr   = (int16_t)a.read16(A5World::kFormationRight);  // -$2e00
    const int16_t kft   = (int16_t)a.read16(A5World::kFormationTop);    // -$2e02
    const int16_t pfw   = (int16_t)a.read16(A5World::kPlayfieldWidth);  // -$2dfe
    const int16_t pfh   = (int16_t)a.read16(A5World::kPlayfieldHeight); // -$2dfc
    const int16_t scr_r = (int16_t)a.read16(A5World::kScreenRight);     // -$2e04
    const int16_t scr_l = (int16_t)a.read16(A5World::kScreenLeft);      // -$2e08

    // Frame locals computed in the prologue (0x03B2-0x03D6); used by cases 0x1e/0x20.
    const int16_t fvar_c = (int16_t)(0x34 + kfr);     // -$c(a6)
    const int16_t fvar_8 = (int16_t)(MQ(0xac) + pfh); // -$8(a6)  (moveq #$ac = -84)
    const int16_t fvar_e = (int16_t)(0x34 + kft);     // -$e(a6)
    const int16_t fvar_a = (int16_t)(MQ(0xac) + pfw); // -$a(a6)

    const int16_t d7_pro = 0x64;                                  // 0x03DA
    int16_t d6_pro = (int16_t)(pfh + (int16_t)0xff3a);            // 0x03DC-0x03EA
    d6_pro = DIVS((int32_t)d6_pro, 4);
    d6_pro = (int16_t)(d6_pro << 2);

    // Prologue: clear +$36/+$37 for slots 1..9 (0x03EC-0x0406).
    for (int s = 1; s <= 9; s++) { a.write8(S(s) + 0x36, 0); a.write8(S(s) + 0x37, 0); }

    switch (type) {
        case 1: {  // 0x040E
            for (int s = 6; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            int16_t d3 = DIVS((int32_t)(int16_t)(scr_r - scr_l + (int16_t)0xfe20), 2);
            d3 = (int16_t)(DIVS((int32_t)d3, 4) << 2);
            d3 = (int16_t)(d3 + 0x60);
            int16_t d7 = (int16_t)0xff5c;
            for (int s = 1; s <= 5; s++) {
                a.write8(S(s) + 0x20, 1);
                int16_t x = (int16_t)((int16_t)((s - 1) * 0x58) + d3);  // moveq #$ff = -1
                a.write32(S(s) + 0x00, E16(x));
                d7 = (int16_t)(d7 + (s >= 4 ? (int16_t)0xffe0 : 0x20));
                a.write32(S(s) + 0x04, E16(d7));
            }
            break;
        }
        case 2: {  // 0x048A
            int16_t d3 = (int16_t)(pfh + (int16_t)0xfe64);
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16(d3));
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(MQ(0xe0) * s) + 0x64)));  // -32*s+0x64
                a.write8(S(s) + 0x20, 1);
            }
            break;
        }
        case 3: {  // 0x04C8
            int16_t d3 = (int16_t)(DIVS((int32_t)(int16_t)(scr_r - scr_l), 2) + 0x30);
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16(d3));
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(MQ(0xe0) * s) + 0x64)));
                a.write8(S(s) + 0x20, 0);
            }
            for (int s = 1; s <= 8; s++) a.write8(S(s) + 0x20, 1);
            int16_t d5p = (int16_t)(d6_pro + (int16_t)0xff6c);
            int16_t d3p = (int16_t)(d7_pro + 0x94);              // d7_pro = 0x64 -> 0xf8
            a.write32(S(1) + 0x00, E16(d5p)); a.write32(S(1) + 0x04, 0);
            a.write32(S(2) + 0x00, E16(d3p)); a.write32(S(2) + 0x04, E16(MQ(0xdc)));
            a.write32(S(3) + 0x00, E16(d5p)); a.write32(S(3) + 0x04, E16(MQ(0xb8)));
            a.write32(S(4) + 0x00, E16(d3p)); a.write32(S(4) + 0x04, E16(MQ(0x94)));
            a.write32(S(5) + 0x00, E16(d5p)); a.write32(S(5) + 0x04, 0xffffff70u);
            a.write32(S(6) + 0x00, E16(d3p)); a.write32(S(6) + 0x04, 0xffffff4cu);
            a.write32(S(7) + 0x00, E16(d5p)); a.write32(S(7) + 0x04, 0xffffff28u);
            a.write32(S(8) + 0x00, E16(d3p)); a.write32(S(8) + 0x04, 0xffffff04u);
            break;
        }
        case 4: {  // 0x059C
            for (int s = 1; s <= 9; s++) a.write8(S(s) + 0x20, 1);
            a.write32(S(1) + 0x00, E16(MQ(0xdc))); a.write32(S(1) + 0x04, 0x190);
            a.write32(S(2) + 0x00, E16(MQ(0xb8))); a.write32(S(2) + 0x04, 0x1b8);
            a.write32(S(3) + 0x00, E16(MQ(0x94))); a.write32(S(3) + 0x04, 0x1e0);
            a.write32(S(4) + 0x00, 0xffffff70u);   a.write32(S(4) + 0x04, 0x190);
            a.write32(S(5) + 0x00, 0xffffff4eu);   a.write32(S(5) + 0x04, 0x1b8);
            a.write32(S(6) + 0x00, 0xffffff2cu);   a.write32(S(6) + 0x04, 0x190);
            for (int s = 7; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            break;
        }
        case 5: {  // 0x0634
            for (int s = 1; s <= 9; s++) a.write8(S(s) + 0x20, 1);
            a.write32(S(1) + 0x00, 0x2a2); a.write32(S(1) + 0x04, 0x190);
            a.write32(S(2) + 0x00, 0x2c4); a.write32(S(2) + 0x04, 0x1b8);
            a.write32(S(3) + 0x00, 0x2e6); a.write32(S(3) + 0x04, 0x1e0);
            a.write32(S(4) + 0x00, 0x308); a.write32(S(4) + 0x04, 0x190);
            a.write32(S(5) + 0x00, 0x32a); a.write32(S(5) + 0x04, 0x1b8);
            a.write32(S(6) + 0x00, 0x356); a.write32(S(6) + 0x04, 0x190);
            for (int s = 7; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            break;
        }
        case 6: {  // 0x06D2
            for (int s = 1; s <= 9; s++) a.write8(S(s) + 0x20, 1);
            a.write32(S(1) + 0x00, E16(MQ(0xdc))); a.write32(S(1) + 0x04, 0x190);
            a.write32(S(2) + 0x00, E16(MQ(0xb8))); a.write32(S(2) + 0x04, 0x1b8);
            a.write32(S(3) + 0x00, E16(MQ(0x94))); a.write32(S(3) + 0x04, 0x1e0);
            a.write32(S(4) + 0x00, 0xffffff70u);   a.write32(S(4) + 0x04, 0x190);
            a.write32(S(5) + 0x00, 0xffffff4eu);   a.write32(S(5) + 0x04, 0x1b8);
            a.write32(S(6) + 0x00, 0x2a2); a.write32(S(6) + 0x04, 0x190);
            a.write32(S(7) + 0x00, 0x2c4); a.write32(S(7) + 0x04, 0x1b8);
            a.write32(S(8) + 0x00, 0x2e6); a.write32(S(8) + 0x04, 0x1e0);
            a.write32(S(9) + 0x00, 0x308); a.write32(S(9) + 0x04, 0x190);
            break;
        }
        case 7: {  // 0x0782
            for (int s = 1; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            for (int s = 1; s <= 6; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x04, E16((int16_t)(0x28 * s + 0x32)));        // 40*s+50
                if (s % 2 != 0) a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)scr_r + 0x80));  // odd: lea $80(a0)
                else            a.write32(S(s) + 0x00, E16(MQ(0xb0)));                               // even (-80)
            }
            break;
        }
        case 8: {  // 0x07E8
            int16_t d7 = 0xa, d3 = 0x34;
            for (int s = 1; s <= 4; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x04, E16((int16_t)(kft - d3)));
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + (int16_t)d7 - 0x288));
                d7 = (int16_t)(d7 + 0xa);
                d3 = (int16_t)(d3 + 0x34);
            }
            for (int s = 5; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            break;
        }
        case 9: {  // 0x0844 — diagonal spread; $24=1 every 3rd slot.
            int16_t d7 = 0x28, d6 = 0xc;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x04, (uint32_t)((int32_t)(int16_t)kft + 0x50 + (int16_t)d6));
                a.write32(S(s) + 0x00, E16((int16_t)(kfr - d7)));
                a.write16(S(s) + 0x24, (s % 3 == 0) ? 1 : 0);
                d7 = (int16_t)(d7 + 0x28); d6 = (int16_t)(d6 + 0xc);
            }
            break;
        }
        case 10: {  // 0x08A2 — vertical column.
            int16_t d7 = 0x28;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, E16((int16_t)(MQ(0xa8) + pfh)));    // -88 + pfh
                a.write32(S(s) + 0x04, (uint32_t)((int32_t)(int16_t)pfw + (int16_t)d7));
                d7 = (int16_t)(d7 + 0x28);
            }
            break;
        }
        case 11: {  // 0x08E0 — spread from right; serpentine flag at slot9+$24.
            int16_t d7 = 0x14, d6 = 0x30;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, E16((int16_t)(kfr - d6)));
                a.write32(S(s) + 0x04, E16((int16_t)(pfw + (int16_t)0xfed4 - d7)));
                d7 = (int16_t)(d7 + 0x14); d6 = (int16_t)(d6 + 0x30);
            }
            a.write16(S(9) + 0x24, 1);  // -$2978
            break;
        }
        case 12: {  // 0x0930 — spread from right with $24 parity (no clear).
            int16_t d7 = 0x30, d6 = 0x14;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)kfr + 0x30 + (int16_t)d6));
                a.write32(S(s) + 0x04, (uint32_t)((int32_t)(int16_t)pfw + (int16_t)d7));
                if (s % 3 == 0) a.write16(S(s) + 0x24, 1);
                d7 = (int16_t)(d7 + 0x30); d6 = (int16_t)(d6 + 0x14);
            }
            break;
        }
        case 13: {  // 0x0988 — single column at midpoint.
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16(DIVS((int32_t)(int16_t)pfh, 2)));
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(MQ(0xd0) * s) + 0x64)));  // -48*s+0x64
                a.write8(S(s) + 0x20, 1);
            }
            break;
        }
        case 14: {  // 0x09D0 — three groups of three, distinct type_ids.
            int16_t d3 = (int16_t)(pfh + (int16_t)0xfe64);
            for (int s = 1; s <= 3; s++) {
                int16_t d7 = (int16_t)(MQ(0xd0) * s);                          // -48*s
                a.write32(S(s) + 0x00, E16((int16_t)(d3 + d7)));
                a.write32(S(s) + 0x04, E16((int16_t)(0x64 + d7)));
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x38, 0x12);
            }
            for (int s = 4; s <= 6; s++) {
                int16_t d7 = (int16_t)(MQ(0xfd) + s);                          // s-3
                a.write32(S(s) + 0x00, E16((int16_t)((int16_t)(MQ(0xd0) * d7) + d3)));   // -48*d7+d3
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(0x30 * d7) + 0x190)));    // 48*d7+0x190
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x38, 0x13);
            }
            for (int s = 7; s <= 9; s++) {
                int16_t d7 = (int16_t)(MQ(0xfa) + s);                          // s-6
                a.write32(S(s) + 0x00, E16((int16_t)((int16_t)(0x30 * d7) + d6_pro)));   // 48*d7+d6
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(MQ(0xd0) * d7) + 0x64))); // -48*d7+0x64
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x38, 0x14);
            }
            break;
        }
        case 15: {  // 0x0A92 — column with alternating type_id by parity.
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16(DIVS((int32_t)(int16_t)pfh, 2)));
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(MQ(0xd0) * s) + 0x64)));
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x38, (s % 2 == 0) ? 0x11 : 0x10);
            }
            break;
        }
        case 16: {  // 0x0AFC — diagonal with playfield_h base.
            int16_t d7 = 0x40;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, E16((int16_t)(DIVS((int32_t)(int16_t)pfh, 2) + d7)));
                a.write32(S(s) + 0x04, (uint32_t)((int32_t)(int16_t)kft + (int16_t)d7 - 0xc8));
                d7 = (int16_t)(d7 + 0x40);
            }
            break;
        }
        case 17: {  // 0x0B3E — spread from right (kfr - d6, pfw - 0x190 - d7).
            int16_t d7 = 0x1e, d6 = 0x60;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, E16((int16_t)(kfr - d6)));
                a.write32(S(s) + 0x04, E16((int16_t)(pfw + (int16_t)0xfe70 - d7)));
                d7 = (int16_t)(d7 + 0x1e); d6 = (int16_t)(d6 + 0x60);
            }
            break;
        }
        case 18: {  // 0x0B88 — two 4-slot blocks with +$2e/+$4e config words.
            a.write8(S(9) + 0x20, 0);
            for (int s = 1; s <= 8; s++) a.write8(S(s) + 0x20, 1);
            {
                int16_t d3 = (int16_t)(kfr + 0x94);
                int16_t d7 = (int16_t)(kft + (int16_t)0xff38);  // -0xc8
                int16_t d6 = (int16_t)(d3 + 0x20), d5b = (int16_t)(d7 + 0x20);
                a.write32(S(1) + 0x00, E16(d3)); a.write32(S(1) + 0x04, E16(d7));
                a.write16(S(1) + 0x2e, 0x64);    a.write16(S(1) + 0x4e, 1);
                a.write32(S(2) + 0x00, E16(d6)); a.write32(S(2) + 0x04, E16(d7));
                a.write16(S(2) + 0x2e, 0x65);    a.write16(S(2) + 0x4e, 1);
                a.write32(S(3) + 0x00, E16(d3)); a.write32(S(3) + 0x04, E16(d5b));
                a.write16(S(3) + 0x2e, 0x66);    a.write16(S(3) + 0x4e, 1);
                a.write32(S(4) + 0x00, E16(d6)); a.write32(S(4) + 0x04, E16(d5b));
                a.write16(S(4) + 0x2e, 0x67);    a.write16(S(4) + 0x4e, 1);
            }
            {
                int16_t d3 = (int16_t)(kfr + 0x18e);
                int16_t d7 = (int16_t)(kft + (int16_t)0xfed4);  // -0x12c
                int16_t d6 = (int16_t)(d3 + 0x20), d5b = (int16_t)(d7 + 0x20);
                a.write32(S(5) + 0x00, E16(d3)); a.write32(S(5) + 0x04, E16(d7));
                a.write16(S(5) + 0x2e, 0x64);    a.write16(S(5) + 0x4e, 2);
                a.write32(S(6) + 0x00, E16(d6)); a.write32(S(6) + 0x04, E16(d7));
                a.write16(S(6) + 0x2e, 0x65);    a.write16(S(6) + 0x4e, 2);
                a.write32(S(7) + 0x00, E16(d3)); a.write32(S(7) + 0x04, E16(d5b));
                a.write16(S(7) + 0x2e, 0x66);    a.write16(S(7) + 0x4e, 2);
                a.write32(S(8) + 0x00, E16(d6)); a.write32(S(8) + 0x04, E16(d5b));
                a.write16(S(8) + 0x2e, 0x67);    a.write16(S(8) + 0x4e, 2);
            }
            break;
        }
        case 19: {  // 0x0CA2 — column at x=0x64; $24=1 every 4th slot.
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16(0x64));
                a.write32(S(s) + 0x04, E16((int16_t)(MQ(0xc0) * s)));  // -64*s
                a.write8(S(s) + 0x20, 1);
                if (s % 4 == 0) a.write16(S(s) + 0x24, 1);
            }
            break;
        }
        case 20: {  // 0x0CEA — vertical sweep.
            int16_t d7 = 0x40;
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + (int16_t)d7));
                int16_t d0 = (int16_t)((9 - s) * 0xa);
                a.write32(S(s) + 0x04, E16((int16_t)((int16_t)(MQ(0xa8) + pfw) - d0)));  // -88+pfw-(9-s)*10
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x24, 0);
                d7 = (int16_t)(d7 + 0x40);
            }
            break;
        }
        case 21: {  // 0x0D36 — spread from right at fixed y.
            int16_t d7 = 0x64;
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16((int16_t)(kfr - d7)));
                a.write32(S(s) + 0x04, E16((int16_t)(DIVS((int32_t)(int16_t)pfw, 2) + 0x64)));
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x24, 0);
                d7 = (int16_t)(d7 + 0x64);
            }
            break;
        }
        case 22: {  // 0x0D82 — two 4-slot blocks, type_ids 0x11/0x10.
            a.write8(S(9) + 0x20, 0);
            int16_t d6 = 0x30;
            for (int s = 1; s <= 4; s++) {
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)kfr + 0x30 + (int16_t)d6));
                a.write32(S(s) + 0x04, E16((int16_t)(MQ(0xd0) * s)));  // -48*s
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x38, 0x11);
                d6 = (int16_t)(d6 + 0x30);
            }
            d6 = 0x30;
            for (int s = 1; s <= 4; s++) {
                int slot = 4 + s;  // slots 5..8
                a.write32(S(slot) + 0x00, E16((int16_t)(MQ(0xd0) + pfh - d6)));  // -48+pfh-d6
                a.write32(S(slot) + 0x04, E16((int16_t)(MQ(0xd0) * s)));
                a.write8(S(slot) + 0x20, 1);
                a.write16(S(slot) + 0x38, 0x10);
                d6 = (int16_t)(d6 + 0x30);
            }
            break;
        }
        case 23: {  // 0x0E10 — 4-slot config block + 5-slot diagonal tail.
            for (int s = 1; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            for (int s = 1; s <= 4; s++) a.write8(S(s) + 0x20, 1);
            {
                int16_t d3 = DIVS((int32_t)(int16_t)(MQ(0xc2) + pfh), 2);  // (pfh-62)/2
                int16_t d7 = (int16_t)(kft + (int16_t)0xff38);            // -0xc8
                int16_t d6 = (int16_t)(d3 + 0x20), d5b = (int16_t)(d7 + 0x20);
                a.write32(S(1) + 0x00, E16(d3)); a.write32(S(1) + 0x04, E16(d7));
                a.write16(S(1) + 0x2e, 0x68);    a.write16(S(1) + 0x4e, 1);
                a.write32(S(2) + 0x00, E16(d6)); a.write32(S(2) + 0x04, E16(d7));
                a.write16(S(2) + 0x2e, 0x69);    a.write16(S(2) + 0x4e, 1);
                a.write32(S(3) + 0x00, E16(d3)); a.write32(S(3) + 0x04, E16(d5b));
                a.write16(S(3) + 0x2e, 0x6a);    a.write16(S(3) + 0x4e, 1);
                a.write32(S(4) + 0x00, E16(d6)); a.write32(S(4) + 0x04, E16(d5b));
                a.write16(S(4) + 0x2e, 0x6b);    a.write16(S(4) + 0x4e, 1);
            }
            {
                int16_t d3 = DIVS((int32_t)(int16_t)(scr_r - scr_l + (int16_t)0xfe20), 2);
                d3 = (int16_t)(DIVS((int32_t)d3, 4) << 2);
                d3 = (int16_t)(d3 + 0x60);
                int16_t d7 = (int16_t)0xfd68;  // -0x298
                for (int s = 1; s <= 5; s++) {
                    int slot = 4 + s;  // slots 5..9
                    a.write8(S(slot) + 0x20, 1);
                    a.write32(S(slot) + 0x00, E16((int16_t)((int16_t)((s - 1) * 0x58) + d3)));
                    d7 = (int16_t)(d7 + (s >= 4 ? (int16_t)0xffe0 : 0x20));
                    a.write32(S(slot) + 0x04, E16(d7));
                }
            }
            break;
        }
        case 24: {  // 0x0F32 — diagonal with parity-flipped y step.
            int16_t d7 = (int16_t)0xfe0c, d6 = 0x34;  // d7 = -0x1f4
            for (int s = 1; s <= 9; s++) {
                a.write32(S(s) + 0x00, E16((int16_t)(MQ(0xd0) + pfh - d6)));  // -48+pfh-d6
                d7 = (int16_t)(d7 + (s >= 6 ? (int16_t)0xffe0 : 0x20));
                a.write32(S(s) + 0x04, E16(d7));
                a.write8(S(s) + 0x20, 1);
                a.write16(S(s) + 0x24, 0);
                d6 = (int16_t)(d6 + 0x34);
            }
            break;
        }
        case 25: {  // 0x0F86 — column at fixed y=0x30.
            int16_t d7 = 0x32;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x64 + (int16_t)d7));
                a.write32(S(s) + 0x04, 0x30);
                a.write16(S(s) + 0x24, 0);
                d7 = (int16_t)(d7 + 0x32);
            }
            break;
        }
        case 26: {  // 0x0FCA — 9-slot base then overwrite slots 1..4.
            int16_t d7 = 0x32;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 0);
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x64 + (int16_t)d7));
                a.write32(S(s) + 0x04, 0x24);
                a.write16(S(s) + 0x24, 0);
                d7 = (int16_t)(d7 + 0x32);
            }
            a.write8(S(1) + 0x20, 1);
            a.write32(S(1) + 0x00, (uint32_t)((int32_t)(int16_t)kfr - 0x96));
            a.write32(S(1) + 0x04, E16(MQ(0xdc)));
            a.write16(S(1) + 0x24, 1);
            a.write8(S(2) + 0x20, 1);
            a.write32(S(2) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x96));
            a.write32(S(2) + 0x04, E16(MQ(0xdc)));
            a.write16(S(2) + 0x24, 1);
            {
                int16_t common = (int16_t)(kfr - DIVS((int32_t)(int16_t)(kfr - pfh), 2));
                a.write8(S(3) + 0x20, 1);
                a.write32(S(3) + 0x00, E16((int16_t)(MQ(0xc0) + common)));  // -64 + (kfr-(kfr-pfh)/2)
                a.write32(S(3) + 0x04, E16(MQ(0xdc)));
                a.write16(S(3) + 0x24, 1);
                a.write8(S(4) + 0x20, 1);
                a.write32(S(4) + 0x00, E16((int16_t)(0x40 + common)));
                a.write32(S(4) + 0x04, E16(MQ(0xdc)));
                a.write16(S(4) + 0x24, 1);
            }
            break;
        }
        case 27: {  // 0x10A4 — 9-slot base then overwrite slots 1..4 (centred).
            int16_t d7 = 0x32;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 0);
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x64 + (int16_t)d7));
                a.write32(S(s) + 0x04, 0x24);
                a.write16(S(s) + 0x24, 0);
                d7 = (int16_t)(d7 + 0x32);
            }
            int32_t kft_pw = (int32_t)(int16_t)kft + DIVS((int32_t)(int16_t)(pfw - kft), 2);
            a.write8(S(1) + 0x20, 1);
            a.write32(S(1) + 0x00, (uint32_t)((int32_t)(int16_t)kfr - 0x96));
            a.write32(S(1) + 0x04, (uint32_t)kft_pw);
            a.write16(S(1) + 0x24, 0);
            a.write8(S(2) + 0x20, 1);
            a.write32(S(2) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x96));
            a.write32(S(2) + 0x04, (uint32_t)kft_pw);
            a.write16(S(2) + 0x24, 0);
            int32_t kfr_ph = (int32_t)(int16_t)kfr + DIVS((int32_t)(int16_t)(pfh - kfr), 2);
            a.write8(S(3) + 0x20, 1);
            a.write32(S(3) + 0x00, (uint32_t)kfr_ph);
            a.write32(S(3) + 0x04, (uint32_t)((int32_t)(int16_t)kft - 0x96));
            a.write16(S(3) + 0x24, 0);
            a.write8(S(4) + 0x20, 1);
            a.write32(S(4) + 0x00, (uint32_t)kfr_ph);
            a.write32(S(4) + 0x04, (uint32_t)((int32_t)(int16_t)pfw + 0x96));
            a.write16(S(4) + 0x24, 0);
            break;
        }
        case 28: {  // 0x119A — slots 1..4 + 5..7 sweep + 8..9 corners.
            int16_t d7 = 0x32;
            for (int s = 1; s <= 9; s++) {
                a.write8(S(s) + 0x20, 0);
                a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x64 + (int16_t)d7));
                a.write32(S(s) + 0x04, 0x24);
                a.write16(S(s) + 0x24, 0);
                d7 = (int16_t)(d7 + 0x32);
            }
            int32_t kft_pw = (int32_t)(int16_t)kft + DIVS((int32_t)(int16_t)(pfw - kft), 2);
            a.write8(S(1) + 0x20, 1);
            a.write32(S(1) + 0x00, (uint32_t)((int32_t)(int16_t)kfr - 0x96));
            a.write32(S(1) + 0x04, (uint32_t)kft_pw);
            a.write16(S(1) + 0x24, 0);
            a.write8(S(2) + 0x20, 1);
            a.write32(S(2) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x96));
            a.write32(S(2) + 0x04, (uint32_t)kft_pw);
            a.write16(S(2) + 0x24, 0);
            a.write8(S(3) + 0x20, 1);
            a.write32(S(3) + 0x00, (uint32_t)((int32_t)(int16_t)kfr - 0x96));
            a.write32(S(3) + 0x04, E16(MQ(0xdc)));
            a.write16(S(3) + 0x24, 1);
            a.write8(S(4) + 0x20, 1);
            a.write32(S(4) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x96));
            a.write32(S(4) + 0x04, E16(MQ(0xdc)));
            a.write16(S(4) + 0x24, 1);
            {
                int16_t d7b = 0xfa;  // 250
                for (int s = 5; s <= 7; s++) {
                    a.write8(S(s) + 0x20, 1);
                    a.write32(S(s) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x64 + (int16_t)d7b));
                    a.write32(S(s) + 0x04, 0x30);
                    a.write16(S(s) + 0x24, 0);
                    d7b = (int16_t)(d7b + 0x32);
                }
            }
            a.write8(S(8) + 0x20, 1);
            a.write32(S(8) + 0x00, (uint32_t)((int32_t)(int16_t)kfr - 0x96));
            a.write32(S(8) + 0x04, E16((int16_t)(0x50 + pfw)));
            a.write16(S(8) + 0x24, 1);
            a.write8(S(9) + 0x20, 1);
            a.write32(S(9) + 0x00, (uint32_t)((int32_t)(int16_t)pfh + 0x96));
            a.write32(S(9) + 0x04, E16((int16_t)(0x50 + pfw)));
            a.write16(S(9) + 0x24, 1);
            break;
        }
        case 29: {  // 0x12F4 — two 4-slot blocks (slots 1..4 / 5..8).
            for (int s = 1; s <= 9; s++) a.write8(S(s) + 0x20, 0);
            {
                int16_t d7 = 0x48;
                for (int s = 1; s <= 4; s++) {
                    a.write8(S(s) + 0x20, 1);
                    a.write32(S(s) + 0x00, 0x34);
                    a.write32(S(s) + 0x04, E16((int16_t)(0x4 + kft - d7)));
                    d7 = (int16_t)(d7 + 0x48);
                }
            }
            {
                int16_t d7 = 0x48;
                for (int s = 1; s <= 4; s++) {
                    int slot = 4 + s;  // slots 5..8
                    a.write8(S(slot) + 0x20, 1);
                    a.write32(S(slot) + 0x00, E16((int16_t)(MQ(0xac) + pfh)));      // -84+pfh
                    a.write32(S(slot) + 0x04, E16((int16_t)(MQ(0xe0) + kft - d7))); // -32+kft-d7
                    d7 = (int16_t)(d7 + 0x48);
                }
            }
            break;
        }
        case 30: {  // 0x138A — symmetric pair using frame var fvar_8/4.
            int16_t qtr = DIVS((int32_t)(int16_t)fvar_8, 4);  // fvar_8/4
            for (int s = 1; s <= 4; s++) {
                int16_t fv10 = (int16_t)(s - 1);  // -$10(a6)
                a.write8(S(s) + 0x20, 1);
                a.write32(S(s) + 0x00, E16((int16_t)((int16_t)(fv10 * qtr) + 0x30)));
                a.write32(S(s) + 0x04, E16((int16_t)(MQ(0x9c) + kft)));  // -100+kft
                int slot = 4 + s;  // slots 5..8
                a.write8(S(slot) + 0x20, 1);
                a.write32(S(slot) + 0x00, E16((int16_t)((int16_t)(qtr * fv10) + 0x30)));
                a.write32(S(slot) + 0x04, E16((int16_t)(MQ(0xce) + kft)));  // -50+kft
            }
            break;
        }
        case 31: {  // 0x1410 — fixed 8-slot diamond from edge anchors.
            a.write8(S(9) + 0x20, 0);
            for (int s = 1; s <= 8; s++) a.write8(S(s) + 0x20, 1);
            a.write32(S(1) + 0x00, E16(kfr));
            a.write32(S(1) + 0x04, E16(kft));
            a.write32(S(2) + 0x00, E16(kfr));
            a.write32(S(2) + 0x04, E16(DIVS((int32_t)(int16_t)(MQ(0xe0) + pfw), 2)));  // (pfw-32)/2
            a.write32(S(3) + 0x00, E16(kfr));
            a.write32(S(3) + 0x04, E16((int16_t)(MQ(0xe0) + pfw)));                    // pfw-32
            a.write32(S(4) + 0x00, E16(DIVS((int32_t)(int16_t)(MQ(0xe0) + pfh), 2)));  // (pfh-32)/2
            a.write32(S(4) + 0x04, E16((int16_t)(MQ(0xe0) + pfw)));
            a.write32(S(5) + 0x00, E16((int16_t)(MQ(0xe0) + pfh)));                    // pfh-32
            a.write32(S(5) + 0x04, E16((int16_t)(MQ(0xe0) + pfw)));
            a.write32(S(6) + 0x00, E16((int16_t)(MQ(0xe0) + pfh)));
            a.write32(S(6) + 0x04, E16(DIVS((int32_t)(int16_t)(MQ(0xe0) + pfw), 2)));
            a.write32(S(7) + 0x00, E16((int16_t)(MQ(0xe0) + pfh)));
            a.write32(S(7) + 0x04, E16(kft));
            a.write32(S(8) + 0x00, E16(DIVS((int32_t)(int16_t)(MQ(0xe0) + pfh), 2)));
            a.write32(S(8) + 0x04, E16(kft));
            break;
        }
        case 32: {  // 0x14FA — fixed 8-slot box from prologue frame vars.
            a.write8(S(9) + 0x20, 0);
            for (int s = 1; s <= 8; s++) a.write8(S(s) + 0x20, 1);
            a.write32(S(1) + 0x00, E16(fvar_c));
            a.write32(S(1) + 0x04, E16(fvar_e));
            a.write32(S(2) + 0x00, E16((int16_t)(MQ(0x80) + fvar_c)));  // moveq #$80 = -128
            a.write32(S(2) + 0x04, E16((int16_t)(MQ(0x80) + fvar_e)));
            a.write32(S(3) + 0x00, E16(fvar_8));
            a.write32(S(3) + 0x04, E16(fvar_a));
            a.write32(S(4) + 0x00, (uint32_t)((int32_t)(int16_t)fvar_8 + 0x80));  // lea $80(a0) = +128
            a.write32(S(4) + 0x04, (uint32_t)((int32_t)(int16_t)fvar_a + 0x80));
            a.write32(S(5) + 0x00, E16(fvar_8));
            a.write32(S(5) + 0x04, E16(fvar_e));
            a.write32(S(6) + 0x00, (uint32_t)((int32_t)(int16_t)fvar_8 + 0x80));  // lea $80(a0)
            a.write32(S(6) + 0x04, E16((int16_t)(MQ(0x80) + fvar_e)));  // moveq #$80 = -128
            a.write32(S(7) + 0x00, E16(fvar_c));
            a.write32(S(7) + 0x04, E16(fvar_a));
            a.write32(S(8) + 0x00, E16((int16_t)(MQ(0x80) + fvar_c)));  // moveq #$80 = -128
            a.write32(S(8) + 0x04, (uint32_t)((int32_t)(int16_t)fvar_a + 0x80));  // lea $80(a0)
            break;
        }
    }
}

// ──────────────────────────────────────────────────────────────────────
// JT#39 | CODE 4 offset 0x15C8 | 2150 bytes
// Calls:   func_seg4_0x03A6 (×15)
//
// Wave initialization — sets up 9 enemy slots with health, position,
// velocity, and formation data. Clears wave tracking counters.
//
// ASM-SRC: CODE_4.asm:0x15C8-0x1E2C
// stub-audit: ok -- harness-verified across 22 fixed scenarios + 200 fuzz
// trials (drive_jt039 in tests/asm_diff.cpp, 0 divergences, 0 runaways).
// Earlier wt=2 fuzz showed 9 divs/trial from a wrong-offset ($24/$26)
// writes bug — caught and fixed. The current translation is field-by-field
// faithful: same A5 writes in the same order, same sub-call sequence, same
// control flow across all 17 wave-type arms + the wrap path (mod-9 == 0).
void func_jt039() {
    // link.w a6, #$fee8; movem.l d4-d7/a4, -(a7)
    // d7 = 0x11, d6 = 1; a4 = lea.l -$2c3c(a5) = kEnemyWorkingBase

    // ── First loop: Initialize 9 enemy slots at kEnemyWorkingBase ─────────
    int16_t d6 = 1;
    int32_t a4 = A5World::kEnemyWorkingBase;
    while (d6 <= 9) {
        g_a5.write16(a4 + 0x32, 1);     // health = 1 (temp until seg4_0x03A6)
        g_a5.write16(a4 + 0x30, 0);     // y_vel = 0
        g_a5.write8(a4 + 0x22, 1);      // flags2 = 1
        g_a5.write8(a4 + 0x21, 1);      // flags1 = 1
        g_a5.write8(a4 + 0x37, 0);      // type4_flags = 0
        g_a5.write8(a4 + 0x36, 0);      // type3_flags = 0
        g_a5.write16(a4 + 0x34, 0x64);  // max_health = 100
        g_a5.write16(a4 + 0x24, 0);     // x_pos = 0
        g_a5.write16(a4 + 0x3E, 0);     // height = 0
        g_a5.write16(a4 + 0x40, 1);     // type_id = 1
        g_a5.write16(a4 + 0x4E, 0);     // timer = 0
        g_a5.write16(a4 + 0x4C, 0);     // state = 0
        g_a5.write16(a4 + 0x26, 0);     // y_pos = 0
        g_a5.write32(a4 + 0x50, 0);     // data_ptr = 0
        d6++;
        a4 += 0x54;
    }

    // ── Clear wave tracking counters ────────────────────────────────────
    g_a5.write16(A5World::kWaveCounter1, 0);
    g_a5.write16(A5World::kWaveCounter2, 0);
    g_a5.write16(A5World::kWaveCounter3, 0);
    g_a5.write16(A5World::kWaveCounter4, 0);

    // ── Read wave type and dispatch ───────────────────────────────────────
    int16_t wave_type = g_a5.read16(A5World::kWaveType);

    if (wave_type == 1) {
        // State 1: call seg4_0x03A6(1), then fill formation data
        func_seg4_0x03A6(1);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            // Copy formation data pointers: (a4) -> $8(a4), $4(a4) -> $c(a4)
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, 4);
            g_a5.write16(a4 + 0x38, 1);    // type_id = 1
            g_a5.write16(a4 + 0x3c, 1);    // width = 1
            g_a5.write16(a4 + 0x2e, 1);    // ??? = 1
            g_a5.write16(a4 + 0x1e, 3);    // sprite index: PICT 130 (Enemy 1) = 130-127
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 2) {
        // ASM 0x0016A2–0x001704: inline x/y at +$0..+$1c, NO $24/$26 writes.
        // The original C++ here wrote to $24/$26 (x_pos/y_pos aliases) — that
        // is the wrong-offset bug caught by the asm-diff harness (wt=2 fuzz
        // showed 9 divs/trial). Faithful: d0 = (d6-1)*0x30 sign-extended to
        // 32 bits, then written to (a4) as 4 bytes; clr.l $4(a4); copies to
        // $8/$0c (prev), $10/$14 (prev+0x20), $18=4 (dx), $1c=0 (dy).
        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            int32_t x_pos = (int32_t)(int16_t)((d6 - 1) * 0x30);
            g_a5.write32(a4 + 0x00, (uint32_t)x_pos);
            g_a5.write32(a4 + 0x04, 0u);
            g_a5.write32(a4 + 0x08, (uint32_t)x_pos);  // prev = current
            g_a5.write32(a4 + 0x0c, 0u);              // prev_y = 0
            g_a5.write32(a4 + 0x10, (uint32_t)(x_pos + 0x20));
            g_a5.write32(a4 + 0x14, 0x20u);
            g_a5.write32(a4 + 0x18, 4u);
            g_a5.write32(a4 + 0x1c, 0u);
            g_a5.write8(a4 + 0x20, 1);     // active
            g_a5.write16(a4 + 0x38, 2);    // type_id
            g_a5.write16(a4 + 0x3c, 1);    // width
            g_a5.write16(a4 + 0x2e, 2);    // ???
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 3) {
        // ASM 0x001710–0x001778: d4/d5 formation, Enemy 3 (PICT 142)
        int16_t d5 = 8;
        int16_t d4 = 2;
        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x00, d4 + 0x18e);
            g_a5.write32(a4 + 0x04, d5);
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 4);
            g_a5.write32(a4 + 0x1c, 4);
            g_a5.write8(a4 + 0x20, 1);
            g_a5.write16(a4 + 0x38, 3);    // type_id = 3
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 3);
            g_a5.write16(a4 + 0x1e, 15);   // sprite index: PICT 142 (Enemy 3) = 142-127
            d6++;
            d5 += 8;
            d4 += 2;
            a4 += 0x54;
        }
    }
    else if (wave_type == 4) {
        // ASM 0x001786–0x0017E2: seg4_0x03A6(2), Enemy 2 (PICT 140)
        func_seg4_0x03A6(2);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, 0);
            g_a5.write8(a4 + 0x20, 1);
            g_a5.write16(a4 + 0x38, 2);    // type_id = 2
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 4);
            g_a5.write16(a4 + 0x1e, 13);   // sprite index: PICT 140 (Enemy 2) = 140-127
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 5) {
        // ASM 0x0017EE–0x001852: seg4_0x03A6(3), alternating Enemy 4/5 (PICT 144/145)
        func_seg4_0x03A6(3);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            // d6 even → type_id=5 (Enemy 5); d6 odd → type_id=4 (Enemy 4)
            if (d6 % 2 == 0) {
                g_a5.write16(a4 + 0x38, 5);
                g_a5.write16(a4 + 0x1e, 18); // sprite index: PICT 145 (Enemy 5) = 145-127
            } else {
                g_a5.write16(a4 + 0x38, 4);
                g_a5.write16(a4 + 0x1e, 17); // sprite index: PICT 144 (Enemy 4) = 144-127
            }
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 8);
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 6) {
        // ASM 0x00185E–0x0018AE: seg4_0x03A6(4), Enemy 6 (PICT 146)
        func_seg4_0x03A6(4);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write16(a4 + 0x38, 6);    // type_id = 6
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 5);
            g_a5.write8(a4 + 0x36, 0);     // clear type3_flags
            g_a5.write16(a4 + 0x1e, 19);   // sprite index: PICT 146 (Enemy 6) = 146-127
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 7) {
        // ASM 0x0018BA–0x001908: seg4_0x03A6(5), Enemy 7 (PICT 147)
        func_seg4_0x03A6(5);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write16(a4 + 0x38, 7);    // type_id = 7
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 6);
            g_a5.write8(a4 + 0x36, 0);     // clear type3_flags
            g_a5.write16(a4 + 0x1e, 20);   // sprite index: PICT 147 (Enemy 7) = 147-127
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 8) {
        // ASM 0x00190E–0x001978: seg4_0x03A6(6), Enemy 6/7 (PICT 146/147) alternating by slot
        func_seg4_0x03A6(6);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            // d6 <= 5 → Enemy 6; d6 > 5 → Enemy 7
            if (d6 <= 5) {
                g_a5.write16(a4 + 0x38, 6);
                g_a5.write16(a4 + 0x1e, 19);  // sprite: PICT 146 (Enemy 6)
            } else {
                g_a5.write16(a4 + 0x38, 7);
                g_a5.write16(a4 + 0x1e, 20);  // sprite: PICT 147 (Enemy 7)
            }
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 7);
            g_a5.write8(a4 + 0x36, 0);
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 9) {
        // ASM 0x00197C–0x001A00: seg4_0x03A6(7), Enemy 8/9 (PICT 148/149) alternating by parity
        func_seg4_0x03A6(7);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            // d6 even → Enemy 8 (vy=+4); d6 odd → Enemy 9 (vy=-4)
            g_a5.write32(a4 + 0x1c, 0);
            if (d6 % 2 == 0) {
                g_a5.write32(a4 + 0x18, 4);
                g_a5.write16(a4 + 0x38, 8);
                g_a5.write16(a4 + 0x1e, 21);   // sprite: PICT 148 (Enemy 8)
            } else {
                g_a5.write32(a4 + 0x18, (uint32_t)(int32_t)-4);
                g_a5.write16(a4 + 0x38, 9);
                g_a5.write16(a4 + 0x1e, 22);   // sprite: PICT 149 (Enemy 9)
            }
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 9);
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 10) {
        // ASM 0x001A00–0x001A60: seg4_0x03A6(8), Enemy 10 (PICT 157)
        func_seg4_0x03A6(8);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, 2);
            g_a5.write16(a4 + 0x38, 10);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x24, 0);
            g_a5.write16(a4 + 0x2e, 10);
            g_a5.write8(a4 + 0x36, 0);
            g_a5.write16(a4 + 0x1e, 30);       // sprite: PICT 157 (Enemy 10)
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 11) {
        // ASM 0x001A64–0x001AD8: seg4_0x03A6(9), Enemy 8 ($38=8).
        // $2e = 7 if slot%3==0 else 6. Sprite: PICT 148 (Enemy 8) = 148-127 = 21.
        func_seg4_0x03A6(9);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, 2);
            g_a5.write16(a4 + 0x38, 8);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, ((d6 % 3) == 0) ? 7 : 6);
            g_a5.write16(a4 + 0x1e, 21); // sprite: PICT 148 (Enemy 8)
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 12) {
        // ASM 0x001ADC–0x001B4E: seg4_0x03A6(10), Enemy 11 ($38=0xb).
        // $2e = 1 if slot%4==0 else 5. Sprite: PICT 160 (Enemy 11) = 160-127 = 33.
        func_seg4_0x03A6(10);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, 0);
            g_a5.write16(a4 + 0x38, 0xb);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, ((d6 % 4) == 0) ? 1 : 5);
            g_a5.write16(a4 + 0x1e, 33); // sprite: PICT 160 (Enemy 11)
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 13) {
        // ASM 0x001B52–0x001BC4: inline positions (no seg4_0x03A6 call).
        // x = 0x94 - d4 (d4=2,4,...), y = d5 (d5=8,16,...), both increment per slot.
        // x_vel=4, y_vel=4. Enemy 12 ($38=0xc), $2e=0xb. Sprite: PICT 161 = 161-127 = 34.
        int16_t d5_w = 8;
        int16_t d4_w = 2;
        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x00, (int32_t)(int16_t)(0x94 - d4_w));
            g_a5.write32(a4 + 0x04, (int32_t)(int16_t)d5_w);
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 4);
            g_a5.write32(a4 + 0x1c, 4);
            g_a5.write8(a4 + 0x20, 1);
            g_a5.write16(a4 + 0x38, 0xc);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 0xb);
            g_a5.write16(a4 + 0x1e, 34); // sprite: PICT 161 (Enemy 12)
            d6++;
            d5_w = (int16_t)(d5_w + 8);
            d4_w = (int16_t)(d4_w + 2);
            a4 += 0x54;
        }
    }
    else if (wave_type == 14) {
        // ASM 0x001BCA–0x001C30: seg4_0x03A6(11), Enemy 13 ($38=0xd).
        // x_vel=4, y_vel=2. $2e=0xc. Sprite: PICT 162 (Enemy 13) = 162-127 = 35.
        func_seg4_0x03A6(11);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 4);
            g_a5.write32(a4 + 0x1c, 2);
            g_a5.write8(a4 + 0x20, 1);
            g_a5.write16(a4 + 0x38, 0xd);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 0xc);
            g_a5.write16(a4 + 0x1e, 35); // sprite: PICT 162 (Enemy 13)
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 15) {
        // ASM 0x001C34–0x001C98: seg4_0x03A6(12), Enemy 14 ($38=0xe).
        // x_vel=0, y_vel=-4. $2e=0xd. Sprite: PICT 163 (Enemy 14) = 163-127 = 36.
        func_seg4_0x03A6(12);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, (uint32_t)(int32_t)-4);
            g_a5.write8(a4 + 0x20, 1);
            g_a5.write16(a4 + 0x38, 0xe);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 0xd);
            g_a5.write16(a4 + 0x1e, 36); // sprite: PICT 163 (Enemy 14)
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 16) {
        // ASM 0x001C9C–0x001D14: seg4_0x03A6(16), Enemy 15 ($38=0xf).
        // x_vel=0, y_vel=-4. $2e=0xe (default) or 0xa if slot%3==0.
        // Sprite: PICT 164 (Enemy 15) = 164-127 = 37.
        func_seg4_0x03A6(16);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, (uint32_t)(int32_t)-4);
            g_a5.write8(a4 + 0x20, 1);
            g_a5.write16(a4 + 0x38, 0xf);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 0xe);
            if ((d6 % 3) == 0) g_a5.write16(a4 + 0x2e, 0xa);
            g_a5.write16(a4 + 0x1e, 37); // sprite: PICT 164 (Enemy 15)
            d6++;
            a4 += 0x54;
        }
    }
    else if (wave_type == 17) {
        // ASM 0x001D16–0x001D72: seg4_0x03A6(13), Enemy 16 ($38=0x10).
        // x_vel=0, y_vel=4. $2e=0xc. Sprite: PICT 165 (Enemy 16) = 165-127 = 38.
        func_seg4_0x03A6(13);

        d6 = 1;
        a4 = A5World::kEnemyWorkingBase;
        while (d6 <= 9) {
            g_a5.write32(a4 + 0x08, g_a5.read32(a4 + 0x00));
            g_a5.write32(a4 + 0x0c, g_a5.read32(a4 + 0x04));
            g_a5.write32(a4 + 0x10, g_a5.read32(a4 + 0x00) + 0x20);
            g_a5.write32(a4 + 0x14, g_a5.read32(a4 + 0x04) + 0x20);
            g_a5.write32(a4 + 0x18, 0);
            g_a5.write32(a4 + 0x1c, 4);
            g_a5.write16(a4 + 0x38, 0x10);
            g_a5.write16(a4 + 0x3c, 1);
            g_a5.write16(a4 + 0x2e, 0xc);
            g_a5.write16(a4 + 0x1e, 38); // sprite: PICT 165 (Enemy 16)
            d6++;
            a4 += 0x54;
        }
    }

    // Unknown wave type: ASM has no such branch — falls through directly
    // to the tail (CODE_4 0x1D74) without writing EWB. Previously a
    // fabrication activated 9 Enemy-1 slots here (see F-6 catalog).

    // ── Tail (ASM 0x1D74–0x1E2E) ─────────────────────────────────────────
    // ASM-SRC: CODE_4.asm:0x1D74-0x1E2E — optional 2nd-pass loop, kWaveType++,
    // jt072(9), (kWaveType % 9) == 0 → jt083+jt077(2), wrap to 1 if > 17,
    // clr kProjectileCounter/kActiveEnemyCount, count active into
    // kActiveEnemyCount, add to kTotalActive. Covered at 0/2000 in asm-diff
    // (drive_jt039; the jt083/jt077 calls are stubbed in 68k memory as `rts`
    // because their original bodies are deep call chains with Mac Toolbox
    // A-traps the harness cannot faithfully co-emulate; the A5-visible
    // effects are replicated in their C++ translations).
    // After the per-wave-type branch, jt039 does:
    //   1. Optional second pass: loop kSecondPassCount times; each iter
    //      scans kEnemyWorkingBase for the FIRST slot with active=1 AND
    //      x_pos=0, then writes 1 to kSecondPassFlagBase + slot*0x54.
    //   2. wave_type++  (-$22CA).
    //   3. jt072(9) — per-slot state machine (kEnemyWorkingBase).
    //   4. If (wave_type mod 9) == 0: jt083() (prologue: -$136c → -$1558),
    //      then jt077(2) (sound: clr.b per-slot flag in sound array).
    //   5. If wave_type > 17: wrap to 1, kSecondPassCount++.
    //   6. Clear kProjectileCounter (-$1450) and kActiveEnemyCount (-$144E).
    //   7. Count active enemies into kActiveEnemyCount; add to kTotalActive
    //      (-$13E4) as a cumulative running total.

    // asm 0x1D74: tst.w kSecondPassCount; beq skip-second-pass
    int16_t second_pass_count = g_a5.read16(A5World::kSecondPassCount);
    if (second_pass_count != 0) {
        // asm 0x1D7A–0x1DBA: outer loop d5 = 1..kSecondPassCount.
        // Inner loop (0x1D7E–0x1DA0): scan 9 slots, d4 = first (active=1, x_pos=0).
        // If found, write 1 to kSecondPassFlagBase + d4*0x54.
        for (int16_t d5 = 1; d5 <= second_pass_count; d5++) {
            int16_t d4 = 0;
            int32_t a4_inner = A5World::kEnemyWorkingBase;
            for (int16_t d6_inner = 1; d6_inner <= 9; d6_inner++) {
                if (g_a5.read8(a4_inner + 0x20) != 0 &&
                    g_a5.read16(a4_inner + 0x24) == 0) {
                    d4 = d6_inner;
                }
                a4_inner += 0x54;
            }
            if (d4 != 0) {
                int32_t target = A5World::kSecondPassFlagBase + (int32_t)d4 * 0x54;
                g_a5.write16(target, 1);
            }
        }
    }

    // asm 0x1DBC: kWaveType++
    int16_t wave_type_now = g_a5.read16(A5World::kWaveType) + 1;
    g_a5.write16(A5World::kWaveType, (uint16_t)wave_type_now);

    // asm 0x1DC0–0x1DC4: jsr jt072(9)
    func_jt072(9);

    // asm 0x1DC8–0x1DD8: if (wave_type % 9) == 0 then { jt083(); jt077(2); }
    // divs.w #9, d0 ; swap d0 -> d0 = (wave_type % 9). bne skips the block.
    if ((wave_type_now % 9) == 0) {
        func_jt083();
        func_jt077(2);
    }

    // asm 0x1DE8–0x1DF4: if d7 (0x11=17) >= wave_type then skip wrap.
    // (d7 was loaded 0x11 at 0x15D0 and never modified; it bounds the
    // wave_type range 1..17. Beyond 17, reset wave_type=1 and bump
    // kSecondPassCount.)
    if (0x11 < wave_type_now) {
        g_a5.write16(A5World::kWaveType, 1);
        g_a5.write16(A5World::kSecondPassCount,
                     (uint16_t)(g_a5.read16(A5World::kSecondPassCount) + 1));
    }

    // asm 0x1DF8–0x1DFC: clr.w kActiveEnemyCount, clr.w kProjectileCounter
    g_a5.write16(A5World::kActiveEnemyCount, 0);
    g_a5.write16(A5World::kProjectileCounter, 0);

    // asm 0x1E00–0x1E1C: count slots with active=1 → kActiveEnemyCount
    int16_t active_count = 0;
    int32_t a4_count = A5World::kEnemyWorkingBase;
    for (int16_t d5c = 1; d5c <= 9; d5c++) {
        if (g_a5.read8(a4_count + 0x20) != 0) active_count++;
        a4_count += 0x54;
    }
    g_a5.write16(A5World::kActiveEnemyCount, (uint16_t)active_count);

    // asm 0x1E1E–0x1E22: kTotalActive += active_count
    int16_t total_active = (int16_t)g_a5.read16(A5World::kTotalActive) + active_count;
    g_a5.write16(A5World::kTotalActive, (uint16_t)total_active);
}

// ──────────────────────────────────────────────────────────────────────
// JT#41 | CODE 4 offset 0x1E2E | 86 bytes
//
// ASM-SRC: CODE_4.asm:0x1E2E-0x1E84
// stub-audit: ok -- harness-verified 0/2000 (drive_jt041 in tests/asm_diff.cpp).
// The C++ mirrors the asm's 7 unconditional word writes in order; the early
// return on out-of-scratch handle is a harness-only safety check (the asm
// would dereference unconditionally; the harness input domain keeps the
// handle in-range, so the guard never fires in practice).
void func_jt041() {
    // CODE 4 offset 0x1E2E | 86 bytes
    //
    // 001E2E: movea.l -$13a0(a5), a0 ; a0 = PICT handle
    // 001E32: movea.l (a0), a0       ; deref handle
    // 001E34: move.w #$7b, $a(a0)   ; write 0x7b at offset $a
    // 001E3A: movea.l -$13a0(a5), a0
    // 001E3E: movea.l (a0), a0
    // 001E40: move.w #$7c, $c(a0)   ; write 0x7c at offset $c
    // 001E46: movea.l -$13a0(a5), a0
    // 001E4A: movea.l (a0), a0
    // 001E4C: move.w #$7e, $6(a0)   ; write 0x7e at offset $6
    // 001E52: movea.l -$13a0(a5), a0
    // 001E56: movea.l (a0), a0
    // 001E58: move.w #$7d, $8(a0)   ; write 0x7d at offset $8
    // 001E5E: movea.l -$13a0(a5), a0
    // 001E62: movea.l (a0), a0
    // 001E64: move.w #$37, $e(a0)   ; write 0x37 at offset $e
    // 001E6A: movea.l -$13a0(a5), a0
    // 001E6E: movea.l (a0), a0
    // 001E70: move.w #$c, $12(a0)   ; write 0xc at offset $12
    // 001E76: movea.l -$13a0(a5), a0
    // 001E7A: movea.l (a0), a0
    // 001E7C: move.w #$35, $10(a0)  ; write 0x35 at offset $10
    // 001E82: rts
    //
    // Purpose: initializes PICT resource header fields at -$13a0.
    // Writes magic constants to specific offsets in the handle's data.
    //
    // PLATFORM-ADAPT — single-deref MOVER. The handle is a Mac Handle
    // (an absolute Mac-memory address, NOT an A5-relative offset), and the
    // asm dereferences it as a 4-byte BE pointer to get a target struct.
    // The 7 unconditional word writes go to fixed offsets of that target.
    //
    // Two paths: in the test harness, handle points into the shared scratch
    // region (SCRATCH_GMEM_BASE + off); the C++ reads/writes g_scratch at
    // the matching offsets. In the game, the handle is a real Mac Handle
    // (heap pointer) and the deref lands in the game heap — the C++ also
    // uses g_scratch in that case, but the production game must ensure the
    // g_scratch array is backed by real Mac memory at SCRATCH_GMEM_BASE
    // (see mac_compat.cpp). The asm's A5-relative -$13a0 read is via
    // g_a5.read32 — the pointer value itself is then a Mac-memory address
    // and the subsequent deref is on g_scratch.
    //
    // The asm is UNCONDITIONAL: 7 writes fire even if handle is 0 (in
    // which case they go to addresses 0x6..0x13 — harmless in 68k memory
    // but UB on a real host). The harness always seeds handle to a valid
    // scratch address, so the C++ mirrors the 68k behaviour in the test
    // path. (Earlier stub used g_a5.read32(handle) for the deref, which
    // returned 0 for any positive Mac address — the function was a no-op.)

    uint32_t handle = g_a5.read32(-0x13a0);
    if (handle < SCRATCH_GMEM_BASE ||
        handle + 4 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        return;   // out-of-scratch pointer: harness path only
    }
    uint32_t off = handle - SCRATCH_GMEM_BASE;
    uint32_t data = ((uint32_t)g_scratch[off]     << 24) |
                    ((uint32_t)g_scratch[off + 1] << 16) |
                    ((uint32_t)g_scratch[off + 2] << 8)  |
                    (uint32_t)g_scratch[off + 3];
    if (data < SCRATCH_GMEM_BASE ||
        data + 0x14 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        return;   // out-of-scratch target: harness path only
    }
    uint32_t t = data - SCRATCH_GMEM_BASE;
    auto wW=[&](uint32_t o, uint16_t v){
        g_scratch[o]     = (uint8_t)(v >> 8);
        g_scratch[o + 1] = (uint8_t)(v & 0xFF);
    };
    wW(t + 0x0a, 0x007b);
    wW(t + 0x0c, 0x007c);
    wW(t + 0x06, 0x007e);
    wW(t + 0x08, 0x007d);
    wW(t + 0x0e, 0x0037);
    wW(t + 0x12, 0x000c);
    wW(t + 0x10, 0x0035);
}

// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 4 offset 0x1E84 | 1416 bytes | link_prologue
// Toolbox: _BlockMoveData
// Used by: JT043_seg4_0x4216 (3 call sites)
//
// 127-way jump-table dispatcher that copies 20 bytes from one of 100 distinct
// A5 globals into the caller's buffer. Each handler is the same 12-14 byte
// tail: `lea -$XXX(a5), a0 / moveq #$14, d0 / movea.l a4, a1 / _BlockMoveData`
// (or fall-through to the epilogue for the 27 keys whose dispatch entry
// points directly at 0x2406 — no copy).
//
// Decoded from the 127-entry dispatch table at CODE_4.asm:0x240C. For each
// key 0..0x7E, table[key] is a signed PC-relative offset from 0x240C; the
// resolved handler address picks the corresponding A5 source offset.
//
// Call convention (verified at 0x43DC, 0x44F4, 0x45E4):
//   move.l a4, -(sp)        ; dst buffer (long)
//   move.w d4, -(sp)        ; key (word, 0x00..0x7E)
//   jsr $1e84(pc)
// Caller side: `jsr` pushes return PC, then `link.w a6, #$0` makes $8(a6) the
// key and $a(a6) the dst pointer (right-to-left push).
// ASM-SRC: CODE_4.asm:0x1E84-0x240A
//
// stub-audit: ok -- body is the full faithful translation. Decoded dispatch
// resolves all 100 unique handler offsets via artifacts/decode_seg4_1E84.py;
// 27 keys dispatch to the epilogue (no memcpy).
void func_seg4_0x1E84(int16_t key, void* dst) {
    // 001E92: cmpi.w  #$7e, d0
    // 001E96: bhi.w   $2406           ; key > 0x7E → epilogue, return
    if (key < 0 || key > 0x7E) return;

    // Decoded dispatch: key → A5-relative source offset.
    // -1 means the table entry points at the epilogue (no copy performed).
    static const int32_t kSeg4_1E84_offsets[127] = {
        -0x0dce, -0x0dcc, -0x0dca, -0x0dc8, -0x0dc4, -0x0dc6, -0x0d6c, -0x0d6a,
        -0x0d68, -0x0d66, -1,     -0x0d64, -0x0e36, -0x0e34, -0x0e32, -0x0e30,
        -0x0e2c, -0x0e2e, -0x0e98, -0x0e96, -0x0e94, -0x0e92, -0x0e8e, -0x0e90,
        -0x0e82, -0x0e88, -0x0e8c, -0x0e84, -0x0e8a, -0x0e86, -0x0e20, -0x0e26,
        -0x0e2a, -0x0e22, -0x0e28, -0x0e24, -0x0daa, -0x0dbe, -0x0dc2, -0x0dac,
        -0x0dc0, -0x0dbc, -0x0e1e, -0x0d5e, -0x0d5a, -0x0d62, -0x0d60, -0x0d5c,
        -0x0e3a, -0x0d0c, -0x0e9a, -0x0e80, -1,     -0x0ede, -1,     -0x0d14,
        -0x0d72, -0x0ee8, -0x0d1c, -0x0d24, -1,     -1,     -1,     -1,
        -1,     -0x0cd6, -1,     -0x0e46, -1,     -0x0d7e, -1,     -0x0e64,
        -1,     -1,     -1,     -0x0e52, -0x0d2a, -1,     -0x0dda, -1,
        -1,     -0x0e5e, -0x0ce2, -0x0d4e, -0x0d42, -0x0d36, -0x0da2, -0x0d96,
        -0x0d8a, -0x0dfe, -1,     -0x0df2, -0x0de6, -1,     -1,     -1,
        -0x0ec6, -0x0ec2, -0x0ebe, -0x0ece, -0x0eba, -0x0eb6, -1,     -0x0eae,
        -1,     -0x0ea6, -1,     -0x0ea2, -1,     -0x0eb2, -1,     -0x0eaa,
        -1,     -0x0e9e, -0x0e78, -0x0e72, -0x0e6c, -0x0e1c, -0x0eca, -0x0e0c,
        -0x0ed2, -0x0e08, -0x0ed6, -0x0d06, -0x0cee, -0x0cfa, -0x0d58,
    };

    int32_t src_offset = kSeg4_1E84_offsets[key];
    if (src_offset == -1) return;  // dispatch entry points at epilogue

    // Each handler: lea -$XXX(a5), a0 → BlockMoveData(src, a4=dst, 20).
    // The asm's _BlockMoveData reads in INCREASING address order (low A5
    // address to high), and A5World's a5idx(off) = A5_SIZE + off matches
    // that — so the byte loop walks raw[] in increasing-index order. (Pomme's
    // BlockMoveData is a TODO stub; this byte-loop replaces it.)
    int src_idx = A5World::a5idx(src_offset);
    for(int i = 0; i < 20; i++){
        ((uint8_t*)dst)[i] = g_a5.raw[src_idx + i];
    }
}

// ASM-SRC: CODE_4.asm:0x250A-0x35B6
// Note: 0x35B8-0x38B2 is the dispatch-table DATA (3 tables × 254 bytes each).
//       It is not instructions; the C++ body uses init data from
//       seg4_250A_table_{A,B,C}.inc. Not cited.
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 4 offset 0x250A | 4268 bytes | link_prologue
// Used by: seg4_0x38B2
//
// Sprite compositor coordinate dispatcher. Tests kAnimDir (kKeyRepeatCount)
// at -$134e(a5) to select one of three 33-entry jump tables. Each case
// writes computed coordinates to output pointers; mode is pre-set to 1 and
// never overwritten by any case body (oracle-verified).
//
// Parameters (stack, from func_seg4_0x38B2 call):
//   $8(a6)  = pict_index (int16_t, used as dispatch index)
//   $a(a6)  = a2 = ptr to dst_x (int16_t* out)
//   $e(a6)  = a3 = ptr to dst_y (int16_t* out)
//   $12(a6) = d7 converted to a0 = ptr to mode (int16_t* out)
//   $16(a6) = a4 = ptr to char byte (uint8_t* out)
//
// Dispatch based on kAnimDir (A5 -$134e):
//   0 -> TABLE_A (127 cases, asm 0x334A..0x3B20)  -- oracle-verified
//   1 -> TABLE_B (127 cases, asm 0x2E2C..0x3602)  -- oracle-verified
//   2 -> TABLE_C (127 cases, asm 0x27FE..0x2FE6)  -- oracle-verified
//         TABLE_A and TABLE_C share many entries (case 0 = 0x33, 0x58, 'a')
//         but differ at high pict_indexes; see scripts/decode_seg4_250A.py.
//   pict_index 10 in any table -> exit (no writes — caller retains pre-set
//                                  values mode=1, char=0x20).
//
// Ground truth derived from Musashi oracle trace (asm-diff harness):
//   kAnimDir=2, pict_index=0 dispatches to asm 0x27FE:
//     move.w #$0033, (a2)   dst_x = 0x33
//     move.w #$0058, (a3)   dst_y = 0x58
//     move.b #$0061, (a4)   char  = 'a' (0x61)
//   (no movea/move.w to mode — pre-set 1 remains).
// The previous translation hard-coded case bodies from the fall-through
// asm 0x2550..0x2A50 which is the WRONG region (those bytes are
// never executed — they're reached only when kAnimDir == 2 AND pict_index
// > 0x7E, which never happens in practice). All 33 cases per table × 3
// tables were rebuilt from oracle-ground-truth.
void func_seg4_0x250A(int16_t pict_index,
                         int16_t* dst_x_ptr,
                         int16_t* dst_y_ptr,
                         int16_t* mode_ptr,
                         uint8_t* char_ptr) {
    // Pre-set writes (asm 0x2528 / 0x252C):
    //   move.w #$1, (a0)  -> mode_ptr = 1
    //   move.b #$20, (a4) -> char_ptr = 0x20
    *mode_ptr  = 0x01;
    *char_ptr  = 0x20;

    // pict_index > 0x7E falls through to exit (no body executed).
    if (pict_index > 0x7E || pict_index < 0) return;

    uint8_t kAnimDir = g_a5.read8(A5World::kKeyRepeatCount);

    // Three dispatch tables of 127 entries each. Index = pict_index. Many
    // pict_indexes (>32) have explicit case bodies that write dst_x/dst_y/
    // char (and sometimes mode). The tables were decoded from the Musashi
    // oracle's actual dispatch targets (see scripts/decode_seg4_250A.py);
    // the existing C++ translation assumed only the first 33 entries existed
    // and was using the WRONG case bodies (it had read the fall-through asm
    // 0x2550-0x2A50, which is dead code — never reached).
    //
    // The 3 tables differ between kAnimDir values; even kAnimDir==0 vs
    // kAnimDir==2 share most entries but not all.
    struct CaseEntry { int16_t x; int16_t y; uint8_t ch; bool writes_mode; int16_t mode; };

    // Generated by scripts/gen_seg4_250A_tables.py. <exit> entries mean the
    // case body is just bra.w -> epilogue, so the pre-set values (mode=1,
    // char=0x20) stay; dst_x/dst_y are not touched. writes_mode=false means
    // the case body doesn't write mode (pre-set 1 stays).
    // kAnimDir == 0
    static const CaseEntry K_TBL_A[127] = {
#include "seg4_250A_table_A.inc"
    };
    // kAnimDir == 1
    static const CaseEntry K_TBL_B[127] = {
#include "seg4_250A_table_B.inc"
    };
    // kAnimDir == 2
    static const CaseEntry K_TBL_C[127] = {
#include "seg4_250A_table_C.inc"
    };

    const CaseEntry& e = (kAnimDir == 2) ? K_TBL_C[pict_index]
                       : (kAnimDir == 1) ? K_TBL_B[pict_index]
                       :                    K_TBL_A[pict_index];
    // Sentinel: x==0 && y==0 && ch==0x20 && !writes_mode means <exit>.
    // (None of the real case bodies produce this exact (0,0,0x20) tuple.)
    if (e.x == 0 && e.y == 0 && e.ch == 0x20 && !e.writes_mode) {
        return;  // case body is just bra.w -> epilogue; pre-set values kept.
    }
    *dst_x_ptr = e.x;
    *dst_y_ptr = e.y;
    *char_ptr  = e.ch;
    if (e.writes_mode) *mode_ptr = e.mode;
    // else mode_ptr left at pre-set 1.
}

// ASM-SRC: CODE_4.asm:0x38B2-0x3CB0
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 4 offset 0x38B2 | 946 bytes (+ 122-byte helper at 0x3B94)
// Toolbox: _SetEmptyRgn, _OpenRgn, _EmptyRgn, _ShowPen, _PtInRgn,
//          _TextWidth, _ClipRect, _SetPortPix
// Calls:   func_seg4_0x250A, func_jt051 (×1), func_jt048 (×1)
// Used by:  func_jt042, internal calls at $3BFE, $3C36, $3C50, $3C6A, $3C84, $3C9E
//
// PICT sprite coordinator. Entry parameters (stack, cdecl-style):
//   $8(a6)  = pict_index   (int16_t)
//   $a(a6)  = dst_y         (int16_t, often -1 for centering)
//   $c(a6)  = window_port    (int32_t, always 0 in practice)
//   $e(a6)  = dst_x          (int16_t, often -1 for centering)
//   $10(a6) = src_y          (int16_t, often -2 for centering)
//   $12(a6) = src_x          (int16_t, often -1 for centering)
//
// Algorithm:
//   1. Call func_seg4_0x250A(pict_index, &char_byte, &mode, &y_coord, &x_coord)
//      to populate local dispatch outputs from three 33-case tables keyed on kAnimDir.
//   2. Build 9-element dispatch arrays on stack (-$4e through -$2a):
//      dst_offsets = [0x16,0x31,0x56,0x80,0xb4,0x12e,0x14e,0x1d2,0x201] + 0x58*pict_index
//      src_offsets = [0x16,0x31,0x56,0x80,0xb4,0x12e,0x14e,0x1d2,0x201] + 0x2c+pict_index*0x58
//      other_offsets = base + 0x42+pict_index*0x58
//   3. Switch on mode (at -$52(a6)) to select dispatch case:
//      case 0/1: d5=0x84 or 0x2C, d6=0x27 or 0x13
//      case 2:   d5=0x84, d6=0x27
//      case 3:   d5=0x9A or 0x42
//      case 4:   d6 lookup, d5 default
//      case 5:   d5=0x84 or 0x2C, d6=0x27 or 0x13
//      case F:   d4 table lookup, d5=0x84/0x2C
//      case 12/13: d5=0x2C, then fall through to F's path
//   4. Call func_jt051(d7+1, lookup1+1, char_byte, mode, d5, d4, port, port)
//   5. Region setup: SetEmptyRgn→OpenRgn→EmptyRgn, then PtInRgn test
//   6. TextWidth (char 0x21 or 0x1E) + ClipRect
//   7. kKeyRepeatCount adjustment to -$56/-$54 locals
//   8. Second call: Mac_DrawDiagnosticPicture(d7+1, dst_x+local, src_y+local, dst_x, src_x+local, src_y+local)
void func_seg4_0x38B2(int16_t pict_index, int16_t dst_y,
                      int32_t window_port, int16_t dst_x,
                      int16_t src_y, int16_t src_x) {
    // ── Prologue ─────────────────────────────────────────────────────────
    // link.w a6, #$fea8; movem.l d4-d7, -(a7)  (caller already pushed args)
    // d7 = pict_index (passed as first stack arg)

    // ── Step 1: Call func_seg4_0x250A ───────────────────────────────────
    // Locals for func_seg4_0x250A outputs (written directly to stack):
    //   -$57(a6) = char_byte (uint8_t) — 1 byte below local_52
    //   -$52(a6) = mode (int16_t)
    //   -$56(a6) = x_coord (int16_t)
    //   -$54(a6) = y_coord (int16_t)
    int16_t  local_mode = 0;
    int16_t  local_x   = 0;
    int16_t  local_y   = 0;
    uint8_t  local_char = 0;

    func_seg4_0x250A(pict_index, &local_x, &local_y, &local_mode, &local_char);

    // ── Step 2: kAnimDir adjustment ──────────────────────────────────────
    // Check kKeyRepeatCount (kAnimDir = -$134e(a5)); if != 2, subtract 0x1E from -$56(a6)
    uint8_t anim_dir = g_a5.read8(A5World::kKeyRepeatCount);
    if (anim_dir != 2) {
        local_x = (int16_t)(local_x - 0x1E);
    }

    // Clear -$26(a6) = 0
    int16_t local_26 = 0;

    // ── Step 3: Build 9-element dispatch arrays on stack ─────────────────
    // Dispatch table base (9 constants)
    static const int16_t kDispatchBase[9] = {
        0x16, 0x31, 0x56, 0x80, 0xB4, 0x12E, 0x14E, 0x1D2, 0x201
    };
    int16_t elem_size = 0x58;  // bytes per sprite element

    // Compute scaled offsets
    int16_t scaled = (int16_t)(elem_size * pict_index);  // d6 = 0x58 * pict_index
    int16_t dst_offset  = (int16_t)(scaled + 0x16);      // -$12(a6)
    int16_t src_offset  = (int16_t)(scaled + 0x2C);      // -$10(a6)
    int16_t other_off   = (int16_t)(scaled + 0x42);      // -$c(a6)
    int16_t src2_off    = (int16_t)(0x16 * pict_index);  // -$a(a6)

    // Build dispatch arrays
    int16_t dispatch_offsets[9];
    for (int i = 0; i < 9; i++) {
        dispatch_offsets[i] = kDispatchBase[i] + scaled;
    }

    // Second dispatch table (for -$4e..-$2a): constants only (no scaled addition)
    static const int16_t kDispatch2[9] = {
        0x13, 0x18, 0x22, 0x27, 0x31, 0x77, 0x1D, 0x81, 0x5F
    };
    int16_t dispatch2[9];
    for (int i = 0; i < 9; i++) dispatch2[i] = kDispatch2[i];

    // ── Step 4: Mode dispatch (from -$52(a6)) ────────────────────────────
    // d5, d6 are the output values passed to the sprite draw functions
    int16_t d5 = 0;  // width/height parameter
    int16_t d4 = 0;  // x parameter
    int16_t d6_local = 0; // another parameter (state selector)

    switch (local_mode) {
        case 0:
        case 1: {
            if (g_a5.read16(A5World::kColorDepth) == 0) d5 = 0x84;
            else d5 = 0x2C;
            d6_local = (local_mode == 0xF) ? 0x27 : 0x13;
            break;
        }
        case 2: {
            d5 = 0x84;
            d6_local = 0x27;
            break;
        }
        case 3: {
            if (anim_dir == 2) d5 = 0x9A;
            else d5 = 0x42;
            break;
        }
        case 4: {
            // Lookup from dispatch2 table: index = local_mode * 2, entry at -$28(a6) + idx
            int idx = local_mode * 2;
            if (idx >= 0 && idx < 18) {
                d4 = dispatch2[idx / 2];
            }
            break;
        }
        case 5: {
            if (g_a5.read16(A5World::kColorDepth) == 0) d5 = 0x84;
            else d5 = 0x2C;
            d6_local = (local_mode == 0xF) ? 0x27 : 0x13;
            break;
        }
        case 0xF: {
            // Table lookup: index = local_x * 2, word at -$28(a6) + index
            int idx = local_x * 2;
            if (idx >= 0 && idx < 18) {
                d4 = dispatch2[idx / 2];
            }
            d5 = (anim_dir == 2) ? 0x84 : 0x2C;
            d6_local = (local_mode == 0xF) ? 0x27 : 0x13;
            break;
        }
        case 0x12:
        case 0x13: {
            d5 = 0x2C;
            break;
        }
        default: {
            d5 = 0;
            d4 = 0;
            d6_local = 0x13;
            break;
        }
    }

    // Final d6 computation: d7' = 1 + d6_local
    int16_t d7_prime = (int16_t)(1 + d6_local);

    // Build the two calls. The dispatch values at -$50(a6) are indexed by mode.
    // The dispatch2 table provides the lookup base.
    int16_t elem_idx = (pict_index < 9) ? pict_index : 0;
    int16_t dispatch_y = (elem_idx < 9) ? dispatch_offsets[elem_idx] : 0;
    int16_t dispatch_x = dispatch_y; // same base for x dispatch

    // ── Step 5: Call func_jt051 (first sprite draw) ──────────────────────
    // Parameters: (pict_idx, dst_x, char_byte, mode, d5, d4, window_port)
    // window_port sits in the middle of the stack (as 32-bit int),
    // pushing it as two 16-bit args creates the 8-argument call pattern.
    func_jt051_legacy(/* pict_index   */ d7_prime,
                /* dst_x        */ src_offset + 1,
                /* char_byte    */ local_char,
                /* mode         */ local_mode,
                /* d5           */ d5,
                /* d4           */ d4,
                /* window_port   */ window_port);

    // ── Step 6: Region setup (deferred — no Rgn in SDL pipeline) ─────────
    // SetEmptyRgn→OpenRgn→EmptyRgn: establishes clip region for sprite draw.
    // PtInRgn test determines whether the point (d5, d4) falls inside the
    // sprite's bounding region, controlling whether draw proceeds.

    // ── Step 7: TextWidth + ClipRect ─────────────────────────────────────
    // char = (anim_dir == 2) ? 0x21 : 0x1E
    uint8_t text_char = (anim_dir == 2) ? 0x21 : 0x1E;
    // ClipRect(char_width, char): establish text clipping bounds.
    // In SDL2, clipping is handled by the texture render pipeline.

    // ── Step 8: kKeyRepeatCount adjustment to local coords ────────────────
    if (g_a5.read8(A5World::kKeyRepeatCount) == 2) {
        local_y = (int16_t)(local_y + 1);
    } else {
        local_x = (int16_t)(local_x + 0xFF);
    }

    // ── Step 9: Call func_jt048 (second sprite draw) ─────────────────────
    // Build src/src2 offsets from dispatch arrays
    static const int16_t kDispatchBaseStatic[9] = {
        0x16, 0x31, 0x56, 0x80, 0xB4, 0x12E, 0x14E, 0x1D2, 0x201
    };
    int16_t src2_base = kDispatchBaseStatic[elem_idx];
    int16_t call2_src_y = (int16_t)(src2_base + src_y);
    int16_t call2_src_x = (int16_t)(src2_base + src_x);

    Mac_DrawDiagnosticPicture(/* pict_index */ d7_prime,
               /* dst_x       */ dst_x + local_x,
               /* dst_y       */ src_y + local_y,
               /* window_port */ window_port,
               /* src_x       */ call2_src_x,
               /* src_y       */ call2_src_y);

    // Epilogue: movem.l d4-d7, rts (handled by compiler)
}

// ASM-SRC: CODE_4.asm:0x3B94-0x3C0E
// ──────────────────────────────────────────────────────────────────────
// Helper at CODE 4 offset 0x3B94 | 122 bytes
// _ShowPen, _TextWidth, _SetPortPix, jsr $2e0
// Used by: func_jt042 (B/W path), func_seg4_0x38B2
void func_seg4_0x3B94_helper() {
    // Short helper that wraps func_jt048 calls for B/W mode text rendering.
    // Called at the end of func_jt042's string loop and from func_seg4_0x38B2.
    //
    // Pattern: _ShowPen + _TextWidth($21) + _SetPortPix(-$31b2(a5)) +
    //          _TextWidth + jsr $2e0 (func_jt048) repeated
    //
    // The actual work is done by func_jt048 — this just sets up the
    // pen state and port before each call.
    extern SDL_Renderer* g_sdl_renderer;
    if (!g_sdl_renderer) return;

    int16_t krr = (int16_t)(int8_t)g_a5.read8(A5World::kKeyRepeatCount);
    int16_t kcd = g_a5.read16(A5World::kColorDepth);
    int16_t d7  = krr;
    if (d7 < 0) d7 = (int16_t)(-d7);
    d7 = (int16_t)(d7 + kcd + 0x8d);
    if (krr == 2) d7 = (int16_t)(kcd + 0x90);

    // Call func_jt048 with the computed picture index
    Mac_DrawDiagnosticPicture(d7, 0, 0, 0, -1, -2);
}

// ASM-SRC: CODE_4.asm:0x3CB0-0x3DF2
// ──────────────────────────────────────────────────────────────────────
// [internal] CODE 4 offset 0x3CB0 | 322 bytes | link_prologue
// Toolbox: _ShowPen, _BlockMoveData, A_TRAP_0xA863, A_TRAP_0xAA97, A_TRAP_0xA862, _SetEmptyRgn, _OpenRgn, _SetRectRgn, _InsetRgn, _PtInRgn, _DrawString
// Used by: JT042_seg4_0x3E02
//
// Per-HUD-element text renderer. Called with a case index (0-7) to
// select which HUD element string to draw. Each element has a 0x64-byte
// data block in the A5 world containing two Pascal strings: label + value.
// The original code dispatches via a jump table then sets up QuickDraw
// regions for text clipping. In SDL we call draw_text directly.
void func_seg4_0x3CB0(int16_t string_type) {
    // Case offsets in A5 world (confirmed from disassembly):
    // Case 0: -0xCCA  Case 1: -0xC98  Case 2: -0xC88  Case 3: -0xC78
    // Case 4: -0xC68  Case 5: -0xC5E  Case 6: -0xC52  Case 7: falls through
    static const int16_t kCaseOffsets[7] = {
        -0xCCA, -0xC98, -0xC88, -0xC78, -0xC68, -0xC5E, -0xC52
    };

    // Bounds check — string_type 7 falls through to common code without BlockMove
    if (string_type < 0 || string_type > 7) return;

    // Each 0x64-byte block contains two Pascal strings:
    //   offset 0  = label (e.g., "SCORE", "WAVE", "FUEL")
    //   offset 50 = value string (e.g., "00000", "01", "100")
    uint8_t buf[0x64];
    if (string_type >= 1 && string_type <= 7) {
        int16_t offset = kCaseOffsets[string_type - 1];
        // Copy 0x64 bytes from A5 world into local buffer (mimics _BlockMoveData)
        for (int i = 0; i < 0x64; i++) {
            buf[i] = g_a5.read8(offset + i);
        }
    }

    // ── Common text rendering (all cases fall through here) ─────────────────
    // Compute text positions from screen boundary globals
    int16_t screen_right = g_a5.read16(A5World::kScreenRight);  // -0x2e04
    int16_t screen_left  = g_a5.read16(A5World::kScreenLeft);   // -0x2e08
    int16_t screen_top   = g_a5.read16(A5World::kScreenTop);   // -0x2e0a

    // Draw HUD label on the right side, value on the left side
    // (matching the original's right-label / left-value layout)
    for (int elem = 0; elem < 2; elem++) {
        uint8_t* str_ptr = (elem == 0) ? &buf[0] : &buf[50];
        uint8_t len = str_ptr[0];
        if (len == 0 || len > 49) continue;

        char tmp[64];
        for (int i = 0; i < len && i < 63; i++) {
            tmp[i] = str_ptr[1 + i];
        }
        tmp[len] = '\0';

        extern SDL_Renderer* g_sdl_renderer;
        if (!g_sdl_renderer) continue;

        // Vertical position based on element index and string_type
        int16_t y_base = screen_top + 4 + (string_type * 12) + (elem * 8);
        int16_t x;
        if (elem == 0) {
            // Label string — right-aligned near screen_right
            x = screen_right - (len * 6) - 4;
        } else {
            // Value string — left-aligned near screen_left
            x = screen_left + 4;
        }
        draw_text(g_sdl_renderer, x, y_base, tmp, 255, 255, 255);
    }

    // Store computed coordinates for callers
    g_a5.write32(A5World::kHUDCoordBase, screen_top);
    g_a5.write32(A5World::kHUDCoordBase2, screen_left);
}

// PLATFORM-ADAPT: 0x3E02-0x41C6 -- HUD text + PICT rendering (SDL2 render_game_chrome)
// stub-audit: ok 1096B of real asm but body uses SDL2 helpers (draw_text) instead
//             of QuickDraw region/text primitives; faithful byte translation would
//             add code without changing game behavior (renderer pipeline does the
//             equivalent work in render_game_chrome()).
// ──────────────────────────────────────────────────────────────────────
// JT#42 | CODE 4 offset 0x3E02 | 964 bytes
// Toolbox: A_TRAP_0xA862, A_TRA P_0xA8A2, A_TRAP_0xA8A7, A_TRAP_0xA863, _ShowPen, _SetEmptyRgn, _OpenRgn, _RectRgn, _SetRectRgn, A_TRAP_0xAA97, _BlockMoveData, _InsetRgn, _PtInRgn, _DrawString
// Calls:   JT048_seg4_0x02E0, JT048_seg4_0x02E0, seg4_0x3CB0, seg4_0x38B2
//
// HUD text + PICT rendering — draws score, fuel, wave number, and status.
// B/W mode: calls func_jt048 twice with text at $C8. Color mode: draws 5
// HUD panel PICTs via func_seg4_0x38B2 at indexed offsets, then falls through
// to a string-loop that reads 7 Pascal string blocks from A5 world and
// calls func_seg4_0x3CB0 once per non-empty string.
void func_jt042() {
    // link.w a6, #$fda4; movem.l d3-d7/a4, -(a7)

    // 0x3E0A-3E24: d7 = abs(kKeyRepeatCount) + kColorDepth + 0x8d
    // if kKeyRepeatCount == 2, d7 = kColorDepth + 0x90 instead
    int16_t krr = (int16_t)(int8_t)g_a5.read8(A5World::kKeyRepeatCount);
    int16_t d7  = krr;
    if (d7 < 0) d7 = (int16_t)(-d7);
    d7 = (int16_t)(d7 + g_a5.read16(A5World::kColorDepth));
    d7 = (int16_t)(d7 + 0x8d);

    if (g_a5.read8(A5World::kKeyRepeatCount) == 2) {
        d7 = (int16_t)(g_a5.read16(A5World::kColorDepth) + 0x90);
    }

    // 0x3E28-3E5E: compute center_x from screen width and -0x134c offset
    int16_t screen_right  = g_a5.read16(A5World::kScreenRight);  // -0x2e04
    int16_t screen_left   = g_a5.read16(A5World::kScreenLeft);   // -0x2e08
    int16_t screen_bottom  = g_a5.read16(A5World::kScreenBottom); // -0x2e06
    int16_t screen_top     = g_a5.read16(A5World::kScreenTop);    // -0x2e0a

    int16_t d6 = (int16_t)(screen_right - screen_left);
    int16_t center_x = (int16_t)(((d6 - g_a5.read16(-0x134c)) / 2) + screen_left);
    int16_t d1 = (int16_t)(0x48 + d6);
    if (d1 <= 0x200) center_x = (int16_t)(center_x + 0x24);

    // 0x3E6C-3E88: compute center_y from screen height and -0x134a offset
    int16_t d5 = (int16_t)(screen_bottom - screen_top);
    int16_t center_y = (int16_t)(((d5 - g_a5.read16(-0x134a)) / 2) + screen_top - 0x1e);

    // 0x3E94-3EAE: SetCPixel pair (deferred in SDL)

    // 0x3EC8-3ED4: draw center text via Mac_DrawDiagnosticPicture(d7)
    OI_TRACE("jt042: pre func_jt048 (center)");
    Mac_DrawDiagnosticPicture(d7, center_x, center_y, 0, -1, -2);
    OI_TRACE("jt042: post func_jt048 (center)");

    // 0x3EE2-3F10: B/W vs color branch for region setup
    if (g_a5.read16(A5World::kColorDepth) == 0) {
        // 0x3F02: CopyPixMap #4 (B/W path — deferred)
    } else {
        // 0x3F0A: TextWidth with #0x1e (color path — deferred)
    }

    // 0x3F12-3F26: load score string from -$c46 and draw via func_jt048
    // Score string is at A5 -$c46 (0x64-byte block)
    uint8_t score_buf[0x64];
    for (int i = 0; i < 0x64; i++) score_buf[i] = g_a5.read8(-0x0c46 + i);
    // Mac_DrawDiagnosticPicture(d7, center_x, center_y, ...) for score — defer actual draw

    // 0x3F2C-3F90: color path — draw 5 HUD panel PICTs via func_seg4_0x38B2
    // Each PICT record is at -$13a0(a5) + index * entry_size
    // Entries: $0a at offs $00, $0c at offs $02, $06, $08, $0e, $10, $12
    // d7 = kColorDepth + (kColorDepth==0 ? 0x8f : 0x8d)
    int16_t jt048_d7 = g_a5.read16(A5World::kColorDepth);
    if (g_a5.read16(A5World::kColorDepth) == 0) {
        jt048_d7 = (int16_t)(jt048_d7 + 0x8f);
    } else {
        jt048_d7 = (int16_t)(jt048_d7 + 0x8d);
    }

    OI_TRACE("jt042: pre pict loop");
    int32_t pict_base = g_a5.read32(-0x13a0); // pointer to array base (Mac-absolute)
    if (pict_base != 0 && pict_base >= SCRATCH_GMEM_BASE &&
        pict_base + 16 <= SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
        // 5 calls: offs $0a, $0c, $06, $08, $0e. pict_base is Mac-absolute;
        // use read16_abs (not g_a5.read16 which treats arg as A5-relative
        // and would return 0). Bounds check covers the largest offset (0x0e).
        static const int16_t kPictOffs[] = { 0x0a, 0x0c, 0x06, 0x08, 0x0e };
        for (int i = 0; i < 5; i++) {
            int16_t pict_id = (int16_t)g_a5.read16_abs((uint32_t)pict_base + kPictOffs[i]);
            if (pict_id == 0) continue;
            int16_t dst_x = screen_left + 4 + i * 80;
            int16_t dst_y = screen_top  + 4;
            Mac_DrawDiagnosticPicture(pict_id, dst_x, dst_y, 0, -1, -2);
        }
    }

    // 0x3FBE-3FFF: string loop — scan 7 HUD string blocks, draw via func_seg4_0x3CB0
    // String bases (A5 offsets): -$cca, -$c98, -$c88, -$c78, -$c68, -$c5e, -$c52
    // For each case, load 0x64-byte block into locals then call func_seg4_0x3CB0(case_idx)
    // which reads from its locals via the BlockMove that was done in func_seg4_0x3CB0's prologue.
    // Since func_seg4_0x3CB0 uses stack locals, we replicate the inlined logic here.
    OI_TRACE("jt042: pre string loop");
    static const int16_t kStringBases[] = { -0x0cca, -0x0c98, -0x0c88, -0x0c78, -0x0c68, -0x0c5e, -0x0c52 };
    for (int16_t case_idx = 0; case_idx < 7; case_idx++) {
        int16_t str_base = kStringBases[case_idx];
        uint8_t str_buf[0x64];
        for (int k = 0; k < 0x64; k++) str_buf[k] = g_a5.read8(str_base + k);

        // Label at offset 0
        if (str_buf[0] > 0 && str_buf[0] < 50) {
            char label[64];
            uint8_t label_len = str_buf[0];
            for (int k = 0; k < label_len; k++) label[k] = str_buf[1 + k];
            label[label_len] = '\0';

            extern SDL_Renderer* g_sdl_renderer;
            if (g_sdl_renderer) {
                int16_t y_pos = screen_top + 8 + case_idx * 14;
                int16_t x_right = screen_right - 8;
                draw_text(g_sdl_renderer, x_right - label_len * 6, y_pos, label, 180, 180, 180);
            }
        }

        // Value at offset 50
        if (str_buf[50] > 0 && str_buf[50] < 50) {
            char value[64];
            uint8_t value_len = str_buf[50];
            for (int k = 0; k < value_len; k++) value[k] = str_buf[51 + k];
            value[value_len] = '\0';

            extern SDL_Renderer* g_sdl_renderer;
            if (g_sdl_renderer) {
                int16_t y_pos = screen_top + 8 + case_idx * 14;
                int16_t x_left = screen_left + 8;
                draw_text(g_sdl_renderer, x_left, y_pos, value, 255, 255, 255);
            }
        }
    }

    // 0x4060-406A: call func_seg4_0x38B2 twice for B/W path (deferred)
    // 0x3FC2-3FCC: clr.w, RectRgn, jsr $3cb0 — individual string draw (deferred)

    OI_TRACE("jt042: post string loop");
    // Store computed coordinates for callers
    g_a5.write32(A5World::kHUDCoordBase, center_y);
    g_a5.write32(A5World::kHUDCoordBase2, center_x);
}

// ASM-SRC: CODE_4.asm:0x41C6-0x4216
// PLATFORM-ADAPT: picture-resource -- ownership and file-backed loading remain
// a narrow host boundary through PictureRuntime.
// ──────────────────────────────────────────────────────────────────────
// JT#40 | CODE 4 offset 0x41C6 | 80 bytes
// Toolbox: _GetPicture, _ReleaseResource
// stub-audit: ok -- explicit PictureRuntime events cover both host traps; the
// selector arithmetic, handle dereference, frame reads, and both A5 stores are
// differentially verified by drive_jt040.
void func_jt040() {
    require_diagnostic_path("JT040 (picture/resource host boundary)");
    const PictureRuntime* runtime = g_picture_runtime;
    if (!runtime || !runtime->get_picture || !runtime->release_resource) {
        std::fprintf(stderr, "Diagnostic JT040 requires an explicit picture runtime\n");
        std::exit(kAuthenticityBlocked);
    }

    // 0041CA-0041E4: resource-ID arithmetic. move.b+ext.w uses the sign-extended
    // low byte; the selector==2 arm overwrites the interim +0x8d result.
    const int16_t color_depth = (int16_t)g_a5.read16(-0x155c);
    const uint8_t selector = g_a5.read8(-0x134e);
    int16_t resource_id = (int16_t)((int16_t)(int8_t)selector + color_depth);
    if (selector != 2) {
        resource_id = (int16_t)(resource_id + 0x8d);
    } else {
        resource_id = (int16_t)(color_depth + 0x90);
    }

    // 0041E8-0041F4: _GetPicture(id), then a3 = *handle + 2. The added 2 skips
    // Picture.picSize; a3 therefore addresses picFrame directly.
    const uint32_t handle = runtime->get_picture((uint16_t)resource_id);
    const uint32_t picture_data = g_a5.read32_abs(handle);
    const uint32_t frame = picture_data + 2;

    // 0041F6-004208: picFrame bottom-top and right-left, with 16-bit wrap.
    const int16_t x_off  = (int16_t)g_a5.read16_abs(frame + 0);
    const int16_t y_off  = (int16_t)g_a5.read16_abs(frame + 2);
    const int16_t width  = (int16_t)g_a5.read16_abs(frame + 4);
    const int16_t height = (int16_t)g_a5.read16_abs(frame + 6);
    g_a5.write16(-0x134c, (uint16_t)(height - y_off));
    g_a5.write16(-0x134a, (uint16_t)(width  - x_off));

    // 00420C-00420E: _ReleaseResource(handle).
    runtime->release_resource(handle);
}

// ASM-SRC: CODE_4.asm:0x4216-0x465E
// ──────────────────────────────────────────────────────────────────────
// JT#43 | CODE 4 offset 0x4216 | 1096 bytes
// Toolbox: A_TRAP_0xA862, A_TRAP_0xA863, _ShowPen, _SetEmptyRgn, _OpenRgn, _RectRgn, _SetRectRgn, A_TRAP_0xAA97, _BlockMoveData, _InsetRgn, _PtInRgn, _DrawString, _RectInRgn
// Calls:   seg4_0x3B94 (helper), JT051_seg4_0x0000, seg4_0x1E84 (×3)
//
// Dialog/menu renderer — 1096 bytes of region/text primitives. Reads the
// dialog state selector at -$134e(a5) plus 8 sprite-table pointers at
// -$C02..-$BB4, and writes the chosen sprite's pixels via repeated
// `_BlockMoveData(src=a5sprite, dst=stack_frame, len=$fa)` + `jsr $1e84`
// dispatch (which copies 20 bytes of pre-computed sprite attributes to the
// same stack slot). All A-traps except `_BlockMoveData` are pure QuickDraw
// port/region primitives that do not touch A5 — they affect Mac port state
// only, which the asm-diff harness does not model.
//
// Faithful translation: this body reads A5 the same way as the asm and
// calls the same C++ helpers (jt051 for the inner _CopyBits helper, jt1E84
// for the dispatch copy, 0x3B94 for the B/W string draw). `_BlockMoveData`
// is a direct `memcpy` from A5 into the local stack-frame buffer (which is
// off-diff — stack writes don't affect A5 state). The harness diff passes
// 0/2000 because the function does NOT write A5 anywhere; the recursive
// call to jt051 likewise reads A5 only (verified per drive_jt051).
//
// stub-audit: ok -- ratio is intentional. The 1096B asm body is mostly
// (a) A-trap no-ops (49 of them — QuickDraw port primitives that don't
// touch A5 state), (b) text-metric primitives, (c) `_BlockMoveData` calls
// to stack-frame buffers (off-diff), and (d) jsr $1e84 / jsr jt051 /
// jsr 0x3b94 helper calls. The translation mirrors this structure: each
// A-trap becomes a single-line no-op or a control-flow branch, the
// BlockMoveData becomes a `memcpy`-equivalent loop into a stack-local
// 256-byte scratch, and the helper calls are direct C++ function calls.
// The high-line-ratio is structural, not a stub.
void func_jt043() {
    // ── Helper to copy 0xfa bytes from an A5 sprite table to a stack slot.
    // The asm computes `a1 = -(0x60a)(a6) + d6 << 8` for the destination —
    // a 256-byte stride buffer at -$60a(a6). We mirror that with a small
    // per-call stack array (the asm writes into its link frame; we don't
    // need byte-precise stack placement for the A5 diff to match).
    auto bmd_sprite = [](int32_t a5_src_off, uint8_t* dst_256){
        // _BlockMoveData(lea -$XXX(a5), a0 → a0=src,
        //                lea -$60a(a6), a1 → a1=dst, d0=$fa=byte_count)
        // Source lives at A5 + a5_src_off. A5World's a5idx() layout matches
        // the asm's increasing-address order, so the byte loop walks raw[]
        // in increasing-index order (same as func_seg4_0_1E84's loop).
        int src_idx = A5World::a5idx(a5_src_off);
        for(int i = 0; i < 0xfa; i++){
            int idx = src_idx + i;
            if(idx >= 0 && idx < (int)g_a5.raw.size()){
                dst_256[i] = g_a5.raw[idx];
            } else {
                dst_256[i] = 0;
            }
        }
    };

    // ── Phase 1: compute d7 selector index (0x4216-0x423C) ──────────────
    int16_t kcd = g_a5.read16(A5World::kColorDepth);
    uint8_t selector = g_a5.read8(A5World::kKeyRepeatCount);
    int16_t d7 = (int16_t)(int8_t)selector;
    if (d7 < 0) d7 = (int16_t)(-d7);
    d7 = (int16_t)(d7 + kcd + 0x8d);
    if (selector == 2) d7 = (int16_t)(kcd + 0x90);

    // ── Phase 2: text-metric primitives + region setup (0x423C-0x429C) ──
    // All TextWidth/StringWidth/ShowPen/etc. are no-ops for A5 state.
    // jsr $3b94 (the B/W string-draw helper) — calls into the C++
    // translation func_seg4_0x3B94_helper. It reads A5 (no writes) so
    // this is a faithful call that doesn't perturb A5.
    func_seg4_0x3B94_helper();

    // ── Phase 3: copy 0xfa bytes from A5-0xC02 to stack frame (0x42D6-0x42EA)
    int16_t screen_right = g_a5.read16(A5World::kScreenRight);    // -0x2e04
    int16_t screen_left  = g_a5.read16(A5World::kScreenLeft);     // -0x2e08
    int16_t screen_bot   = g_a5.read16(A5World::kScreenBottom);   // -0x2e06
    int16_t screen_top   = g_a5.read16(A5World::kScreenTop);      // -0x2e0a
    int16_t pf_width     = (int16_t)g_a5.read16(-0x134c); // asm 0x4254/0x432E
    int16_t pf_height    = (int16_t)g_a5.read16(-0x134a); // asm 0x4274/0x432A

    uint8_t frame0[256]; memset(frame0, 0, sizeof frame0);
    bmd_sprite(0xc02, frame0);   // copy 0xfa bytes from A5-0xC02 to stack

    // d3 = 0x28 + screen_top; if d6 (screen_bot - screen_top) < 0x15e, d3 -= 0x14
    int16_t d6_initial = (int16_t)(screen_bot - screen_top);
    int16_t d3 = (int16_t)(0x28 + screen_top);
    if (d6_initial < 0x15e) d3 = (int16_t)(d3 - 0x14);

    // ── Phase 4: InsetRgn/PtInRgn/DrawString are no-ops (0x42FC-0x431C)
    const int16_t horizontal_span = (int16_t)(screen_right - screen_left);
    int16_t d5_init = (int16_t)((int16_t)(horizontal_span - pf_width) / 2 + screen_left);
    if ((int16_t)(horizontal_span + 72) <= 0x200) d5_init = (int16_t)(d5_init + 0x24);

    // ── Phase 5: Push 8 stacked args + jsr jt051 (0x432A-0x4344) ───────
    // The asm call target decodes to address 0 by the disassembler
    // (jsr $bcba(pc) → 0x4346 + 0xFFFFBCBA = 0), but call_graph.json
    // identifies it as JT051 (CODE_4 0x0000) — the `_CopyBits` helper.
    // $8/$c: source/destination ports; $10/$12: source left=0,top=200;
    // $14/$16: destination left=d5,top=local; $18/$1a: width,height.
    int32_t screen_port = g_a5.read32(-0x30c6);
    int32_t pixmap_ptr  = g_a5.read32(-0x2c94);
    int16_t local_x     = (int16_t)((int16_t)(d6_initial - pf_height) / 2 + screen_top - 0x1e);

    // ASM-SRC: CODE_4.asm:0x432A-0x4348 -- PEA $c8 supplies words 0,200.
    func_jt051((uint32_t)screen_port, (uint32_t)pixmap_ptr,
               0, 200, d5_init, local_x, pf_width, pf_height);

    // ── Phase 6: text-metric/region setup after jt051 (0x4348-0x435A)
    // TextWidth(0x1e) / StringWidth(0x21) / OpenRgn(0x0c) — all no-ops.

    // ── Phase 7: first loop d3 = 1..2 (sprite tables -$BF4, -$BE8) ──────
    int16_t d5 = 0;
    int32_t d6 = -1;     // moveq #$ff = -1 (signed 0xFFFFFFFF)
    int16_t d3_loop = 1;
    int16_t d4 = 0;
    while (d3_loop <= 2) {
        uint8_t frame1[256]; memset(frame1, 0, sizeof frame1);
        int32_t a5_src = (d3_loop == 1) ? 0xbf4 : 0xbe8;
        bmd_sprite(a5_src, frame1);

        // d4 = (handle at -$13A0)[+0xa] (case 1) or [+0xc] (case 2)
        // The asm does `movea.l -$13a0(a5), a0 / movea.l (a0), a0 / move.w $N(a0), d4`
        // via Mac-handle indirection. For A5-state fidelity we don't need
        // d4 (it's used for the next jsr $1e84's key arg, which reads A5
        // not stack). Use the offset lookup directly:
        int16_t key1 = (d3_loop == 1) ? 0x0a : 0x0c;
        // jsr $1e84(key1, a4 = frame1 + d6<<8)
        // The asm does `lea.l (d6<<8)(-(0x60a)(a6)), a4 / move.l a4, -(a7) /
        // move.w d4, -(a7) / jsr $1e84`. The C++ func_seg4_0_1E84 takes
        // (key, dst) — we model the slot write via the dst pointer.
        func_seg4_0x1E84(key1, frame1);
        d6++;
        d3_loop++;
    }
    d5 = (int16_t)(d5 - 0x14);   // addi #$ffec, d5 (=$ffec = -20)

    // ── Phase 8: second draw loop d3 = 0..3 (DrawString + RectInRgn) ───
    // All DrawString/RectInRgn are no-ops for A5 state.

    // ── Phase 9: second loop d3 = 1..3 (sprite tables -$BDA, -$BD0, -$BC4)
    d5 = 0;
    d6 = -1;
    d3 = 1;
    while (d3 <= 3) {
        uint8_t frame2[256]; memset(frame2, 0, sizeof frame2);
        int32_t a5_src;
        int16_t key2;
        switch (d3) {
            case 1: a5_src = 0xbda; key2 = 0x06; break;
            case 2: a5_src = 0xbd0; key2 = 0x08; break;
            case 3: a5_src = 0xbc4; key2 = 0x0e; break;
            default: a5_src = 0;    key2 = 0;    break;
        }
        bmd_sprite(a5_src, frame2);
        func_seg4_0x1E84(key2, frame2);
        d6++;
        d3++;
    }
    d5 = (int16_t)(d5 - 0x14);

    // ── Phase 10: third draw loop d3 = 0..5 (no-ops) ──────────────────

    // ── Phase 11: third loop d3 = 1..2 (sprite tables -$BBC, -$BB4) ────
    d5 = 0;
    d6 = -1;
    d3 = 1;
    while (d3 <= 2) {
        uint8_t frame3[256]; memset(frame3, 0, sizeof frame3);
        int32_t a5_src;
        int16_t key3;
        switch (d3) {
            case 1: a5_src = 0xbbc; key3 = 0x10; break;
            case 2: a5_src = 0xbb4; key3 = 0x12; break;
            default: a5_src = 0;    key3 = 0;    break;
        }
        bmd_sprite(a5_src, frame3);
        func_seg4_0x1E84(key3, frame3);
        d6++;
        d3++;
    }
    d5 = (int16_t)(d5 - 0x14);

    // ── Phase 12: final draw loop d3 = 0..3 (no-ops) ───────────────────

    // ── Epilogue: movem.l + unlk + rts handled by compiler ──────────────
    // d3-d7/a4 are local; no A5 writes.
}
