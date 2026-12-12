#pragma once
// =============================================================================
// functions.h — Forward declarations for all Operation Intercept functions
//
// 88 jump-table functions + additional internal functions discovered
// via disassembly. All functions use C calling convention.
//
// Naming: func_jt### = jump table entry ###
//         func_segN_0xOFFSET = discovered internal function
// =============================================================================

#include <cstdint>
#include <optional>

// ── Jump Table Functions (88 entries) ────────────────────────────────────────

// CODE 1
void func_jt000();  // _ExitToShell, _GetResource, _ReleaseResource
void func_jt001();
void func_jt002();
void func_jt003();
void func_jt004();
int32_t dispatch_jt004_longmul(int32_t a, int32_t b);  // CODE_1 0x00EA leaf multiply
void func_jt005();
void func_jt006();
void func_jt007();
void func_jt008();
int32_t dispatch_jt005_ulongdiv(uint32_t a, uint32_t b);  // CODE_1 0x0120 — unsigned 32/32 quotient (no swap)
int32_t dispatch_jt006_ulongdiv(uint32_t a, uint32_t b);  // CODE_1 0x0140 — unsigned 32/32 remainder (swap)
int32_t dispatch_jt007_ldiv(int32_t a, int32_t b);        // CODE_1 0x0162 — signed 32/32 quotient (no swap)
int32_t dispatch_jt008_ldiv(int32_t a, int32_t b);        // CODE_1 0x0182 — signed 32/32 remainder (swap)
void func_jt009();

// PC-popping dispatcher helpers — exported so the asm-diff harness can call
// the C++ translation directly (see tests/asm_diff.cpp:drive_jtNNN). The
// void wrappers func_jt001/002/003 are still the API for callers that don't
// need the matched-target value (the recompile just inlines them).
int16_t dispatch_jt001_word(const uint16_t* table, int16_t key);
int16_t dispatch_jt002_long(const uint16_t* table, int32_t key);
int16_t dispatch_jt003_range(const uint16_t* table, int16_t key);

// CODE 2
void func_jt010(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt011(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt012(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt013(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt014(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt015(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt016(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt017(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt018(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt019(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt020(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
void func_jt021(int32_t dst_stride, int32_t dst_index, int32_t dst_elem,
                int32_t src_stride, int32_t src_index, int32_t src_elem,
                uintptr_t dst_table, uintptr_t src_table);
// CODE_2 0x13B4 — Gestalt-compatibility shim. out_ptr is a Mac-absolute
// address for the selector's 4-byte response; selector is a 4-byte OSType
// ('sysv', 'proc', …); out_result receives the OSErr (0 / 0xEA51 / 0xEA52).
void func_jt022(int32_t out_ptr, int32_t selector, int16_t* out_result);
void func_jt023(int32_t next_handler, int16_t param_word);
// Internal helper: JT#23's actual tail-call dispatcher body (CODE_2 0x15C2).
// Translators that need the value JT#23 writes to (a7) — as opposed to
// func_jt023's void no-op wrapper — call this directly. Used by
// func_seg5_0x28D8 and tested by drive_jt023 (0/2000).
int32_t dispatch_jt023(int32_t next_handler, int16_t param_word);
void func_jt024(uint32_t* contig_out, uint32_t* total_out);
void func_jt025(int32_t number, uint8_t* text);
int16_t func_jt026(uint8_t* sys_env_rec, int16_t version_requested);
// Internal helper for jt026's trap-unavailable fallback (CODE_2 0x1272-0x13B4).
int16_t func_seg2_0x1272_sysenvirons_fallback(uint8_t* sys_env_rec);
// CODE 2 — AND/ADD blit movers. ABI is HETEROGENEOUS:
//   jt027-030 take 6 Pascal long args: $8=src_idx, $c=dest_stride, $10=dest_idx,
//     $14=dest_elem, $18=dest_table, $1c=src_table. Epilogue: adda.w #$18,a7.
//   jt031-034 take 5 Pascal long args: $8=dest_stride, $c=dest_idx, $10=dest_elem,
//     $14=dest_table, $18=src_ptr (DIRECT, not a table). Epilogue: adda.w #$14,a7.
// Verified against CODE_2.asm 0x1602-0x2644.
void func_jt027(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table);
void func_jt028(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table);
void func_jt029(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table);
void func_jt030(int32_t src_idx, int32_t dest_stride, int32_t dest_idx,
                int32_t dest_elem, uintptr_t dest_table, uintptr_t src_table);
void func_jt031(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr);
void func_jt032(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr);
void func_jt033(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr);
void func_jt034(int32_t dest_stride, int32_t dest_idx, int32_t dest_elem,
                uintptr_t dest_table, uintptr_t src_ptr);
// ABI verified against CODE_2.asm 0x0000-0x0052: 4 Pascal long args
//   $8=stride  $c=table_index  $10=elem_index  $14=table_base (vector of row ptrs)
// table_base is a host pointer (uintptr_t) — the original 32-bit on-disk pointer
// width is widened to the host so int->ptr truncation can't corrupt addresses on
// LP64/LLP64 hosts (Win64 image base is > 4 GB).
void func_jt035(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt036(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt037(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);
void func_jt038(int32_t stride, int16_t table_index, int32_t elem_index,
                uintptr_t table_base);

// CODE 4
void func_jt039();
void func_jt040();  // _GetPicture, _ReleaseResource
void func_jt041();
void func_jt042();  // A_TRAP_0xA862, A_TRAP_0xA8A2, A_TRAP_0xA8A7
void func_jt043();  // A_TRAP_0xA862, A_TRAP_0xA863, _ShowPen
uint32_t func_jt044(uint32_t rect_ptr); // colour-port creation, Mac address token
void func_jt045(uint32_t port);  // _ClosePort wrapper
uint32_t func_jt046(uint32_t rect_ptr);  // Diagnostic-only monochrome port; Macintosh address in/out
void func_jt047(uint32_t port);  // ClosePort/DisposPtr teardown
void Mac_DrawDiagnosticPicture(int16_t pict_index, int16_t dst_x, int16_t dst_y,
                int32_t window_port, int16_t src_x, int16_t src_y);
void func_jt048(uint16_t resource_id, uint32_t port, int16_t h, int16_t v);
void func_jt049();  // _GetResource, _HSetState, _BeginUpdate
void func_jt050();  // A_TRAP_0xA02A, _ReleaseResource
void func_jt051(uint32_t source_port, uint32_t destination_port,
                int16_t source_left, int16_t source_top,
                int16_t destination_left, int16_t destination_top,
                int16_t width, int16_t height);
void func_jt051_legacy(int32_t, int32_t, int16_t, int16_t,
                       int16_t, int16_t, int16_t);

// CODE 5
int32_t func_jt052(uintptr_t a0);
void func_jt053();
void func_jt054();
void func_jt055();  // A_TRAP_0xAB1D, A_TRAP_0xA05D, A_TRAP_0xA862
void func_jt056();
void func_jt057();
void func_jt058(uint32_t dialog);  // _ErrorSound, _StdRgn, A_TRAP_0xA8A9
void func_jt059();  // _Button, _GetMouse, A_TRAP_0xA8AD
void func_jt060();
void func_jt061();  // A_TRAP_0xA862, _ShowPen, A_TRAP_0xA8A2
void func_jt062();  // A_TRAP_0xA862, A_TRAP_0xA8A2, _BlockMoveData
void func_jt063(uint32_t error_string_ptr = 0);  // A_TRAP_0xA853, _FreeDialog, _FindDItem
void func_jt064();  // _ShowPen, A_TRAP_0xA032, A_TRAP_0xA862
void func_jt065();  // first ChangedResource/WriteResource entry
void func_seg5_0x579E();  // second ChangedResource/WriteResource entry
void func_seg5_0x57AC();  // third ChangedResource/WriteResource entry
void func_jt066(int16_t shipIndex, std::optional<int16_t> incoming_d6 = std::nullopt);  // JT#66 / CODE_5 0x3B00 — ship sprite-id selector
void func_jt067();  // _Button, _GetMouse, A_TRAP_0xA8AD
void func_jt068();  // A_TRAP_0xA862, A_TRAP_0xA863, A_TRAP_0xA8A1
void func_jt069(int16_t scale_param);
void func_jt070();  // _SetEmptyRgn, _OpenRgn, _SetRectRgn
void func_jt071();  // _Button, _GetMouse
void func_jt072(int16_t arg);
void func_jt073();  // _TickCount
void func_seg5_0_1D4A();  // helper sub-function called by jt073 at 0x1D24
void func_jt074(int16_t p1);  // _ShowPen, A_TRAP_0xA862, A_TRAP_0xA8A2
void func_jt075();  // _SetWindowPic, A_TRAP_0xA851, A_TRAP_0xA853
void func_jt076();  // A_TRAP_0xA063, startup controller, game-loop transfer
void func_seg5_0x1F88();  // region/window-manager startup helper
void func_seg5_0x2014();  // region/window-manager restore helper
void func_jt077(int16_t arg);  // A_TRAP_0xA801, A_TRAP_0xA807, _SndPlay
void func_jt078();  // A_TRAP_0xA801, A_TRAP_0xA807, _SndPlay
void func_jt079(uint32_t channel);
void func_jt079();  // A_TRAP_0xA804
void func_seg5_0_session_init_globals();  // session-start globals init (extracted from jt079)
void func_jt080(const void* record_ptr, int32_t search_value);

// CODE 7
void func_jt081();
void func_jt082();
void Mac_PlayDiagnosticSound(uint16_t sound_id);

// CODE 8
void func_jt083();  // BlockMoveData + ShowPen (A-traps skipped in harness)
// func_jt067 / func_jt068 are in seg5.cpp (CODE 5) — do NOT redeclare here
int16_t func_jt084(int16_t low, int16_t high);  // A_TRAP_0xA861 (_Random, scaled to range)
bool func_jt085(uint16_t keycode);  // _GetKeys
bool func_jt085_asm(uint16_t keycode, const uint8_t keymap[16]);  // asm-faithful, takes pre-seeded KeyMap
void func_jt086();  // _HidePen, _ShowPen, A_TRAP_0xA862
void func_jt087();  // A_TRAP_0xAB1D, _GetKeys, _BlockMoveData

// CODE 8 internal helpers (0x387E–0x3AD0 omitted helpers)
void func_seg8_0x01FA();  // star-field digit write + QuickDraw region setup
void func_seg8_0x020A();  // star-field timer digits + _OpenRgn
void func_seg8_0x025A();  // ship selection renderer (replaced by SDL2 direct draw)
void func_seg8_0x0272();  // ship stat string renderer (replaced by SDL2 direct draw)
void func_seg8_0x029A();  // ship name string renderer (replaced by SDL2 direct draw)

// ── Internal Functions (discovered via BSR/LINK analysis) ─────────────────

void func_seg4_0x03A6(int16_t type);
void func_seg4_0x1E84(int16_t key, void* dst);
void func_seg4_0x250A(int16_t pict_index,
                       int16_t* dst_x_ptr,
                       int16_t* dst_y_ptr,
                       int16_t* mode_ptr,
                       uint8_t* char_ptr);
void func_seg4_0x38B2();
void func_seg4_0x3CB0(int16_t string_type);
void func_seg5_0x0000();
void func_seg5_0x00B4(uint32_t channel);
void func_seg5_0x027A();
void func_seg5_0x02D4();
void func_seg5_0x0834();
void func_seg5_0x0D52();
void func_seg5_0x0E5E();
void func_seg5_0x0EA0();
// 3 stacked words: $8(a6)=arg_x, $a(a6)=arg_y, $c(a6)=arg_alt (toggle state,
// shifts the knob PICT left by $13 px per unit). See src/seg5.cpp.
void func_seg5_0x0EEA(int16_t arg_x, int16_t arg_y, int16_t arg_alt);
void func_seg5_0x0F70(int16_t x_offset, int16_t y_offset);
void func_seg5_0x100E();
void func_seg5_0x1090();
void func_seg5_0x10CE(void* a4_ptr);
void func_seg5_0_142C(void* a4_ptr, int16_t p2);
void func_seg5_0x1BB2();
void func_seg5_0x13E8();  // called by jt073 at 0x1D40 (separate 66-byte fn, lives inside 0x10CE range)
void func_seg5_0_1DD0();
void func_seg5_0x1EAA();
void func_seg5_0x244E();
void func_seg5_0x26CE();
int16_t func_seg5_0x28D8();
void func_seg5_0_2902();
int16_t func_seg5_0x2946(int16_t d0_in);
int16_t func_seg5_0x2B2E(int16_t layer);
void func_seg5_0x2B9A();
void func_seg5_0x2CBE();
void func_seg5_0x2E4C();
void func_seg5_0x3134(int16_t index);
void func_seg5_0x3260(int16_t index);
void func_seg5_0x3400(uint32_t dialog, uint16_t item);
uint32_t func_seg5_0x343A(uint32_t arg_ptr, uint16_t alert_id, uint8_t divisor_flag);
void func_seg5_0x35A2(uint32_t param0);
void func_seg5_0x36DC(int16_t item_idx);
void func_seg5_0x3C1C(int16_t y0, int16_t x0, int16_t player, int16_t ship);
void func_seg5_0x4494(void* region_ptr);
void func_seg5_0x4568(int16_t type, void* region_ptr);
void func_seg5_0x4620(int16_t x_base, int16_t y_base, int16_t stat_index);
void func_seg5_0x5266(int16_t entry_index, int16_t x_base, int16_t y_base, int16_t column, int16_t field_type, int32_t number);
void func_seg5_0x5426(int16_t x_base, int16_t y_base, int16_t w, int16_t field_type);
void func_seg5_0x54FE(int16_t x_base, int16_t y_base, int16_t entry_idx);
void func_seg5_0x55FE();
int16_t func_seg5_0x562E();
void func_seg5_0x572E();
void func_seg5_0x57BA();
void func_seg5_0x5820();
void func_seg5_0x58AE();
void func_seg5_0x5916();
void func_seg5_0x5998();
int16_t func_seg5_0x610E(int16_t keycode, int16_t shift, uint32_t incoming_d7);
int16_t func_seg7_0x0000(int16_t param);
// Per-voice buffer allocator: 11 × _SetPtrSize into the 0x2E-byte A5 record at
// -0x22C8 + 0x2E*index, then a clear loop. The arg is the record index (the
// 68k reads it as a word at $8(a6)); the sample count is read from rec+0.
void func_seg7_0x001C(int16_t sound_index);
void func_seg8_0x0000();
void func_seg8_0x0454();
void func_seg8_0x04C4();
void func_seg8_0x0526(int16_t proj_index);
void func_seg8_0x0656(int16_t shipIndex);
void func_seg8_0x0802(int16_t enemy_x, int16_t enemy_y);
void func_seg8_0x099E(int16_t param);
void func_seg8_0x0A7C(int16_t shipIndex);
void func_seg8_0x0D36(int16_t proj_index);
void func_seg8_0x0E70(int16_t enemy_idx);
void func_seg8_0x12BA(int16_t enemy_idx);
void func_seg8_0x17BA(int16_t proj_idx);
void func_seg8_0x180A(int16_t shipIndex);
void func_seg8_0x1ABA(int16_t shipIndex);
void func_seg8_0x1E60(int16_t src, int16_t dst, int16_t type);
void func_seg8_0x00B6();  // internal, called from func_jt087 at 0x37E2
void func_seg8_0x1EF4();  // internal, called from func_jt087 at 0x37F6
void func_seg8_0x2076();
void func_seg8_0x22A2();
void func_seg8_0x25E0();
void func_seg8_0x2D86();

// ── Audio management ───────────────────────────────────────────────────────
void Audio_Shutdown();

void func_seg5_startup_address_tables(bool initial_color=false, uint32_t initial_secondary_base=0); // CODE 5 startup block extraction

void func_seg5_colour_startup_tables(); // mapped CODE 5 colour pointer/table chain
