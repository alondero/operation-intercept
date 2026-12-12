# Original colour startup resource ownership

The two files in `assets/mac/` retain the original application and sound
resource forks. Packaging removes only the AppleDouble envelope; it performs
no image, sound, text or record conversion. The manifest records fork lengths,
SHA-256 fingerprints and original wrapped-source fingerprints. The application
contains 232 records and the sound fork contains 10. Monochrome resources may
remain uninterpreted bytes in the fork; B&W execution/rendering is outside v1.

`src/mac_resources.h` parses resource types, signed IDs, attributes, MacRoman
name bytes and exact payloads. It checks section/list/payload/name bounds,
overlaps and duplicate identities before returning a parsed fork. It accepts
raw forks and version-2 AppleDouble/AppleSingle resource entries. Pomme's host
handles and decoded ARGB pictures are not Macintosh master pointers and cannot
be stored in original A5 slots.

`OIResources::Store` binds explicitly opened file references to a
`MacOwnedArena`. A loaded resource owns one arena allocation containing a
big-endian 32-bit master pointer followed by its exact payload. Repeated loads
return the same handle and retain mutations. Search starts at the current file
and follows earlier bound files. Loaded-record evidence includes home file,
type/ID, master address and lock state. Release zeros the master, revokes the
allocation's mapping and removes the cached handle; reload obtains fresh bytes
and a new address. A resource with `resChanged` remains loaded on release.

These lifecycle rules follow [Inside Macintosh: More Macintosh Toolbox,
chapter 1](https://developer.apple.com/library/archive/documentation/mac/pdf/MoreMacintoshToolbox.pdf),
especially pages 1-72, 1-107 and 1-121 through 1-125. Address placement and the
single-block layout are explicit host ownership policy. The arena neither
compacts nor reuses retired allocations. They do not establish original
Memory Manager address placement, master-pointer pools or heap fragmentation.
Store copies are prohibited because cached handles have a single owner.

Missing resources/file references report the Resource Manager errors -192/-193.
Allocation exhaustion reports -108 without changing heap bytes, cursor, cache
or load count. Unowned HLock rejects; unsupported compressed, System-heap and
zero-byte resource allocation paths reject before allocation. Binding is not
OpenResFile: file-open/preload, System/ROM map search, purging, compaction,
CloseResFile and disk resource writing remain unresolved. There is no default
live startup provider; authentic rejects before the diagnostic resource export.

The independent Python parser produces an OIR1 oracle packet containing all
242 original records and expands DATA 0/ZERO 0 into the canonical A5 image.
OIR1 is comparison transport, not a game persistence format. The native game
can export its independently parsed records using the explicit diagnostic
`--dump-resource-bank` command before SDL initialization. All 797,573 packet
bytes must match, including names and attributes, with the first differing
byte reported. Evidence generation verifies pinned original fork fingerprints.

The Resource Manager ownership drive covers 128 original PIC4/PICT/snd/HIGH/
STaT/PREF records and 15 lifecycle/failure policy cases: cached mutations,
lock/release/reload, current-file priority and fallback, invalid/duplicate file
references, unowned handles, atomic allocation failure, changed resources,
unsupported allocations, exact owner revocation and AddResource rejection.
AddResource in the actual-resource fixture rejects explicitly; missing
persistence creation cannot silently enter the synthetic matrix's no-op. Parser tests cover signed
IDs, MacRoman names, wrapped/raw identity and 18 malformed fork cases.

The composed startup drive executes unchanged CODE 1/2/4/5/7 through the real
CODE 5 0x244E controller and its translated native counterpart. PIC4, PICT,
sound and existing persistence handles now load original payloads into
independent original/native heaps. Initial A5 comes from DATA/ZERO. The oracle
uses the independently parsed OIR1 packet; it never calls the native parser or
Store. This comparison adds loaded-resource ownership and current-file state
to the full A5/heap/low-memory/cursor/call/draw/ABI/live-stack/return surfaces
documented in `startup-runtime-contract.md`.

There are 48 normal cases: 32 original startup returns and 16 injected missing
PICT/sound trap failures at the real error-callee entry. Twelve native-only
fault cases detect changed first/final PIC4 bytes, PICT frame, master pointer,
omitted release and resource ID. Every fault must report a first checkpoint
field; missing faults or a mismatch cannot pass the collector. It runs twice
and requires identical output hashes. Its provenance covers fork/A5/oracle
inputs, untouched original code/dispatch, native/harness sources and actual
native object freshness, including the game's main object used by the export.

GetNewWindow/GetNewPalette still use modeled effects even though WIND/clut
payloads are exported. Device/OpenCPort/regions/palette/pixels, SANE, sound and
timing effects remain supplied. Missing-resource cases inject trap results;
dialogs and their subsequent returns are unproved. Native volatile CPU/SR and
dead stack parity remain open. This is bounded controller/resource evidence;
natural boot/navigation and byte-exact disk persistence remain unresolved.

Run `python scripts/run_asm_diff.py --diagnose-startup-resources`, then
`python scripts/compare_startup_resources.py`. Matching deliberately exits
2/INCOMPLETE. The full gate requires this evidence independently of citation,
render, natural end-to-end, sound/timing and disk persistence evidence.
`authenticity_eligible` remains false.

The legacy JT033/JT034 framebuffer movers accept host pointer tables and host
LONG pixels, rather than these Macintosh byte records. Their existing small
argument tests do not establish preserved high-WORD/index-wrap behavior. Direct
authentic entry now rejects before dereferencing a pointer. Mapped big-endian
blitter recovery is a remaining framebuffer boundary, not implied by resource
loading or draw-intent comparisons.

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
