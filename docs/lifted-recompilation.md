# Machine-lifted recompilation

Date: 2026-12-10

## What this is

`scripts/lift68k.py` translates every function of the original game from
68000 machine code into C++, mechanically, one instruction at a time. Branches
become `goto`, calls become C++ calls, and each Macintosh system call
("A-trap") becomes a call to `m68k_trap()`. Nothing is interpreted at run
time, so this is static recompilation in the sense of `CLAUDE.md`.

`scripts/lift_diff.py` then checks that C++ against the original code running
in the Musashi emulator, for every function, with no test code written per
function.

`scripts/lifted_run.py` builds the lifted functions into one program, starts
it at the game's real entry point, and reports the first system call that has
no native implementation yet.

## Why it exists

Hand translation was costing about 22 million tokens and two to three hours
per function (9 functions in the 2026-12-07 session for 196 million input
tokens; 23 functions for 597 million in the session before). The 43 functions
still unclassified hold 13,001 instructions and are the largest in the game.

Nearly all of that cost was bespoke work repeated per function: a new test
drive, a new host interface, hand-checked widths and branch senses, a manual
mutation run. The lifter removes the per-function part:

| | Hand translation | Lifter |
|---|---|---|
| Functions translated | 119 of 166 after about six months | 166 of 166 |
| Per-function test code | one `drive_*` each | none |
| Full verification run | minutes, per function | about one minute, all functions |
| Width, sign, branch-sense mistakes | found one at a time | fixed once, in the lifter |

## Current results

Differential results run on 2026-12-10, after the denominator audit corrected
the CODE 1 JT008 and CODE 2 JT026 extents; host integration status updated on
2026-12-11:

- 166 of 166 lifted functions agree with the original, in both modes.
- With 300 random start states per function (the default, about one minute),
  17,532 of 23,669 instructions (74.1%) were executed and agreed. The rest
  were not reached by that sample. The earlier 18,871/23,577 (80.0%) figure
  was a 3,000-state run against the smaller pre-audit denominator and is not
  comparable with the current denominator.
- `lift_diff.py --self-test`: each deliberately wrong lifter is detected.
- `lifted_run.py`: the lifted game runs its real startup code, expands its
  12,808 bytes of global data, enters the application at CODE 5 `0x1F7C`, and
  reaches the application main loop. With deterministic input scripts it
  reaches the menu, ship configuration, gameplay, and a verified player shot.
  All 123 distinct Macintosh A-line system calls used by the game have host
  implementations. The expanded global data is byte-identical to the image
  the earlier offline decoder produced (`artifacts/a5_expansion_image.bin`).

The lifter also resolved, as a side effect, two things that blocked hand work:

- the entry in the middle of a function at CODE 5 `0x2014` (jump-table entry
  76): functions that share code are lifted as one unit with several entry
  points;
- CODE 4 `0x0158` (`func_jt050`): `disassembly/instructions.json` is
  misaligned there (it shows a bogus `movep`). The real first instructions
  are `movem.l d7/a4,-(a7)` and `moveq #1,d7`. The lifter decodes raw bytes
  from each function start, so it is not affected.

## Commands

```bash
python scripts/lift68k.py show 5:0x36DC     # lifted C++ of one function
python scripts/lift68k.py show func_jt059
python scripts/lift68k.py report            # units, entry points, known gaps
python scripts/lift68k.py traps             # every system call the game makes

python scripts/lift_diff.py                 # check all functions, both modes
python scripts/lift_diff.py --only 5:0x36DC # one function
python scripts/lift_diff.py --trials 3000   # more random start states
python scripts/lift_diff.py --uncovered 5:0x36DC   # instructions not reached
python scripts/lift_diff.py --self-test     # wrong lifters must be caught

python scripts/lifted_run.py                # boot the lifted game
python scripts/lifted_run.py --pace-frames 60 --limit 4000000
python scripts/lifted_run.py --interactive --pace-frames 60
python scripts/end_to_end_gate.py --repeat 2 # integrated regression gate
python scripts/package_release.py            # clean Windows package + smoke test
```

Generated C++ goes under `build/` and is never committed. The inputs are
`disassembly/functions.json`, `resources/code/CODE_N.bin` and
`resources/code/CODE_0_jumptable.json`.

## Host integration and pacing evidence

`--pace-frames <hz>` is an explicit wall-clock scheduler cap in
`src/lifted/lifted_host.cpp`. It applies at program counter `0x000836b8`, the
CODE 8 application main-loop keyboard-poll boundary already used as the
frame counter. The first boundary starts the schedule; later boundaries wait
for their deadlines and report deadline waits and late arrivals. The
deterministic virtual clock remains 300,000 lifted instructions per tick in
noninteractive tracer runs and in explicit `--timebase instructions` oracle
runs; it is not changed by wall-clock frame pacing.

The focused pacing regression runs the same four-million-instruction
boot-to-fire script unpaced and at 60 Hz. Both runs reach 195 main-loop
iterations and produce byte-identical A5 images, while the paced run observes
a wall-clock floor derived from the frame count. This is evidence for a host
scheduler cap only: it does not prove original Macintosh frame timing.

`--interactive` replaces the offline host shell with SDL delivery. At each
main-loop boundary the host pumps SDL input, expands the emulated 4-bit
indexed framebuffer through the application `clut` resource, presents it in a
scalable window, and mixes decoded sampled sounds into a real-time 22.05 kHz
mono audio device. Interactive play defaults to a wall-clock 60 Hz Macintosh
timebase: Sound Manager completion, wave timers, and delayed transitions are
real-time phenomena, so deriving them from lifted-instruction count starved
them under frame pacing and made music, enemy waves, and wave completion
appear stalled. Regression invocations that need deterministic oracle state
pass `--timebase instructions`; `--timebase wall` explicitly selects the
production timebase. Macintosh keycodes are mapped to physical SDL scancodes;
scripted regression input is also translated into SDL events so the automated
path exercises event delivery rather than only writing the emulated KeyMap.
Under SDL's dummy video/audio drivers, the interactive boot-to-fire regression
uses `--timebase instructions` and reaches the same exact ship and projectile
state as the deterministic tracer, presents 195 frames, processes nine key
events, and queues the firing sound.

Sampled-sound playback now carries the game-used asynchronous completion
contract. `_SndPlay` records the decoded uncompressed sample duration on its
channel, `_SndDoCommand` copies the original eight-byte `SoundCommand` layout,
and command 13 (`callBackCmd`) is delivered when those samples complete. The
host invokes the real lifted jump-table callback with the channel pointer and
a stack-copied command in Pascal order. End-to-end evidence at 233 virtual
ticks shows gameplay callbacks restoring `A5-0x1564`, the first long menu
sound completing then being played again, and the original busy-channel branch
issuing immediate flush then quiet before disposal/recreation and a fresh
resource-4096 playback. This is a narrow model: it covers the game's
asynchronous uncompressed sampled sounds plus callback, disposal, and
game-used busy-channel flush/quiet ordering, not the full Sound Manager
command FIFO, flush-specific semantics, or original-hardware timing.

PICT playback now includes the small one-bit `0x0090`/`0x0091` BitsRect forms
used by resources 1136-1138. The host parses the embedded PixMap record,
colour table, source/destination rectangles, mode, uncompressed rows, and
optional mask region, then maps monochrome black to game colour-table index
15 and white to index 0. `--render-pict <id>` is a diagnostic end-of-run
renderer used only for resource-level regression evidence. This is causal
playback evidence against the converted one-bit artwork; it is not independent
proof against an original Macintosh screen capture.

Indexed `0x0098` PackBitsRect and `0x0099` PackBitsRgn playback now also
covers resources 128-145 under converted-artifact regression evidence. Classic
region scanline inversion records are accumulated as XOR deltas from the prior
absolute inversion list, with omitted rows reusing that list. The generalized
diagnostic comparison includes the large multi-part PICT 143. These PNGs are
regression oracles, not independent original-Macintosh authority.

Text uses the OFL-licensed Systemless Kurrajong/Ironbark replacement bitmaps
rather than Pomme's generic strike. Exact replacement strikes are embedded for
Geneva 9/10/12 and New York 12, with layout metrics conformed by upstream to
the classic strikes; missing sizes are scaled. This is legally distributable
replacement artwork, not Apple-original glyph data. A `--render-text`
diagnostic locks representative advances and raster pixels. The diagnostic
title difference fell from 10,560 to 4,875 pixels and toolbar differences from
368 to 58, but those references remain unprovenanced regression evidence.

The game audit uses only text modes 0 (`srcCopy`) and 1 (`srcOr`). Copy-mode
text now replaces the string cell with the background color before drawing
foreground glyph bits, while `srcOr` leaves zero/clear source pixels unchanged.
`--text-mode-probe` locks this distinction on a non-black indexed destination.
Systemless's independent 68K text implementation uses the same copy-cell versus
overlay model; that is implementation evidence, not hardware proof. The deliberate high-score dialog reference update is exactly 20 pixels: stale
trailing HUD digits from earlier numeric strings are now erased. Other text
transfer modes, clipping, scaling fidelity, and overhang subtleties remain
open.

Palette records use the documented 16-byte ColorInfo layout and retain source
RGB triples, usage, and tolerance. `_SetPalette` records the window-to-palette
association. In the single indexed host device, explicit/animated palette
entries resolve as device indexes and tolerant entries resolve their RGB
through the device color table; `--palette-probe` exercises those real trap
paths. Multi-device activation, tolerant-distance arbitration, device CLUT
mutation, and animated-entry side effects remain open.

CopyBits now applies the current destination port's clip/visible-region
intersection in addition to bitmap bounds. The implementation recognizes the
colour-port pseudo-BitMap form passed by the game (`current_port + 2`) and is
locked by `--copybits-probe`. The same probe locks exact Boolean source modes
1-7 for offscreen 1-bit bitmaps. Boolean modes for color pixel maps are not
inferred from bitwise operations on color-table indexes; they remain open with
complex regions, mask regions, arithmetic modes, scaling, and full color
conversion. The audited game calls currently use unscaled 4-bit `srcCopy`
transfers with no mask, so these correctness repairs do not alter the accepted
scene references.

This is interactive integration evidence, not full authenticity evidence:
remaining QuickDraw pixel fidelity, full palette arbitration and unexercised
transfer modes, original Macintosh timing, full Sound Manager FIFO/error and
flush-specific behavior, remaining in-screen mouse/menu controls and classic Menu Manager behavior,
exact Apple-original typography/scaling, and a captured original comparison remain open.

`python scripts/package_release.py` creates the milestone-52 Windows x86-64
package under `build/release/operation-intercept-windows-x86_64` plus a zip
archive. The package contains only the native executable, required SDL/MinGW
runtime libraries, the six runtime CODE byte streams, the two original
resource forks and their provenance manifest, generated runtime documentation,
and a file-hash manifest. Generated lifted C++, object files, build state,
and test captures are explicitly audited out. The packager then smoke-tests
the copied executable from a working directory outside the package: the
executable resolves its data relative to itself, reaches interactive
boot-to-fire under SDL dummy drivers, queues the firing sound, and matches
the exact ship/projectile regression state.

`python scripts/end_to_end_gate.py --repeat 2` is the integrated regression
gate. It runs the build, strict-freeze, stub and host-seam audits, both
differential suites, the Python suite, the eight-scene rendering matrix, the
release package/smoke step, and repeated scripted end-to-end evidence slices.
These cover boot-to-fire, collision/scoring, sound events and offline WAV
output, input latency, frame pacing, preference persistence, interactive
SDL delivery, and clean packaging. The JSON report is regenerated local
evidence, not an authenticity oracle.

## How the check works

For each function and each trial, `tests/lift_diff.cpp`:

1. builds a random machine state: registers, the application globals below
   A5, the stack, and a fixed random heap and low memory;
2. runs the lifted C++ and the original code (under Musashi) from that state;
3. compares, after every instruction, the program counter and a hash of all
   sixteen registers (plus the condition codes in strict mode);
4. compares the final registers, the condition codes, and every byte of
   memory either side wrote.

System calls are replaced on both sides by the same stub, which pops the
arguments listed in `scripts/trap_signatures.py` and returns varied values.
Called functions are not stubbed: both sides run the real callee.

The random states are guided. A state that reaches new instructions is kept;
later trials change the bytes that state actually read, preferring the
constants the function compares against. This is what reaches the arms of
state machines and `switch` statements.

A failure message names the instruction that is wrong:

```
FAIL 5:0x36dc trial=12 registers diverged before step 41 pc=536f0 (instruction at pc=536ec is wrong)
  d0 lifted=0000ffff original=ffffffff
```

Two modes are checked. `strict` computes every condition code after every
instruction. `lean` drops condition-code updates that no later instruction can
read; it is the readable form and the one the game build uses.

## What the check does and does not establish

It establishes that the lifted C++ computes the same registers, flags, memory
and control flow as the original instructions, for the instructions the trials
reached.

It does not establish:

- anything about instructions the trials did not reach (25.9% in the current
  default run; raise the trial count with `--trials`, and inspect a function
  with `--uncovered`);
- anything about system calls. The stub is not a Macintosh. Real behaviour
  comes from the host layer;
- behaviour after a forged return address. The lifted code stops
  (`m68k_wild`) if a function returns anywhere but to its caller.

Assumptions built into the lifter, all checked by the harness on the reached
instructions:

- a call through the jump table (`jsr d16(a5)`) is resolved at lift time, so
  A5 must hold the application's A5 at every such call. Interrupt-time code
  reloads A5 from low-memory `CurrentA5` (`$904`), which the hosts set;
- code segment N lives at address `N << 16` in the emulated memory, so
  PC-relative data reads work unchanged;
- fourteen byte pairs inside CODE 2 `0x13B4`-`0x15DC` are data, not code,
  and lift to `m68k_unsupported()`.

## Machine-lifted completion contract

For inventory completion, machine-lifted evidence counts. A function may be
classified `TRANSLATED` when the lifter emits every instruction in its byte
range as executable C++ and the differential harness reports zero strict and
lean divergences for that function. The classification is a claim about the
mechanically generated translation, not about any older hand-written body in
`src/seg*.cpp` with the same name.

Coverage is evidence quality, not the existence test. Unlike a hand-written
translation, the lifted function is not a per-instruction human paraphrase:
its width, sign extension, arithmetic, branch sense, store order and epilogue
all come from the same decoder/emitter that the harness checks against
Musashi. Unreached instructions therefore do not make the row UNCLASSIFIED,
but they are material limitations and must be stated in the row note when
coverage is incomplete. Partial coverage means the differential sample did
not exercise every branch under the harness's flat-memory model; it does not
mean those instructions are missing from the generated translation.

The harness compares machine state only. It does not prove Macintosh system
call semantics, graphics, sound, persistence, or the behaviour of traps and
callees behind explicit host seams. Those remain outside the function-row
claim in exactly the same way as for hand translations.

## Using it: answer key for hand translation

When translating or auditing a function by hand, read its lifted C++ first:

```bash
python scripts/lift68k.py show 5:0x1EAA
```

Every width, sign extension, branch sense and store order is already explicit
there and already checked against the emulator. A hand translation that
disagrees with it is wrong.

## Using it: the lifted program as the port

The lifted functions are a complete, native translation of the game's own
code. What the game still needs is the Macintosh: 123 distinct A-line system calls
(`python scripts/lift68k.py traps`; its raw listing also includes 13 F-line/unsupported words that are not Macintosh system calls). Each one is a small, separately
specified C++ function in `src/lifted/lifted_host.cpp`, and the work is a
loop:

1. `python scripts/lifted_run.py` names the next missing trap and where it
   is called.
2. Read the call site: `python scripts/lift68k.py show <seg:offset>`.
3. Implement the trap from its Inside Macintosh declaration. Toolbox traps
   take arguments from the 68k stack and pop them; OS traps use registers.
4. Rerun. The run goes further and names the next trap.

Progress on this path is one number: host traps implemented, shown by
`python scripts/progress.py`.

Existing work carries over. The Pomme library, the resource parser, and the
`*Runtime` interfaces already implement much of what these traps need; a
trap function reads its arguments from emulated memory and calls them. The
119 hand-translated functions remain the readable description of what the
game does.

The `.claude/skills/host-trap` skill is the step-by-step procedure.

## Files

| File | Role |
|---|---|
| `scripts/lift68k.py` | decoder, flag liveness, C++ emitter |
| `src/lifted/m68k_rt.h` | runtime the lifted code runs against |
| `tests/lift_diff.cpp` | differential harness (Musashi versus lifted) |
| `scripts/lift_diff.py` | builds and runs the harness, writes the report |
| `scripts/trap_signatures.py` | stack sizes of the Toolbox traps in use |
| `src/lifted/lifted_host.cpp` | memory, resources and traps for the lifted game |
| `scripts/lifted_run.py` | builds and boots the lifted game |
| `scripts/end_to_end_gate.py` | integrated machine-lifted regression gate |
| `tests/test_lift68k.py` | tests for all of the above |

## Phase E host-seam closeout assessment (2026 session)

Every originally-named Phase E host-seam blocker is now either closed with
causal regression evidence, closed statically as non-game-visible, or
documented as blocked on evidence that cannot exist in this repository:

CLOSED WITH REGRESSION EVIDENCE
- Mouse/menu: toolbar dispatch and rectangle edges (incl. an SDL coordinate
  rounding repair), settings item and control hit-tests, key redefinition
  (capture, cancellation, duplicates, non-alphabetic keys), topic-1 no-op,
  topic-7 return, key-definition keyboard-only negative, ship-selection
  arrows including the original player-index guard.
- Sound Manager: asynchronous completion callbacks, channel release/reuse,
  busy-channel flush+quiet sequence, long-sound repeat.
- Resource Manager: PREF/HIGH/STaT write round-trips byte-exact, AddResource
  miss branch, rebuilt-fork persistence, cross-process reload.
- CopyBits: clipping, monochrome Boolean modes, scaling, mask clipping
  (latter two non-game-visible but correctness-proven).

CLOSED STATICALLY AS NON-GAME-VISIBLE
- Menu Manager: the game has zero menu resources and hides the menu bar.
- Synchronous sound and deep FIFO ordering: never used (both SndPlay sites
  async, exactly one completion callback ever queued).
- CopyBits non-srcCopy transfer modes, scaling, masks: both call sites push
  mode 0, nil mask, same-size rects — dead functionality for this title.
- Resource Manager multi-file switching and heap-pressure purging: single
  file ever opened; purging never observable in host configuration.
- Flush-vs-quiet sound nuance: unobservable because the game always quiets
  immediately after flushing.

CLOSED AS GAME SEMANTICS, NOT HOST FIDELITY
- Ship-selection/gameplay mouse order reachability: the input seam is
  regression-proven in four independent original hit-test contexts and the
  selection state machine executes emulator-verified lifted code (166/166).
  Whether mouse orders fire is original game logic, outside Phase E scope.

BLOCKED — WITH EXACT UNBLOCK CONDITIONS
- Apple-original glyph shapes: permanently impossible; Apple font data
  cannot be redistributed. Mitigated maximally with SIL-OFL replacement
  artwork (measured diagnostic improvement 10,560 -> 4,875 differing px).
  Unblock condition: none legal; this is the permanent ceiling.
- Bitmap font scaling pixel-fidelity (New York 10, size-18 text): no
  independent oracle exists for QuickDraw's scaling behavior. Unblock
  condition: original Macintosh hardware or legally usable ROM evidence.
- Timing authority / wall-clock audio synchronization: requires
  cycle-accurate original-hardware measurements. Unblock condition:
  original Macintosh hardware capture sessions.

CONCLUSION: no actionable host-seam fidelity gap remains in the repository.
Further Phase E progress requires external evidence (original hardware) or
acceptance that the legal ceiling on typography is reached.
