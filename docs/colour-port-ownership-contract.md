# Guarded colour-port public ownership model

This supplements the JT044 instruction contract in
[colour-port-contract.md](colour-port-contract.md). `MacColourPortModel` is a
diagnostic implementation of documented public initialization and a bounded
solid paint operation. Every mutating entry rejects authentic before mapping,
allocating or writing. No live provider is installed; matching this model does
not establish Macintosh Toolbox/ROM behavior or enable natural startup.

Apple's [OpenCPort description](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-213.html)
establishes allocation of a port's associated records followed by initialization.
The public defaults include the colour-port version flags, half-pixel pen
fraction, one-pixel pen, black pen/fill patterns, white background pattern,
default text attributes, and nil recording/custom drawing pointers. Screen
bounds and highlight RGB are supplied inputs; live system selection is unproved.
[InitCPort](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-214.html) establishes
copying the current device PixMap and sharing its CLUT **handle**, rather than
copying the table bytes. JT044 subsequently replaces baseAddr, rowBytes and
bounds in that new PixMap with its own cleared framebuffer.

The big-endian owner chain is GDHandle -> GDevice.gdPMap -> PixMapHandle ->
50-byte PixMap -> pmTable -> colour table. A port owns independent PixMap,
GrafVars, visible region, clipping region and three public PixPat records.
It initially borrows the supplied screen framebuffer and device CLUT; its
offscreen framebuffer is a separate JT044 allocation. Application GetCTable
copies and Palette records retain the owners described in
[palette-ownership-contract.md](palette-ownership-contract.md).

The [CGrafPort layout](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-203.html)
includes the patStretch WORD after colrBit: picSave, rgnSave, polySave and
grafProcs lie at offsets 92, 96, 100 and 104 in the 108-byte record.
Style occupies byte 70; byte 71 remains explicitly opaque. The model copies
all 50 source PixMap bytes, including resolution, components and pmTable,
before allocations and writes. [PixMap](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-202.html)
supplies its public layout; only owned, positive-size, even-pitch, four-bit
indexed devices with sixteen-entry tables are accepted.

The [GrafVars record](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-210.html)
contains the caller-supplied highlight and zeroed remaining public defaults.
The [PixPat record](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-208.html)
exposes a basic pattern type and eight pat1Data bytes. Its other fields remain
heap poison. [NewPixPat](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-247.html)
describes additional cache/data handles without establishing every allocation
size or initial byte. This model therefore supplies neither those handles nor
their mutations. Seven aligned combined master/data allocations are declared
host policy, as is rejection of exhaustion before mutation. Original partial
allocation, compaction, disposal and error effects remain unresolved.

[ClipRect](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-45.html) changes
the existing clip region and copies the rectangle.
[RectRgn](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-139.html) and
[SetRectRgn](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-138.html) establish
rectangular and canonical zero-bounds empty regions. The model handles only
owned ten-byte rectangular records.
[ForeColor](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-170.html) selectors
30/33 request white/black. Exact supplied CLUT matches update requested RGB
and actual pixel index; approximate matching and device changes are unresolved.
[Painting rectangles](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-60.html)
uses the pen pattern/mode. Only solid black basic pen patterns, patCopy,
ordinary visible pens, nil recording/custom routines and four-bit images are
accepted. Live component/plane/reserved fields are revalidated. Rectangle,
port, PixMap, visible and clip bounds intersect; edge nibbles and all outside
bytes remain intact. New ports reject interior overlap with existing owners;
source/destination framebuffers reject all port/child/device metadata overlap
before mutation. Intentional image sharing remains supported. General patterns, regions,
recording, alternate modes and depth are rejected before any write.

## Evidence

`--diagnose-startup-ports` runs unchanged CODE 5 startup and its original
callees with independently written trap effects in Musashi memory. It uses
independent Python-exported original resources and original DATA/ZERO A5.
It does **not** execute Toolbox ROM instructions. Native effects call the new
model; the original side writes the public fields and pixels independently.

An early checkpoint at CODE 4 0x019C observes OpenCPort before JT044 overwrites
the PixMap. It occurs twice per startup; the second occurrence also catches
the first offscreen paint. Existing controller checkpoints remain in place.
Comparisons cover all A5/heap/low-memory bytes, cursor/call counts, selected
device/port, owner records, resource/palette state, ordered Toolbox arguments
and results, draw intent, original preserved-register ABI and live stack
records through return. Byte-write journals describe the declared raster
model's order; Macintosh store widths/order and private cache writes remain
unproved. Native volatile CPU/SR/dead-stack parity is still absent.

There are 32 startup returns, 2,496 public ownership/failure checks, 32 owned
PaintRect calls and 256 explicit post-return PIC4 draws. Eight mutations each
run twice: resolution, shared table owner, visible bounds, highlight RGB,
pen fraction, fill pattern, pixel byte, and omitted write event. The early
checkpoint reports the first differing field. The last mutation leaves final
pixels equal, so journal comparison must detect it separately.

`compare_startup_ports.py` requires two deterministic fresh runs, all case/fault
signatures and fingerprints of original resources, source/parser, executable
and actual linked compiler dependencies. Matches exit 2, INCOMPLETE. The full
gate records public-field function evidence and bounded paint-model evidence
separately from natural UI, complete rendering, sound/timing and persistence.

Still supplied/unproved: live device, InitGraf, screen/highlight selection,
OpenCPort's current-port selection, window/system regions and PICT drawing,
private pattern caches/allocations, palette activation/seed normalization,
SANE, original Memory Manager and error callee returns. Those boundaries keep
authentic blocked. F-35/F-33 remain confined to the guarded diagnostic preview.
B&W remains outside v1.

Resolution fields use Macintosh offsets +22/+26, following the packSize LONG
at +18. Device/clone test records now seed both 72-dpi Fixed values correctly;
the resolution fault changes hRes and the first-field label matches that span.
Unpacked four-bit drawing requires packType/packSize zero at open and paint;
source and live-draw header mutations reject without writes. Public layout:
[Apple PixMap reference](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-202.html).
