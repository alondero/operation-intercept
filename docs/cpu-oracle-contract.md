# Musashi address-arithmetic correction

The documented oracle remains the vendored Musashi/Toolbox harness. Its CPU
implementation also requires independent validation; a green differential
result cannot establish behavior when the emulator implements the wrong ISA.

A local patch in commit `5be4d47097224852229406b7b88f3d42dc6a16a7`
incorrectly applied `MAKE_INT_16` to ADDA.L data/address-register operands.
It made some legacy translations pass by discarding the source's high WORD.
Motorola specifies sign extension for the WORD form only; the LONG form adds
the complete 32-bit source. ADDA preserves condition codes.
See the [Motorola instruction reference, ADDA 4-7](https://www.nxp.com/docs/en/reference-manual/M68000PRM.pdf)
and [upstream Musashi opcode source](https://github.com/kstenerud/Musashi/blob/master/m68k_in.c).

Both the local opcode template and generated `m68kops.c` register handlers now
use the full DY/AY operands again. ADDA.W retains its sign extension. Original
game CODE resources are unchanged. A dedicated 256-case CPU drive runs WORD
and LONG D1/A1 operands with high-bit patterns, wrapping destinations and two
SR inputs. It checks A0, instruction PC, unchanged SR/source registers and SP.
Reset-cycle consumption is handled before checking the executed instruction.
Its synthetic opcodes occupy a separate fixture, outside original game CODE.

The first mapped PIC4 run with the former core differed in 162 normal cases
and failed to detect the upper-WORD fault. After correcting the core, all 332
normal cases match and all 12 injected faults are detected. Full-suite rerun
exposed errors in JT017/JT020/JT021 and JT060 which the incorrect core concealed.

The copy routines subtract 8/16/20 from a WORD before using the resulting LONG
in ADDA.L. Underflow preserves the incoming high WORD, producing a positive
65,536-byte addition for the tested positive small strides. The native routines
now retain this behavior. Their diagnostic tests own every accessed byte in
separate source/destination buffers, avoiding CODE/A5/CPU-stack overlap, and
compare the entire buffers. JT060 now adds the full resource data pointer to
the two sign-extended record fields; its earlier claim that D1C0 was ADDA.W
was incorrect and has been removed. Host-pointer copy paths remain guarded.

The complete earlier selected suite and both startup matrices must be rerun
with this correction. Reports predating it, including
`authenticity-gate-startup-resources-final.json`, are historical evidence and
must not be treated as current CPU validation. The corrected selected suite
has passed in `artifacts/startup-blit-full-second.log`; the final gate also
requires the CPU drive, startup-return/resource comparisons and bounded pixels.

This is focused ISA conformance, not certification of all Musashi instructions
or Macintosh hardware. Toolbox effects and native register/stack equivalence
retain their separate stated limits. Release authenticity remains ineligible.

Final integration evidence: `artifacts/authenticity-gate-startup-blits-final.json`
passes all required checks and 123 tests, with 131 distinct drives / 136 calls.
The two blitter run hashes are
`2ee24f74bae648b1fe2159ed6de47f0f796be5441969584b93df190680f5fff2`.
Both earlier startup matrices were rerun with the corrected core and agree.
The report remains `authenticity_eligible=false`; all natural release-chain
fields remain false. Standards and Spec reviews have no unresolved findings.
