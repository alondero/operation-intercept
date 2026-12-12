# CODE 8 0x0454 port and copy contract

The native helper now preserves the original local sequence: source SetPort,
JT051 CopyBits, destination SetPort. The original A873 traps were incorrectly
described as ShowPen and omitted from the native body. The expanded original
oracle caught the missing calls in all 657 cases before the repair.

## Run

```text
python scripts/run_asm_diff.py --diagnose-0454
```

The matching local diagnostic exits 2 because host port behavior and pixels
remain unproved. It also runs in the complete configured differential suite.
Authentic entry fails before coordinate computation or any draw/port callback.

## Recovered sequence

Original CODE 8 0x0454-0x04C4 computes source-left/source-top through wrapping
WORD subtraction, signed extension, and signed division by two. Source-left
is aligned to four pixels as a WORD. It then selects A5 `-0x30C6` as the source
port, computes destination coordinates from A5 bounds with wrapping WORD
addition, and aligns destination-left. JT051 receives two numeric Mac ports
and six WORDs, with width 268 and height 47. The final SetPort selects the
current value at A5 `-0x2C94` after the copy.

`Mac_GameplaySetPort` carries the numeric port identity through the existing
typed trap seam. The ordered recorder retains port selections alongside the
CopyBits record; independent stream equality cannot hide a misplaced port call.
The diagnostic default host adapter remains provisional. The port model records
arguments and Pascal cleanup rather than emulating the Macintosh ROM's port,
clip, palette, or low-memory state.

## Evidence

The probe executes original 0454 and original JT051 without replacing their
bodies. It compares all 12,808 A5 bytes, all 65,536 scratch-heap bytes, caller
stack balance, D6 preservation, one normalized CopyBits command, and the complete
three-event chronology. The matrix includes 400 signed-boundary combinations,
256 reproducible fixtures, and an independent normal-size checkpoint. Historical
nonzero display selectors probe the existing JT051 contract; they do not make
monochrome a v1 release target.

For the explicit 640/480 fixture with zero destination origins, the checkpoint
requires source rectangle `{top=216,left=184,bottom=263,right=452}` and destination
rectangle `{top=168,left=136,bottom=215,right=404}`, mode zero and null mask.
Source and destination bitmap addresses are also checked, with source SetPort
before the command and destination SetPort afterward.

This adds draw-intent evidence. It does not establish framebuffer, font,
clipping/palette, host input-port, natural-navigation, sound, or persistence
parity. `authenticity_eligible` stays false.

## CODE 8 0x04C4 rectangle intent

The adjacent helper is no longer an empty native body. Original 0x04C4-0x0524
selects the source port, sets ForeColor 0x21, constructs and paints a rectangle,
and restores the destination port. Its rectangle is 268 by 49, rather than the
268 by 47 copied by 0x0454. Centering uses wrapping WORD subtraction, signed
WORD division toward zero, and four-pixel left alignment. For the 640/480
checkpoint, PaintRect receives `{top=216,left=184,bottom=265,right=452}`.

```text
python scripts/run_asm_diff.py --diagnose-04c4
```

The replacement drive executes the unchanged original instructions in 613
cases: 100 signed-boundary combinations, 512 reproducible fixtures, and one
independent checkpoint. It checks all A5 and scratch-heap bytes, stack balance,
D6 preservation, strict modeled traps, and the four ordered port/color/paint
commands. It replaces the older A5-only drive that could pass with no drawing.

A typed rectangle runtime is required; missing diagnostic callbacks fail before
any port or paint operation. Authentic direct entry rejects even when callbacks
are installed. The diagnostic exits 2 after local parity because actual host
port state, palette, clipping, and pixels remain unverified. Native JT083 still
has a partial parent sequence, so this child proof does not certify that caller
or natural rendering.
