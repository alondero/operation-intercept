# Bounded colour startup SANE arithmetic

This removes supplied numeric bytes/result 42 from the composed diagnostic
startup drive. It does not establish a live Macintosh SANE runtime. Authentic
entry remains guarded before operand access; eligibility remains false.

## Recovered sequence

Unchanged JT049, CODE 4 0x0092-0x0152, visits 121 picture slots. Existing PIC4
handles at slot indices divisible by three trigger these Pack4/A9EB calls:

| Post-trap PC | Selector | Operation | Live record |
|---|---|---|---|
| CODE4 00FC | 200E, FI2X | Signed WORD to extended | A6-12 -> A6-10 |
| CODE4 010A | 1004, FMULS | Multiply by single 0.5 | CODE4+154 -> A6-10 |
| CODE4 0118 | 2006, FDIVI | Divide by signed WORD 121 | CODE4+152 -> A6-10 |
| CODE4 0122 | 0016, FTINTX | Truncate toward zero | A6-10, ten bytes |
| CODE4 0130 | 2010, FX2I | Extended to signed WORD | A6-10 -> A6-14 |

The numerator starts at 100 and advances by 100 per slot. The resulting
progress WORD is trunc(slot_index * 50 / 121); it is not a constant. The
divisor/single bytes come from the original mapped CODE bytes, queried with
`python scripts/asmq.py table 4 0x0152 3 --width w --cpp kStartupSaneConstants`.
The native controller already sends the original selectors and addresses.

MC68000 extended values occupy ten big-endian bytes: sign/exponent WORD and
explicit 64-bit significand. At extended precision, the supported operations
use nearest-even, upward, downward or toward-zero rounding; FTINTX always
truncates toward zero. The MC68000 environment has direction mask 6000,
exception mask 1F00, precision mask 0060 and halt mask 001F. Inexact is 1000;
existing flags are sticky. These encodings differ from other SANE platforms.
[Apple Computer, Apple Numerics Manual, second edition (1988), chapters 19-22
and Appendix E](https://manuals.plus/m/1f06cc272b1e59ae58f6379edca5b7829815540f233f0679c0f5f26cb9dbcbde).

## Native provider and oracle

`src/mac_sane.h` computes the observed operations using integer normalization,
exact quotient/remainder and explicit rounding. It uses no host floating-point
format. The caller supplies a logical environment WORD and owned byte spans;
calculation returns a result without mutating input or destination storage.

The original CODE runs in Musashi with the documented declared Toolbox
harness. Its SANE trap effects call the separately compiled C adapter
`tests/sane_softfloat_oracle.c`, using vendored SoftFloat extended arithmetic.
This numeric standard oracle is independent of the native integer algorithm.
No Macintosh SANE/ROM instructions execute. Existing fixture-only drives
retain their scoped fake arithmetic; `--diagnose-startup-sane` enables actual
arithmetic on both sides alongside original resources and owned colour ports.

The focused drive compares 65,536 signed WORD pipelines, 2,160 edge pipelines,
44 direct integer-rounding cases, 68 exponent-boundary cases, 338,701
operations and 53 guarded inputs. Exact subnormal results reject even when
SoftFloat does not raise an underflow exception. Rejections check the oracle's
destination and environment remain unchanged, as well as the native result.
It additionally checks trunc(signed_WORD / 242) with integer arithmetic and
expected sticky inexact flags. All intermediate extended bytes are compared,
including byte 9; integer conversion output canaries remain unchanged.

Thirty-two startup cases return through the unchanged controller. Their
4,160 SANE calls compare selectors, source inputs, live read/write operands,
all committed result bytes read back from live storage, environment and call
order at each post-trap checkpoint.
Fully overwritten conversion destination bytes from prior dead frames are
excluded. Complete A5, heap, lowmem, allocation cursors, ownership and draw
intent remain compared at the controller/port checkpoints and return; original
preserved registers and live caller stack remain checked. Numeric checkpoints
do not resnapshot the entire heap. Existing 256 explicit post-return PIC4
draws and bounded solid-paint comparisons remain separate renderer evidence.

Faults 30-35 each run twice: corrupt the tenth extended byte at its store after
calculation, change 0.5 to 1,
change divisor 121 to 122, omit truncation, change the output WORD, and clear
inexact. Each must report its first live numeric field at the relevant
post-trap checkpoint. Collector tests reject omitted calls/cases/faults,
incorrect first fields, stderr, normal divergences and unexpected success.
Two fresh runs must have identical stdout fingerprints and current compiled
inputs, including the C adapter, original CODE/forks and native dependencies.
All six harness/Musashi/SoftFloat/adapter objects are hashed and checked against
their actual GCC dependency records, including extensionless SoftFloat sources.
Relinking a newer harness cannot conceal an older compiled oracle object.

## Explicit unresolved boundaries

The provider accepts only the five observed selectors, normal finite extended
values or signed zero, normal power-of-two single factors, nonzero signed WORD
divisors, extended precision and disabled halts. Unsupported widths, selectors,
special/unnormal operands, general factors, nonextended precision, halts,
reserved environment bits, range overflow and underflow reject before commit.
This rejection is an explicit guard policy, not recovered SANE failure behavior.

Physical Macintosh environment storage, trap D0/CCR/volatile effects and halt
stack behavior remain unproved. Memory Manager/private port initialization,
InitGraf/GDevice/Window Manager/System effects, palette activation, natural
navigation, sound/timing and byte-exact persistence remain open. There is no
live provider binding or authentic eligibility change.

Reproduce with `python scripts/run_asm_diff.py --diagnose-startup-sane`, then
`python scripts/compare_startup_sane.py`. Matching diagnostic exits remain 2
with `INCOMPLETE`; the full gate requires this numeric chain independently
of citation, renderer and natural end-to-end evidence.
