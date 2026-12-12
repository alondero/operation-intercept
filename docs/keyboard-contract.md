# Keyboard byte contract

The native host KeyMap previously combined two representations. GetKeys set
bits in host UInt32 values and JT085 read those values as bytes. JT087 then
stored the same values through big-endian A5 LONG writes. On the Windows host,
this reversed the four bytes in each word: a pressed A (Mac key 0) became key
24 in the gameplay map, while direct JT085 polling still returned key 0.

The deterministic probe reproduced 93 mismatches before the fix. GetKeys now
sets bits in sixteen explicit bytes, and Mac_CaptureGameplayKeyMap preserves
those bytes at A5 -0x1344. This avoids dependence on host integer byte order.
The existing fourteen SDL-to-Mac mappings are unchanged.

## Oracle and checks

```text
python scripts/run_asm_diff.py --diagnose-keyboard
```

The Musashi/Toolbox oracle executes original JT087 instructions 0x36B8-0x36BE
(the GetKeys capture only), and original JT085 at 0x2050-0x2076 without replacing
its body. The explicit A976 trap model writes independently constructed Mac
key bytes and performs Pascal argument cleanup. Strict mode rejects other
traps; adding this model does not allow unmodeled GetKeys in scenario replay.

Eighteen fixtures cover each existing mapped key alone, no keys, all mapped
keys, and two alternating combinations. Each fixture checks native GetKeys
bytes, the full A5 image after original/native capture, and caller stack balance.
All 128 valid Mac key codes are then polled in each fixture: 2,304 comparisons
of original JT085, native live JT085, and the stored A5 bits. Checks include
unchanged A5 during polling, stack cleanup, D6 preservation, trap counts, and
native source poll counts. The passing diagnostic exits 2 to retain its local
scope. The full configured differential suite also executes it.

## Remaining limits

The diagnostic source supplies SDL scancode state through the same conversion
used by live GetKeys. It does not emulate SDL event pumping or prove Macintosh
keyboard layout, other key bindings, keyboard hardware, event ordering, mouse
port mapping, or natural gameplay transitions. Real host event delivery still
requires an original/native scenario comparison.

GetKeys rejects authentic entry before polling, even with the diagnostic source
installed. This also protects direct JT085 and gameplay capture calls. The
startup and JT087 guards remain, and authenticity_eligible stays false.

## Persistent input integration

The scancode scenario in [scenario-format.md](scenario-format.md) now runs
original/native key capture before each secondary tick. Its 13-tick movement
and single-fire sequence matches with identical repeated trace hashes. Each
I/K capture event is also checked against the requested held-key input, not
only against the other implementation. The initial state and bindings remain
synthetic, and the full JT087/event loop is still outside this evidence.
