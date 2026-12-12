# JT048 picture contract

The colour v1 recovery follows unchanged CODE 4 0x02E0-0x03A6.
The actual arguments are resource ID WORD, port LONG, horizontal WORD,
vertical WORD. GetPicture receives the exact ID; there is no 128 bias.
The record is an absolute Macintosh master pointer: picFrame is at
2 + *handle, not handle + 2 or a fabricated relative offset.

The routine saves the current port, selects the supplied port, obtains the
picture, reads its frame, computes the destination, draws, releases the
resource and restores the saved port. A missing handle calls original JT063
with the Pascal string at A5-0x3112. The oracle stops at that real error-callee
entry; it does not patch the callee or establish its subsequent behavior.

Width and height subtract frame endpoints as wrapping WORDs. Each coordinate
of -1 independently requests centering. Screen height subtracts 26 first;
centering subtracts the picture extent as a WORD, sign extends, divides by
two with truncation toward zero, and adds the screen origin with WORD wrap.
Destination bottom/right add height/width to the selected coordinates.
For a 640x480 screen and 512x342 picture, centered left/top are 64/56.

PictureRuntime declares GetPort, SetPort, GetPicture, Macintosh record
mapping, the resource-error boundary, DrawPicture and ReleaseResource.
There is no default provider. Authentic direct entry rejects before any
callback; missing/incomplete dependencies reject before callbacks even in
diagnostic mode. Unmapped master/frame records fail loudly. The legacy
six-argument preview is named Mac_DrawDiagnosticPicture and separately
quarantined under F-36. Its callers still require original ABI recovery.

The Musashi/Toolbox oracle executes unchanged original JT048 against
independent state and heap fixtures. **2,020 cases** comprise four explicit
centering gold cases, 2,000 full-WORD samples across all four centering
combinations, and 16 missing-resource boundaries. Each successful branch has
501 cases. Comparisons cover complete 12,808-byte A5 state, 64-KiB heap,
ordered lifecycle events, draw rectangle, selected/restored port, original
SP and preserved registers. Earlier surrogate tests with a false relative
pointer have been removed rather than counted as evidence.

A further **64 completed offscreen callers** execute unchanged original
0x1EAA, both real JT044 calls, real JT048 and the initializer return.
Independent 1-MiB heaps, local Rect, allocation cursors, full A5 and ordered
allocator/QuickDraw/resource events match. The earlier 64 entry-boundary
cases remain useful separate diagnostics.

GetPicture supplies fixture bytes; OpenCPort defaults, QuickDraw region,
clip/paint/draw pixels and resource release effects remain modeled.
These drives establish translation and ordered draw/lifecycle intent under
declared contracts, not native Toolbox parity, natural startup or framebuffer
parity. The live startup still uses F-35/F-33 placeholders. Authenticity
eligibility remains false.

Run `python scripts/run_asm_diff.py --diagnose-colour-port` for these bounded
contracts. A matching diagnostic exits 2 to retain the unresolved runtime
boundary. The full authenticity gate checks integration and direct guards.

A temporary combined mutation changed the resource ID, PICT frame offset,
error-string argument, release handle and restored port. The comparator
rejected all 2,020 standalone cases (including all 16 error boundaries) and
all 64 completed callers. Source was restored before the final gate.
Local-only log: artifacts/colour-port-picture-mutation.log. This establishes
fault sensitivity without expanding the declared Toolbox effects boundary.
