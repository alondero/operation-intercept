# JT084 raw Random WORD contract

CODE 8 0x1FDE-0x2022 is a range transform around Toolbox trap A861. The native
transform now matches original CODE and original CODE 1 arithmetic helpers for
3,200 cases. This proves the transform for supplied trap values; it does not
prove the Macintosh Random generator, seed, low-memory mutations, or stream.

## Recovered operations

1. Consume exactly one raw 16-bit Random value, even when the bounds are equal.
2. Subtract low from high as a wrapping WORD and zero-extend the result.
3. Zero-extend the raw Random WORD, including its high bit.
4. Multiply through JT004, retaining the low 32 product bits.
5. Interpret that product as signed and divide by 65536 through JT007, with
   truncation toward zero.
6. Add the quotient to low as a wrapping WORD.

For ordinary increasing ranges, the high bound is excluded. For example,
`low=0, high=100, raw=65535` returns 99. Wrapped/reversed bounds can make the
product negative: `low=0, high=-1, raw=65535` returns -1. A host modulo over
`high-low+1`, a 15-bit mask, or an early bound check does not preserve this code.

`src/random_runtime.h` supplies raw trap values through `g_random_word_source`.
The authentic profile rejects the Random seam before invoking any source,
including the legacy deterministic test mode. Development retains a quarantined
host RNG; it provides no original stream evidence. Persistent scenario replay
still rejects Random traps and nonempty RNG tapes until consumption and stream
state are represented in its contract.

## Validation

```text
python scripts/run_asm_diff.py --diagnose-jt084
```

The probe executes original JT084, JT004, and JT007 without replacing those
bodies. It compares return values, all A5 bytes, caller stack cleanup, D6
preservation, and exactly one original/native Random call. Its 1,200 boundary
cases cover ten bounds and twelve raw WORDs; 2,000 reproducible samples cover
additional ranges. Independent result checkpoints guard against a shared wrong
range adapter. The probe restores D6 before later suite drives and exits 2
because the runtime seed/stream remains unverified.

The CODE 8 0x099E call at 0x09EA also had reversed C++ arguments. The original
big-endian LONG `0x00010007` places low=1 at `$8(a6)` and high=7 at `$a(a6)`;
the native call now uses that order. The return is overwritten by `moveq #5`,
but the Random consumption is preserved. Other callers require full random
stream drives before claiming end-to-end parity.

## Caller continuation: CODE 8 0x099E

The same command now also executes the original 0x099E gameplay caller and
its original JT084/arithmetic callees. Each side consumes its own cursor over
the same ordered raw-WORD tape. Calls with no free slot consume zero values;
parameter zero consumes three, and other parameters consume two. Both-free
fixtures require the original last-free-slot selection.

The first expanded probe reproduced 1,150 full-A5 divergences in 4,401 cases,
and a second run reproduced the same count. The first differing coordinate
byte was original `00`, native `ff`. Original 0x0A26-0x0A32 and 0x0A54-0x0A60
perform wrapping WORD addition, logical shifts, and `MOVEQ #0` / `MOVE.W`
into the LONG store register. The native code instead signed-extended the
aligned coordinate and shifted signed negative values. It now uses unsigned
WORD alignment and explicit zero-extension, preserving these original quirks
rather than normalizing unexpected bounds.

After the fix, 4,403 cases match all A5 bytes, stack cleanup, D6 preservation,
and exact Random consumption: 3,888 boundary/occupancy/parameter/tape cases,
512 reproducible samples, and three independent checkpoints. Those checkpoints
require slot-two coordinates `(340,164)`, `(340,32780)`, and `(65516,48)` for
explicit fixtures, including high-bit WORDs and a negative wrapped product.
The coordinate representation here belongs to the two 0x2A-byte spawn records;
it does not change the separately proven raw signed LONG ship positions.

The caller rejects authentic execution before activation or coordinate writes.
This proves the caller for supplied Random tapes; original generator state,
seed progression, persistent scenario tapes, ordinary boot/navigation, and
render/audio/persistence output remain unproved.
