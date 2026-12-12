# Authenticity audit and completion plan

**Audit date:** 2026-09-03  
**Target:** the colour Macintosh build of *Operation Intercept*, statically recompiled for native x86-64/SDL2  
**Verdict:** the project has a strong reverse-engineering foundation, but the current executable is not yet an authenticity-complete port. The largest gap is no longer finding code; it is proving that translated code, UI composition, timing, input, persistence, and audio produce the same observable result as the original.

## Executive assessment

There has been substantial, reusable progress:

- The original CODE resources are extracted and annotated, an A5-world model exists, and the active program path is understood.
- The Musashi differential harness is real and valuable. At this audit the full configured suite reports **113 enabled call sites across 110 distinct drive functions** and passes, including extensive fuzzing of difficult routines.
- Every one of the 23,582 disassembled instructions is covered by a source annotation of some kind, strict `ASM-SRC` tagging passes, and the high-severity stub audit is clean.
- The native program builds and reaches its menu/game loop without shipping a 68k emulator.

Those facts do **not** mean that the game is 100% decompiled or behaviorally verified. The former coverage figure combined two different kinds of evidence:

| Coverage class | Instructions | Percent | What it establishes |
|---|---:|---:|---|
| Cited by either `ASM-SRC` or `PLATFORM-ADAPT` | 23,582 / 23,582 | 100.00% | Every instruction is accounted for by a source-range annotation. |
| Backed by an `ASM-SRC` range | 16,931 / 23,582 | 71.80% | A C++ region claims a direct relationship to the cited instructions. It does not by itself prove correctness. |
| `PLATFORM-ADAPT` only | 6,651 / 23,582 | 28.20% | The original range is represented only by replacement/adaptation code, which may be a legitimate host seam or a behavior gap. |

In total, `PLATFORM-ADAPT` markers touch 7,182 instructions (30.46%); 531 of those instructions (2.25%) overlap an `ASM-SRC` citation, leaving the 6,651 adaptation-only instructions shown above.

CODE 5 is the largest concentration of risk: **4,832 of 8,429 instructions (57.33%) are `PLATFORM-ADAPT` only**. The corrected calculation is in [`scripts/asm_coverage.py`](../scripts/asm_coverage.py), and its reporting is consumed by [`scripts/progress.py`](../scripts/progress.py).

The honest project status is therefore:

- **Decompilation corpus and mapping:** advanced.
- **Isolated state-transform verification:** advanced for the functions and branches actually driven.
- **End-to-end gameplay equivalence:** not established.
- **UI and pixel equivalence:** not established.
- **Audio, timing, and persistence equivalence:** not established.
- **Black-and-white mode equivalence:** not established.

A single completion percentage hides these distinctions and should not be used as a release claim.

## What the current tests prove—and what they do not

The differential harness in [`tests/asm_diff.cpp`](../tests/asm_diff.cpp) executes original 68k routines under Musashi and compares selected registers/A5 memory against native C++ routines. This is the best verification asset in the repository. A green drive is strong evidence for the particular seeded inputs, patched call contracts, observed fields, and paths declared by that drive. The current static inventory is **113 enabled call sites across 110 distinct drive functions**; repeated calls are deliberate scenario variants, not 113 independent end-to-end tests.

However, the reported 110 drives are configured function/drive invocations, not 110 end-to-end gameplay proofs. A drive can deliberately stub downstream calls, observe only an A5 subset, or omit renderer/audio side effects. In particular, the large drive for `func_seg8_0x25E0` verifies state effects but does not compare the pixels drawn by SDL helpers. A green full suite therefore proves neither a matching frame nor matching player experience.

The project should report five independent dimensions from now on:

1. **Cited:** the original instruction is accounted for by a marker.
2. **ASM-backed:** there is a direct translation claim for the instruction range.
3. **Function-diffed:** original and C++ state agree for a documented branch/input matrix.
4. **Observable-output-diffed:** framebuffer, draw commands, sound events, and persistence effects agree.
5. **End-to-end-diffed:** a naturally navigated deterministic scenario agrees tick by tick.

No lower level should be promoted to a higher one implicitly.

## Primary-source corrections

### The native content area is 640×480

Direct inspection of `WIND 128` in the [original resource fork](<../extracted/Operation Intercept/Operation Intercept.rsrc>) gives the big-endian QuickDraw rectangle `{top=0, left=0, bottom=480, right=640}`. Its opening bytes are `00 00 00 00 01 E0 02 80`, so the main window content area is unambiguously **640×480**.

`PICT 128`, extracted as [`assets/images/128.4-bitpictures.png`](../assets/images/128.4-bitpictures.png), is **512×342** because it is a packed sprite/chrome atlas. It is not the screen rectangle. Commit `f5ce46e` inferred the display size from that atlas and proportionally migrated the game from 640×480 to 512×342; the commit itself called the derived chrome values provisional. That migration was based on the wrong resource interpretation and also changed the aspect ratio from 4:3 to about 1.50.

Restoring a 640×480 logical framebuffer is necessary, but it is not sufficient. Only the outer window rectangle is proven by `WIND 128`; playfield, toolbar, panel, text, and sprite coordinates still need to be recovered from the disassembly, PICT bounds, and original output rather than accepted merely because older 640×480 constants look plausible.

### Main screens are not a missing DLOG/DITL hierarchy

The [resource listing](../resources/resource_listing.txt) contains only one DLOG, `DLOG 130`, plus `DITL 128` and `DITL 131`. Direct decoding shows:

- `DLOG 130` has rectangle `{40, 40, 132, 444}` and is the screen-depth dialog.
- `DITL 131` contains the depth warning/options, including “16 Colors” and “B&W”.
- `DITL 128` is the small OK-style alert item list.

The opening, title, overview, settings, ship-selection, keyboard, and statistics screens are composed from PICT resources plus rectangles, text measurements, and copy operations computed by CODE 5/CODE 8. They are not a family of undiscovered DLOG resources. The older guidance in [`docs/ui-sprite-placement-issues.md`](ui-sprite-placement-issues.md) that asks for a DLOG/DITL for every screen should be treated as superseded by this finding.

## Trap-map and startup corrections made this session

The generated disassembly now resolves the application-startup and dialog
opcodes through an explicit canonical override layer: `A912` is `_InitWindows`,
`A9CC` is `_TEInit`, `A97B` is `_InitDialogs`, `A97C` is `_GetNewDialog`,
`AA2A` is `_GetMainDevice`, and `AAA2` is `_PMgrDispatch`. The OS opcode `A05D`
is `_SwapMMUMode`; `_Enqueue` is `A96F`. These assignments are independently
checkable against the Macintosh trap tables in [Inside Macintosh X-Ref
1988](https://vintageapple.org/macprogramming/pdf/Inside_Macintosh_X-Ref_1988.pdf)
and [Inside Macintosh](https://puyoman.net/documentation/Inside_Macintosh.pdf).

The legacy hand-curated literal is retained for provenance, so it still has
duplicate keys and stale names in its historical block (and the older planning
notes intentionally preserve those historical hypotheses). The post-literal
canonical overrides are authoritative for generated listings, tests, and
current C++ annotations: `A05D` is `_SwapMMUMode`, `A991` is `_ModalDialog`,
and `A983` is `_DisposDialog`. Numeric opcodes remain the emulation contract
until each call site's stack/result behaviour is re-audited. This is a
release-blocking semantic task, not a cosmetic rename.

The startup path now expands the original `DATA 0` and `ZERO 0` resources into
the exact 12,808-byte A5 image (SHA-256
`52c0de2eaf5d26c34642a85299772664d52d243c240942313e8d13943deec9c7`) before
`func_jt000`. The former synthetic menu/ship-string writers were removed after
they overwrote genuine level-summary strings. Python regression tests cover the
expanded hash and known Pascal-string offsets. The integrated
`scripts/authenticity_gate.py` command now asks the native executable to dump
that image before translated startup and checks the same size/hash, so the
loader itself is covered by a reproducible native evidence step. This remains
startup evidence, not an end-to-end gameplay proof: later startup routines are
allowed to mutate A5 and those mutations still need a trace contract.

The ship-selection card is now source-backed: all six original fields for each
of the three ships, the heading/player/help/prompt strings, the four-word
`0x3C1C` call ABI, the `40x44` portrait resources, and the recovered
`640 -> 568 -> 664` centering chain are represented. The visible adapter remains
diagnostic-only because Macintosh Geneva/New York rasterization and natural
two-player navigation are not yet proven.

## Runtime architecture and risk concentration

The live path is:

```text
main.cpp
  -> seg1::func_jt000
    -> seg5::func_seg5_0x244E
      -> seg5::func_seg5_0x26CE
        -> seg8::func_jt087
```

[`func_jt087`](../src/seg8.cpp) is the long-running input/state/render loop. It dispatches the entity and projectile work in segment 8, formation and PICT-related work in segment 4, blitting work in segment 2, and sound paths in segment 7. That makes CODE 5's high adaptation-only share and the remaining partial CODE 8 routines release-critical, not peripheral cleanup.

## Severity-ranked findings

Severity means:

- **P0:** prevents a truthful authenticity claim or makes validation results inadmissible.
- **P1:** produces a material gameplay/UI divergence or leaves a major observable subsystem unproved.
- **P2:** makes completion difficult to reproduce, maintain, or explain.

### P0 — Historical “100%” conflated bookkeeping with behavior

The old headline was citation-union coverage. It counted `PLATFORM-ADAPT` exactly like `ASM-SRC`, despite the former including wholesale native replacements and partial logic. The updated metrics expose 71.80% ASM-backed and 28.20% adaptation-only, but release documents and dashboards must consistently adopt the new language.

**Gate:** no documentation, badge, or progress output may label citation coverage as translated, harness-verified, faithful, or complete. Each of the five evidence levels above must be displayed separately.

### P0 — The display model was derived from an atlas, not the window resource

The 512×342 logical canvas distorted all 640×480 references and caused geometry to be proportionally invented. It also made the verifier compare a 1024×684 doubled host output against differently sized references. A 640×480 logical geometry source and native-size canonical capture are being restored in [`src/game_geometry.h`](../src/game_geometry.h), [`src/main.cpp`](../src/main.cpp), [`src/mac_compat.cpp`](../src/mac_compat.cpp), [`src/seg5.cpp`](../src/seg5.cpp), and [`src/seg8.cpp`](../src/seg8.cpp).

**Gate:** the authoritative framebuffer is exactly 640×480 before optional presentation scaling. Every remaining chrome coordinate has a provenance record: resource field, exact instruction range, original-runtime trace, or explicitly temporary hypothesis.

### P0 — The screenshot gate could pass stale, resampled, known-broken output

At the start of the audit, [`scripts/verify.py`](../scripts/verify.py) selected existing captures, proportionally resampled mismatched dimensions, inspected only partial regions for important screens, and used thresholds calibrated just above known-broken baselines. This is useful as a local regression alarm, but it is not an authenticity oracle.

Fresh capture was itself broken on Windows: the runner looked for an extensionless executable, attempted Linux-only `xvfb-run`, bypassed the canonical build wrapper in one path, and the SDL dummy video driver had no accelerated renderer. Once capture ran, a hard-coded surface mask also exposed swapped red/blue channels. The runner, software-renderer fallback, native geometry, and explicit pixel format are being corrected in [`scripts/game_runner.py`](../scripts/game_runner.py) and [`src/mac_compat.cpp`](../src/mac_compat.cpp).

**Gate:** one command must build, launch, and create a new non-empty capture at an explicit path; it must fail if the new file was not written. The verifier must reject stale artifacts, dimension mismatches, resampling, and unknown pixel formats. Capture metadata must include source revision, binary hash, scenario, seed, virtual-clock definition, SDL backend, dimensions, and pixel format. `scripts/verify.py --require-authenticity` now provides the release boundary: it rejects missing/ineligible sidecars and any reference that is not a full `authoritative-native` manifest entry. The current runner deliberately emits diagnostic manifests with explicit null seed/clock/input fields, so this mode correctly fails until the deterministic corpus exists.

### P0 — Reachable core gameplay still contains guessed or partial behavior

`func_seg8_0x22A2` covers 830 original bytes (284 instructions) and remains explicitly partial at the runtime boundary. As of 2026-10-02, its local input, timer, activity, arithmetic, depletion, and movement branches have been translated against the original instructions. The pause callee, HUD rendering, projectile-hit paths, and host input-port semantics still prevent a live faithfulness claim. Its entry rejects the authentic profile before executing any of these paths.

The former `func_jt087` input block is removed: it applied invented arrow movement, forced activity, projectile creation, and cooldown before calling the original secondary tick. JT087 now retains the original 0x37D6-0x37FE dispatch order without those duplicate mutations. Raw LONG coordinate semantics are proved for the tested 0x22A2 paths. The remaining event loop, host input mapping, forced-state transitions, and renderer are still diagnostic-only.

An opt-in `--diagnose-22a2` probe in [`tests/asm_diff.cpp`](../tests/asm_diff.cpp) reproduced the four missing velocity/mouse stores before translation. The current matrix runs **217 scenarios with zero full-A5 byte divergences**, models Button/SetPort/GetMouse symmetrically (including trap counts and port argument), and observes **12/12 original call instructions** executing. It covers keyboard precedence, signed Points, mouse dead-zone boundaries, record iteration, timer wraparound, raw-pixel movement/exclusive bounds, fuel/depletion, signed rounding, item pickup collisions, and an active projectile spawn. The original HUD callee now executes under normalized text/CopyBits models; the pause call now executes with JT051 draw intent and JT078 normalized sound events compared. The diagnostic still exits 2 and is excluded from the green drive count.

The unequal-axis probes establish `+0x1e/+0x36/+0x5e` as horizontal position/velocity/mouse and `+0x22/+0x3a/+0x60` as vertical. The earlier probe labels had these axes reversed. Positions and velocities are raw signed longs in this path: movement adds 4 directly, and accepted far edges become position+40/+44. Mouse comparisons sign-extend Point words without scaling. This proves the representation for the tested instruction paths, not every consumer or renderer.

The expanded counter probe also reproduced a native integer-overflow exception
for `INT32_MIN % -1`. CODE 1's software division core returns remainder zero
and a wrapping quotient; both signed helpers now widen before division. The
tick matrix and all four division drives include this edge explicitly.

**Pause continuation (2026-10-02):** `func_seg8_0x0000` no longer substitutes a guessed one-tick delta. Its local sequence now follows original CODE 8 0x0000-0x00B4: start TickCount, signed-WORD panel centering, the 20-byte JT051 call (two ports plus six words), repeated JT078/Return-key polling, ForeColor 0x21, clearing the panel rectangle, and unsigned elapsed-tick accumulation only when the accumulator is nonzero. `--diagnose-pause` compares all A5 bytes and ordered call/trap arguments in **272 scenarios with zero failures**, including signed-coordinate overflow, delayed Return, zero accumulator, tick wrap, accumulator wrap, and zero elapsed time. The original key-check body at 0x2050 executes with a modeled GetKeys trap. The current probe executes original JT051 and compares its normalized CopyBits command; JT078 executes with normalized sound-event comparison, including eight active-sound scenarios. No pixel, PCM, or asynchronous callback-delivery parity is asserted. The host runtime bridge is absent, so diagnostic pause fails loudly, and authentic direct entry is blocked even if test hooks are installed. The 95th `0x22A2` scenario now executes the formerly missing 0x22CE call; all twelve call instructions are observed without certifying their complete runtime contracts.

**JT051 continuation (2026-10-02):** the native helper now has the original eight-argument ABI (two ports plus six words), WORD-wrapped rectangles, source/destination direction, source-bitmap resolution, copy mode zero, and null mask. The fabricated 2x2 copies and host casts of Mac addresses are removed. A normalized `CopyBitsCommand` sink records numeric Mac bitmap addresses and rectangles separately from pixel output. `--diagnose-jt051` executes all original helper instructions with modeled SetRect/CopyBits traps: **272 scenarios, zero command/state/stack divergences**, covering both depth branches, unequal source/destination coordinates, zero dimensions, and signed WORD overflow. Pause now calls this native helper and executes the real original helper rather than an RTS stub. The `0x0454` and JT043 call ABIs are corrected; JT043's dialog extents come from -0x134c/-0x134a rather than the unrelated playfield globals. Its existing 2,000-case drive now compares CopyBits commands too. The partial 0x38B2 seven-argument call remains a separately guarded diagnostic no-op, without guessing missing arguments. Authentic helper entry is blocked: Mac-port mapping, palette, clipping, actual framebuffer output, and natural navigation still have no parity evidence.

**JT078 continuation (2026-10-02):** removed the incorrect JT082 playback substitution. CODE 5 0x00E0 now preserves the three guards, signed System-version comparison, channel disposal and creation effects, wrapping sound counter, resource-handle selection, completion clear, and queued command arguments. A typed numeric-Mac-address seam models SndDisposeChannel, SndNewChannel, SndPlay, and SndDoCommand independently. `--diagnose-jt078` matches **334 scenarios with zero whole-A5/event/stack divergences**, including guard exits, signed overflow, null channels, and individual trap errors. Pause executes original JT078 rather than a synthetic boundary trap. Authentic JT078 entry remains guarded even with test hooks installed: PCM, asynchronous callback delivery, and the host queue have no parity evidence. Canonical trap names and generated query artifacts now match [Apple's Sound.h declarations](https://www.cs.vu.nl/~eliens/research/media/lib-of-vs-libs-QTDevWin-CIncludes-Sound.h.html).

**HUD continuation (2026-10-02):** replaced the cached-value-only 0x0A7C body with the original score/statistic/weapon/gauge sequence and a typed QuickDraw boundary. JT025 is now the original LONG/Str255 NumToString wrapper rather than a misidentified GrowWindow stub; signed decimal behavior follows [Apple's Pack7 documentation](https://bitsavers.org/pdf/apple/mac/Inside_Macintosh_Vol_2_1984.pdf). `--diagnose-hud` executes original 0x0A7C, JT025, and JT051 with modeled ROM operations: **688 cases, zero full-A5/ordered-command/stack differences**. Cases cover both players and display branches, all redraw combinations, signed coordinates/widths, integer conversion limits, weapon selection, fuel increase/decrease, threshold edges, and wrapped WORD differences. Draw-command comparisons caught and corrected a source-axis swap during translation. The 99-case `0x22A2` matrix no longer substitutes a HUD stub and includes four unequal-stat redraw cases. Palette, text mode, MoveTo, Pascal-string contents, and CopyBits ordering are compared; original font metrics, QuickDraw port state, and pixels are not certified. Authentic HUD entry remains blocked. Standards/spec reviews found no blocking issues; randomized player selection was corrected to avoid the LCG low-bit bias.

**Collision continuation (2026-10-02):** added an explicit authentic-entry guard to 0x180A and corrected four LONG anchor additions to wrap before signed comparisons. The prior source comment claiming opaque A5 pointers prevented differential testing was false. `--diagnose-collision` compares all A5 bytes and original stack cleanup in **544 cases with zero failures**, covering both ships, all nine projectile slots, three ordered collision anchors, valid ship types 1-3, both shield paths, destruction/animation, guard exits, persistence flags, and signed coordinate limits. Nine selected original instruction counters confirm execution of the targeted hit/shield/cleanup/animation branches; this is not exhaustive branch coverage. Original JT066, JT077, and 17BA execute; audio is explicitly disabled in the fixtures. Five hit cases now run inside the **104-case 0x22A2 matrix**, including the following HUD updates, with zero state or ordered-command differences. Active JT077, invalid-type JT066 incoming-register context, simultaneous hits, and natural traces remain unproved. The standalone diagnostic stays incomplete (exit 2), outside the live green drive count. Standards and spec reviews found no blocking issues.

**JT066 register continuation (2026-10-02):** fallback ship types do not define a constant-zero frame. Original CODE 5 0x3B00 preserves the caller's D6 low word and still mirrors it through the alive gate. The native interface now accepts optional explicit register context; missing fallback context is blocked in authentic mode and remains diagnostic-only isolation. The collision caller supplies its computed animation-field Mac address, and the expired-timer caller supplies the old timer value. **2,048 cases match every A5 byte, stack cleanup, and original full-D6 restoration**, across defined/fallback types, incoming register patterns, flags, gates, and randomized WORD states. The drive saves/restores harness D6 to avoid contaminating later fixtures. The collision matrix expands to **1,366 matching cases**, including fallback types and selected simultaneous hits. Five expired-timer cases bring `0x22A2` to **109 matching cases**. Original context for other one-argument callers remains unproved for fallback types; their authentic guard must remain. Active JT077 and natural traces are still unresolved. Standards/spec reviews found no blocking issues, and no application-level authenticity claim is made.

**JT077 continuation (2026-10-02):** corrected first-available selection to the original last-available channel, signed WORD count/version comparisons, fallback flush then quiet, channel recreation/output-pointer mutation despite ignored errors, original sound-handle lookup, selected-flag clear, and final command ordering. A804 is `SndDoImmediate`, not dialog initialization: helpers 0x00B4/0x0088 send flushCmd 4/quietCmd 3 with the caller's numeric channel and zero parameters, as confirmed by the [Apple Sound.h declarations](https://www.cs.vu.nl/~eliens/research/media/lib-of-vs-libs-QTDevWin-CIncludes-Sound.h.html). The Musashi/Toolbox oracle executes both helpers unchanged; immediate events normalize the command contents instead of their temporary stack address. **366 cases match full A5, ordered sound events with pre-call state, and caller stack cleanup**, covering simultaneous availability, signed version/count boundaries within the fixture range, empty availability, disabled gates, null channels, ignored errors, and output-pointer writes with errors. Slot-count fixtures are -32768/-1/0/1/2/3; this does not establish larger resource configurations or a complete original runtime oracle. Removed the legacy drive's two RTS writes, which had overwritten helper immediate operands rather than entry instructions, and deleted its unused fabricated native wrapper. Added **96 active-sound collision fixtures** (including selected multiple-hit cases), bringing that diagnostic to **1,462 matching cases**. Direct authentic entry to JT077, both immediate helpers, and host-authored session initialization remains blocked. Remaining no-argument JT079 callers explicitly quarantine unknown channel arguments. The older 0x027A cleanup omits resource release/channel disposal: it is now correctly marked partial and authentic-blocked, with a direct-entry regression probe. State-only cleanup comparisons cannot prove those effects. Queue execution, callback delivery, PCM, and natural traces remain unresolved; both sound and collision diagnostics intentionally exit 2. Standards/spec reviews found no blocking findings.

**Integrated tick continuation (2026-10-02):** added a unified input/draw/sound/pause chronology alongside the independent event streams. This catches calls occurring in the wrong order across domains even if each individual stream and the final state match. Each scenario clears its traces, executes original CODE bytes, compares caller stack cleanup, all 12,808 A5 bytes, independent events, and unified chronology, and reports the first differing event with its domain/kind/arguments. Added 108 active-sound integration fixtures: signed System versions, simultaneous/no channel availability, both control modes, shield paths, selected multiple hits, disabled PREF, and ignored errors/output-pointer behavior. The matrix now has **217 zero-diff cases**, **106 with original sound events**, and **766 matching sound events**. These are independently initialized ticks, not a persistent natural replay. Original JT087 0x37D6-0x37FE proves there is no extra host movement/fire block before the tick: F-1 and its F-15 static cooldown are deleted, correcting their previous falsely resolved adaptation labels. The recovered 0x22A2/0x1ABA paths now own normal-frame movement and firing; no fabricated substitute is inserted. Existing authentic guards remain. Framebuffer parity, host event/port mapping, async sound delivery, original boot/mode transitions, and natural replay still prevent a live-release claim.

**Persistent replay continuation (2026-10-02):** the versioned [scenario contract](scenario-format.md) now runs 13 secondary ticks from explicit synthetic A5/heap/PREF fixtures: idle, move, release, fire once, release, idle. Original and native state remain independent across ticks; all A5 and heap bytes and ordered events are compared, with independent movement/projectile checkpoints and first-field divergence reporting. Two complete traces have identical hashes. Resources include the CODE 0 jump-table metadata; fixtures, source, scripts, packet, executable, and traces have recorded hashes. Undeclared Toolbox traps, legacy TickCount/Random surrogates, and unsupported evidence requests fail loudly. This is the Musashi/Toolbox oracle, not original emulator boot: natural navigation, the complete game loop, RNG consumption, framebuffer pixels, PCM/callback delivery, and persistence remain open. It exits 2 and gives no release eligibility credit.

**Random transform continuation (2026-10-02):** [JT084's contract](random-contract.md) now matches 3,200 original-code cases, including unsigned high-bit Random WORDs, wrapping range/product arithmetic, signed division, and equal/reversed bounds. Removed the inclusive modulo transform and early-bound return; the original consumes one Random value even for equal bounds. A typed raw-WORD source supports oracle comparison; the legacy host RNG is quarantined and authentic calls reject before any source or deterministic test fallback. Corrected the unused 0x099E call's big-endian argument order. Full seed/stream progression, caller consumption, and nonempty scenario tapes remain open; local diagnostics exit 2.

**Random caller continuation (2026-10-02):** original CODE 8 0x099E and its JT084/arithmetic callees now run with independent raw-WORD tape cursors. The expanded probe reproduced 1,150/4,401 full-A5 failures twice: the native spawn coordinates signed-extended a WORD where original `MOVEQ #0` / `MOVE.W` zero-extends it. Replaced signed shifts/extension with wrapping unsigned WORD alignment and zero-extension. The corrected caller matches **4,403 cases**, including exact zero/two/three Random consumption, last-free-slot selection, full A5/stack/D6 checks, and independent normal/high-bit/negative-product coordinate checkpoints. Its authentic entry now rejects before activation or coordinate writes. This local caller proof supplies no original RNG seed/stream, natural navigation, renderer, sound-delivery, or persistence credit; nonempty persistent scenario tapes remain unsupported.

**Display-copy continuation (2026-10-02):** [CODE 8 0x0454](display-flush-contract.md) now preserves original source SetPort -> JT051 CopyBits -> destination SetPort order. The first integrated draw-intent probe failed all 657 fixtures because the native helper omitted both A873 port calls; the repaired sequence matches **657 cases**, executing original JT051 and checking full A5/heap, stack balance, D6 preservation, CopyBits fields, and unified event order. An independent normal-size checkpoint checks both rectangles and bitmap identities. Authentic entry rejects before computation/drawing. ROM/host port state, clipping/palette, and framebuffer pixels remain unverified; this is local intent evidence, not natural release coverage.

**Rectangle continuation (2026-10-02):** CODE 8 0x04C4 now follows original source SetPort, ForeColor 0x21, wrapped SetRect, PaintRect, and destination SetPort rather than an empty body. The paint area is 268 by 49; adjacent 0x0454 copies 268 by 47. The replacement strict draw-intent drive matches **613 cases** with full A5/heap, stack, D6, and four-event chronology checks, including an independent normal-size rectangle checkpoint. It replaces the older state-only drive, which could pass without drawing. Missing diagnostic callbacks fail before effects; authentic entry remains blocked even with hooks. Original ROM/host ports, clipping/palette, pixels, and the partial JT083 parent remain unproved. Both spec and standards reviews found no blocking issues.

**Keyboard continuation (2026-10-02):** the live GetKeys -> JT087 capture used host integer bit packing followed by big-endian LONG stores, reversing bytes within each KeyMap word. Pressed A became Mac key 24 in A5 although direct JT085 polling returned A. The new [keyboard contract](keyboard-contract.md) reproduced 93 mismatches before repair. Native GetKeys now packs explicit bytes and gameplay capture stores the same sixteen bytes. Original JT087 capture instructions and original JT085 match **18 capture fixtures and 2,304 key polls**, checking full A5, stack cleanup, D6, and source/trap counts. The existing fourteen SDL mappings are unchanged; Macintosh layout, additional bindings, event delivery, mouse ports, and natural transitions remain unverified. Authentic GetKeys rejects before SDL or an injected hook. Both reviews found no blockers.

**Captured-input replay continuation (2026-10-02):** added a separate synthetic scancode fixture that executes original JT087 GetKeys instructions 0x36B8-0x36BE and native host keyboard conversion before every secondary tick. Independent original/native state and heap match across **13 ticks**, including movement and one projectile spawn, with two identical complete trace hashes. The original direct-Mac-key fixture remains; the gate requires both repeated replays. Ordered sixteen-byte capture events are checked against timestamped held-key inputs, preventing shared wrong capture or direct injection from counting as adapter evidence. Unknown flags and unmapped pressed keys reject before trace creation. Synthetic arrow/Space/Escape bindings have separate preference hashes. This proves the capture-to-secondary-tick seam, not boot, the complete JT087/event loop, SDL event delivery, layout, or natural navigation; release eligibility remains false.

**Spawn-pool update continuation (2026-10-02):** corrected original 0x1EF4 signed MOVEQ far offsets (-28/-20), wrapped WORD limits, wrapped LONG movement, and 0x1E60 integer velocity negation. The first focused matrix exposed 242 divergences; the repaired [update contract](enemy-update-contract.md) matches **1,956 cases** with full A5/heap, stack and D6 checks, executing unchanged quiet collision callees and replication. Independent normal-size bounds and first/last source-slot checkpoints establish deactivation and same-tick child iteration; the older shifted-coordinate fixtures masked the bounds mismatch. Active collision/drawing/audio remain unverified and direct authentic update entry is blocked. Button/SetPort/GetMouse now also guard before host access or hooks; diagnostic window-to-port mouse conversion remains unproved. No natural or full-loop coverage credit is asserted.

**Persistent spawn-pool continuation (2026-10-02):** the new explicitly partial `spawn_pool_and_secondary_tick` scenario executes original/native 0x1EF4 before 0x22A2 with independently carried A5/heap. Its **21 ticks** match across two identical traces, including shot creation, -8 vertical movement, activity at y=20, retirement at y=12, and stable idle state. Ordered routine-entry events are checked against the original relative dispatch order; independent state checkpoints reject shared wrong movement or retirement. The gate now checks this scenario alongside both 13-tick input variants. Quiet collision callees execute, but 0x2076, rendering, complete JT087, boot/mode transitions, actual clocks and host input delivery remain excluded. The start is synthetic; natural-navigation and authenticity eligibility remain false.

**Main-projectile continuation (2026-10-02):** original 0x2076 requires both +0x24/+0x36 dispatch gates, uses a signed ship count and unshifted geometry records without an active-byte guard, and interprets SUBQ/BHI through carry/zero flags. The native substitute violated these conditions and consumed extra Random values; the initial probe found 2,783 failures. The repaired [projectile contract](projectile-update-contract.md) matches **4,840 cases**, executing real quiet animation, supplied-WORD Random, and actual spawn callees with full A5/heap, stack, D6 and RNG-count comparisons. Independent checkpoints distinguish results 1/2 from 3/4. LONG movement and bounding anchors wrap. Authentic entry is guarded; complex animation tables, resources and live RNG remain unproved. Existing persistent scenarios still omit this dispatcher and require empty RNG tapes.

**Persistent projectile-tape continuation (2026-10-02):** scenario version 2 adds a bounded raw Random WORD tape with independent persistent cursors, ordered consumption events, exact per-tick counts, and rejection of exhausted or unused values. A fourth synthetic 21-tick fixture executes original/native 0x1EF4 then 0x22A2 then 0x2076, comparing full independently carried A5/heap. One main projectile moves each tick; a supplied zero at step 18 permits a later spawn into the previously retired player-shot record. Original 0x0526 retains that record's frame counter, independently checked as 13 after two further updates. Two identical matching traces are required by the gate. Version 1 remains empty-tape-only. [Scenario documentation](scenario-format.md) records the new packet and limits; original RNG generation, complex animation/resources, renderer, natural boot/navigation, audio delivery, and persistence remain unproved. Authentic guards and false eligibility are unchanged.

**Movement-table initializer continuation (2026-10-02):** original JT082 is a no-argument initializer for sixteen projectile motion tables, not audio playback. Restored production initialization using static data generated from byte-checked CODE 7 instructions and the real 0x001C callee. The former WAV body is now an explicitly guarded diagnostic helper with renamed guessed callers. A strict original/native proof compares full A5/heap, stack, D6, 176 allocation calls, independent cursors and count checkpoints across **178 initializers**, then executes real 0x0D36 on independently initialized tables in **1,104 animation cases**. The previous patched, sixteen-byte surrogate drive had not tested production. [Contract and limits](projectile-update-contract.md) distinguish source-backed table parity from the unproved live memory runtime, natural initialization/dispatch, rendering and audio delivery. Authentic JT082 and direct allocator entries remain guarded.

The combined validation passes 88 repository tests, the configured differential suite (including 688 HUD cases, 272 helper cases, 334 JT078 and 366 JT077 event cases, and 2,000 JT043 command comparisons), 217 secondary-tick cases, and 272 pause cases. The integration report remains `authenticity_eligible: false`. Harness-backed unit tests now run **after** the differential harness is rebuilt: the old order tested the prior binary and produced stale failures during this translation. State, draw intent, pixels, audio output, and natural scenario coverage remain separate claims.

**Gate:** build a branch matrix for `0x22A2`, model or symmetrically isolate each callee/trap, translate against the oracle, and make a real live drive green. Then replace each reachable `func_jt087` fallback with an ASM-backed/oracle-diffed path. No authentic-profile natural trace may execute a `FABRICATION`, semantic `STUB`, or known-partial replacement.

### P1 — Renderer state is tested, renderer output is not

The `0x25E0` differential work is meaningful for A5 state, but its SDL draw helpers are outside the comparison surface. A correct state diff can coexist with wrong source rectangles, draw order, clipping, palettes, transparency, scaling, and fonts.

**Gate:** introduce a renderer boundary that can emit deterministic draw commands and render to a software-owned 640×480 framebuffer. Compare original and native command intent where possible, then compare pixels at stable checkpoints. Keep GPU/presentation scaling outside the authenticity surface.

### P1 — Several highly visible elements are replacements

- The background uses a hand-written 400-star LCG texture in [`src/seg8.cpp`](../src/seg8.cpp), while the original path is resource/pixmap/copy driven.
- Text uses [`src/bitmap_font.h`](../src/bitmap_font.h), a VGA/CP437-style bitmap approximation, instead of original Macintosh font metrics and rasterization available through the Toolbox/Pomme path.
- HUD source rectangles, panel stretching, labels, lives, fuel, score, and some screen composition remain visibly divergent.

**Gate:** recover star/background copy semantics, use the original Macintosh font/metrics or an exact captured equivalent, and verify each screen at 1:1 logical pixels. Replacement visuals can remain only in a separately labelled non-authentic/debug profile.

### P1 — Resource-backed persistence is bypassed

The original fork contains `PREF 128`, `HIGH 128`, and `STaT 128`. Their native loader/saver paths in [`src/seg5.cpp`](../src/seg5.cpp) currently emulate selected memory effects while Toolbox resource calls are no-ops. This can make preferences, high scores, and statistics appear functional in a single process while differing in defaults, layout, mutation, or round trips.

**Gate:** define a host file adapter around the original resource schemas, test byte-for-byte defaults and mutations against original runs, and add restart/round-trip scenarios.

### P1 — Black-and-white mode is not implemented faithfully

The 2,318-byte B&W compositor region is largely represented by a platform adaptation that delegates to the colour renderer, with multiple B&W copy/pattern operations still no-op'd. Loading a monochrome atlas does not establish monochrome drawing semantics.

**Scope decision:** the pragmatic recommendation is to define the first authenticity release explicitly as the **colour Macintosh build only**. B&W must then be disabled or clearly marked unavailable in that profile and must not count toward completion. If parity with every original display mode is required for version 1, B&W needs its own framebuffer, palette/pattern, font, and screenshot corpus and should be planned as a separate workstream rather than hidden behind the colour path.

### P2 — The reference screenshots have uncertain provenance

The files in [`docs/reference-screens`](reference-screens/) are valuable visual evidence but are not yet authoritative pixel oracles. Their dimensions vary:

| Files | Dimensions |
|---|---:|
| `gameplay.png`, `highscores.png` | 643×483 |
| `keybindings.png` | 642×481 |
| `opening.png`, `titlescreen.png` | 652×492 |
| `overview.png`, `setkeybindings.png` | 640×482 |
| `settings.png`, `shipselection2.png` | 640×480 |
| `shipselection.png` | 643×482 |
| `shipselection3.png` | 637×481 |

The excess pixels may be capture borders or padding, but their side/origin is not recorded. `shipselection3.png` is narrower than the proven 640-pixel window, so no crop can recover the missing columns. Cropping everything proportionally or choosing a convenient 640×480 rectangle would manufacture evidence.

**Gate:** add a manifest with emulator/version, source binary hash, display mode, palette/depth, capture method, tick/input state, original dimensions, and an explicit content rectangle. Mark legacy images with unknown origin as **diagnostic only**. Re-capture any image that lacks all 640×480 content.

### P2 — Documentation and automation lag the code

[`README.md`](../README.md), [`docs/project-assessment.md`](project-assessment.md), [`docs/falsification-catalog.md`](falsification-catalog.md), and local handoff notes describe different project eras and sometimes contradict the current call path or resource evidence. No checked-in CI/CTest gate was found that runs the build, strict annotation checks, differential suite, runner tests, and deterministic capture checks together.

**Gate:** update status documents from generated evidence, retain historical plans as history, and add one repeatable Windows/Linux verification entry point in CI.

## Authenticity contract

The target should be stated as an observable contract:

> Given the same original resource data, preferences/save data, RNG stream, virtual Macintosh clock, and timestamped input sequence, the native colour build produces the same per-tick observable game state, 640×480 framebuffer, sound events, and persistence mutations as the original. Only host adapters differ internally, and original quirks are preserved in the authentic profile.

“Observable game state” should include at least:

- menu/mode/selection state and transition tick;
- player, secondary, enemy, and projectile records;
- position, velocity, animation, collision, activation, cooldown, lives, fuel, score, wave, and timers;
- RNG consumption count/state;
- framebuffer checksum plus checkpoint image;
- sound resource ID, parameters, channel, start/stop event, and tick;
- preference/high-score/statistics reads and writes.

Quality-of-life changes such as arbitrary window scaling, remapping host controls, or modern save locations are legitimate outside that surface. Logic fixes, rebalanced timing, smoother movement, replacement art, or corrected original quirks must be optional and disabled by default in the authentic profile.

## Frozen v1 contract and implementation order (2026-10-02)

The v1 target is the **4-bit colour Macintosh build**. B&W is a future target
and unavailable in the authentic profile. Keep citation coverage, function-diff
coverage, render coverage, and end-to-end coverage separate.
`authenticity_eligible` stays false until the full evidence chain passes.

The native executable now defaults to the authentic profile and fails with
status 3 before startup because its startup/gameplay route is unresolved.
JT087 has a second entry guard. Explicit `--profile=diagnostic` preserves the
development route; forced screenshots cannot unlock authentic execution.

Follow this order; the immediate implementation target is **CODE 8 0x22A2**:

1. Freeze the colour-only contract and separate evidence metrics.
2. Establish a deterministic original-runtime oracle and scenario format:
   resource/preference fixture hashes, RNG seed or tape, virtual `TickCount`,
   timestamped keyboard/mouse input, mode transitions, per-tick state fields,
   sound events, framebuffer checkpoints, and persistence mutations.
3. Finish `0x22A2`: resolve velocity-v/h and mouse-v/h, then probe player count,
   input source, movement/clamping, timers, collision, record iteration, all
   twelve call sites, and all three traps. Prove `+0x1e/+0x22` representation
   against the oracle before changing coordinate semantics. Remove corresponding
   JT087 fabricated behavior only once its replacement is verified.
4. Replace or quarantine host-authored movement, forced activation, projectile
   creation, and cooldown logic; unresolved authentic paths must fail loudly.
5. Add the first natural trace: boot -> title -> new game -> ship selection ->
   gameplay -> idle -> move -> fire once -> idle. Compare state each tick and
   report the first differing field.
6. Add a canonical 640x480 software framebuffer and/or normalized draw-command
   recorder: resource/sprite IDs, rectangles, copy modes, clipping, palette,
   text metrics, and draw order. Compare intent before pixels, then replace
   procedural stars and fallback fonts.
7. Cover natural entry/exit for title, overview, settings, key bindings, ship
   selection, statistics, and high scores. Forced-state captures are diagnostics.
8. Complete virtual timing, sound events, byte-exact PREF then HIGH/STaT round
   trips, restart/persistence scenarios, and repeated-run hashes.
9. Require two identical clean-checkout runs of build/strict audits, all drives,
   natural scenarios, reachability checks, state/draw/framebuffer/sound/persistence
   parity, and complete artifact provenance before promoting the release gate.

**Current oracle and limits:** the available executable evidence is the
Musashi/Toolbox differential harness running original CODE bytes, with explicit
trap models and isolated callees. It is an oracle for the particular modeled
function paths, not a fully instrumented original emulator or proof of natural
application execution, rendering, audio, or persistence. The current
`--diagnose-22a2` probes execute original 0x0A7C with modeled text/CopyBits
operations. The current 217-scenario matrix has zero full-A5 byte differences,
matching ordered HUD commands, and reaches 12/12 call sites, while remaining
intentionally red (exit 2). Unverified pause pixels/sound and original HUD
font/pixel dependencies must not become a live-drive claim.

Do not prioritize increasing the 71.80% ASM-backed number, polishing forced
screenshots, or implementing B&W ahead of this sequence.

## Validation system to build

### 1. Preserve an evidence hierarchy

Use primary evidence in this order, recording the source for every conclusion:

1. Original resource bytes and CODE instructions for static facts.
2. Instrumented original execution for values determined at runtime.
3. Musashi-vs-C++ function drives for isolated state transforms.
4. Synchronized original-vs-native state, framebuffer, sound, and persistence traces.
5. Provenanced original screenshots for visual checkpoints.
6. Unprovenanced screenshots and native-only baselines for diagnostics only.

Visual resemblance must not override a resource or runtime fact. Conversely, an ASM citation must not override a demonstrated output mismatch.

### 2. Define deterministic scenario files

Create a small, versioned scenario format containing:

- initial preference/resource fixtures;
- RNG seed or exact random-value tape;
- virtual `TickCount` sequence;
- key/mouse transitions tagged by tick;
- expected mode transitions and checkpoint ticks;
- expected final persistence mutations.

Run the same file against an instrumented original and the native build. Forced states remain useful for local diagnosis, but release scenarios must enter screens through ordinary menu/input transitions so dispatch, timing, and initialization are tested too.

The first minimum corpus should cover:

- boot/depth selection/opening/title;
- one-player and two-player ship-selection flows;
- overview, settings, key binding, and high-score screens entered and exited naturally;
- idle gameplay, movement in every direction, firing, projectile expiry, enemy spawn/movement, collision, death/respawn, scoring, wave completion, and game over;
- preferences/high-score/statistics persistence across restart.

### 3. Compare state before chasing pixels

At each tick, serialize selected A5 scalars and typed record arrays in a stable endian-independent trace. Report the first differing tick and field, not only a final checksum. This turns “gameplay feels wrong” into a small causal divergence and prevents later render differences from masking an earlier state error.

Function drives should publish their branch matrix: fixed cases, edge cases, fuzz count, callees stubbed or executed, fields compared, and any unobserved side effects. Drive count alone is not a coverage measure.

### 4. Make the framebuffer deterministic

Maintain a canonical 640×480 software framebuffer or equivalent renderer command stream before SDL presentation. At each checkpoint:

- reject any size other than 640×480;
- never proportionally resample either side;
- compare exact palette/RGB values for copy/blit regions;
- report exact-match percentage, mean/max channel error, differing bounding box, and a diff image;
- use masks only for a documented original nondeterminism, never to hide an unfinished region.

Perceptual metrics can help sort large differences, but release gates should be exact or use narrowly justified tolerances. Thresholds must be derived from the target behavior, not set a few percent above the current broken output.

### 5. Trace drawing and sound events

Before full pixel parity, log normalized drawing operations: resource/sprite ID, source rectangle, destination point/rectangle, transfer mode, clip, palette, text/font/size/style, and order. This separates wrong game state from wrong renderer interpretation.

Likewise, compare normalized sound events before comparing host audio waveforms. Once event parity is green, verify decoded PCM/resource conversion separately; device buffering is a host concern and should not contaminate game-tick equivalence.

### 6. Record provenance with every artifact

Every oracle/capture artifact should carry:

- original and native revision/binary hashes;
- resource-fork hash;
- scenario and fixture hashes;
- emulator/harness version;
- display depth, content rectangle, palette, and pixel format;
- clock and RNG policy;
- OS/SDL backend for the native presentation artifact;
- creation timestamp and producing command.

The verifier should consume this manifest rather than selecting whichever timestamped BMP happens to be newest.

## Phased completion plan

### Phase 0 — Make measurement trustworthy

Work:

- Separate citation, ASM-backed, adaptation-only, overlap, drive, output, and end-to-end metrics.
- Restore the resource-proven 640×480 logical canvas.
- Make fresh Windows/Linux headless capture reliable and deterministic.
- Fix pixel format/channel handling.
- Replace proportional/partial authenticity checks with strict native-pixel checks and explicit reference provenance.

Exit gate:

- A clean checkout can build and produce a newly created 640×480 title and gameplay capture in one command.
- The capture's known test colours survive a save/load round trip exactly.
- Verification refuses stale, resized, undersized, or provenance-free inputs for release mode.

### Phase 1 — Close the core state loop

Work:

- Turn the `0x22A2` diagnostic into branch-complete live drives, starting with player count, keyboard/mouse selection, movement/clamps, timer/fire paths, collision, and record iteration.
- Translate its downstream contracts rather than hiding them behind asymmetric stubs.
- Use oracle evidence to resolve coordinate representation at `+0x1e/+0x22`.
- Remove `func_jt087`'s fabricated input, forced activation, projectile, cooldown, and fixed-point fallback paths as faithful equivalents land.
- Add deterministic per-tick state traces for the gameplay corpus.

Exit gate:

- Original and native traces match from ordinary new-game navigation through movement, firing, collision, death/respawn, scoring, and one completed wave.
- No known partial/fabricated gameplay path is reachable in the authentic profile.

### Phase 2 — Reconstruct rendering, not screenshots

Work:

- Add a recordable render-command seam and canonical software framebuffer.
- Recover original sprite/PIC/PICT rectangles, copy modes, clips, palette behavior, draw order, and chrome composition.
- Replace the procedural starfield with the source-backed original behavior.
- Replace VGA-font rendering with faithful Macintosh text metrics/rasterization.
- Verify HUD labels, lives, fuel, score, players, projectiles, enemies, effects, and toolbar at fixed state checkpoints.

Exit gate:

- Every gameplay checkpoint has matching draw intent and a pixel-exact, or narrowly documented, 640×480 diff.
- Renderer tests fail on source-rectangle, ordering, palette, transparency, clipping, text, and scaling regressions.

### Phase 3 — Complete UI and natural navigation

Work:

- Reconstruct PICT-plus-ASM composition for every main screen; do not search for nonexistent per-screen DLOGs.
- Recover hit regions, keyboard/mouse transitions, sliders, selections, and text placement from code/original traces.
- Re-capture the original screen corpus with manifests.
- Add natural input scenarios for every screen and return path.

Exit gate:

- Each UI screen is reachable without `--force-state`, behaves identically under the same inputs, and matches its provenanced 640×480 checkpoint.

### Phase 4 — Audio, timing, and persistence

Work:

- Virtualize Mac ticks and audit every host-time dependency.
- Compare sound-event streams and then resource decode/PCM output.
- Implement `PREF`, `HIGH`, and `STaT` schemas behind a host filesystem adapter.
- Test defaults, mutation, failure behavior, and restart round trips.

Exit gate:

- Multi-run deterministic traces match sound events and persistent bytes as well as game state and pixels.

### Phase 5 — Decide and enforce B&W scope

For a colour-only v1, remove B&W from completion metrics and make the limitation visible in the UI/release notes. For full-mode parity, implement the monochrome compositor as a separate target with its own resource, pattern, font, and framebuffer oracles.

Exit gate:

- The build cannot silently present the colour compositor as an authentic B&W mode.

### Phase 6 — Release qualification

Work:

- Run build, strict source audit, stub audit, all function drives, runner unit tests, deterministic scenarios, pixel checks, audio checks, and persistence checks in CI.
- Generate the release evidence report from machine-readable results.
- Update README/status documents and archive superseded claims.

Exit gate:

- A clean Windows build passes the complete colour-authenticity corpus twice with identical hashes.
- Linux host-adapter tests pass where supported without changing canonical state/framebuffer hashes.
- Every remaining adaptation is documented as a host seam with a contract test.

## Progress made during this audit session

The session did more than identify problems. The current working tree contains or is actively integrating these corrections:

| Workstream | Session result | Claim boundary |
|---|---|---|
| Truthful metrics | Coverage now separates cited, ASM-backed, adaptation, overlap, and adaptation-only counts; progress labels no longer call citation union “harness-verified”. | This improves reporting; it does not increase behavioral coverage. |
| Windows capture runner | Executable resolution includes `.exe` and multi-config layouts; the project build wrapper is used for the normal Ninja path; `xvfb-run` is Unix-only; dummy SDL/software capture and new-file checks are covered by runner tests. | Requires the final integrated build/capture run on the session tree. |
| Native geometry | A central geometry header restores the resource-proven 640×480 canvas and keeps the 512×342 atlas identity separate. | Inner chrome coordinates remain hypotheses until traced. |
| Headless rendering/capture | SDL now falls back from accelerated to software rendering, and the screenshot path requests/describes one explicit pixel format, removing the discovered red/blue swap. | A known-colour capture round-trip remains the acceptance test. |
| Pixel verifier | Native-size, no-resample verification is being introduced and stale legacy baselines are being demoted. | It is not an original-game oracle until reference manifests/original recaptures exist. |
| A5 startup image | `DATA 0` + `ZERO 0` now expand into the exact 12,808-byte canonical image; the synthetic menu/ship writers were removed. The native runner can dump and hash the pre-mutation image. | Startup bytes are now gated; post-init A5 mutations and natural-flow state equivalence remain open. |
| Trap semantics | Canonical startup/dialog/QuickDraw labels are applied after the historical table and generated listings were regenerated; tests cover the critical opcodes. | The legacy literal retains duplicate keys and several C++ call-site comments/skip models still require semantic review. |
| Ship-selection card | CODE 5 field offsets, four-word ABI, source-backed Pascal strings, original portraits, and native 640×480 placement are restored. | The text rasterizer is provisional and the forced-state adapter is not natural-navigation evidence. |
| Display profile | CODE 5's `0` (4-bit colour) / `1000` (1-bit monochrome) selectors are named explicitly; the native diagnostic target selects the colour profile. | The monochrome compositor and profile-selection dialog remain unproved. |
| `0x22A2` oracle | The local body now matches the full A5 image in 217 input/timer/movement/collision/fire/arithmetic scenarios and reaches 12/12 call sites. | Pause host/drawing/sound dependencies, HUD font/pixel dependencies, collision async sound delivery and host input-port mapping remain open; the diagnostic exits 2 and is not a live green drive. |

All of these should be described as working-tree progress until the integrated build, full differential suite, fresh captures, and strict checks complete successfully.

## Pragmatic next-session backlog

Do these in order; each item creates evidence needed by the next one.

0. **Complete the trap-semantic pass first.** Remove or quarantine the legacy duplicate-key block, audit every `A05D/A991/A983` call-site name against the numeric opcode, and verify stack/result effects before changing any trap-skip handler.

1. **Close Phase 0 integration.** Run `python scripts/authenticity_gate.py`; it now performs the canonical build, runner/unit checks, full differential suite, strict source/stub audits, native A5 startup hash, and fresh title/gameplay/ship captures. Verify exact 640×480 dimensions and known RGB values. Save the machine-readable report and capture manifests.
2. **Finish the strict verifier.** Require explicit capture paths and reference manifests; remove timestamp discovery and resampling from release mode; mark every legacy reference as diagnostic or recapture it.
3. **Finish the `--diagnose-22a2` translation loop.** Preserve the 217 zero-diff local cases, resolve the pause host/drawing/sound bridge at 0x22CE/0x0000, verify original HUD metrics/pixels and async sound completion before registering a genuine live `drive_22A2`.
4. **Preserve recovered player semantics.** The tested 0x22A2 paths prove raw LONG position/velocity and the duplicate JT087 fallback is removed. Verify the remaining consumers and natural transitions without restoring guessed movement or fire behavior.
5. **Create the first synchronized scenario.** Naturally navigate title -> new game -> gameplay, hold/release each direction, fire once, and idle. Compare mode, player/secondary records, RNG consumption, and sound events each tick before adding pixels.
6. **Add a render-command trace.** Start with one gameplay checkpoint and the full P1/P2 HUD. Record every sprite/text copy and compare it to an instrumented original frame; use the result to replace guessed panel/text layout.
7. **Replace the two most visible fabrications.** Recover the original star/background path and Macintosh font metrics/rasterization, each with focused renderer tests.
8. **Implement one persistence vertical slice.** Start with `PREF 128`: original default bytes, one setting change, quit, restart, and exact reload. Reuse the adapter for `HIGH` and `STaT`.
9. **Update public status and CI.** Once the gates above are executable, generate a five-axis evidence summary in CI and rewrite the README around it.

The Phase 0 integration command is now available as
`python scripts/authenticity_gate.py`. It writes a machine-readable report and
fresh sidecars, but intentionally reports `authenticity_eligible: false` while
the forced-state, renderer, gameplay, timing, audio, persistence, and
monochrome gaps remain.

## Release claim checklist

Do not call the colour port authentic until all answers are yes:

- Is the canonical game buffer 640×480 with no verifier resampling?
- Can every release capture be reproduced from a manifest and a fresh binary?
- Are all reachable gameplay branches ASM-backed and oracle-diffed, including `0x22A2` and `func_jt087`?
- Do naturally navigated deterministic scenarios match state at every tick?
- Do render commands and framebuffer checkpoints match the original?
- Do sound-event streams and persistent resource mutations match?
- Are all `PLATFORM-ADAPT` regions either proven host seams or explicitly excluded from the authentic profile?
- Are original quirks preserved and modern changes opt-in?
- Is B&W either separately proven or clearly out of scope and unavailable?
- Can CI reproduce the evidence from a clean checkout?

The project is much closer to this outcome than the present visuals suggest: the difficult corpus extraction, disassembly, A5 mapping, and differential harness already exist. Completion now depends on using those assets to replace reachable guesses and on making observable-output evidence—not citation totals—the release gate.

Startup call order and mistaken disassembly boundaries are documented in
[startup-runtime-contract.md](startup-runtime-contract.md). Native JT000 now
uses JT076, which initializes once and then calls JT087. Partial initialization,
VBL setup, and JT083 wave-summary drawing remain authentic-blocked. Motion-table
evidence now includes 1,104 real dispatcher cases from independently initialized
original/native heaps; this remains local evidence, not natural-startup parity.
