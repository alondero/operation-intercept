# Complete Static Translation Roadmap

Date: 2026-12-06
Current baseline at writing: **106 of 166 inventory rows explicitly complete**.

> **2026-12-10 contract update:** machine-lifted evidence may now satisfy TRANSLATED when the complete byte range is emitted by `scripts/lift68k.py` and strict/lean `lift_diff` evidence has zero failures. Coverage gaps must be disclosed. The red-green-mutation standard below remains the standard for hand-written translations and for strengthening evidence quality; it is not the only completion route. Current counts are in `progress.html` and `nextsessionprompt.md`.
>
> **2026-12-10 Phase 6 update:** the exclusion/denominator audit is complete. All 72,182 executable CODE bytes are machine-accounted exactly once: 70,704 in the 166 discovered function extents and 1,478 in twelve positively proven non-code ranges. There are zero unaccounted bytes or instruction rows. Phase 7 advanced by resolving the shared deterministic JT084 caller-cleanup ABI, but the remaining harness/host-seam hardening items are still open.

## Completion contract

“100% decompiled” means every row in `disassembly/functions.json` is explicitly classified in `disassembly/function_classification.json` as one of:

- **TRANSLATED** — original control flow, arithmetic, state mutation, call composition, and ordering are faithfully implemented and verified;
- **HOST-SEAM** — only operating-system, hardware, or host-runtime behavior remains outside the static translation, with no hidden game decisions;
- **EXCLUDED** — proven dead, non-v1, data-like, or otherwise outside the reachable static-translation target.

It does not require original Macintosh System/ROM parity, pixel-exact rendering, audible sound parity, or byte-exact resource-manager behavior unless one of those is needed to prove game logic.

Citation coverage is supporting evidence only. The completion metric is explicit row classification.

## Current inventory

The table below is the launch inventory used to plan Phases 1-5. As of the 2026-12-10 closeout, the actual classification state is 162 TRANSLATED, 4 EXCLUDED, and 0 UNCLASSIFIED (166/166 rows explicitly complete).

| Class | Rows |
|---|---:|
| TRANSLATED | 102 |
| EXCLUDED | 4 |
| UNCLASSIFIED | 60 |
| **Explicitly complete** | **106 / 166** |

Remaining unclassified work:

| Segment | Rows | Bytes | Main content |
|---|---:|---:|---|
| CODE 5 | 38 | 20,442 | menus, dialogs, startup, resources, text, input, state machines |
| CODE 4 | 13 | 16,712 | gameplay and renderer composition |
| CODE 8 | 6 | 8,246 | renderer/gameplay composition |
| CODE 7 | 1 | 2,594 | sound/music routine `func_jt082` |
| CODE 2 | 1 | 270 | `func_jt022` dispatch/hardware-probe chain |
| CODE 1 | 1 | 158 | `func_jt000` |
| **Total** | **60** | **48,422** | **15,041 instructions** |

The row count understates the difficulty. Rows over 600 bytes are only 26 rows, but contain about 40,532 bytes and 12,425 instructions — over 80% of the remaining instruction volume.

## Evidence standard for every row

A row must not be reclassified merely because a C++ body exists or because a legacy drive mentions it. The standard is:

1. Read the actual instructions with `scripts/asmq.py`; never trust prose labels.
2. Establish arguments, direct stores, indirect stores, callees, traps, and input domain.
3. Write or strengthen the differential test first and observe the current body fail.
4. Translate faithfully, including exact widths, signedness, branch sense, table stride, store ordering, and stack behavior.
5. Compose real translated callees instead of permanent probe boundaries whenever the callee is already classified.
6. Compare complete relevant state: A5 memory, scratch memory, ordered host events, return values, and stack balance as applicable.
7. Cover every branch arm and important boundary, not only happy-path fuzz.
8. Bug-inject key constants, strides, branch comparisons, ordering, or host-event arguments; record divergences; revert the mutation.
9. Document exact host-seam limits. A host seam must not contain hit tests, scoring, state transitions, original timing decisions, renderer composition, or other game logic.
10. Run all gates before committing.

## Roadmap phases

### Phase 1 — small rows that unlock reusable host boundaries

There are 26 unclassified rows of 300 bytes or fewer. They are the fastest way to increase row completion, but their larger purpose is to establish reusable contracts for:

- resource manager and handle memory;
- QuickDraw text and rectangle operations;
- cursor, alert, dialog, and window positioning;
- color ports, patterns, and erase operations;
- shutdown and process exit;
- remaining memory-manager behavior.

Priority small rows:

| Row | Size | Why it matters |
|---|---:|---|
| CODE 5 `0x23C8` | 134 | shutdown/exit chain |
| CODE 5 `0x5820` | 142 | `'HIGH'` resource loader; existing evidence is partial |
| CODE 4 `0x0180` | 144 | color-port allocation |
| CODE 5 `0x08DE` | 148 | QuickDraw port/color/pattern erase sequence |
| CODE 4 `0x022C` | 150 | harness-referenced memory/allocation row |
| CODE 1 `0x0008` | 158 | last CODE 1 row |
| CODE 5 `0x58AE` | 168 | resource-table scan/shift/write chain |
| CODE 5 `0x362C` | 176 | dialog/menu adjacent row |

Do not treat small size as proof of simplicity: `0x35A2` is only 68 bytes but depends on the 360-byte `0x343A` positioning helper.

### Phase 2 — alert/dialog dependency chain

Critical path:

1. CODE 5 `0x343A` — 360-byte resource/window positioning helper;
2. CODE 5 `0x35A2` — alert-display wrapper;
3. CODE 5 `0x35E6` — adjacent dialog/alert row;
4. downstream dialog/menu rows such as `0x362C`.

`0x343A` uses `_GetResource`, arithmetic-package operations, `_MoveWindow`, and caller-supplied output storage. It must either be faithfully translated and composed, or explicitly bounded with evidence that no game decision is being hidden. Caller-boundary `rts` treatment is not classification.

### Phase 3 — strengthen already harness-referenced rows

Eighteen unclassified rows are already harness-referenced. That is a starting point, not evidence of completion. Audit these for weak probes, missing branches, stubbed callees, incomplete memory comparison, and stale trap identities.

Important examples:

- CODE 5 `0x2B9A`, `0x2CBE`, `0x2E4C`, `0x142C`;
- CODE 4 `0x4216`, `0x1E84`;
- CODE 8 `0x25E0`;
- CODE 4 `0x15C8`, `0x250A`, `0x03A6`;
- CODE 7 `0x011C`.

JT057 is the model: compose real classified callees, compare complete memory and ordered host events, prove both branch directions, and mutation-test important decisions.

### Phase 4 — medium rows and subsystem clusters

The 301–600-byte band contains 9 rows. Work subsystem-by-subsystem rather than strictly by size:

1. resource initialization and persistence;
2. menu text, hit testing, and drawing;
3. alert/dialog/window positioning;
4. renderer support;
5. startup/runtime integration and shutdown.

This ordering maximizes reuse of each new narrow host boundary.

### Phase 5 — large monoliths

The large rows are the endgame and most of the remaining instruction volume:

| Row | Size | Subsystem |
|---|---:|---|
| CODE 4 `0x03A6` | 4,642 | gameplay/render composition |
| CODE 4 `0x250A` | 4,270 | gameplay/render composition |
| CODE 5 `0x468A` / `func_jt062` | 3,036 | menu/ship-selection state machine |
| CODE 7 `0x011C` / `func_jt082` | 2,594 | sound/music |
| CODE 8 `0x2D86` | 2,318 | renderer/gameplay composition |
| CODE 4 `0x15C8` / `func_jt039` | 2,150 | gameplay/render composition |
| CODE 8 `0x25E0` | 1,958 | renderer composition |
| CODE 5 `0x5AAC` / `func_jt064` | 1,634 | menu/runtime composition |
| CODE 4 `0x1E84` | 1,416 | gameplay/render helper chain |

Method for each monolith:

1. map calls, branches, inputs, stores, and local data structures;
2. identify independently testable slices without prematurely changing inventory boundaries;
3. translate leaf-like inner pieces first;
4. compose already classified callees;
5. create exact memory/host-event contracts for each slice;
6. integrate slices into the whole-row contract;
7. mutation-test key decisions before classification.

### Phase 6 — exclusion audit — complete

Some rows may be EXCLUDED rather than TRANSLATED, but exclusion requires positive evidence. Candidates include dead code after a real `rts`, unreachable compatibility code, data misidentified as a function, and non-v1 black-and-white paths. Never exclude a row merely because translation is inconvenient.

This audit is now machine-checked by `scripts/denominator_audit.py` and regression-tested by `tests/test_denominator_audit.py`:

- total byte coverage is exactly once per segment: 72,182/72,182 bytes accounted;
- 70,704 bytes are inside the 166 discovered function extents;
- 1,478 bytes are in twelve positively proven non-code ranges;
- zero unaccounted bytes and zero unaccounted unassigned instruction rows remain;
- 66/66 positive checks pass.

The audit validates literal/inline data, keycode tables, and dispatch tables positively. Dispatch-table checks include byte length versus entry count, index domain versus the maximum selector, referencing instruction sequences, nearby bounds comparisons where present, instruction alignment of every target, and containment inside the owning function extent. The audit also corrected two real extents: CODE 1 JT008 now ends at byte-exclusive `0x023C`, and CODE 2 JT026 now ends at `0x13B4`, including the SysEnvirons fallback path. End-exclusive citations were corrected accordingly.

### Phase 7 — final hardening — active

Current state: the shared deterministic JT084 caller-cleanup ABI issue is resolved and regression-guarded. The remaining hardening items below are open.

After all rows have explicit classes:

- retire temporary probe boundaries where real translated callees now exist;
- narrow misleading `PLATFORM-ADAPT` bodies;
- correct remaining stale trap-table labels;
- align older weak drives with the complete-memory standard;
- re-run build, full asm-diff, strict-freeze, stub audit, inventory, and Python tests.

## Ambitious 5–6 hour sprint plan

This is a timeboxed planning target, not a promise. The goal is to prove whether the small-row frontier can cascade now that the JT025/JT041/`0x3260` composition examples exist.

Starting point: **106 complete rows**; `0x57BA` is now classified and provides the resource/handle boundary.

### Ambitious target

Classify these four remaining core rows:

1. CODE 5 `0x343A` — alert/window positioning helper;
2. CODE 5 `0x35A2` — alert-display wrapper;
3. CODE 5 `0x35E6` — adjacent dialog/alert row;
4. CODE 5 `0x23C8` — shutdown/exit chain.

That would move completion from **106 to 110 rows** (**66.3%**), assuming all are classified TRANSLATED/HOST-SEAM rather than excluded.

### Stretch target

If the core chain lands early, continue with up to four more rows:

5. CODE 5 `0x5820` — `'HIGH'` resource loader;
6. CODE 4 `0x0180` — color-port allocation;
7. CODE 5 `0x08DE` — QuickDraw erase sequence;
8. CODE 4 `0x022C` — harness-referenced allocation row.

The stretch outcome is **114 complete rows** (**68.7%**). If any target is proven dead/non-v1 and becomes EXCLUDED instead, that still counts as completion when the evidence is strong.

### Sprint operating rules

- Spend the first 20–30 minutes only on reconnaissance and seam design: trap identities, stack ABI, handle/memory layout, and dependency order.
- Do not start with `0x35A2` merely because it is 68 bytes; it is blocked by `0x343A`.
- Cap `0x343A` at roughly 90 minutes of focused work. If there is no red-to-green differential evidence by then, park it with a re-entry checklist and pivot to independent rows.
- Cap any other row at roughly 45 minutes without measurable progress. “Measurable progress” means a new failing oracle contract, a corrected translation, or a green branch/memory comparison — not prose.
- Keep each row or tightly coupled row chain in its own commit.
- Never downgrade evidence to hit the timebox. A partially audited row remains UNCLASSIFIED.
- If independent audit/recon agents are available and explicitly permitted by the operator, use them in parallel for read-only call-graph/trap reconnaissance. Keep source edits serial to avoid conflicts.
- At the end, run the full gates even if only one row moved.

### Copyable next-session prompt

```text
Continue the Operation Intercept complete-static-translation roadmap in docs/complete-static-translation-roadmap.md. This is a 5–6 hour ambitious sprint, not a license to weaken evidence.

Start with python scripts/progress.py and the plan-session/translate-function pipeline. Attack the small-row/host-seam frontier in this order: CODE5 0x343A, CODE5 0x35A2, CODE5 0x35E6, CODE5 0x23C8. CODE5 0x57BA is already complete; the ambitious target is four more newly completed rows (106 -> 110 complete). If those land early, continue with CODE5 0x5820, CODE4 0x0180, CODE5 0x08DE, and CODE4 0x022C toward the stretch target (106 -> 114 complete).

Use the established red-green-mutation standard for every row: exact asm contract, failing differential evidence first, faithful translation, complete A5/scratch/host-event comparison where coverable, real classified callee composition where possible, mutation sensitivity evidence, then classification. Do not count a row complete if only prose or an old weak drive exists. Cap 0x343A at about 90 minutes without red-to-green progress; park it with a memory note and pivot rather than rabbit-holing. Cap other rows at about 45 minutes without measurable progress.

Commit each row or tightly coupled chain separately. Before finishing, run build, full asm-diff, strict-freeze, stub audit, inventory, Python tests, git diff --check, update progress/session documentation, and rewrite nextsessionprompt.md.
```

## Immediate risks

- `0x343A` may require a real arithmetic-package/windowing model and consume the sprint by itself.
- Several adaptation-only menu rows are SDL-shaped fabrications, not translations; their existing bodies must be treated as untrusted.
- Host-memory ownership and double dereferences remain the main comparator hazard.
- Large rows dominate the remaining instruction count even while small rows dominate the remaining row count.
- Retiring probes too early can hide real callee behavior; retire them only after the callee is classified and composes cleanly.
