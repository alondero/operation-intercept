# Owned colour blitter contract

JT033 (CODE 2 0x1DEC–0x20E4) and JT034 (0x20E4–0x2644) now have
explicit mapped Macintosh implementations. Both reject authentic entry first.
No default live provider is installed. The previous host-pointer routines remain
separately named diagnostic fallbacks; those fallbacks retain their guards.
B&W execution and rendering remain outside colour v1.

`ColourBlitRuntime` maps stable owned big-endian bytes using physical 24-bit
Macintosh addresses. Host-pointer casts are excluded from this route. The five
LONG Pascal arguments are pitch, table index, element coordinate, row table and
source payload. ASL.W wraps before signed indexed addressing. ASR.W changes the
low WORD while preserving the incoming upper WORD; ADDA.L adds that complete
LONG. Arithmetic wraps at 32 bits before bus address masking.

JT033 consumes 1,024 bytes in 32 rows. Each row loads eight LONGs before any
destination writes. Four cells receive an AND store followed by an ADD store:
256 ordered writes. JT034 consumes 1,760 bytes in 44 rows, loading ten LONGs
before writing five cells. Its first four cells have intermediate AND stores;
the fifth is computed in a register and written once: 396 ordered writes.
The last cell does not post-increment. The recovered corrections produce the
original row advance, including overlapping rows and zero or negative pitch.

Before the first pixel mutation, validate source ownership and every destination
row. Odd addresses, unowned records, physical-address wrap across a contiguous
record, missing mapper and host pointers exceeding 32 bits reject explicitly.
These are unsupported-storage boundaries, not emulated Macintosh address-error
or Memory Manager failure behavior. Preflight maps ranges without preloading
source values, preserving original MOVEM timing and source/destination aliasing.

The independent Musashi drive reloads unchanged original CODE 2. It compares all
A5 bytes, the entire independently owned heap, and every LONG write's address,
prior value and new value, including intermediate stores. Original preserved
D0–D7/A1–A6, A0 return PC, Pascal cleanup, argument bytes and caller canary are
checked. Native register/SR/dead-stack equivalence remains unresolved.

The matrix has 256 argument/pitch/alias cases and all 76 original PIC4 records
with 1,024/1,760-byte payloads. Three smaller PIC4 records are excluded explicitly.
Native bytes come from the raw resource fork/Store; independent Python parsing
supplies original payloads. Master pointers, resource owner and allocation
cursor are checked. Nonuniform data exercises byte order; cases include even
LONG addresses with two-byte alignment, WORD-index wrap and preserved high bits.

Twelve native-only faults, six kinds twice, must report their first state field:
wrong source, pitch, row index, discarded upper WORD, omitted intermediate-write
observation and a corrupted cell. The omitted-write fault leaves final pixels
unchanged and specifically checks the ordered mutation surface. Twelve storage
boundary cases must reject before any heap/A5/write-journal mutation.

A separate composition runs the real translated startup controller with original
resource bytes, then probes eight mover calls after each of 32 original startup
returns, using screen widths 640/512/448/452/1024/736 and explicitly supplied
four-byte-aligned screen pitches. The broader
startup matrices retain their existing pitch inputs, including odd pitches
that the mapped mover rejects before writing. These 256 draws use A5 resource handles, startup-created screen/offscreen
row tables, actual stored pitches and mapped framebuffers. No title or gameplay
state is seeded. These explicit post-return probes do not establish natural UI
dispatch, palette interpretation, display presentation or startup QuickDraw
pixels; InitGraf/OpenCPort/window/device/region/palette effects remain fixtures.

Reproduce with `python scripts/run_asm_diff.py --diagnose-colour-blits`, then
`python scripts/compare_colour_blits.py`. Matching evidence exits 2 / INCOMPLETE.
The collector requires two identical output hashes, all normal/fault/boundary
cases and fresh native objects with actual compiler dependencies. The full gate
retains bounded pixel evidence separately from citation, function comparison
and natural end-to-end evidence. `authenticity_eligible` remains false.

The oracle correction and invalidated historical results are documented in
[cpu-oracle-contract.md](cpu-oracle-contract.md). Natural JT076/MaxApplZone/JT087,
live Toolbox ownership, numerical SANE, sound/timing, persistence and the first
boot-to-fire scenario still need their own release evidence.

Final integration evidence: `artifacts/authenticity-gate-startup-blits-final.json`
passes all required checks and 123 tests, with 131 distinct drives / 136 calls.
The two blitter run hashes are
`2ee24f74bae648b1fe2159ed6de47f0f796be5441969584b93df190680f5fff2`.
Both earlier startup matrices were rerun with the corrected core and agree.
The report remains `authenticity_eligible=false`; all natural release-chain
fields remain false. Standards and Spec reviews have no unresolved findings.
