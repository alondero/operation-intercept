# Startup colour-table and palette ownership

Scope: colour Macintosh v1, original CODE 5 0x2530..0x2560 and the later two
offscreen palette associations. B&W remains outside v1. This is **bounded
public-field/ownership evidence**, not a live Palette Manager or display proof.
Authentic rejects before every mutating `MacPaletteModel` method. The startup
controller also retains its first-entry authentic guard and no live provider.

## Original arguments and bytes

`asmq fn 5:0x244E` shows GetCTable ID 129, then NewPalette with 16 entries,
the returned CTabHandle and `PEA $2.W`. The pushed LONG is `00000002`.
At the trap's SP, tolerance is the first WORD (`0000`), usage is the next
WORD (`0002`), the colour-table handle starts at SP+4 and entries at SP+8.
The logical API arguments are therefore **(16, table, 2, 0)**: tolerant usage,
zero tolerance. The old harness/controller combined the last two WORDs into
one argument; each WORD is now observed independently. An initially reversed
native interpretation produced a first Toolbox argument difference and a
`ciUsage` heap difference; the correction uses the unchanged original stack.

The raw application fork has `clut` 129, 136 bytes, 16 ColorSpecs and SHA-256
`272c158b0f3ba7f2960fac64101784243d1adc973d3e43aa27c0a1cee919feb9`.
Its source seed is zero, flags zero and ctSize 15. Values and RGB components
come from the original fork; there is no transcribed colour table.

Apple describes [GetCTable](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-252.html)
as returning a ColourTable handle or nil if the resource is absent. The
[resource format](https://dev.os9.ca/techpubs/mac/QuickDraw/QuickDraw-267.html)
describes the seed as the resource ID. This source resource does not follow
that recommendation. **Whether the original GetCTable normalizes its seed is
unestablished.** The diagnostic copy retains the source seed explicitly; that
policy cannot establish original ROM/Toolbox byte equivalence.

Apple's [NewPalette](https://dev.os9.ca/techpubs/mac/ACIReference/ACIReference-23.html)
copies available RGB colours and assigns the requested usage and tolerance;
nil input supplies black RGB. The public [Palette header](https://dev.os9.ca/techpubs/mac/ACIReference/ACIReference-15.html)
contains the count and private fields. Each [ColorInfo](https://dev.os9.ca/techpubs/mac/ACIReference/ACIReference-16.html)
contains RGB, usage, tolerance and private fields. The model writes only the
established public fields; private fields retain independently seeded heap
poison, never an invented Macintosh initialization.

## Owned diagnostic contract

`src/mac_palette.h` owns separate fresh colour-table and palette handles in
MacOwnedArena. Each big-endian master pointer resolves to that allocation's
data at handle+4. This placement, four-byte alignment and noncompacting
retirement remain explicit host policies. Source RGB mutations are observed
through owned table bytes; a fresh copy does not share payload storage.

The supported table format is an opened application-fork resource, flags zero,
1..256 entries and an exact payload length. Compressed/System-heap formats,
other flags, malformed lengths, forged/lost/wrong owners and an unsupported
palette count reject before mutation. A request needing unspecified remainder
initialization rejects. Missing source and exhausted host arena return nil;
failed allocation creates no record or partial bytes. Unbound disposal revokes
ownership. Disposal of an associated palette rejects before effects because its
window/activation lifecycle is not established.

The raw-resource startup model now uses these owned records instead of the
fixed C00700/C00740 results. Window/port associations retain palette handles
and cUpdates in a compared side table. This implements the documented public
association from [SetPalette](https://dev.os9.ca/techpubs/mac/ACIReference/ACIReference-26.html).
Its implicit activation, private manager mutations and event effects remain
supplied fixtures. [ActivatePalette](https://dev.os9.ca/techpubs/mac/ACIReference/ACIReference-28.html)
can modify device tables and generate updates; its display/device consequences
are **not** implemented or proved by recording the call. No source-clut RGB
table is silently installed as the framebuffer's display palette.

## Comparison and sensitivity

Run `python scripts/run_asm_diff.py --diagnose-startup-palettes`, then
`python scripts/compare_startup_palettes.py`. Matching deliberately exits
**2 / INCOMPLETE**. The independent oracle decodes original Pascal trap stack
arguments, reads the separately Python-parsed resource packet and writes
Musashi bytes; it never invokes the native palette implementation. Original
CODE/callees remain unchanged. Its Toolbox effects are documented models.

There are **32 startup returns**, **552 ownership/public-field/failure cases**
and **12 detected faults** (six kinds twice). Tests include fresh-copy mutation
isolation, nil RGB, both usage/tolerance WORD fields with representative values, 1/2/8/16 entries, two heap
poisons, retirement, forged/master-pointer/wrong-kind owners, malformed tables,
unsupported counts, bound-disposal rejection and exact-capacity failure.

At controller checkpoints and return, compare complete A5, independent 2-MiB
heaps, low memory, cursor/allocation calls, ordered Toolbox/draw intent,
palette owners and window bindings, original preserved ABI/live caller stack
and return/error status. Private poison bytes are included in whole-heap
comparison; their agreement is a model check, not Macintosh evidence.
Faults report the first state field: ColorSpec, ciUsage, ciTolerance, ctSeed,
the window's cUpdates or its missing association, all first seen at 0x25E6.
Native CPU/SR/dead-stack equivalence remains outside this oracle contract.

The collector requires two identical runs, all case/fault signatures, fresh
compiled sources/objects, original fork/CODE/dispatch fingerprints and the
independent parser. The full gate requires this result separately under the
function-diff chain. Citation, packed pixel comparisons, natural rendering,
end-to-end navigation, sound/timing and persistence remain distinct;
**authenticity_eligible stays false**.

## Remaining startup work

Establish original ctSeed handling and Palette Manager private/activation
effects against an actual Macintosh Toolbox implementation. Recover device,
OpenCPort, window and region defaults, device CLUT ownership, numerical SANE,
Memory Manager and real error-callee behavior before installing a live provider.
System/ROM resource lookup and cached modified clut lookup are unresolved.
Only after those boundaries are real can the natural boot-to-first-fire scenario
be treated as release evidence. Current post-startup pixel probes remain bounded.
