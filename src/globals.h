#pragma once
// =============================================================================
// globals.h — Operation Intercept A5 World (Mac global variable area)
//
// On Classic Mac, A5 points to a fixed memory region:
//   - BELOW A5: global variables (12808 bytes)
//   - ABOVE A5: jump table (offset +32, size depends on segment count)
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
#include "entity.h"

// Forward declarations for the Mac-absolute read helpers (read32_abs /
// read16_abs) below. These are defined in mac_compat.cpp alongside g_scratch
// storage. Forward-declaring here keeps the helpers inline in the header so
// the asm-diff harness can use them without a separate TU.
extern const uint32_t SCRATCH_GMEM_BASE;
extern const uint32_t MAC_A5_BASE;
extern uint8_t g_scratch[];
extern const int      SCRATCH_BYTES;

// PLATFORM-ADAPT: mac-lowmem -- Classic Mac low-memory globals window.
// On a real Mac, addresses 0x0000-0x0FFF hold system globals the Toolbox and
// applications read directly with absolute-short addressing (`move.w $15a.w,
// d0` = SysVersion). The 68k side of the asm-diff harness reads those bytes
// straight out of g_mem[0x0000..]; the C++ side reads the same bytes here.
// Production initialises this window once (mac_lowmem_init) to describe the
// machine we claim to be. Every documented offset used by the translation is
// named in the kLowMem* constants below.
extern const int LOWMEM_BYTES;             // 0x1000
extern uint8_t   g_lowmem[];

// Named low-memory globals touched by the CODE_2 Gestalt fallback
// (CODE_2.asm:0x1478-0x15BE). Addresses are the canonical Inside Macintosh
// ones.
enum : uint32_t {
    kLowMemMemTop      = 0x0108,  // .l  top of physical RAM
    kLowMemCPUFlag     = 0x012F,  // .b  0=68000 1=68010 2=68020 3=68030 4=68040
    kLowMemSysVersion  = 0x015A,  // .w  System file version (BCD, e.g. 0x0700)
    kLowMemSPConfig    = 0x01FB,  // .b  serial-port config nibbles
    kLowMemKbdType     = 0x021E,  // .b  keyboard model id
    kLowMemROM85       = 0x028E,  // .w  <0 on 64K ROM; >0x3FFF on pre-Mac-II
    kLowMemPortBUse    = 0x0291,  // .b  serial port B ownership (bit7 set = free)
    kLowMemROMBase     = 0x02AE,  // .l  base address of the ROM
    kLowMemABusVars    = 0x02DC,  // .l  AppleTalk variables pointer
    kLowMemHWCfgFlags  = 0x0B22,  // .w  bit 12 (= bit 4 of the byte at 0xB22) = FPU
    kLowMemMMUType     = 0x0CB1,  // .b  0=none 1=68851 2=68030 3=68040...
    kLowMemROMVerExtra = 0x0CB3,  // .b  extended machine-type id
};

// PLATFORM-ADAPT: mac-lowmem -- NGetTrapAddress model.
// A346 = NGetTrapAddress(D0, OSTrap), A746 = NGetTrapAddress(D0, ToolTrap).
// Real Macs return the dispatch-table entry for the trap; software probes for
// a trap's existence by comparing the result against the address of
// _Unimplemented ($A89F, tool trap 0x09F). We model the dispatch table as a
// synthetic address range so the comparison is meaningful without emulating a
// ROM. Traps flagged in g_trap_unimpl_* resolve to the _Unimplemented address.
extern const uint32_t TRAP_TABLE_BASE;     // 0x00E00000
extern uint8_t g_trap_unimpl_os[32];       // bitmap, 256 OS trap numbers
extern uint8_t g_trap_unimpl_tool[64];     // bitmap, 512 tool trap numbers

// tool_trap: true for A746 (Toolbox table, 9-bit trap number),
//            false for A346 (OS table, 8-bit trap number).
uint32_t mac_ngettrapaddress(bool tool_trap, uint32_t d0);
// Address _Unimplemented resolves to (= mac_ngettrapaddress(true, 0xA89F)).
uint32_t mac_unimplemented_addr();
// Reset the low-memory window and trap bitmaps to the production defaults.
void mac_lowmem_init();
// Fill the low-memory window with the machine description this port claims to
// be (Macintosh II class, System 7.0, Color QuickDraw, no FPU/MMU). Call once
// at startup; calls mac_lowmem_init() first. The asm-diff harness deliberately
// does NOT call this — its drives supply their own machine per trial.
void mac_describe_host_machine();
// Narrow host-system seam for the _SysEnvirons trap (A090). Fills a
// 16-byte big-endian SysEnvRec image and returns the OSErr result code.
int16_t mac_sysenvirons_host(uint8_t out16[16], int16_t version_requested);
// Host-machine system version exposed through the narrow _SysEnvirons seam.
// The harness may change it to represent controlled Macintosh host cases;
// production leaves the Macintosh II/System 7 default.
extern uint16_t g_mac_host_system_version;
// Host-machine Color QuickDraw availability exposed through _SysEnvirons.
extern uint8_t g_mac_host_has_color_qd;
// Narrow HFS host seams used by the pre-SysEnvirons compatibility fallback.
int16_t mac_hfs_dispatch_host(uint8_t parameter_block[122], int16_t selector);
int16_t mac_getvolinfo_host(uint8_t parameter_block[122]);
// Narrow host-system seam for _GetMainDevice (AA2A). Returns the active
// GDHandle supplied by the host/device model.
uint32_t mac_getmaindevice_host();

// Narrow host-memory seam for _PurgeSpace (A162). D0 is total free memory
// after purge; A0 is the largest contiguous block after purge.
extern uint32_t g_mac_purgespace_total;
extern uint32_t g_mac_purgespace_contig;
void mac_purgespace_host(uint32_t* total, uint32_t* contig);

// PLATFORM-ADAPT: mac-lowmem -- 68881/68882 `fsave` state-frame format word.
// CODE_2 0x14C2-0x14CC executes `fsave -(a7)` and reads the pushed frame's
// format word to tell a 68881 from a 68882. There is no FPU in the port, so
// the word comes from here: 0x1F18/0x3F18 = 68881, 0x3F38/0x1F38 = 68882,
// anything else = none. Production leaves it 0 and never reaches the probe
// (HWCfgFlags bit 12 is clear); the asm-diff harness models the two F-line
// instructions and pushes this word so both sides agree.
extern uint16_t g_fpu_state_frame_format;

// PLATFORM-ADAPT: mac-lowmem -- _OSDispatch ($A88F) selector $16 result.
// CODE_2 0x15B4-0x15BC calls it to obtain the physical RAM size when the trap
// exists. Modeled as a plain value on both sides of the harness.
extern uint32_t g_osdispatch_ram_size;

// Starts at 0xC000 and advances per A11E call, matching the scratch region's
// 0xC000..0xFC00 reservation for jt046. The asm-diff harness reads/writes the
// same global from the A-trap handler so the 68k and C++ sides stay in sync
// (otherwise other drives' A11E calls would desync the two views).
extern uint32_t g_jt046_next_alloc;

// _SetPtrSize (A11E) allocation surrogate, shared by the C++ translations and
// the asm-diff harness's A11E trap handler. Both sides MUST derive pointers
// from this one function, otherwise the 68k oracle and the translation
// disagree on every returned address. Bump-allocates out of the same
// g_jt046_next_alloc cursor: negative/zero sizes clamp to 1 byte, the result
// is 4-byte aligned, and exhausting the 0xFC00 cap returns 0 (NULL) rather
// than handing back a partial block. Used by func_seg7_0x001C (11 calls per
// voice) and func_jt046.
uint32_t mac_setptrsize_alloc(int32_t byte_count);

// func_seg5_0x0EEA (CODE_5 0x0EEA-0x0F70) makes NO A5 stores — its entire
// observable effect is the argument block it pushes for its two JT#48 draw
// calls. To give the asm-diff harness a comparison surface, the translation
// records those two argument blocks here; drive_seg5_0EEA compares them
// against the 68k oracle's pushes, captured by a recording stub installed
// over CODE_4 0x02E0. Layout per call: [0]=_GetPicture resource id
// ($8(a6)), [1]=dst_x ($e(a6)), [2]=dst_y ($10(a6)); the long pen/window
// arg ($a(a6)) is kept separately because it is 32-bit.
extern int16_t g_seg5_0EEA_args[2][3];
extern int32_t g_seg5_0EEA_pen[2];
extern int32_t g_seg5_0EEA_ncalls;

// Same capture surface for func_seg5_0x100E, the adjacent two-call menu
// animation draw helper.
extern int16_t g_seg5_100E_args[2][3];
extern int32_t g_seg5_100E_pen[2];
extern int32_t g_seg5_100E_ncalls;

// Raw A5 world — 12808 bytes of Mac global variable space.
// Replace raw bytes with named fields as the disassembly is understood.
struct A5World {
    // ── Layout / sizing constants ───────────────────────────────────────────
    static constexpr int A5_SIZE = 12808;
    static constexpr int a5idx(int a5_offset) { return A5_SIZE + a5_offset; }
    // raw-pointer to the byte at A5 + a5_offset (negative offsets go below A5).
    // Used by BlockMoveData/MemCopy region copies that can't go through the
    // value-returning read*/write* helpers.
    uint8_t* a5_ptr(int a5_offset) { return raw.data() + a5idx(a5_offset); }
    const uint8_t* a5_ptr(int a5_offset) const { return raw.data() + a5idx(a5_offset); }

    // ── Raw global storage (to be refactored into named fields) ────────────
    // Organized as a byte array for now. Layout matches the asm-diff
    // harness's a5idx() exactly: byte N below A5 is at raw[A5_SIZE - N],
    // multi-byte fields are BE (MSB at lower raw index). All access goes
    // through read*/write* helpers — direct raw[] indexing is reserved
    // for memcpy-style region copies (BlockMoveData et al.) and must use
    // the same a5idx() formula.
    std::array<uint8_t, A5_SIZE> raw{};

    // ── Extracted C++ state (replacing raw memory) ─────────────────────────
    std::array<Entity, 20> entities{}; // 20 entity slots
    
    // ── Named A5 globals (identified from disassembly) ───────────────────────
    // All offsets are negative (globals live BELOW A5 in Mac memory model).
    // Use: g_a5.read16(A5World::kGameMode) instead of g_a5.read16(-0x2c96)
    static constexpr int kGameMode        = -0x2c96; // uint8: 0=normal,1=pause,2=init
    static constexpr int kBlankEntityTemplate = -0x0572; // 250-byte blank entity blueprint
    
    // Entity Arrays
    static constexpr int kPlayerArray     = -0x15dc; // 2 elements * 42 bytes
    // Player HUD state (per-ship, stride 118 bytes):
    // -0x2de4 = score_actual, -0x2de0 = score_displayed
    // -0x2df6 = fuel_actual, -0x2df4 = fuel_displayed
    // -0x2dac = weapon_actual, -0x2daa = weapon_displayed
    // -0x2d96 = ship count
    // (identified from func_seg8_0x0A7C at CODE_8.asm:0x0AAC–0x0BE4)
    static constexpr int kEnemyArray      = -0x259c; // 20 elements * 36 bytes (stride 0x24)
    static constexpr int kSecondaryArray  = -0x2d84; // 9 elements * 118 bytes (stride 0x76)
    // Secondary state array (used by enemy flight AI at -0x1606 in ASM)
    static constexpr int kSecondaryState   = -0x1606; // secondary state array base (per-slot, stride 0x2a)
    static constexpr int kProjectileArray = -0x2c90; // 9 elements * 84 bytes (stride 0x54)
    // Projectile-type table at A5 + proj_type*0x2E (CODE_8.asm:0x20C2-0x20F9).
    // Each entry holds Mac-absolute pointers to signed-byte velocity arrays;
    // $3c(a4) is the sign-extended word index into the array. Used by
    // func_seg8_0_2076 for vx/vy. See reference_seg8_vxvy_table_pattern_*.md.
    static constexpr int kVxTablePtr = -0x22C6; // ptr → vx byte array
    static constexpr int kVyTablePtr = -0x22C2; // ptr → vy byte array (4 bytes later)
    static constexpr int kProjectileCounter = -0x1450; // uint16: projectile cleanup counter
    static constexpr int kGameModeHi      = -0x2c95; // uint8: high byte of game mode pair
    static constexpr int kMainDevice      = -0x30e6; // GDHandle: original GetMainDevice
    static constexpr int kMainWindow      = kMainDevice; // legacy name; not a WindowPtr
    static constexpr int kScreenPort      = -0x30c6; // GrafPtr: color screen port
    static constexpr int kSpriteArray1    = -0x135e; // Ptr: sprite position array 1 base
    static constexpr int kSpriteArray2    = -0x1362; // Ptr: sprite position array 2 base
    static constexpr int kRowStride1      = -0x1380; // int32: row stride for array 1
    static constexpr int kRowStride2      = -0x137c; // int32: row stride for array 2
    // ── A5 layout invariant: GetKeys KeyMap window ────────────────────
    // GetKeys writes 16 bytes to kKeyboardState at -0x1344 (covering
    // -0x1344..-0x1334 inclusive). Any A5World constant placed inside this
    // window will be silently stomped every frame (KeyMap[4..5] = -0x1340,
    // KeyMap[10..11] = -0x1338, etc.). Verified free offsets below -0x1344:
    // -0x1332 (see kDiagnosticShipIndex). Verify new constants with
    //   `scripts/asmq.py find "13[0-3][0-9a-f]"` before adding them.
    static constexpr int kKeyboardState   = -0x1344; // uint8[16]: GetKeys KeyMap buffer (DO NOT place other fields at -0x1340..-0x1334)
    static constexpr int kTickCount       = -0x136c; // uint32: last TickCount result
    static constexpr int kSpriteDataPtr   = -0x1586; // Ptr: sprite source data
    static constexpr int kHasColorWindow  = -0x1378; // int32: non-zero = color window active
    static constexpr int kGameModeFlag    = -0x2c94; // Ptr: main window (also used as flag)
    // QuickDraw device bounds populated by InitGraf. Rect storage order is
    // {top,left,bottom,right}; these live in the original qd globals.
    static constexpr int kQDDeviceTop      = -0x31b2;
    static constexpr int kQDDeviceLeft     = -0x31b0;
    static constexpr int kQDDeviceBottom   = -0x31ae;
    static constexpr int kQDDeviceRight    = -0x31ac;
    // Device Rect copied by CODE 5 0x562E, then normalized by 0x1DD0.
    static constexpr int kDeviceTop        = -0x13c6;
    static constexpr int kDeviceLeft       = -0x13c4;
    static constexpr int kDeviceBottom     = -0x13c2;
    static constexpr int kDeviceRight      = -0x13c0;
    static constexpr int kNormalizedTop    = -0x13ce;
    static constexpr int kNormalizedLeft   = -0x13cc;
    static constexpr int kNormalizedBottom = -0x13ca;
    static constexpr int kNormalizedRight  = -0x13c8;
    static constexpr int kOffscreenBottom = -0x2dfe; // Rect.bottom for the padded offscreen port
    static constexpr int kOffscreenRight  = -0x2dfc; // Rect.right for the padded offscreen port
    static constexpr int kOffscreenLeft   = -0x2e00; // Rect.left for the padded offscreen port
    static constexpr int kOffscreenTop    = -0x2e02; // Rect.top for the padded offscreen port
    // Compatibility aliases retained while translated call sites are renamed.
    static constexpr int kPlayfieldWidth  = kOffscreenBottom;
    static constexpr int kPlayfieldHeight = kOffscreenRight;
    static constexpr int kFormationRight  = kOffscreenLeft;
    static constexpr int kFormationTop    = kOffscreenTop;
    static constexpr int kScreenBottom   = -0x2e06; // int16: screen bottom boundary
    static constexpr int kEntityCount2    = -0x2e06; // alias for kScreenBottom
    // Additional constants from disassembly frequency analysis:
    static constexpr int kPixmapHeight    = -0x13e2; // int32: pixmap/sprite sheet height (rows)
    static constexpr int kPixmapWidth     = -0x13de; // int32: pixmap/sprite sheet width (columns)
    static constexpr int kTileSize        = -0x13d8; // int16: current tile size (0x31=large, 0x18=small)
    static constexpr int kSpriteFlag      = -0x13a2; // int16: sprite initialization flag
    static constexpr int kKeyMapByte      = -0x133e; // uint8: KeyMap byte for key testing
    static constexpr int kKeyRepeatCount  = -0x134e; // uint8: key repeat countdown / key state
    static constexpr int kColorDepth      = -0x155c; // int16: display profile (0=4-bit color, 1000=1-bit B&W)
    // CODE 5 0x5684-0x568C writes these exact selectors after the depth
    // dialog. The port currently targets the source-backed colour profile;
    // monochrome remains a separately tracked authenticity workstream.
    static constexpr int16_t kFourBitColorProfile = 0;
    static constexpr int16_t kOneBitMonoProfile   = 1000;
    static constexpr int kGameState1           = -0x2c98; // int16: game state word 1
    static constexpr int kSecondaryArrayCount  = -0x2c98; // alias: secondary array active count (renderer loop bound)
    static constexpr int kGameState2      = -0x2c9a; // int16: game state word 2
    static constexpr int kScreenRight     = -0x2e04; // int16: screen/playfield right boundary
    static constexpr int kScreenLeft      = -0x2e08; // int16: screen/playfield left boundary
    static constexpr int kScreenTop       = -0x2e0a; // int16: screen top boundary
    static constexpr int kInitFlag1       = -0x2d28; // int16: init flag 1 (cleared at session start)
    static constexpr int kInitFlag2       = -0x2cb2; // int16: init flag 2 (set to 1 at session start)
    static constexpr int kInitFlag3       = -0x2d10; // int16: init flag 3 (set to 1 at session start)
    static constexpr int kCounter1        = -0x2d7a; // int32: frame counter 1
    static constexpr int kCounterFlag1    = -0x2d80; // int16: counter 1 enable flag
    static constexpr int kCounter2        = -0x2d04; // int32: frame counter 2
    static constexpr int kCounterFlag2    = -0x2d0a; // int16: counter 2 enable flag
    static constexpr int kLastRenderTick  = -0x1454; // uint32: last render tick timestamp
    static constexpr int kAnimState       = -0x1348; // int16: animation/menu state (0-7)
    // Jump table at CODE_8 offset 0x3B2E maps anim_state to game_mode:
    // 0 → default (no change), 1 → ?, 2 → game_mode 3, 3 → 4, 4 → 5, 5 → 6, 6 → 2, 7 → 1
    // (based on observed move.b #$X, -$2c96(a5) blocks at offsets 0x3A9E..0x3ACA)
    static constexpr int kAnimDir         = -0x1346; // int16: animation direction (-1/+1)
    // Port-only state used by forced diagnostic ship-selection captures. The
    // original stores each player's chosen ship in its $76-byte state record;
    // this free A5 slot must not be presented as an original global.
    static constexpr int kDiagnosticShipIndex = -0x1332;
    static constexpr int kFrameSkip       = -0x1366; // int16: frame skip flag
    static constexpr int kEnqueueFlag     = -0x13da; // int16: enqueue pending flag
    static constexpr int kWindowData      = -0x30b6; // int32: window data pointer
    // Menu Pascal strings (max 50 bytes each). Mapping to kAnimState:
    // 0: -$b06, 1: -$af4/-$ade (conditional), 2: -$ac8, 3: -$abe, 4: -$aa4, 5: -$a92, 6: -$a7a, 7: -$a6e
    static constexpr int kMenuString0 = -0xb06;   // kAnimState 0
    static constexpr int kMenuString1 = -0xaf4;   // kAnimState 1 when kGameState1 == 1
    static constexpr int kMenuString2 = -0xade;   // kAnimState 1 otherwise
    static constexpr int kMenuString3 = -0xac8;   // kAnimState 2
    static constexpr int kMenuString4 = -0xabe;   // kAnimState 3
    static constexpr int kMenuString5 = -0xaa4;   // kAnimState 4
    static constexpr int kMenuString6 = -0xa92;   // kAnimState 5
    static constexpr int kMenuString7 = -0xa7a;   // kAnimState 6
    static constexpr int kMenuString8 = -0xa6e;   // kAnimState 7

    // Wave management
    static constexpr int kWaveType      = -0x22CA; // uint16: wave type selector (1-17, wraps)
    static constexpr int kWaveCounter1 = -0x1396;
    static constexpr int kWaveCounter2 = -0x1394;
    static constexpr int kWaveCounter3 = -0x1392;
    static constexpr int kWaveCounter4 = -0x1390;
    // jt039 tail (CODE_4 0x1D74-0x1E2E)
    static constexpr int kSecondPassCount  = -0x1368; // uint16: outer-pass loop count (jt039)
    static constexpr int kSecondPassFlagBase = -0x2C6C; // per-slot flag (stride 0x54), set in jt039's optional second pass
    static constexpr int kActiveEnemyCount = -0x144E; // uint16: active enemy counter (jt039 tail +0x1DF8..0x1E22)
    static constexpr int kTotalActive      = -0x13E4; // uint16: accumulated active count (jt039 tail 0x1E22 add)

    // Enemy working arrays (raw A5 offsets — used by jt039/seg4_0x03A6)
    // Stride $54 (84 bytes), 9 elements for kEnemyWorkingBase
    static constexpr int kEnemyWorkingBase   = -0x2c3c; // 9 × $54 enemy slots
    static constexpr int kEnemySecondaryBase = -0x2a98; // 6 × $54 secondary slots

    // Formation data pointers (set by seg4_0x03A6 type 3)
    static constexpr int kFormDataPtr1  = -0x2c3c;
    static constexpr int kFormDataPtr2  = -0x2be8;
    static constexpr int kFormDataPtr3  = -0x2b94;
    static constexpr int kFormDataPtr4  = -0x2b40;
    static constexpr int kFormDataPtr5  = -0x2b3c;
    static constexpr int kFormDataPtr6  = -0x2aec;
    static constexpr int kFormDataPtr7  = -0x2ae8;
    static constexpr int kFormDataPtr8  = -0x2a98;
    static constexpr int kFormDataPtr9  = -0x2a44;
    static constexpr int kFormDataPtr10 = -0x29f0;

    // HUD text
    static constexpr int kHUDStringPtr   = -0x2c94; // Ptr: HUD string pointer
    static constexpr int kHUDCoordBase   = -0x13d6; // row position
    static constexpr int kHUDCoordBase2  = -0x13d2; // column position

    // Jump table dispatch chain for CODE 2 tail-call handlers
    // func_jt023: NOT.w d0 / cmp.w $1d2.w,d0 / bcc -> table lookup via $11c.w
    static constexpr int kJt023NextHandler = -0x01D2; // word: comparison threshold
    static constexpr int kJt023TableBase   = -0x011C; // longword: lookup table base for jt023

    // Ship-selection Pascal strings from the expanded DATA/ZERO A5 image.
    // CODE 5 0x3C4C-0x3D38 copies six independent fields for each ship;
    // these are not a $76-stride table (that stride belongs to player state).
    inline static constexpr int kShipFieldOffsets[3][6] = {
        {-0x498, -0x482, -0x474, -0x464, -0x44a, -0x43e},
        {-0x438, -0x424, -0x416, -0x406, -0x3f4, -0x3e8},
        {-0x3e2, -0x3d0, -0x3c2, -0x3b2, -0x398, -0x38c},
    };
    static constexpr int kShipHeading          = -0x386;
    static constexpr int kShipPlayer1          = -0x376;
    static constexpr int kShipPlayer2          = -0x36c;
    static constexpr int kShipKeyboardHelp     = -0x362;
    static constexpr int kShipMouseHelp        = -0x33e;
    static constexpr int kShipDemoRestriction  = -0x2f8;
    static constexpr int kShipBeginPrompt      = -0x318;

    // ── Helpers (BE-indexed A5 — matches the asm-diff harness exactly) ─────
    //
    // Layout: a5_offset is negative for globals (below A5). raw[] is indexed as
    // a5idx(a5_offset) = A5_SIZE + a5_offset — i.e. raw[0] = the byte at
    // A5 - A5_SIZE, raw[A5_SIZE - 1] = the byte at A5 - 1. Bytes within a
    // multi-byte field are stored BIG-ENDIAN (MSB at the lower raw index,
    // which is the lower Mac address). This matches the harness's a5idx()
    // + be_seed/be_peek exactly, so a field written at one width and read
    // at another (e.g. write32 then read16 on the high half) returns the
    // same logical uint on both sides.
    //
    // The previous scheme stored read*/write* at DIFFERENT raw indices for
    // different widths (idx = -offset - N where N is the width), which was
    // self-consistent for same-width accesses but BROKE width-mismatched
    // round-trips — and forced the harness comparators to read the wrong
    // logical value when an asm read16 saw the high half of an asm-written
    // long. After this refactor, raw[] and the harness's a5_in[] agree on
    // indexing AND byte order, so read*/write* have one canonical layout
    // and cross-width reads/writes round-trip correctly.
    //
    // IMPORTANT: do not memcmp the underlying raw[] bytes against a 68k
    // memory image — that's the job of the asm-diff harness. Always compare
    // LOGICAL VALUES via read*/write* at declared widths.
    uint16_t read16(int a5_offset) const {
        int idx = a5idx(a5_offset);
        if (idx < 0 || idx + 1 >= (int)raw.size()) return 0;
        return (uint16_t(raw[idx]) << 8) | raw[idx + 1];
    }
    uint32_t read32(int a5_offset) const {
        int idx = a5idx(a5_offset);
        if (idx < 0 || idx + 3 >= (int)raw.size()) return 0;
        return (uint32_t(raw[idx]) << 24) | (uint32_t(raw[idx+1]) << 16) |
               (uint32_t(raw[idx+2]) << 8)  | raw[idx+3];
    }
    uint8_t read8(int a5_offset) const {
        int idx = a5idx(a5_offset);
        if (idx < 0 || idx >= (int)raw.size()) return 0;
        return raw[idx];
    }
    void write8(int a5_offset, uint8_t val) {
        int idx = a5idx(a5_offset);
        if (idx < 0 || idx >= (int)raw.size()) return;
        raw[idx] = val;
    }
    void write16(int a5_offset, uint16_t val) {
        int idx = a5idx(a5_offset);
        if (idx < 0 || idx + 1 >= (int)raw.size()) return;
        raw[idx]   = (val >> 8) & 0xFF;
        raw[idx+1] = val & 0xFF;
    }
    void write32(int a5_offset, uint32_t val) {
        int idx = a5idx(a5_offset);
        if (idx < 0 || idx + 3 >= (int)raw.size()) return;
        raw[idx]   = (val >> 24) & 0xFF;
        raw[idx+1] = (val >> 16) & 0xFF;
        raw[idx+2] = (val >>  8) & 0xFF;
        raw[idx+3] =  val        & 0xFF;
    }
    // be_read32/be_write32 are kept as aliases (post-refactor these ARE the
    // BE-correct primitives; the name remains for sites that already called
    // them under the implicit "BE" semantic).
    uint32_t be_read32(int a5_offset) const { return read32(a5_offset); }
    void     be_write32(int a5_offset, uint32_t val) { write32(a5_offset, val); }

    // ── Mac-absolute read helpers (g_scratch MOVER pattern) ────────────────
    //
    // Some 68k routines dereference Mac-handle pointers (positive heap
    // addresses) after loading them from A5. The 68k reads g_mem[addr] in BE
    // (memory image as the 68000 sees it). The C++ cannot use read32(addr)
    // because that treats `addr` as a negative A5-relative offset — for a
    // positive heap address it sign-extends through &raw[] and returns 0
    // (or worse, leaks bytes from elsewhere in the A5 world).
    //
    // The fix: the asm-diff harness keeps g_scratch and g_mem[SCRATCH_GMEM_BASE
    // ..] in sync byte-for-byte. When a Mac-absolute read lands inside the
    // scratch region (the only case the harness can model), the C++ side
    // reads the equivalent byte from g_scratch[addr - SCRATCH_GMEM_BASE].
    // In production, g_scratch is real Mac memory; the helper would need to
    // route to a Pomme deref — but that's PLATFORM-ADAPT, not asm-diff.
    //
    // See [[reference-code5-jt053-scratch-pattern]] and
    // [[reference-rts-stub-pattern]] for the original g_scratch MOVER
    // application. read32_abs is the small Mac-deref primitive that the
    // jt077 deref chain (handle → master pointer → resource_count) needs.
    uint32_t read32_abs(uint32_t addr) const {
        if (addr + 4 <= (uint32_t)LOWMEM_BYTES) {   // Mac low-memory globals
            return ((uint32_t)g_lowmem[addr]     << 24) |
                   ((uint32_t)g_lowmem[addr + 1] << 16) |
                   ((uint32_t)g_lowmem[addr + 2] <<  8) |
                   (uint32_t)g_lowmem[addr + 3];
        }
        if (addr >= MAC_A5_BASE - (uint32_t)A5_SIZE && addr + 4 <= MAC_A5_BASE) {
            const uint32_t base = addr - (MAC_A5_BASE - (uint32_t)A5_SIZE);
            return ((uint32_t)raw[base]     << 24) |
                   ((uint32_t)raw[base + 1] << 16) |
                   ((uint32_t)raw[base + 2] <<  8) |
                   (uint32_t)raw[base + 3];
        }
        if (addr < SCRATCH_GMEM_BASE ||
            addr + 4 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            return 0;  // outside the harness-modellable region
        }
        uint32_t off = addr - SCRATCH_GMEM_BASE;
        return ((uint32_t)g_scratch[off]     << 24) |
               ((uint32_t)g_scratch[off + 1] << 16) |
               ((uint32_t)g_scratch[off + 2] <<  8) |
               (uint32_t)g_scratch[off + 3];
    }
    uint16_t read16_abs(uint32_t addr) const {
        if (addr + 2 <= (uint32_t)LOWMEM_BYTES) {   // Mac low-memory globals
            return (uint16_t)(((uint32_t)g_lowmem[addr] << 8) | g_lowmem[addr + 1]);
        }
        if (addr >= MAC_A5_BASE - (uint32_t)A5_SIZE && addr + 2 <= MAC_A5_BASE) {
            const uint32_t base = addr - (MAC_A5_BASE - (uint32_t)A5_SIZE);
            return (uint16_t)(((uint32_t)raw[base] << 8) | raw[base + 1]);
        }
        if (addr < SCRATCH_GMEM_BASE ||
            addr + 2 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            return 0;
        }
        uint32_t off = addr - SCRATCH_GMEM_BASE;
        return (uint16_t)(((uint32_t)g_scratch[off] << 8) | g_scratch[off + 1]);
    }
    uint8_t read8_abs(uint32_t addr) const {
        if (addr + 1 <= (uint32_t)LOWMEM_BYTES) {   // Mac low-memory globals
            return g_lowmem[addr];
        }
        if (addr >= MAC_A5_BASE - (uint32_t)A5_SIZE && addr + 1 <= MAC_A5_BASE) {
            return raw[addr - (MAC_A5_BASE - (uint32_t)A5_SIZE)];
        }
        if (addr < SCRATCH_GMEM_BASE ||
            addr + 1 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            return 0;
        }
        return g_scratch[addr - SCRATCH_GMEM_BASE];
    }
    void write8_abs(uint32_t addr, uint8_t val) {
        if (addr + 1 <= (uint32_t)LOWMEM_BYTES) {
            g_lowmem[addr] = val;
            return;
        }
        if (addr >= MAC_A5_BASE - (uint32_t)A5_SIZE && addr + 1 <= MAC_A5_BASE) {
            raw[addr - (MAC_A5_BASE - (uint32_t)A5_SIZE)] = val;
            return;
        }
        if (addr < SCRATCH_GMEM_BASE ||
            addr + 1 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            return;
        }
        g_scratch[addr - SCRATCH_GMEM_BASE] = val;
    }
    void write32_abs(uint32_t addr, uint32_t val) {
        if (addr + 4 <= (uint32_t)LOWMEM_BYTES) {
            g_lowmem[addr + 0] = (uint8_t)(val >> 24);
            g_lowmem[addr + 1] = (uint8_t)(val >> 16);
            g_lowmem[addr + 2] = (uint8_t)(val >>  8);
            g_lowmem[addr + 3] = (uint8_t)(val      );
            return;
        }
        if (addr >= MAC_A5_BASE - (uint32_t)A5_SIZE && addr + 4 <= MAC_A5_BASE) {
            const uint32_t base = addr - (MAC_A5_BASE - (uint32_t)A5_SIZE);
            raw[base + 0] = (uint8_t)(val >> 24);
            raw[base + 1] = (uint8_t)(val >> 16);
            raw[base + 2] = (uint8_t)(val >>  8);
            raw[base + 3] = (uint8_t)(val      );
            return;
        }
        if (addr < SCRATCH_GMEM_BASE ||
            addr + 4 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            return;
        }
        uint32_t off = addr - SCRATCH_GMEM_BASE;
        g_scratch[off + 0] = (uint8_t)(val >> 24);
        g_scratch[off + 1] = (uint8_t)(val >> 16);
        g_scratch[off + 2] = (uint8_t)(val >>  8);
        g_scratch[off + 3] = (uint8_t)(val      );
    }
    void write16_abs(uint32_t addr, uint16_t val) {
        if (addr + 2 <= (uint32_t)LOWMEM_BYTES) {
            g_lowmem[addr + 0] = (uint8_t)(val >> 8);
            g_lowmem[addr + 1] = (uint8_t)(val     );
            return;
        }
        if (addr >= MAC_A5_BASE - (uint32_t)A5_SIZE && addr + 2 <= MAC_A5_BASE) {
            const uint32_t base = addr - (MAC_A5_BASE - (uint32_t)A5_SIZE);
            raw[base + 0] = (uint8_t)(val >> 8);
            raw[base + 1] = (uint8_t)(val     );
            return;
        }
        if (addr < SCRATCH_GMEM_BASE ||
            addr + 2 > SCRATCH_GMEM_BASE + (uint32_t)SCRATCH_BYTES) {
            return;
        }
        uint32_t off = addr - SCRATCH_GMEM_BASE;
        g_scratch[off + 0] = (uint8_t)(val >> 8);
        g_scratch[off + 1] = (uint8_t)(val     );
    }
};

// Singleton global state — equivalent to the Mac A5 World
extern A5World g_a5;

// PLATFORM-ADAPT: scratch storage for the -$2(a6) stack-local in
// func_seg8_0_0454 (CODE_8 0x0454). The asm writes d0 to -$2(a6) — a single
// 16-bit word on the Pascal link frame, NOT in A5 world. The harness diffs
// A5 state (not stack locals), so this write is invisible to the diff. We
// still capture it here so the C++ translation is faithful at runtime —
// production code allocates the local on the stack via the C++ frame.
extern int16_t g_seg8_0454_local_x;
// When true, the C++ side returns deterministic values (e.g. func_jt084 returns
// its LOW arg) so that asm-diff trials can compare against a 68k oracle with
// matching deterministic behavior. Set only by tests/asm_diff.cpp.
extern bool g_asm_diff_deterministic;

// PLATFORM-ADAPT: shared scratch region for pointer-dereferencing functions
// (e.g. func_jt053 / func_jt056). The 68k side dereferences pointers as Mac
// memory addresses; the C++ side dereferences them as offsets into this
// host buffer. The test harness keeps g_scratch and g_mem[SCRATCH_GMEM_BASE..]
// in sync byte-for-byte. In the game, g_scratch is real Mac memory and
// SCRATCH_GMEM_BASE is the base address of that region.
extern const uint32_t SCRATCH_GMEM_BASE;
extern const uint32_t MAC_A5_BASE;
extern uint8_t g_scratch[];
extern const int      SCRATCH_BYTES;

// _GetMainDevice (AA2A) host/device seam. The value is the active GDHandle;
// drives seed a GDevice -> PixMap chain in scratch memory at that handle.
// Production and the oracle share the same narrow host/device input.
extern uint32_t g_mac_main_device_handle;

// Host input seam for the ModalDialog item selected in func_seg5_0x562E.
// The original branch structure is preserved; only the user-interface event
// source is narrow. The harness sets this to 1 or 2 to prove both exits.
extern int16_t g_host_modal_dialog_item;

// func_jt022 / drive_jt022: the asm at CODE_2 0x13CE-0x13D8 calls A1AD
// (_GetErrProc) and stores the trap's A0 return into *(out_ptr). The
// harness models A1AD by setting A0 = g_jt022_a1ad_return so the asm's
// `move.l a0,(a1)` writes this value to *out_ptr. The C++ side mirrors
// this by writing g_jt022_a1ad_return to *out_ptr — keeping both sides
// in lockstep. Default lands in SCRATCH_GMEM_BASE+0x700 (well within the
// 64 KB scratch region). Set ONLY by tests/asm_diff.cpp.
extern uint32_t g_jt022_a1ad_return;
