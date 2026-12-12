# CODE 8 0x2076 projectile dispatch contract

The expanded original oracle exposed missing dispatch gates, an invented
nine-record ship scan, and incorrect SUBQ/BHI interpretation. The initial
3,108-case probe produced 2,783 failures. Most were extra native Random calls
when the original dispatch was disabled; actual spawn cases then exposed the
carry/zero decision error.

The native body now preserves WORD +0x24 and BYTE +0x36 guards before Random
or spawn, the signed count at A5 -0x2C98, the first geometry record at -0x2D84,
and the original absence of a ship active-byte guard. It wraps LONG movement
and bounding anchors, and WORD projectile-center/bottom values, before signed
comparisons. It no longer scans a shifted, fixed nine-record substitute.

SUBQ.W #2 sets carry for an unsigned original Random result below 2 and zero
for result 2. BHI skips when the original result exceeds 2. Testing the wrapped
subtraction result instead was wrong: results 1 and 2 enter the bounds-spawn
check; results 3 and 4 skip it. Geometry can still request spawn independently.

## Run and evidence

```text
python scripts/run_asm_diff.py --diagnose-projectiles
```

The strict probe executes original 0x2076 with unchanged 0x0D36, JT084 and its
integer arithmetic helpers, and 0x0526. A supplied raw WORD models each Random
trap. Animation-counter fixtures use a positive remaining count to exercise
the real quiet 0x0D36 path; frame count 20 advances to 21 so actual 0x0526
spawns execute, not just its threshold early exit.

The 4,840-case matrix compares all A5 bytes, the entire scratch heap, stack
balance, D6 preservation, and exact original/native Random counts. It includes
4,320 slot/position/guard/count/Random combinations, 512 reproducible signed
position and velocity samples, and eight independent spawn/RNG checkpoints.
All nine projectile slots are tested individually; fixture ship counts are
0, 1, and 2. Independent checkpoints distinguish Random results 1/2/3/4,
zero ship count, inactive first-ship geometry, and both dispatch guards.

The earlier drive patched callees and observed selected fields, so its green
result did not prove these call-chain or RNG effects. It remains a local legacy
probe; the new strict drive is also in the configured differential suite.

## Limits

A matching focused diagnostic exits 2. Complex animation-table branches,
resource-dependent configurations, original Random seed/stream, host timing,
drawing, and natural full-loop traces remain unproved. The supplied WORDs
prove consumption and local transformations, not RNG generation parity.

Authentic 0x2076 entry rejects before even its global early-return check.
The version 2 [persistent scenario](scenario-format.md) includes this
dispatcher after 0x1EF4 and 0x22A2 with independent supplied-WORD tape cursors.
Version 1 retains empty tapes and rejects Random. The wider table proof below
is separate from the persistent fixture's quiet animation state. Authenticity
eligibility stays false.

## Recovered motion-table initialization

JT082 (CODE 7 0x011C-0x0B3E) initializes sixteen projectile motion tables; it
has no argument and no sound trap. Its former native WAV playback was a
fabrication. The old JT082 drive tested a separate sixteen-byte surrogate,
patched the allocation callee, and omitted all heap writes. That green result
could not establish production behavior.

`generate_projectile_tables.py` verifies every instruction byte against CODE 7
(after its four-byte segment header), rejects unknown instruction shapes and
call targets, and emits static native initializer data. The generated include
contains record counts, pointer-relative writes, original write offsets, and
geometry-dependent WORD expressions. There is no native opcode interpreter.
Each record invokes real native 0x001C in the original order, then writes its
source-backed values. The legacy WAV behavior has a separate guarded diagnostic
name, and its guessed callers use that name; it is no longer JT082.

The strict differential drive executes unchanged original JT082 and 0x001C.
Only NewPtr is modeled, using a bounded diagnostic scratch allocation contract
and an independent oracle cursor. Native allocation starts from its own cursor.
All 12,808 A5 bytes, 65,536 heap bytes, stack balance, D6 preservation, all
176 allocation calls, final cursor, and sixteen independent count checkpoints
must match. Nonzero initial bytes expose missing clears and preserve untouched
cells. **178 initializers** include normal, signed WORD limits, wrapped geometry,
and reproducible full-WORD input samples.

Using independently produced original/native initializer images, **1,104
animation cases** execute real 0x0D36 for every initialized type and valid state.
Six position fixtures include signed LONG limits; counters 0/1 exercise reload
branches, 2 exercises early return, and 0x8000 wraps to positive 0x7FFF.
All state and heap writes are compared, including counter decay/reloads and
state remaps. The original table data therefore reaches the real animation
callee, rather than a synthetic quiet-counter fixture alone.

A further **1,104 dispatcher cases** execute real 0x2076 against each side's
independently initialized tables, across the same type/state/position/counter
matrix. Each fixture activates one main projectile, disables unrelated pool
records, and supplies a fixed Random value. Full A5, heap, stack, D6, and Random
call counts must match. This exercises animation and velocity lookup through
the production dispatcher; it does not establish natural gameplay or complete
coverage of all combinations of active records.

The matching matrix proves this initializer, animation, and dispatcher slice
under the modeled allocation contract. Original memory-manager failure behavior,
live address ownership, natural initialization order, timing, rendering, sound
delivery, and persistence remain open. Authentic JT082 and direct 0x001C entry
reject before allocation or mutation.
