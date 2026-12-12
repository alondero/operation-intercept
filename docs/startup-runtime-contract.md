# Startup runtime contract

Latest controller-through-return evidence is in the final section below.
Earlier slice descriptions retain their historical scope; the default preview
still bypasses real startup, while an explicit runtime now follows 0x244E
through 0x28D6. Both routes remain authentic-blocked.

Authenticity eligibility remains false. The native startup path is diagnostic;
restoring its call order does not prove natural boot or gameplay parity.

## Original entry and boundaries

CODE 1's first LONG after its four-byte segment header is 0x00000282. That A5
jump-table displacement resolves to JT076, CODE 5 0x1F7C. The original wrapper
calls MaxApplZone, calls 0x244E, calls JT087 through displacement 0x2DA, then
returns at 0x1F86. The region helper beginning at 0x1F88 is a separate routine;
its state writes do not belong to JT076.

Initialization beginning at 0x244E falls through its address-table loops and
tail before returning at 0x28D6. The metadata boundary 0x26CE is inside the
instruction beginning at 0x26CC, not a callable startup subroutine. Treating
that boundary as a BSR entry concealed missing initialization.

After clearing the WORD at A5-0x13BE, the original tail calls 0x2902 at 0x284C,
JT082 at 0x2850, and JT081 at 0x2854. JT081 is the CODE 7 0x0B3E RTS entry.
JT082 initializes motion tables; it does not play a sound. Subsequent keyboard
capability detection and initialization remain part of the original tail.

## Native behavior and exclusions

Native JT000 now calls JT076. JT076 calls 0x244E once, then JT087 once. The
misplaced game-loop call inside 0x244E and JT076's unrelated region-state writes
were removed. MaxApplZone remains omitted in the diagnostic host runtime.

Native 0x244E still bypasses incomplete address-table loops and the startup
tail, substituting three diagnostic title-state writes. The separately retained
0x26CE helper is a partial continuation, not an original callable entry. Its
VBL/table/RTS call sequence is corrected to 0x2902, JT082, JT081, but ordinary
native initialization does not execute that continuation.

JT076, 0x244E, the partial continuation, and 0x2902 reject authentic entry before
mutation or host access. The global authentic startup guard remains in force.
The VBL routine's native hardcoded buffer and omitted Macintosh installation
traps are unproved. Memory allocation, ports, address ownership, keyboard traps,
timing, mode transitions, and the complete initialization order still need an
original-runtime comparison before natural boot can be release evidence.

## Separate rendering stub

JT083, CODE 8 0x00F0, draws a wave-summary Pascal-text panel in the original.
Its return is at 0x03AE; the code starting at 0x03B0 is a separate timer/display
helper. The native timestamp-only body is a semantic stub, and now rejects
authentic entry before its timestamp write. Earlier starfield/region comments
were incorrect and have been replaced with the actual unresolved contract.

## Evidence limits

Direct authentic-entry probes cover these guarded paths. The motion-table
initializer and dispatcher have separate local differential evidence described
in [projectile-update-contract.md](projectile-update-contract.md). Those probes
and forced diagnostic captures do not prove the startup chain, natural input,
framebuffer parity, sound delivery, persistence, or release readiness.

## Recovered address-table blocks

`func_seg5_startup_address_tables` extracts original basic blocks rather than
inventing a new original subroutine. Colour startup enters at 0x26BE, fills two
tables, branches from 0x2712 to 0x27E8, and computes two final row addresses.
The refresh entry at 0x2794 fills the same tables and falls through to those
final calculations. This shared arithmetic does not implement the B&W target.

Both loops sign-extend their WORD limit and use unsigned BCC after CMP.L. For
supported nonnegative limits they include index zero and the limit itself.
JT004, resolved from A5 displacement 0x42, computes a wrapping LONG product.
Base addition also wraps. The final rows are `rows` and `rows-27`, so small
row limits intentionally generate a negative multiplier for the latter.
Colour startup uses D6 loaded from `*(A3)` as the second table base; refresh
uses A5-0x137C. These values must not be conflated.

The native partial continuation now calls the refresh extraction in place of
its missing loops and final-address stores. Native 0x244E still bypasses both
the initial extraction and the partial continuation: its truncated host
pointers have no established Macintosh address ownership. No natural-startup
claim follows from this change.

The bounded diagnostic seam requires both table ranges to fit mapped scratch
storage and each inclusive table to fit the original 0x1F40-byte allocation.
It validates both before writing. Negative limits, limits above 1999, unmapped
pointers, end overflow, and wrapped addresses fail loudly. This is an explicit
exclusion of unsupported memory contracts, not original allocation-failure
parity. Authentic entry rejects before validation or state mutation.

The new drive executes unchanged CODE 5 and real JT004, stopping at 0x2816
before unrelated initialization begins. **624 cases** compare every A5 byte,
every mapped-heap byte, stack balance, D6's expected value, and independent
first/last/final-address checkpoints. They cover zero/small limits, 480/640,
the allocation limit 1999, full-LONG pitches and bases, wrapped arithmetic,
and reproducible input samples. The original segment and callees are not
patched to make this slice pass. Full Macintosh startup remains unverified.

Temporary fault injection omitted terminal table entries, corrupted each final
address, and conflated the initial/refresh second base. The comparator rejected
68 cases: row-table failures 15, column-table failures 22, row-end failures 15,
and row-minus-27 failures 16. Faults were reverted before the final gate.
The local log is artifacts/startup-tables-mutation-check.log.

## Colour-port predecessor

The real JT044 creator and colour pointer chain now have separate evidence in
[colour-port-contract.md](colour-port-contract.md): 690 creation cases and
315 composed port-to-table cases, with explicit Toolbox fixture contracts.
The normal offscreen buffers exceed the current scratch allocation model;
these results do not establish live startup ownership or natural boot.
The original device slot is distinct from the window slot, and the native
window creator's erroneous write into the device slot has been removed.

The recovered 0x1EAA colour caller now connects two real JT044 calls through
explicit owned-memory/QuickDraw dependencies. Sixty-four cases compare full
caller state and ordered intent at the original JT048 entry. Another 64 cases
now complete through recovered JT048 and return; its 2,020-case standalone
contract is documented in [picture-contract.md](picture-contract.md). Actual
resource and pixel effects remain modeled. The colour-mode copy of the
monochrome backing pointer is removed. Null-port
substitution remains only in the explicitly named F-35 diagnostic startup
placeholder, which has its own authentic guard. Ordinary
0x244E startup still does not supply these dependencies. See
[the colour-port contract](colour-port-contract.md) for current evidence limits.

## Colour startup controller through return (2026-10-03)

`StartupRuntime` now supplies explicit, stable big-endian Macintosh records,
Toolbox calls, CODE 4 constants, local-frame storage and unresolved error-callee
boundaries. `func_seg5_0x244E` validates all startup/colour-port/offscreen/picture
dependencies before invoking the recovered controller in `colour_startup.inc`.
The authentic guard runs first. No default provider is installed. With no
runtime, diagnostic startup uses the separately named existing preview;
its F-35 null ports and F-33 pitch/framebuffer substitutions remain quarantined.
The explicit controller reaches neither placeholder.

The supported translation follows the original 0x244E-0x28D6 control flow and
real native colour port, picture and table callees. It recovers trap-present
SysEnvirons/Gestalt wrappers; System/version and four-bit display checks; menu
regions, window and palettes; progress frame/percentages; PIC4 loads/HLock/SANE
calls; ten sound resources and channel commands; existing/missing HIGH, STaT
and PREF initialization; VBL/SlotVInstall selection; original movement record
allocations/tables; keyboard picture extents; final title flags and return.
0x26CE remains an invalid standalone entry and is never called by this path.
The movement writes reuse the generator that checks original CODE 7 bytes.

Records and values must preserve their distinct ownership:

- A5-0x30E6 is a GDHandle. Its master pointer names the GDevice, whose +0x16
  names a PixMap handle and whose +0x22/+0x26 supply bounds. PixMap +0x20 is
  the four-bit depth. The WindowPtr belongs at A5-0x2C94.
- Both offscreen ports, their PixMap handles/records and cleared pixel buffers
  belong to mapped allocations. The recovered colour chain masks rowBytes
  with 0x3FFF; no pitch or framebuffer base is inferred.
- Resource master pointers, picture frames, persistence data, sound commands,
  local Rects and table blocks have independent mapped storage. HIGH's original
  250-byte BlockMove crosses A5 into resource-proven jump-table bytes; those
  bytes are separately owned rather than aliased into scratch globals.
- CODE 4 +0x152/+0x154 supply the original SANE constants. Source WORD/constant
  bytes and the eight-byte fixture intermediate are observed in call events.
  Supplied numerical results do not prove SANE arithmetic or its full format.

The Toolbox callback receives API-order logical arguments. Pascal trap stack
slots are decoded only by the Musashi handler. Register traps use: NGetTrapAddress
D0 low WORD -> A0; SysEnvirons D0 version/A0 record -> D0 error; NewPtr/NewHandle
D0 size -> A0 allocation; FreeMem D0 value/A0 auxiliary; Gestalt D0 selector ->
A0 response/D0 error; HLock A0 handle; BlockMove A0 source/A1 destination/D0
size; VInstall A0 task; SlotVInstall A0 task/D0 slot. Full CPU trap clobbering is
not established. QuickDraw events normalize temporary stack Rect addresses to
their contents; resource, port, device and allocation identities remain exact.

`tests/startup_fixture.inc` supplies declared effects on two independent heaps
and cursors. The strict startup handler rejects every undeclared trap. It reloads
unchanged original CODE 1/2/4/5/7 before the drive, leaving all original callees
intact; earlier legacy test patches cannot contaminate this comparison.

**176 normal cases** cover **128 original returns** and **48 error/warning
callee boundaries**. Inputs vary six screen extents, origins, System 6.7/7,
keyboard responses, all eight persistence-presence combinations, PIC4 absent/
sparse/full banks, tick wrap, heap poison and wrapped LONG memory checks.
Failure cases cover old System/environment, memory/free-space checks, table or
pixel allocation failures, missing picture/sound resources, sound-file failure
and channel failure. Error behavior stops at the actual CODE 5 0x35E6/0x35A2
entry with the original Pascal string; dialogs and later returns are unresolved.

At 0x25E6, 0x25EA, 0x2816 and 0x28D6 and at return/error, compare every 12,808
A5 byte, every byte of independent 2-MiB heaps, 4-KiB low memory, allocation
cursor/count, selected port and ordered Toolbox results/arguments/draw intent.
Live locals include the offscreen Rect at its callee return and controller
FreeMem/keyboard records. Musashi's preserved D5-D7/A3-A6/SP and caller return/
canary are checked against the caller ABI. There is no native CPU register
image: complete native register/SR parity and dead stack comparison remain open.
The first difference reports checkpoint and state field, heap offset, Toolbox
argument/result index, allocation field or return/error field.

**18 injected divergences** (nine fault kinds twice) must be detected: System
record, pixel clear, picture ID, OpenCPort ownership, keyboard response, palette
target, table pointer, error string and SANE source WORD. Faults affect only the
native fixture during fault cases; original code stays intact and normal cases
run without faults. The SANE source mutation retains the supplied percentage
result, so its detection specifically tests input observation.

Reproduce with `python scripts/run_asm_diff.py --diagnose-startup`, then
`python scripts/compare_startup.py`. Matching remains exit **2 / INCOMPLETE**.
The collector checks native objects against actual Ninja compiler dependencies
as well as harness freshness, fingerprints sources/CODE 0 dispatch metadata/
objects/binary, runs twice, and requires identical output hashes, all normal cases, every fault
and no first difference. Evidence: `artifacts/startup-comparison.json` and the
full `artifacts/authenticity-gate-startup-return-final.json` integration report.
The startup matrix also runs inside the full differential suite and gate.

Live InitGraf/OpenCPort/device/window/region/palette defaults, Macintosh Memory
Manager compaction/handle semantics, actual resource loading, numerical SANE,
sound delivery, timing and framebuffer pixels remain unresolved. Missing
callbacks/unsupported paths reject; unmapped records exit 2; nil master-pointer
or unchecked movement-allocation paths reject as unproved rather than treating
address zero as a record. ROM/trap-absent fallback, other A5 owners, non-four-bit
depth dialogs, and B&W are guarded. B&W remains outside v1.

JT076/MaxApplZone and JT087 are not made real by this controller comparison.
Do not seed a fabricated title/gameplay state and label it natural boot. Only
once the live provider and remaining startup boundaries are established should
boot -> title -> new game -> ship selection -> gameplay -> idle -> move ->
fire once -> idle become the next per-tick comparison. UI, pixels, sound/timing
and byte-exact disk/restart evidence still need separate release chains.
`authenticity_eligible` remains false.

## Original resource follow-up

The composed controller also has a separate original-resource drive documented
in docs/mac-resource-contract.md. Native parsing retains all 242 original fork
records; exact PIC4/PICT/snd/HIGH/STaT/PREF bytes load into owned Macintosh
master pointers, and initial A5 expands the original DATA/ZERO. The independent
oracle parser supplies original payloads without using the native parser/Store.
The 48-case matrix reaches 32 returns and 16 original missing-resource error
entries; 12 native-only resource faults must be detected. Loaded home file,
current resource file, cached master pointers and lock state are also compared.

The earlier 176-case matrix still uses supplied resource fixtures and retains
its broader environment/allocation/persistence-presence coverage. Neither
matrix establishes live device/QuickDraw/SANE/sound effects. Resource addresses
use explicit noncompacting host policy; original heap placement, OpenResFile
preload/System/ROM effects and disk writes remain open. WIND/clut exports do not
establish window/palette creation. Authentic remains blocked before callbacks.

## Bounded PIC4 pixel follow-up

Mapped JT033/JT034 now compare original resource bytes through their complete
ordered writes, including 256 explicit draws after 32 startup returns. The pixel
matrix supplies widths with supported even offscreen pitches; broader startup
matrices keep their original inputs. Live QuickDraw defaults/palette/display and
natural dispatch remain unresolved. See [colour-blit-contract.md](colour-blit-contract.md).

The local ADDA.L CPU patch was incorrect and has been corrected. Earlier gate
reports are historical; current evidence must use the corrected core and rerun
all selected comparisons. See [cpu-oracle-contract.md](cpu-oracle-contract.md).

## Bounded palette ownership follow-up

Raw-resource startup now owns fresh original-clut copies and Palette public
fields, with compared Macintosh master pointers and window/port bindings.
The original NewPalette API arguments are (16, table, usage=2, tolerance=0).
Thirty-two returning cases and 552 ownership/failure checks pass; all 12
palette faults identify their first field at checkpoint 0x25E6. Whole-heap
comparison includes explicitly poisoned private bytes, whose Macintosh values
remain unestablished. ctSeed normalization, SetPalette implicit activation,
ActivatePalette device CLUT/update effects and live startup remain unresolved
and authentic-guarded. See [palette-ownership-contract.md](palette-ownership-contract.md).

## Public colour-port/paint evidence (2026-10-03)

The independent `--diagnose-startup-ports` drive replaces fixed OpenCPort links
with owned public record defaults and rectangular region/solid four-bit paint
effects. It checks both CODE 4 0x019C boundaries before caller overwrites and
retains the existing controller/return surfaces. Model cache/private bytes,
allocation/selection policy and unowned Window Manager/PICT effects remain
explicit. See [colour-port-ownership-contract.md](colour-port-ownership-contract.md).
Its two-run collector is required for integration; matching exit2 INCOMPLETE
contributes separate function/public-field and bounded paint-model evidence.
It cannot establish natural startup/navigation or live Macintosh parity.

## Recovered startup numeric arithmetic (2026-10-03)

The composed `--diagnose-startup-sane` drive replaces supplied SANE bytes and
constant 42 with the recovered FI2X/FMULS/FDIVI/FTINTX/FX2I sequence. Original
constants are 0.5 and 121; progress is trunc(slot_index * 50 / 121).
[The bounded numeric contract](startup-sane-contract.md) records complete
ten-byte intermediates, logical environment, independent integer/SoftFloat
implementations and post-trap first-field checkpoints through 32 returns.
Coverage: 65536 WORD pipelines, 2160 edge pipelines, 44 direct rounding cases,
338701 operations, 68 exponent-boundary cases, 53 guards, 4160 startup calls
and 12/12 numeric faults. Exact subnormal results reject before commit even
without an underflow exception flag; live outputs are read back after stores.
All six oracle/harness objects and actual GCC dependencies are freshness-checked.
A review also corrected PixMap resolution offsets (+22/+26 after packSize LONG);
owned-port tests now include 2496 checks and packed-header rejection.
Numeric checkpoints inspect live operands/results/environment and trap order;
controller/port checkpoints retain complete A5/heap/lowmem/cursor comparisons.
Prior overwritten conversion destinations are dead stack, not live input.
The required collector remains INCOMPLETE/exit2. Neither implementation executes
Macintosh SANE/ROM; physical environment storage and D0/CCR/volatile/halt effects
remain guarded. Earlier fixture-only drives keep their declared numeric limits.
Native provider binding, private/system initialization and natural boot-to-fire
remain open. Eligibility is false; numeric evidence is a function-diff chain.

## Colour window ownership follow-up (2026-10-03)

The guarded window drive replaces AA46's fixed diagnostic pointer with owned
WIND 128-derived public records, device-linked port, Pascal title and raw wctb.
64 creations/736 guarded inputs/2112 checks and32 startup returns compare;
all12 injected faults identify the first field at AA46 return0x24FC.
System WDEF/private/window-selection/resize/move/show/activation/drawing effects
remain explicit supplied boundaries. No live provider or real startup claim.
See [window contract](colour-window-ownership-contract.md).
