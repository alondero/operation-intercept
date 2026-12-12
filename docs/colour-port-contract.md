# Colour-port and startup-chain contract

Latest composed startup evidence is recorded in the final section below and
in startup-runtime-contract.md; historical slice limits remain scoped to those
drives. No live provider or authentic eligibility is implied.

Authenticity eligibility remains false. JT044 is now translated rather than
an empty handle-resize stub, but its Toolbox ownership remains unverified.
Its default diagnostic runtime is absent and fails explicitly; authentic entry
rejects before any host call, pointer access, allocation, or state mutation.

## Original routine

JT044 is CODE 4 0x0180-0x0210. Its argument is a LONG Macintosh address of an
eight-byte Rect (top, left, bottom, right); its result in D0 is the colour-port
pointer. A5 displacement 0x182 resolves to this creator. The original performs:

1. SetGDevice with the GDHandle at A5-0x30E6.
2. NewPtr for 0x6C bytes, then OpenCPort on the returned pointer.
3. Subtract right-left as a WORD, sign-extend, and divide by two through real
   JT007, truncating toward zero. This is the four-bit row size; no additional
   row alignment is invented.
4. Subtract bottom-top as a WORD, sign-extend, multiply through real JT004,
   and request NewPtrClear using the resulting LONG size.
5. On pixel allocation success, dereference port+2 as a PixMap handle, then
   dereference its master pointer. Store pixel base at +0, row size plus 0x8000
   at +4, top/left at +6, and bottom/right at +10.
6. On pixel allocation failure, call JT063 with A5-0x313A. The return value
   remains the colour-port pointer if the error callee returns.

A11E is NewPtr, A31E is its clear variant, AA31 is SetGDevice, and AA00 is
OpenCPort. The previous resize/SetPort/SetHandleSize interpretation was wrong.

## Explicit native seam

ColourPortRuntime carries device selection, allocation (including the clear
flag), colour-port opening, and the allocation-error call. It has no default
host-pointer conversion or silent no-op bridge. Native inputs use mapped
32-bit Macintosh tokens in A5 or the existing scratch region. Unsupported
records fail loudly, including wrapped and end-overflow Rect addresses.
Pomme's host GrafPort/PixMap structs have different layouts and cannot be cast
into these original byte records.

## Differential evidence

The drive executes unchanged JT044 and real JT007/JT004. SetGDevice,
OpenCPort, NewPtr and NewPtrClear have explicit fixture contracts. Original and
native allocation cursors and event streams are independent. Non-clear port
storage starts nonzero; the clear allocation zeros exactly its requested bytes.
OpenCPort supplies only the required port/PixMap link; unrelated record fields
remain fixture bytes. This does not claim full original OpenCPort behavior.

**690 cases** cover A5 and heap Rects, signed WORD endpoints and wrapped
subtractions, odd widths, zero sizes, ordinary sizes, the 736x576 offscreen
request, extreme requests, supplied allocation failure, and reproducible WORD
samples. **315** return with matching full A5 and heap images, return value,
stack balance, all five preserved registers, allocation cursors, and ordered
device/allocation/open events. **375** match the state, allocation events,
stack shape, and error-string argument at the real JT063 entry. The original
error callee is neither patched nor executed, and the native error callback
stops at the same contract boundary. Error-dialog behavior and its return are
not proved.

## Original port into colour startup

For all **315** successful cases, the independently created original/native
ports feed CODE 5 0x267E-0x2816 and its native extraction. The GetMainDevice
master-pointer/PixMap and two address-table allocations remain supplied
fixtures. Full A5 and heap, stack balance, D6, and checkpoints must match.

A5-0x30E6 is a device handle, not the window pointer at A5-0x2C94. The startup
chain follows device -> PixMap handle -> PixMap and colour port -> PixMap
handle -> PixMap, masks both row sizes with 0x3FFF, and preserves the original
asymmetry: A5-0x137C stores the second handle, while initial table generation
uses that PixMap's pixel base. No fallback pitch or guessed base is used by
this extraction.

Native 0x244E and 0x1EAA still do not execute this mapped creation chain.
They remain diagnostic and authentic-blocked. Natural startup, actual device
and allocation ownership, two live offscreen buffers, palette/region/clip
initialization, framebuffer intent, and pixel parity are still incomplete.
The existing 64-KiB scratch model cannot own the normal full-size offscreen
buffers; the bounded allocation fixture deliberately fails large requests.
First-port allocation failure and OpenCPort failure behavior also remain open.

Temporary fault injection corrupted all four PixMap field groups, allocation
and error-call events, and both startup-chain calculations. The comparator
rejected 210 port cases and all 147 composed cases that reached the chain.
Field failure counts were pixel base 35, rowBytes 35, top/left 35, bottom/right
35, events 70, chain pitch 147, and chain base 147. Faults were reverted before
the final gate; the local log is artifacts/colour-port-mutation-check.log.

The diagnostic window creator no longer stores its WindowPtr in the original
GetMainDevice slot. That slot now has the canonical name kMainDevice; the old
kMainWindow spelling remains an alias for existing translations. No synthetic
device handle is inserted to replace the removed wrong write.

Replay provenance and freshness now include every tests/*.inc compiled harness
contract, including the colour-port and startup-table files. Regressions check
both new hashes and independently changed include timestamps, rejecting stale
execution before launching the harness.

## Monochrome sibling remains outside v1

JT046 (CODE 4 0x022C-0x02C2) uses NewPtr, GetPort, OpenPort, two
RectRgn calls, EraseRect, and SetPort restoration. Its legacy native route
uses bounded scratch allocations, clears non-clear NewPtr storage, and omits
these QuickDraw effects. It now rejects authentic direct entry before any
allocation or memory mutation. An exit observer checks the complete A5 image,
scratch image, and allocation cursor, including a null input.

The existing 2,000-case drive only compares A5-0x1374 and D0. It forces
low-memory $220 to zero and no longer patches the original JT063 callee.
Neither this narrow drive nor the profile guard proves monochrome parity.
B&W remains a separate future target; colour-port ownership is still open.

Deliberately bypassing the JT046 entry guard made the exit observer reject
with code 97 after state mutation. The production guard was restored before
the final integration gate. Local log: artifacts/jt046-guard-mutation.log.

## Full-size owned Macintosh memory

MacOwnedArena owns a fixed byte store at explicit 24-bit Macintosh addresses.
It returns aligned allocation tokens, preserves supplied bytes on non-clear
allocation, zeros exactly the requested clear allocation, and maps only records
entirely within a single allocated block. Wrapped addresses, unallocated space,
alignment gaps, cross-block records, and requests exceeding capacity are
rejected. Failed requests leave the cursor unchanged. Its zero-byte policy
returns failure; original NewPtr(0) semantics are not established by this class.
This is an explicit host ownership policy, not the original Memory Manager.

JT044 now requires a map_record callback for pointer reads and the entire
14-byte PixMap write surface. The colour startup extraction uses that mapping
for device/port records; table generation can write owned allocations through
it. Standalone legacy table slices retain their declared scratch-only map.
None of these helpers enables authentic entry or installs a default runtime.

The new drive executes unchanged original JT044 and real arithmetic calls on
an independently seeded 1-MiB oracle heap. The native side owns a separate
1-MiB arena. **64 creations in 32 consecutive pairs** include 736x576 (211,968
bytes per buffer), 640x480, odd 737x577, and 1024x768 rectangles with varying
signed WORD origins. Each creation compares the complete heap, complete A5,
return value, stack balance, allocation cursor, and ordered Toolbox events.
Non-clear port bytes retain poison; clear pixel buffers are checked through
their exact allocation boundary, including after the second port is created.

Each independently produced second port then enters the real colour startup
blocks: **32 full-dimension table chains**, with owned 8,000-byte table blocks,
compare all heap/A5 bytes, SP, D6, and pixel-base/handle checkpoints. The main
device pointer chain and OpenCPort's port/PixMap links remain supplied fixtures.
The main-device base in this drive points to the first owned pixel allocation;
this is not proof of an original screen device or visible framebuffer.

The arena has no deallocation/reuse, compaction, handles, or full Macintosh
Memory Manager semantics. Complete OpenCPort defaults, regions, palette, clip,
actual screen-device ownership and 0x244E integration remain unresolved.

Sensitivity checks omitted native pixel clears and shifted table entries by
four bytes. The comparator rejected all 64 owned port creations, all 32 owned
startup chains, and all 315 legacy composed chains. Both faults were reverted.
Log: artifacts/colour-port-owned-mutation.log (local-only). Missing record
mapping rejects JT044 before reading even a null Rect. The composed drive
also explicitly requires zero undeclared traps, rather than inferring that
from reaching its terminal program counter.

## Colour offscreen caller 0x1EAA

The native caller now follows the original colour branch through CODE 5
0x1EAA-0x1F74: wrapped WORD screen extents plus 96, first real JT044 call,
A5-0x30C6, SetPort, ForeColor 33, ClipRect, both GrafPort rectangle LONGs,
RectRgn, PaintRect, a second Rect {0,0,342,512}, second real JT044 call,
A5-0x30C2, and the JT048 boundary with resource ID 128, port, h=0, v=0.
CODE 4 0x0334-0x0372 proves that the first coordinate WORD is horizontal
and the second is vertical; zero inputs alone cannot establish that order.
The old null-port substitution is removed from the recovered routine and
isolated as the guarded F-35 diagnostic startup placeholder. The unconditional
A5-0x1370 copy is removed from both paths.
The original writes that backing-pointer copy only in the monochrome branch.
Monochrome entry now rejects before mutation as outside colour v1.

OffscreenRuntime declares every QuickDraw dependency and eight mapped stable
bytes for the local Rect. Missing dependencies and unmapped local storage
reject before A5 mutation or Toolbox callbacks. There is no default bridge.
The former host picture API is quarantined as Mac_DrawDiagnosticPicture
(F-36). Actual JT048 now has a recovered four-argument interface and explicit
resource/QuickDraw runtime; authentic entry remains guarded. The recovered
caller does not route through the host-authored picture preview.

**64 cases** execute unchanged original 0x1EAA and both JT044 calls with real
arithmetic. Native and original own independent 1-MiB heaps and stack-local
Rect bytes. Comparison covers full A5/heap/local Rect, allocation cursors,
QuickDraw/allocator events, SP and the four JT048 arguments at its actual
CODE 4 0x02E0 entry. Clip/region events include Rect contents; paint events
also include the port rectangle at call time, testing write/draw ordering.
No original routine is patched. Native stops at its callback boundary.
The original picture callee, its return, resource loading, actual region/clip
or painting effects, OpenCPort defaults, screen-device behavior and natural
startup are not proved. The RgnHandle supplied by port+0x18 is opaque fixture
state, not a validated region allocation. Authenticity eligibility stays false.

A combined temporary mutation changed all caller Rect words, both port slots,
both GrafPort rectangle LONGs, the local Rect, foreground colour and picture
arguments. All 64 caller cases rejected the altered A5/heap and event stream;
the source was restored before the final gate. Local evidence log:
artifacts/colour-port-offscreen-mutation.log. This checks fault sensitivity;
it does not expand the stated QuickDraw or picture-effect evidence boundary.

The first full integration attempt stopped forced captures at the missing
0x1EAA runtime. Diagnostic 0x244E was still calling that formerly substituted
body. It now explicitly calls initialize_diagnostic_offscreen_placeholder
(F-35) for previews; that helper has its own authentic guard and does not call
the recovered routine. This is quarantined existing behavior, not real port
integration. Actual 0x244E startup must supply real dependencies and retire
this placeholder before becoming release evidence.

## Completed picture composition

A separate 64-case drive now continues the unchanged caller through actual
JT048 and the initializer return, comparing full independent state/heaps,
local Rect, allocation cursors and ordered port/resource/draw events.
This extends the earlier entry-boundary drive through the callee's translated
control flow. Actual picture loading, resource ownership and QuickDraw pixels
remain fixture effects. See [picture-contract.md](picture-contract.md) for
the standalone 2,020-case matrix and precise limits. Live startup still uses
the F-35 placeholder; no natural startup claim follows from this composition.

## Startup controller composition through original return (2026-10-03)

The explicit StartupRuntime path now connects original colour device/window,
palette, real 0x1EAA/JT044/JT048, framebuffer-pointer/table and tail behavior
through CODE 5 0x28D6. It replaces F-35/F-33 only for declared mapped-runtime
calls; the default diagnostic preview retains those named guarded fallbacks.
See [startup-runtime-contract.md](startup-runtime-contract.md) for the exact
supported callees, 128 returns, 48 error boundaries and all evidence limits.

The full startup fixture uses independently owned 2-MiB heaps with separate
GDHandle -> GDevice -> PixMapHandle -> PixMap records, port/window records,
offscreen allocations, resources and cursors. Both real offscreen ports feed
the original colour tables without guessed pitch or framebuffer bases.
OffscreenRuntime's optional SetRect callback exposes the recovered caller's
ordered Toolbox intent; composed startup requires it. Standalone slices can
retain direct proven Rect writes without claiming full Toolbox call order.

Whole-controller comparison includes all A5/heap/low-memory bytes, live Rect/
controller locals, allocation effects, ordered normalized Toolbox/draw intent,
and original return/error entry. Nine native fixture mutations, twice each,
are all rejected. These data establish controller parity under the supplied
contracts. Actual screen pixels, complete OpenCPort defaults, regions/palette,
resource effects and live Memory Manager ownership remain unresolved. Authentic
still rejects before entering either path; B&W is outside colour v1.

## Guarded public ownership follow-up (2026-10-03)

The focused owned-port startup drive now allocates independent public PixMap,
GrafVars, region and pattern records; it observes shared device CLUT ownership
and bounded solid PaintRect bytes through controller return. Historical fixture
drives above retain their declared limits. See
[colour-port-ownership-contract.md](colour-port-ownership-contract.md) for the
early checkpoint, failure/fault cases and explicit private/host-policy limits.
No live provider or authentic release boundary is retired by this model.

## Composed numeric startup follow-up (2026-10-03)

The owned-port startup path now also has a guarded arithmetic composition:
`--diagnose-startup-sane` compares actual ten-byte SANE numeric results and
logical environments through 32 controller returns, alongside the same port,
resource, paint and explicit PIC4 checks. See
[startup-sane-contract.md](startup-sane-contract.md). This adds no live
Macintosh device/window/private-port binding or natural UI/pixel certification.

## Colour window ownership follow-up (2026-10-03)

The guarded window drive replaces AA46's fixed diagnostic pointer with owned
WIND 128-derived public records, device-linked port, Pascal title and raw wctb.
64 creations/736 guarded inputs/2112 checks and32 startup returns compare;
all12 injected faults identify the first field at AA46 return0x24FC.
System WDEF/private/window-selection/resize/move/show/activation/drawing effects
remain explicit supplied boundaries. No live provider or real startup claim.
See [window contract](colour-window-ownership-contract.md).
