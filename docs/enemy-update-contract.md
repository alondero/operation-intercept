# CODE 8 0x1EF4 spawn-pool update contract

The native update used positive 0xE4 and 0xEC when computing far bounds.
Original MOVEQ sign-extends these bytes to -28 and -20. The first focused
matrix reproduced 242 divergences in 1,896 cases, including a record at
x=620 or y=452 that the native loop incorrectly retained.

The repaired native body uses wrapped WORD subtraction followed by signed
extension for the bounds, unsigned low-LONG addition for movement, and signed
LONG comparisons. Replication at 0x1E60 also negates velocity as wrapped LONG
bits, including 0x80000000, rather than using undefined signed negation.
Original JT004 is integer LONG multiplication, not QuickDraw FixMul.

## Run and evidence

```text
python scripts/run_asm_diff.py --diagnose-enemy
```

The probe executes unchanged original 0x1EF4, quiet 0x12BA/0x0E70 collision
paths, and 0x1E60 replication with original JT004. No original callee bodies
are replaced. Fixtures disable live projectiles and ships while testing the
selector at record +0x1A on both sides of 100. This does not establish the
meaning of that selector for every spawned object or active collision parity.

All 1,956 cases match full 12,808-byte A5 state, the 65,536-byte scratch heap,
stack balance, and D6 preservation under strict trap rejection. The matrix
includes 720 boundary combinations across twenty slots, forty signed dimension
edges, 1,024 reproducible position/velocity/dimension fixtures, 128 LONG limits,
forty replication cases, and four independent bounds checkpoints.

For globals -0x2DFC=640 and -0x2DFE=480, the accepted interval is
20 <= x < 620 and 20 <= y < 452. Arithmetic wraps at WORD/LONG widths before
signed comparisons; these are raw coordinates, not artificially shifted ones.
The prior drive's large shifted coordinates often deactivated on both sides,
which hid the boundary mismatch.

Replication selects the last empty slot. A child allocated later in the loop
is processed again in that tick; one allocated before the current record waits
until the next tick. Independent source-slot-1/source-slot-20 checkpoints
require the corresponding child positions, activity, and frame counters.

## Runtime limits and profile boundary

The matching diagnostic exits 2 because active collision, drawing, audio,
resource configurations, and natural full-loop traces remain unproved.
Original/native state parity for quiet callees does not prove omitted blits or
other effects in their active branches. Authentic 0x1EF4 entry rejects before
record updates.

The host Button, SetPort, and GetMouse helpers also reject authentic entry
before SDL access or diagnostic hooks. In diagnostic mode, default GetMouse
still returns SDL window coordinates and SetPort has no verified Mac origin
mapping. A port-local mouse conversion cannot be inferred from these models.
The complete game-loop and natural navigation guards remain in force.

## Persistent replay

The [spawn-pool/scancode scenario](scenario-format.md) now executes this update
before 0x22A2 in every tick. Its 21 ticks match across two identical runs,
including a shot moving from y=100 through the accepted near edge y=20 and
retiring at y=12. Snapshot, active flag, and final counter checkpoints are
independent of state equality. This quiet sequence adds update-to-secondary-tick
integration evidence, not active collision or full gameplay-loop proof.
