# Deterministic scenario contract, versions 1 and 2

Both scenario versions target the frozen v1 4-bit colour Macintosh release. The current executable oracle is
original CODE running under Musashi with explicitly modeled Toolbox calls,
not a fully instrumented original Macintosh emulator. Local parity never makes
`authenticity_eligible` true.

## Run the implemented slice

```text
python scripts/run_asm_diff.py
python scripts/replay_scenario.py tests/scenarios/secondary_idle_move_fire.json
```

A matching replay exits 2 (`INCOMPLETE`); a mismatch or unsupported path exits 1.
The integration gate requires two matching runs, with identical full-trace
hashes. These are repeated local runs, not two clean-checkout release runs.
Reports and complete JSONL traces are written under ignored `artifacts/replay/`.

The checked-in fixture runs 13 persistent secondary ticks: idle, move right,
release, idle, fire once, release, idle. It starts from explicitly synthetic
A5/heap/preferences, executes original CODE 8 0x22A2 and its reached callees,
and compares the native translation. It does not execute boot, title, new game,
ship selection, the complete JT087/game loop, or projectile advancement.
Independent expected checkpoints require actual movement and selection of the
original projectile pool; matching inert states cannot satisfy them.

## JSON fields

`tests/scenarios/secondary_idle_move_fire.json` is the executable example.
`scenario_format.py` validates hashes and the implemented contract before
execution. Required fields are:

- `version`, `name`, `profile`, `scope`, and `oracle` describe the target and limits.
- `resource_fixtures` hashes all six loaded CODE binaries and the CODE 0
  jump-table JSON used to install original call targets.
- `fixture` declares synthetic A5 seeds, original preference binding offsets,
  sound setting, and SHA-256 hashes of compiled A5, heap, and preference bytes.
- `rng` in version 1 declares an empty tape; version 2 declares supplied raw
  unsigned WORDs and exact `calls_per_step` checkpoints for every step.
- `virtual_tick_count` supplies one unsigned 32-bit clock value per step.
- `inputs` records ordered step/tick timestamps, original Mac keycodes, signed
  mouse Points, and button changes. Held keys persist until released.
- `state_fields` names typed A5 fields; `expected` supplies independent checkpoints.
- `expected_mode_transitions`, `sound_events`, `framebuffer_checkpoints`, and
  `persistence_mutations` reserve the wider scenario evidence contract.

Mode transitions, pixels, persistence, and active sound expectations must remain
empty in this slice. The silent fixture rejects observed sound events. Version 1 RNG and
all TickCount traps reject immediately rather than use legacy surrogates. Other
traps must belong to the replay's declared input/draw/sound Toolbox models.
A future fuller oracle must implement these fields before accepting scenarios
that request them; empty placeholders provide no coverage credit.

## Comparison and provenance

Each side keeps its own A5 and heap across ticks. Only exogenous clock and input
are injected symmetrically. Every step compares all 12,808 A5 bytes, all 65,536
heap bytes, and ordered input/draw/sound/pause events. Oracle completion, stack
balance, trap support, and independent checkpoints are also required. The
first mismatch reports its step, virtual tick, and named state field, raw byte,
or event path. No side is reset from the other's result.

Reports hash the scenario, binary packet, resources including jump-table
metadata, initial fixtures, native/harness sources, replay scripts, executable,
and each complete trace. Source, scripts, executable, and resources are checked
again after collection to reject changes during the run. Draw records compare
modeled intent; framebuffer pixels, font rasterization, delivered PCM, callbacks,
original boot/navigation, original RNG generation, and persistence remain unproved.

## Harness transport

The internal big-endian packet begins with `OISC` and version bytes `01 00 00 00`.
A 24-byte header declares A5 size, heap size, frame count (three unsigned LONGs),
TextWidth fixture (signed WORD), and replay flags (unsigned WORD).
A5 and heap follow.
Each 25-byte frame contains unsigned LONG TickCount, 16 Mac KeyMap bytes,
signed WORD mouse-v/mouse-h, and a boolean byte. Header flags at bytes 22-23 use bit 0 for scancode capture and bit 1 for
spawn-pool advancement; unknown bits reject. Zero retains direct keymap input
with secondary ticks only. Packet lengths and values are
validated before execution. Mac scratch memory begins at `0x00F00000`.

The next release evidence slice must start through ordinary boot/title/new-game/
ship-selection input and compare the complete game loop. Preserve this local
fixture as a regression probe while building that natural scenario.

## Scancode capture followed by secondary ticks

```text
python scripts/replay_scenario.py tests/scenarios/secondary_scancode_idle_move_fire.json --output artifacts/replay/scancode
```

The separate fixture declares `keyboard_capture: sdl_scancode_fixture`, rather
than the default `direct_mac_keymap`. It uses synthetic arrow-key/Space/Escape
bindings with its own preference and heap hashes. The original raw-key fixture
and its input semantics are retained.

Before every tick, original JT087 instructions 0x36B8-0x36BE execute GetKeys
against a modeled Mac key buffer. Native GetKeys reads the corresponding SDL
scancode-state fixture through the actual host conversion and captures its
sixteen bytes into A5. Both independently carried states then execute 0x22A2.
An ordered I/K event records all sixteen captured bytes before the tick's
other events. The runner checks it against the timestamped held-key inputs,
so matching but wrong captures fail independently of final gameplay state.

The gate requires two identical 13-tick traces for each fixture. The scancode
variant checks movement and a single projectile spawn through this input seam.
Missing capture evidence, unsupported header flags, and unmapped pressed keys
reject; unsupported packet flags/keys reject before a trace is created.

This executes a small GetKeys slice of JT087, not its full dispatch or event
loop. SDL event pumping, Macintosh keyboard layout, other bindings, boot/mode
transitions, timing traps, mouse-port mapping, pixels, sound delivery, and
persistence remain unproved. Neither fixture counts as natural release evidence.

## Spawn-pool update and shot retirement

```text
python scripts/replay_scenario.py tests/scenarios/spawn_pool_scancode_idle_move_fire.json --output artifacts/replay/spawn-pool
```

The separate `spawn_pool_and_secondary_tick` scope executes original/native
0x1EF4 before 0x22A2, following that relative order in original JT087. Each side
carries its own A5 and heap through both routines and into the next tick. Ordered
E/F events identify routine entry; the runner checks their exact sequence
independently of cross-implementation equality. The two earlier secondary-only
fixtures retain their narrower scope and checkpoints.

The 21-tick scancode fixture creates the shot at step 5. Original checkpoints
require y=100 at creation, y=92 after the next update, y=20 while active at step
15, and y=12/inactive at step 16. At step 20 the inactive shot remains at y=12
with frame counter 11. These checks cover snapshot, movement, retirement, and
idle behavior rather than merely matching a stationary spawned record.

The gate requires two identical matching traces for all three fixtures:
13 direct-key ticks, 13 scancode-capture ticks, and 21 spawn-pool/scancode ticks.
Unsupported scope declarations, wrong dispatch order, or shared wrong retirement
states reject. Resource, fixture, source, transport, binary, and trace hashes
remain part of the report.

The new fixture reaches quiet collision callees only. It does not include the
0x2076 main-projectile dispatcher, the renderer, full JT087, original clock
traps, original boot/mode transitions, or host event delivery. The start and
preferences are synthetic. This is persistent state evidence for a larger
partial gameplay slice; authenticity_eligible and natural_navigation stay false.

## Version 2: persistent random tape and main projectiles

```text
python scripts/replay_scenario.py tests/scenarios/projectile_tape_scancode_idle_move_fire.json --output artifacts/replay/projectile-tape
```

The `spawn_pool_secondary_and_projectile_tick` scope requires version 2 and
executes original/native 0x1EF4, 0x22A2, then 0x2076 after keyboard capture.
This is their relative simulation order in JT087; rendering, timing, sound
updates, and the rest of JT087 are still omitted. Both A5 and heap persist
independently across all three calls and every tick.

Version 2 `rng` requires exactly `kind: tape`, `values`, and `calls_per_step`.
Values are unsigned 16-bit Random trap results, not JT084 range results.
The tape has at most 10,000 values. Counts cover every step and sum to the tape
length. Original and native cursors each start at zero and persist across ticks.
Every Random consumption records R/W `[index, raw_word]` in ordered events.
The runner independently checks each side's values and cumulative cursor
against the declared tape and per-tick counts. Empty or exhausted tapes never
fall back to a fixed value or host RNG; unused values also fail.

The new fixture has 21 ticks and one main projectile with a quiet original
animation counter and synthetic velocity tables. It moves one raw LONG unit
right each tick and consumes one value per tick. Twenty supplied 65535 WORDs
skip the random bounds-spawn branch; the zero WORD at step 18 permits a spawn
into the last inactive pool record, after the player's earlier shot retired.
Independent checkpoints require the new shot at x=131/y=216, followed by
movement to y=232 at step 20. Original 0x0526 does not clear the pool record's
frame counter: its retained 11 becomes 13 after two 0x1EF4 updates. The parent's
spawn timer resets to zero and then advances to two.

Optional `fixture.heap_seeds` use bounded offsets and widths 1/2/4, with the
same big-endian integer semantics as A5 seeds. Seeds cannot overlap the
reserved preference fixture at 0x6000..0x6111. The resulting full heap hash
must match before execution.

Version 2 transport uses magic `OISC 02 00 00 00` and a 28-byte header. Bytes
24..27 contain unsigned LONG tape length. A5 and heap follow the header, then
the tape as big-endian WORDs, then the unchanged 25-byte input frames. Bit 2
requests 0x2076 and requires bit 1 (0x1EF4). Unknown flags, excessive tape
lengths, malformed lengths, and unsupported keymaps reject before tracing.
Version 1's header, flags, scopes, and empty-tape rejection remain unchanged.

The integration gate requires two identical traces for this fourth fixture.
The replay tests reject shared wrong tape values, wrong consumption, omitted
projectile dispatch, exhaustion, empty-tape fallback, unused values, and stale
heap fixture hashes. Supplied tape parity proves consumption and downstream
state for this fixture, not original seed/stream generation. Complex animation,
resource configurations, original boot/navigation, pixels, delivered audio,
persistence, and live input remain unproved. Authentic guards stay in place;
`natural_navigation` and `authenticity_eligible` remain false.
