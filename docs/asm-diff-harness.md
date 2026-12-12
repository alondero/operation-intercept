# 68k Differential Faithfulness Harness

`tests/asm_diff.cpp` verifies that a C++ translation behaves **identically** to
the original 68k routine, by executing both on the same inputs and diffing the
resulting game state. It is the executable form of the Strict-Freeze Rule:
citation markers say *where* a function came from; this harness proves the
translation actually *does the same thing*.

## Why this instead of screenshots

Screenshots compare the **rendering** layer, which is `PLATFORM-ADAPT` (SDL2/
Pomme) and has no ASM original to be faithful to. The thing we actually
translate — entity AI, movers, spawn logic, collision — is pure A5-world state
math *upstream* of rendering. A state diff tests that directly, exactly, and
with no human in the loop. It also catches bugs a pixel diff cannot: a wrong A5
offset or fixed-point scale error that doesn't change the captured frame but
corrupts logic several waves later.

When it was first run against `func_seg8_0x0526`, it found five real
divergences in seconds (wrong threshold offset, first-vs-last slot scan, an
early-return where the asm only skips a sub-block, x/y read from the wrong
array, and a 256x fixed-point error). 1313 of 2000 fuzz trials diverged. After
the retranslation: 0.

## How it works

1. The vendored **Musashi** 68000 core (`tests/vendor/musashi/`, MIT) executes
   the real `resources/code/CODE_*.bin` bytes. Leaf routines are position-
   independent (PC-relative branches, A5-relative data), so the code is loaded
   at an arbitrary base and `PC` is pointed at `base + asm_offset`.
2. A flat 16 MB address space backs the core. `A5` points at a fixed base with
   the 12,808-byte globals block below it; a fake return address ("sentinel")
   on the stack lets the harness detect the final `rts`.
3. A **scenario** is a list of logical writes `{offset, width, value}` applied
   to *both* sides — to the 68k memory in true big-endian, and to the C++
   `g_a5` via its own `writeN`.
4. Both sides run; the harness reads back a **probe set** (the function's output
   footprint) through each side's own accessor and compares logical values. For
   a **pure value-returning** leaf (one that writes no A5 state — e.g. a
   bitmask/lookup helper) there is no probe set to compare; instead the harness
   captures the 68k **return value** (`d0`, low word, read the instant the final
   `rts` lands on the sentinel) and diffs it against the C++ translation's
   `int16_t` return. A leaf can be diffed on its A5 footprint, its return, or
   both.
5. A **fuzzer** randomizes the gate inputs and pre-state over thousands of
   trials. Nonzero process exit = a divergence was found.

### Endianness caveat (important)

`A5World`'s `read16`/`read32` are **byte-swapped relative to true 68k
big-endian** — self-consistent within the port, but it means you must **never
`memcmp` `g_a5.raw` against a 68k memory image**. Always seed and compare
*field-wise* at a declared width, as this harness does. See
`memory/reference_a5world_byteswap.md`.

## Running it

```bash
cd build && ninja                 # the harness links the game's compiled objects
python scripts/run_asm_diff.py    # builds + runs; exit 0 = faithful
```

`run_asm_diff.py` drives the MSYS2 MinGW compiler directly (no bash — a bare
`bash` on this box resolves to WSL and breaks the toolchain paths). It links the
real translation by reusing `build/CMakeFiles/OperationIntercept.dir/*.cpp.obj`
(every TU except `main.cpp`, whose `main()` and CLI globals the harness
supplies), with SDL2/Pomme satisfying the unused siblings' references.

## A-trap (line-A) skip — prerequisite for non-leaf coverage

Mac Toolbox traps are dispatched via 2-byte line-A instructions (`0xAxxx` opcodes
— `_SndPlay`, `_BlockMoveData`, `_GetPicture`, `A_TRAP_0xA801`, etc.).
Without a skip mechanism, Musashi takes the line-A exception and the 68k never
returns. The harness registers an `M68K_ILLG` callback (`m68k_illg_handler` in
`tests/asm_diff.cpp`) that detects 0xA000 high-nibble, advances PC by 2, and
returns 1 ("handled"). For any other illegal opcode, returns 0 to let the
exception fire — distinguishes "we know this is a Mac trap" from "unknown
instruction". This is the prerequisite for running any non-leaf whose callees
hit A-traps (e.g. jt039 → jt077/jt083). See `memory/reference_a_trap_skip.md`.

## Currently under test

| Function | asm | What it does |
|---|---|---|
| `func_seg8_0x0526` | `CODE_8.asm 0x0526-0x0656` | enemy-shot secondary spawn on projectile collision |
| `func_seg8_0x17BA` | `CODE_8.asm 0x17BA-0x180A` | projectile-record init + global cleanup-counter bump |
| `func_seg4_0x03A6` | `CODE_4.asm 0x03A6-0x15C6` | per-type enemy-formation setup (32-arm switch, 9-slot stride-$54 array) |
| `func_seg8_0x1ABA` | `CODE_8.asm 0x1ABA-0x1E5E` | ship state-timer + two-phase enemy-shot spawning (state switch, last-empty slot allocator) |
| `func_seg5_0x3B00` | `CODE_5.asm 0x3B00-0x3C1A` | ship sprite/frame-id selector (3-arm state switch on $74 + flag sub-branches → $66, gated $40/$42/$44) |
| `func_seg5_0x2B2E` | `CODE_5.asm 0x2B2E-0x2B98` | clear-bit mask selector — first **value-returner** (d0 diff, no A5 writes) |
| `func_seg5_0x610E` | `CODE_5.asm 0x610E-0x6328` | Mac keycode→ASCII translator — first **two-arg value-returner** (keycode word + shift byte; d0 diff) |
| `func_jt080`        | `CODE_5.asm 0x001E-0x0086` | id-table marker — first **pointer-arg + long-arg** leaf; Pascal convention, A5-swap via record+4 |
| `func_seg5_0x0000`  | `CODE_5.asm 0x0000-0x001C` | A5-world bootstrap — first leaf that reads Mac **low memory** (`CurrentA5` cell `$904`) |

`func_seg8_0x1ABA` was a **stub masquerading as a translation** (the ~250-insn
spawn body was collapsed to a `// ...simplified...` comment with no strict-freeze
marker). It was translated in full first, then covered. Bringing it under the
harness surfaced two *test-side* bugs that a casual 0/2000 had hidden — see the
two gotchas added below.

`func_seg4_0x03A6` lives in **CODE_4**, not CODE_8 — so the loader now holds two
code blobs at once (`CODE_BASE` for CODE_8, `CODE_BASE_4` for CODE_4) and each
`Fn` carries its own `code_base`. Leaf routines are position-independent, so any
non-overlapping base works. When it was first run it surfaced real divergences
in **27 of the 32** formation types: cases 1-3 wrote `+$24/+$26/+$2c` instead of
the asm's `+$0/+$4`; cases 14,15,17-32 were never translated; and several
`moveq #$NN` negatives (incl. `moveq #$80` = -128 vs `lea $80` = +128) had been
read as positive. After the retranslation: 0/2000.

`func_seg5_0x3B00` lives in **CODE_5** (third code blob, `CODE_BASE_5`). It is the
JT#66 entry — `jsr $232(a5)` resolves to it via `(0x232-0x22)/8 = 66` — called
with the ship index (`move.w <i>,-(a7); jsr $232(a5)`). Like `0x1ABA` it was a
**mislabeled no-op stub** ("Menu state machine tick handler — increments
animation counters"); it is actually a ship sprite/frame-id selector. It is a
3-arm switch on the ship state (`$74`) with flag sub-branches (`$70`/`$68`/`$6a`)
producing an id that is stored to `$66(a4)` and, when the `$4a` byte is set,
mirrored into `$40/$42/$44`. Two translation subtleties: (1) the `subq #3` /
`bmi`/`bpl` arm-selection is **signed**, so only states 1-3 are well-defined —
states `<=0`/`>3` read an *uninitialised register* in the original, so
`drive_3b00` fuzzes states 1-3 only; (2) the state-1 sub-branches store the bare
constant (no `+ shipIndex`) whereas state-2/3 add the index — a per-instruction
distinction the field diff would catch if conflated. First run: 0/2000, then each
probe/arm/gate was proven to bite by injection (id66 2000/2000; dropped `$40`
write 1011/2000 — exactly the gate-open half; state-1/2/3 arms 61/345/86).

A sixth, **`func_seg5_0x2B2E`** (CODE_5 `0x2B2E-0x2B98`), is the first **pure
value-returner** under test — it writes no A5 state, so it is diffed on its
return value rather than a probe set. It is a clear-bit mask selector: it
switches on the stacked 16-bit arg and returns a mask clearing bit `(15 - arg)`
(arg `0`→`0x7FFF`, `2`→`0xDFFF`, … `0xE`→`0xFFFD`). Only the **even args 0..0xE**
are defined; any other arg falls through with `d6` *never assigned* (caller's
garbage), so `drive_2b2e` fuzzes only those eight. The last three arms use
`moveq #$df/$f7/$fd`, which **sign-extend** (`0xDF` ≥ `0x80`), so `d6.w` is
`0xFFDF`/`0xFFF7`/`0xFFFD` — translating those as positive bytes (`0x00DF`) is
the realistic bug, and the injection caught it (`arg=10: asm=0xFFDF cpp=0x00DF`,
~246/2000 fuzz). Like `0x1ABA`/`0x3B00` it was a **mislabeled `void` stub**
("Region/string helper") with the wrong signature; translated in full first.

A seventh, **`func_seg5_0x610E`** (CODE_5 `0x610E-0x6328`), is the first
**two-arg value-returner**: the Macintosh virtual-keycode → ASCII translator
(US layout). It reads a keycode *word* at `$8(a6)` **and** a shift-flag *byte* at
`$a(a6)` (`tst.b` → nonzero = shift held), so `run_oracle_leaf` was extended to
push a second byte arg there and `Fn` gained a `cpp_ret2(int16_t,int16_t)`. It
works via two PC-relative jump tables of *signed 16-bit displacements*
(`adda.w (a1,d0.w),a1; jmp (a1)`): table 1 (`$639e`) maps keycode→base char,
table 2 (`$632a`) maps base char→shifted char. Only keycodes the first table
points at a `moveq` are defined — `FEFC` slots and keycodes `>0x7e` leave `d7`
unset (caller garbage), so `drive_610e` fuzzes only the defined set. The sharp
edge is the **return register's high byte**: the result is a char but it comes
back in `d0.w`, and the final `move.b d7,d0` writes only the low byte. So the
uppercase path's `moveq #$e0,d0` leaves `0xFF` (`'A'` → `0xFF41`, not `0x0041`),
and the shift+control path's `subi.w #$27` underflows to `0xFFxx` (shift+space →
`0xFF20`). A "return just the char byte" translation diverges; the harness
compares the full word. Like the others it was a **mislabeled `void` stub**
("Menu keyboard/text helper… handled natively in SDL2") with the wrong
signature. The decode also surfaced two table-transcription bugs the harness
caught instantly (a misaligned keypad block `0x3f-0x5c`, then short-by-N tails on
both lookup tables), then each distinct path was proven by injection: drop the
high byte → every shift+letter diverges (`0xFF41` vs `0x0041`); ignore the shift
gate → 68 fixed divergences + 940/2000 fuzz; flip one base-table entry → that
keycode diverges in both shift states.

An eighth, **`func_jt080`** (CODE_5 `0x001E-0x0086`), is the first leaf taking a
**pointer arg plus a long arg** under the *Pascal* convention (the asm ends
`movea.l (a7)+,a0; addq.l #$8,a7; jmp (a0)`, popping two long args). `$8(a6)` is a
record pointer; `$c(a6)` is a 32-bit id. It validates the record's magic *word*
at `record+2 == 0x7b`, retargets A5 to `record+4`, then marks an id-table entry:
a direct hit against the "active id" at `-$30b6` sets `flag[0]` (`-$1565`);
otherwise it scans the table at `-$1572` (count word at `-$155e`), records the
**last** matching 1-based index, and sets `flag[index]` (`-$1565 + index`, a
**byte** index — not `index*4`). Driving it needed three new pieces: (1)
`run_oracle_ptr_long` to push the two long args; (2) a record placed in 68k
memory whose `+4` field is `A5_BASE`, so the asm's A5-swap lands back on the
probed image; (3) a matching C++ record (big-endian magic word at `+2`). The C++
ignores the swap (single `g_a5`) — the only platform-adapted part. The
comparison surface is the flag-byte region just past a deliberately small
(`count ≤ 3`) id-table, so the 4-byte entries never overlap the probed flags.
Like `0x1ABA`/`0x3B00`/`0x2B2E`/`0x610E` it was a **mislabeled stub** — the prior
body checked the magic at the wrong offset (`+0`), read the search value from a
*struct field* instead of the 2nd arg, broke on the **first** match, scaled the
flag index by 4, and omitted the direct-hit fast path entirely; it even carried a
bogus third parameter. Translated faithfully first, then each of the four wrong
behaviours was proven to bite by injection (magic`+0` → 2000/2000; dropped
direct-hit → 483/2000; index`*4` → 1531/2000; first-vs-last → caught by the
fixed duplicate-entry scenario, and 189/2000 once the fuzzer was strengthened to
**plant duplicates** — random ids almost never collide, so the last-match path
was initially unfuzzed, a coverage gap the injection discipline surfaced).

A ninth, **`func_seg5_0x0000`** (CODE_5 `0x0000-0x001C`), is the first leaf that
reads Mac **low memory**: it writes two constants (`#$d → -$30be`, `#$7b →
-$30bc`), then reloads A5 from the `CurrentA5` cell at `$904.w` and stores the
old A5 at `-$30ba(newA5)`. The driver seeds `$904 = A5_BASE` (the harness's first
low-memory seed) so `newA5 == oldA5 == A5_BASE` and every write lands in the
probed image. Only the two constants are faithfully diffable — the `-$30ba` store
is an **absolute A5 pointer** (`0x00800000` here) with no meaning in the port, so
it is excluded from the probe set (the C++ writes a sentinel there by design;
PLATFORM-ADAPT of the A5 reload). It was *not* a mislabeled stub — already a
faithful translation of the two constants — so this entry adds the low-memory
seeding mechanism and locks the constants (injecting `#$d → #$e` diverges
2000/2000).

**Assessed but not added — the CODE_2 data-movers** (`func_jt035`/`036`/`037`/
`038`, `jt010`–`021`, `jt027`–`034`, e.g. CODE_2 `0x0000`). These *are* leaves
(pure `move`s + a Pascal `jmp (a0)`) with a confirmed multi-long ABI (`$8`=stride,
`$c`=table index, `$10`=bit offset, `$14`=row-pointer table), but they write
through a **caller-supplied host pointer** into a screen/bitmap buffer and touch
**no A5 state** — invisible to the harness's A5/return comparison surfaces.
Driving them would need a dedicated *buffer* surface (identical scratch buffers
on both sides, compared byte-for-byte). The blocker is portability: the shipped
C++ stores and round-trips pointers through `int32_t` (`int32_t table_base;
int32_t base = table[...]; (uint32_t*)(base + …)`), so it only runs without UB on
a buffer in the host's **low 2 GB** — not obtainable portably on the Win64 box
the harness runs on (a 64-bit `malloc`/static address truncates to a garbage host
pointer and crashes). They also have **zero call sites** in the port (rendering
goes through SDL2/Pomme), so the runtime payoff is low. Verdict: leaf ✓, ABI ✓,
but deferred until either the mover signatures move to `uintptr_t` or the harness
gains a low-address buffer surface.

Each is driven by `drive_<name>()` (fixed scenario + fuzz loop) from `main()`,
sharing the generalized `run_trial(const Fn&, …)` and the `Fn` descriptor.
The full `Fn` field set is:

| Field | Type | Purpose |
|---|---|---|
| `name` | `const char*` | Debug label |
| `code_base` | `uint32_t` | Load base of the CODE_*.bin |
| `asm_off` | `uint32_t` | Post-header asm offset |
| `cpp` | `void(*)(int16_t)` | A5-writing translation, 1-arg |
| `probes` | `vector<Probe>(*)(int16_t)` | Output footprint, 1-arg |
| `cpp_ret` | `int16_t(*)(int16_t)` | 1-arg value-returner, diffed vs `d0` |
| `cpp_ret2` | `int16_t(*)(int16_t,int16_t)` | 2-arg value-returner, diffed vs `d0` |
| `arg_long` | `uint32_t` | 4-byte 2nd-arg override (Mac-absolute pointer) |
| `cpp2` | `void(*)(int16_t,int16_t)` | A5-writing translation, 2-arg |
| `arg2_word` | `bool` | `arg2` is 16-bit at `$a(a6)` (not 1 byte) |
| `probes2` | `vector<Probe>(*)(int16_t,int16_t)` | Output footprint, 2-arg |

For an A5-writing leaf, set `cpp` + `probes`; for a one-arg value-returner,
set `cpp_ret`; for a two-arg value-returner, set `cpp_ret2`; for a two-arg
A5-writer (e.g. `func_seg8_0x1E60(src, dst)`), set `cpp2` + `probes2` +
`arg2_word=true`. Leave the unused members null — both `cpp`/`cpp2` and
`probes`/`probes2` are additive (both run if both are set; in practice set
whichever matches your C++ signature). Adding the next leaf is: write the
descriptor's translation/probe builders and a `drive_<name>()`, then one
more line in `main()`.

## Adding a new function under test

For a **leaf** routine (no `JSR`/`BSR`, no A-traps — check the asm first):

1. Forward-declare it in `asm_diff.cpp` and ensure its TU's object is in the
   link list (`scripts/run_asm_diff.py:GAME_OBJS`).
2. Write a `probes_<name>()` covering every A5 field the asm writes (the output
   footprint), at the correct widths.
3. Add a fixed scenario plus a fuzz loop randomizing the inputs the asm reads.
   **Seed the probed fields NONZERO**, especially `clr`/store-zero targets: the
   harness seeds both sides identically, so a field the asm zeroes is only
   tested if its seed differs from 0 — otherwise a dropped C++ clear leaves the
   field at 0 on both sides and the divergence hides. (Constant-store targets
   are self-testing: the asm overwrites the seed with a known non-seed value.)
   `func_seg8_0x17BA`'s probes were validated by injecting a dropped `clr` and a
   wrong counter delta and confirming both were caught on every trial.
4. Confirm the arg ABI from the asm prologue (e.g. `move.w $8(a6),d3` = one
   16-bit stacked word arg).
5. **Prove the probes bite.** A first-try 0/N on a non-trivial function usually
   means a probe or path is unexercised, not that the translation is perfect.
   Inject a deliberate bug into each distinct path (each arm, each phase, each
   clr) and confirm a divergence; revert. `func_seg8_0x1ABA` was validated with
   bugs in the timer block, every state arm, both phases, and the slot clears.

### Two gotchas `func_seg8_0x1ABA` exposed (both made a buggy build pass)

- **Signed gate seeds.** A gate read by `cmp.w/bge` is *signed*. Seeding its
  field to `0xBEEF` (= −16657 as int16) made the phase-2 gate `0x14 >= field`
  always true, so phase 2 returned on both sides and was never tested — a clean
  0/2000 that covered only half the function. Seed gate fields to realistic
  *positive* values that actually pass the guard.
- **LCG low bits.** `rnd()%8` / `rnd()&1` sample the **low bits** of the LCG,
  whose period is tiny (low 3 bits cycle with period 8). Against ~26 draws/trial
  they resonated so `state` never reached the value that selects one arm — that
  arm went unfuzzed and an injected bug there scored 0/2000. Sample the
  **high** bits instead: `(rnd()>>16) % m`. (The earlier drives still use the
  low-bit form; they happen not to have a single-value-gated path, but new
  drives should prefer the high-bit helper.)

Routines that call other routines or Toolbox A-traps need those stubbed or
co-emulated — not yet supported; start with the many pure-logic leaves.
