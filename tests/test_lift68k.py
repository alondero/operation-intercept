"""Tests for the mechanical 68000 -> C++ lifter and its differential harness."""
import os
import re
import subprocess
import sys
import time
from pathlib import Path

import pytest
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))

import lift68k  # noqa: E402
import lift_diff  # noqa: E402
import lifted_capture  # noqa: E402


@pytest.fixture(scope="module")
def prog():
    return lift68k.Program()


def decode(hexbytes, offset=0x100):
    return lift68k.decode(bytes.fromhex(hexbytes), offset)


def test_decodes_return():
    assert decode("4e75")["op"] == "rts"


def test_decodes_move_immediate_to_a5_global():
    ins = decode("3b7c0001ec54")
    assert (ins["op"], ins["size"]) == ("move", 2)
    assert (ins["src"].kind, ins["src"].value) == ("imm", 1)
    assert (ins["dst"].kind, ins["dst"].reg, ins["dst"].disp) == ("d16", 5, -0x13AC)


def test_decodes_dbra_target_relative_to_extension_word():
    ins = decode("51c9fffc", offset=0x74)
    assert (ins["op"], ins["cc"], ins["reg"], ins["target"]) == ("dbcc", 1, 1, 0x72)


def test_decodes_indexed_jump_table_call():
    ins = decode("4eb51000")
    assert ins["op"] == "jsr"
    assert (ins["dst"].kind, ins["dst"].reg, ins["dst"].idx) == ("idx", 5, (False, 1, False))


def test_word_sized_address_arithmetic_keeps_its_width():
    assert decode("d0c0")["size"] == 2      # adda.w d0, a0
    assert decode("d1c0")["size"] == 4      # adda.l d0, a0


def test_rejects_data_instead_of_guessing():
    with pytest.raises(lift68k.Unsupported):
        decode("7379")                      # not a valid moveq


def test_every_function_is_lifted(prog):
    assert len(prog.functions) == 166
    assert all(prog.fn_insns[i] for i in range(len(prog.functions)))
    for index, target in prog.jt.items():
        assert target in prog.entries, "jump-table entry %d has no lifted entry point" % index


def test_function_start_wins_over_misaligned_disassembly(prog):
    # instructions.json has no row at 4:0x0158 (its sweep was misaligned);
    # the lifter decodes from the raw bytes at the function start instead.
    first = prog.insn(4, 0x158)
    assert first["op"] == "movem" and not first["to_reg"]
    assert prog.insn(4, 0x15C)["op"] == "moveq"


def test_entry_in_the_middle_of_a_function_is_discovered(prog):
    # Jump-table entry 76 lands inside the CODE 5 0x1F7C body.
    unit = prog.unit_of_fn[prog.fn_of[(5, 0x1F7C)]]
    assert 0x2014 in unit["entries"]
    source = lift68k.Emitter(prog).unit_source(unit)
    assert "void lifted_seg5_0x2014(M68k& c)" in source


def test_lifted_source_is_plain_cpp_with_named_traps(prog):
    unit = prog.unit_of_fn[prog.fn_of[(5, 0x362C)]]
    source = lift68k.Emitter(prog).unit_source(unit)
    assert "m68k_trap(c, 0xA974, PC(0x3636)); // _Button" in source
    assert "goto L_36d4;" in source


def test_unobservable_flag_updates_are_dropped_only_in_lean_mode(prog):
    unit = prog.unit_of_fn[prog.fn_of[(5, 0x362C)]]
    lean = lift68k.Emitter(prog).unit_source(unit)
    strict = lift68k.Emitter(prog, full_flags=True).unit_source(unit)
    assert lean.count("m68k_logic") < strict.count("m68k_logic")
    # a flag a branch reads is never dropped
    assert "m68k_logic<uint8_t>(c, d);" in lean.split("// beq.w $36d4")[0][-400:]


def test_function_specs_resolve(prog):
    assert lift68k.resolve_function(prog, "5:0x36DC") == (5, 0x36DC)
    assert lift68k.resolve_function(prog, "func_seg5_0x36DC") == (5, 0x36DC)
    assert lift68k.resolve_function(prog, "func_jt059") == prog.jt[59]


def run_harness(exe, trials):
    return subprocess.run([str(exe), "--trials", str(trials)], cwd=ROOT, env=lift_diff.env(),
                          capture_output=True, text=True, timeout=600)


def test_lifted_code_agrees_with_the_emulator():
    exe, manifest = lift_diff.build("lean", "-O0")
    r = run_harness(exe, 40)
    results = lift_diff.parse(r.stdout, manifest)
    assert len(results) == 166
    assert [k for k, v in results.items() if v["fail"]] == []
    assert r.returncode == 0


def test_harness_detects_a_deliberately_wrong_lifter():
    exe, manifest = lift_diff.build("lean", "-O0", "sub-swap")
    r = run_harness(exe, 20)
    failing = [k for k, v in lift_diff.parse(r.stdout, manifest).items() if v["fail"]]
    assert failing, "a lifter that subtracts the wrong way round went unnoticed"
    assert r.returncode == 1


def test_lifted_game_boots_to_the_application_entry():
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"), "--limit", "5000000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    count = int(r.stdout.split("instructions executed natively: ")[1].split()[0])
    assert count >= 25000          # the whole CODE 1 bootstrap ran
    resource_calls = re.search(r"^    _GetResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert resource_calls is not None
    assert int(resource_calls.group(1)) >= 3
    assert "_FrameRect" in r.stdout
    assert "_PmBackColor" in r.stdout
    assert "_ClipRect" in r.stdout
    assert "trap A9EB" not in r.stdout
    pack4_calls = re.search(r"^    _Pack4\s+(\d+)$", r.stdout, re.MULTILINE)
    assert pack4_calls is not None
    assert int(pack4_calls.group(1)) >= 5
    assert "trap A997" not in r.stdout
    open_res = re.search(r"^    _OpenResFile\s+(\d+)$", r.stdout, re.MULTILINE)
    assert open_res is not None
    assert "trap A807" not in r.stdout
    assert re.search(r"^    _SndNewChannel\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A975" not in r.stdout
    assert re.search(r"^    _TickCount\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A1AD" not in r.stdout
    assert re.search(r"^    _Gestalt\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A06F" not in r.stdout
    assert re.search(r"^    _SlotVInstall\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap AB1D" not in r.stdout
    assert re.search(r"^    _QDExtensions\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A976" not in r.stdout
    assert re.search(r"^    _GetKeys\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A974" not in r.stdout
    assert re.search(r"^    _Button\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A8EC" not in r.stdout
    assert re.search(r"^    _CopyBits\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A88A" not in r.stdout
    assert re.search(r"^    _TextSize\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A889" not in r.stdout
    assert re.search(r"^    _TextMode\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A887" not in r.stdout
    assert re.search(r"^    _TextFont\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A888" not in r.stdout
    assert re.search(r"^    _TextFace\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap AA97" not in r.stdout
    assert re.search(r"^    _PmForeColor\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A893" not in r.stdout
    assert re.search(r"^    _MoveTo\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A884" not in r.stdout
    assert re.search(r"^    _DrawString\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A861" not in r.stdout
    assert re.search(r"^    _Random\s+\d+$", r.stdout, re.MULTILINE) is not None
    assert "trap A892" not in r.stdout
    assert re.search(r"^    _Line\s+\d+$", r.stdout, re.MULTILINE) is not None


def test_sysenvirons_fallback_uses_hfs_volume_chain():
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--patch-memory", "0x28e,2,0xffff,1", "--limit", "200000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "trap A260" not in r.stdout
    assert "trap A207" not in r.stdout
    hfs = re.search(r"^    _HFS_dispatch\s+(\d+)$", r.stdout, re.MULTILINE)
    assert hfs is not None and int(hfs.group(1)) >= 2
    getvol = re.search(r"^    _GetVolInfo\s+(\d+)$", r.stdout, re.MULTILINE)
    assert getvol is not None and int(getvol.group(1)) >= 1


def test_scripted_input_passes_ship_configuration_and_fires(tmp_path):
    # Right arrow + Return opens the ship/configuration screen from the menu.
    # The screen first waits for that Return to be released; a second Return
    # accepts it. The original PREF resource binds fire to space (key 49).
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "4000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "trap A801" not in r.stdout
    dispose = re.search(r"^    _SndDisposeChannel\s+(\d+)$", r.stdout, re.MULTILINE)
    assert dispose is not None and int(dispose.group(1)) >= 1
    assert "trap A805" not in r.stdout
    play = re.search(r"^    _SndPlay\s+(\d+)$", r.stdout, re.MULTILINE)
    assert play is not None and int(play.group(1)) >= 1
    assert "trap A803" not in r.stdout
    command = re.search(r"^    _SndDoCommand\s+(\d+)$", r.stdout, re.MULTILINE)
    assert command is not None and int(command.group(1)) >= 1
    assert "virtual clock: 13 ticks (300000 instructions/tick)" in r.stdout
    assert "vertical-retrace callbacks: 13" in r.stdout
    assert "trap A9EE" not in r.stdout
    pack7 = re.search(r"^    _Pack7\s+(\d+)$", r.stdout, re.MULTILINE)
    assert pack7 is not None and int(pack7.group(1)) >= 1

    # The dumped image starts at CurStackBase, 12,808 bytes below A5. Player
    # shots live in the twenty-entry array indexed from A5-0x25c0 with stride
    # 0x24. At this cap exactly one space-key shot is active: x=246, y=254,
    # owner player 1, projectile type 4 in slot 20. Holding right arrow after
    # firing moves the keyboard-controlled ship from x=228 to x=284 with
    # horizontal velocity 4, giving movement and post-fire state in one trace.
    image = dump.read_bytes()
    assert len(image) == 12808
    ship = 12808 - 0x2D84
    assert int.from_bytes(image[ship + 0x1E:ship + 0x22], "big", signed=True) == 284
    assert int.from_bytes(image[ship + 0x22:ship + 0x26], "big", signed=True) == 468
    assert int.from_bytes(image[ship + 0x36:ship + 0x3A], "big", signed=True) == 4
    assert int.from_bytes(image[ship + 0x3A:ship + 0x3E], "big", signed=True) == 0
    base = 12808 - 0x25C0 + 20 * 0x24
    assert image[base] == 1
    assert int.from_bytes(image[base + 2:base + 6], "big", signed=True) == 246
    assert int.from_bytes(image[base + 6:base + 10], "big", signed=True) == 254
    assert int.from_bytes(image[base + 0x1A:base + 0x1C], "big") == 1
    assert int.from_bytes(image[base + 0x1E:base + 0x20], "big") == 4


def test_scripted_sound_playback_writes_ordered_events_and_wav(tmp_path):
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"
    audio = tmp_path / "gameplay.wav"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "4000000", "--input", script, "--dump-audio", str(audio)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    events = [line for line in r.stdout.splitlines() if line.startswith("  sound ")]
    assert [line.split()[4] for line in events] == [
        "new-channel", "immediate", "new-channel", "immediate", "immediate",
        "dispose-channel", "new-channel", "play", "command",
    ]
    assert "snd=4101" in events[7]
    assert int(events[7].split("samples=")[1]) > 40000
    wav = audio.read_bytes()
    assert wav[:4] == b"RIFF" and wav[8:12] == b"WAVE"
    assert int.from_bytes(wav[4:8], "little") == len(wav) - 8
    assert any(wav[44:])


def test_sound_completion_callbacks_and_busy_channel_reuse(tmp_path):
    # Repeated firing makes the original gameplay sound service run out of
    # available channel slots. In that state it issues flushCmd then quietCmd,
    # disposes and recreates the selected channel, plays the new sound, and
    # queues its completion callback. This is deterministic game evidence;
    # flush-specific behavior is not separable here because the original game
    # always issues quiet immediately afterward.
    base = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u"
    fires = []
    for index in range(8):
        at = 1100 + index * 500
        fires.extend((f"{at}:49d", f"{at + 20}:49u"))
    script = base + "," + ",".join(fires) + ",1115:124d"
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "70000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 233 ticks (300000 instructions/tick)" in r.stdout
    # SoundCommand is eight bytes in the original program: cmd at +0,
    # param1 at +2, param2 at +4. The callback magic is 0x7b and param2
    # carries the application's A5 so the callback can restore its globals.
    assert "cmd=13 param1=123 param2=688128" in r.stdout

    image = dump.read_bytes()
    assert len(image) == 12808
    assert image[12808 - 0x1564] == 1

    events = [line for line in r.stdout.splitlines() if line.startswith("  sound ")]
    assert "sound-completion callbacks: 4" in r.stdout
    assert any("tick 110 callback channel=" in line for line in events)
    assert any("tick 140 callback channel=" in line for line in events)
    assert any("tick 221 callback channel=" in line for line in events)
    assert any("tick 227 callback channel=" in line for line in events)
    assert sum(" play channel=" in line and "snd=4101" in line for line in events) == 2
    assert sum(" play channel=" in line and "snd=4096" in line for line in events) == 3

    flush = next(i for i, line in enumerate(events)
                 if "tick 222 immediate" in line and "cmd=4" in line)
    assert "cmd=3" in events[flush + 1]
    assert "dispose-channel" in events[flush + 2]
    assert "new-channel" in events[flush + 3]
    assert "play channel=" in events[flush + 4] and "snd=4096" in events[flush + 4]
    assert "cmd=13" in events[flush + 5]


def test_scripted_gameplay_wave_timer_expires_and_enemies_advance(tmp_path):
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "30000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 100 ticks (300000 instructions/tick)" in r.stdout
    assert "vertical-retrace callbacks: 99" in r.stdout

    image = dump.read_bytes()
    assert len(image) == 12808

    def long_at_a5_minus(offset):
        pos = 12808 - offset
        return int.from_bytes(image[pos:pos + 4], "big", signed=True)

    def word_at_a5_minus(offset):
        pos = 12808 - offset
        return int.from_bytes(image[pos:pos + 2], "big", signed=True)

    # A5-0x1558 is the initial wave-inhibit timer. It starts at the measured
    # startup tick (3 here) and clears only after TickCount passes start+90.
    # A5-0x155a is the wave number. Enemy records at A5-0x2c3c use stride 0x54;
    # the first active wave has moved far downscreen by tick 100.
    assert long_at_a5_minus(0x1558) == 0
    assert word_at_a5_minus(0x155A) == 1
    enemy_base = 12808 - 0x2C3C
    enemies = []
    for slot in range(5):
        pos = enemy_base + slot * 0x54
        enemies.append((image[pos + 0x20],
                        int.from_bytes(image[pos:pos + 4], "big", signed=True),
                        int.from_bytes(image[pos + 4:pos + 8], "big", signed=True)))
    assert enemies == [(1, 140, 176), (1, 228, 208), (1, 316, 240), (1, 404, 208), (1, 492, 176)]


def test_scripted_collision_destroys_enemy_and_scores(tmp_path):
    # Holding the original space-key fire control produces a vertical stream of
    # player shots. With the ship left at x=228, that stream intersects the
    # second enemy in wave 1. The collision removes that enemy and awards 80.
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d"
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "30000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 100 ticks (300000 instructions/tick)" in r.stdout
    assert "vertical-retrace callbacks: 99" in r.stdout

    image = dump.read_bytes()
    assert len(image) == 12808
    ship = 12808 - 0x2D84
    assert int.from_bytes(image[ship + 0x1E:ship + 0x22], "big", signed=True) == 228
    assert int.from_bytes(image[ship + 0x22:ship + 0x26], "big", signed=True) == 468
    # Player-field +0x16 is the score and +0x1a is the HUD's last displayed
    # score copy. CODE 8 0x0A7C converts +0x16 through NumToString and then
    # copies it into +0x1a after drawing.
    assert int.from_bytes(image[ship + 0x16:ship + 0x1A], "big", signed=True) == 80
    assert int.from_bytes(image[ship + 0x1A:ship + 0x1E], "big", signed=True) == 80

    projectile_base = 12808 - 0x25C0
    shots = []
    for slot in range(15, 21):
        pos = projectile_base + slot * 0x24
        shots.append((slot, image[pos],
                      int.from_bytes(image[pos + 2:pos + 6], "big", signed=True),
                      int.from_bytes(image[pos + 6:pos + 10], "big", signed=True),
                      int.from_bytes(image[pos + 0x1A:pos + 0x1C], "big"),
                      int.from_bytes(image[pos + 0x1E:pos + 0x20], "big")))
    assert shots == [(15, 0, 246, 14, 1, 4), (16, 1, 246, 398, 1, 4),
                     (17, 1, 246, 310, 1, 4), (18, 1, 246, 222, 1, 4),
                     (19, 1, 246, 134, 1, 4), (20, 1, 246, 46, 1, 4)]

    enemy_base = 12808 - 0x2C3C
    enemies = []
    for slot in range(5):
        pos = enemy_base + slot * 0x54
        enemies.append((slot, image[pos + 0x20],
                        int.from_bytes(image[pos:pos + 4], "big", signed=True),
                        int.from_bytes(image[pos + 4:pos + 8], "big", signed=True)))
    assert enemies == [(0, 1, 140, 168), (1, 0, 228, -8),
                       (2, 1, 316, 232), (3, 1, 404, 200),
                       (4, 1, 492, 168)]


def test_scripted_pause_modal_delays_gameplay_and_return_resumes(tmp_path):
    # Tab is the original pause binding. Entering pause starts a modal key loop;
    # because that loop polls GetKeys thousands of times faster than gameplay,
    # the Return that dismisses it must be scheduled far later in the input
    # script. The game then resumes in the same virtual-tick trace.
    script = ("500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,"
              "1150:48d,1160:48u,50000:36d,50010:36u")
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "30000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 100 ticks (300000 instructions/tick)" in r.stdout
    assert "vertical-retrace callbacks: 99" in r.stdout
    getkeys = re.search(r"^    _GetKeys\s+(\d+)$", r.stdout, re.MULTILINE)
    assert getkeys is not None and int(getkeys.group(1)) == 50861
    paint = re.search(r"^    _PaintRect\s+(\d+)$", r.stdout, re.MULTILINE)
    assert paint is not None and int(paint.group(1)) == 11

    image = dump.read_bytes()
    assert len(image) == 12808

    def long_at_a5_minus(offset):
        pos = 12808 - offset
        return int.from_bytes(image[pos:pos + 4], "big", signed=True)

    def word_at_a5_minus(offset):
        pos = 12808 - offset
        return int.from_bytes(image[pos:pos + 2], "big", signed=True)

    assert long_at_a5_minus(0x1558) == 0
    assert word_at_a5_minus(0x155A) == 1
    enemy_base = 12808 - 0x2C3C
    enemies = []
    for slot in range(5):
        pos = enemy_base + slot * 0x54
        enemies.append((image[pos + 0x20],
                        int.from_bytes(image[pos:pos + 4], "big", signed=True),
                        int.from_bytes(image[pos + 4:pos + 8], "big", signed=True)))
    # Unpaused enemies are at y=176/208/240 by this point. The modal pause
    # leaves them exactly 148 pixels behind while preserving their x formation.
    assert enemies == [(1, 140, 28), (1, 228, 60), (1, 316, 92), (1, 404, 60), (1, 492, 28)]


def test_scripted_enemy_collision_costs_one_life_and_updates_hud(tmp_path):
    # Leaving the ship stationary in the first wave's descent path causes a
    # hostile collision before virtual tick 200. Player +0x04 is the lives
    # counter rendered by CODE 8 0x0A7C; +0x06 is its last-displayed HUD copy.
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u"
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "60000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 200 ticks (300000 instructions/tick)" in r.stdout
    assert "vertical-retrace callbacks: 199" in r.stdout

    image = dump.read_bytes()
    assert len(image) == 12808
    ship = 12808 - 0x2D84
    assert int.from_bytes(image[ship + 0x1E:ship + 0x22], "big", signed=True) == 228
    assert int.from_bytes(image[ship + 0x22:ship + 0x26], "big", signed=True) == 468
    assert int.from_bytes(image[ship + 0x04:ship + 0x06], "big", signed=True) == 2
    assert int.from_bytes(image[ship + 0x06:ship + 0x08], "big", signed=True) == 2
    assert int.from_bytes(image[ship + 0x40:ship + 0x42], "big", signed=True) == 52
    assert image[ship + 0x4A] == 1
    assert int.from_bytes(image[ship + 0x70:ship + 0x74], "big", signed=True) == 133

    # Enemy slot 0 is inactive after leaving the playfield; the rest of the
    # formation is still active. The player fields simultaneously show the
    # death/respawn sequence: ship type/animation state is active and +0x70
    # holds the death timestamp used for the post-death protection window.
    enemy_base = 12808 - 0x2C3C
    enemy0 = enemy_base
    assert image[enemy0 + 0x20] == 0
    assert int.from_bytes(image[enemy0:enemy0 + 4], "big", signed=True) == 256
    assert int.from_bytes(image[enemy0 + 4:enemy0 + 8], "big", signed=True) == 538
    active = [image[enemy_base + slot * 0x54 + 0x20] for slot in range(1, 8)]
    assert active == [1, 1, 1, 1, 1, 1, 1]


def test_scripted_escape_returns_to_menu_and_restart_resets_gameplay(tmp_path):
    # Escape leaves gameplay and shows the cursor. The same menu/ship-selection
    # input path then starts a second session: HideCursor fires a second time,
    # score/lives are reset, and the new wave-inhibit timer is only 84 ticks
    # into its 90-tick initial delay at virtual tick 100.
    script = ("500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,"
              "1100:53d,1110:53u,5000:124d,5010:124u,5100:36d,5110:36u,"
              "5200:36d,5210:36u")
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "30000000", "--input", script, "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 100 ticks (300000 instructions/tick)" in r.stdout
    assert "vertical-retrace callbacks: 99" in r.stdout
    hide = re.search(r"^    _HideCursor\s+(\d+)$", r.stdout, re.MULTILINE)
    show = re.search(r"^    _ShowCursor\s+(\d+)$", r.stdout, re.MULTILINE)
    assert hide is not None and int(hide.group(1)) == 2
    assert show is not None and int(show.group(1)) == 1

    image = dump.read_bytes()
    assert len(image) == 12808

    def long_at_a5_minus(offset):
        pos = 12808 - offset
        return int.from_bytes(image[pos:pos + 4], "big", signed=True)

    def word_at_a5_minus(offset):
        pos = 12808 - offset
        return int.from_bytes(image[pos:pos + 2], "big", signed=True)

    ship = 12808 - 0x2D84
    assert int.from_bytes(image[ship + 0x1E:ship + 0x22], "big", signed=True) == 228
    assert int.from_bytes(image[ship + 0x22:ship + 0x26], "big", signed=True) == 468
    assert int.from_bytes(image[ship + 0x04:ship + 0x06], "big", signed=True) == 3
    assert int.from_bytes(image[ship + 0x06:ship + 0x08], "big", signed=True) == 3
    assert int.from_bytes(image[ship + 0x16:ship + 0x1A], "big", signed=True) == 0
    assert long_at_a5_minus(0x1558) == 17
    assert word_at_a5_minus(0x155A) == 0
    assert long_at_a5_minus(0x136C) == 99

    enemy_base = 12808 - 0x2C3C
    enemies = []
    for slot in range(5):
        pos = enemy_base + slot * 0x54
        enemies.append((image[pos + 0x20],
                        int.from_bytes(image[pos:pos + 4], "big", signed=True),
                        int.from_bytes(image[pos + 4:pos + 8], "big", signed=True)))
    assert enemies == [(1, 140, -132), (1, 228, -100), (1, 316, -68),
                       (1, 404, -100), (1, 492, -132)]


def test_seeded_final_life_loss_exits_gameplay_to_menu(tmp_path):
    # Seed the lives counter to one after game start; the subsequent hostile
    # collision and all mode transitions are original game code. This isolates
    # the final-life/game-over exit rather than requiring a long survival script.
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u"
    dump = tmp_path / "a5.bin"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "60000000", "--input", script,
                        "--patch-memory", "a5280,2,1,6000000",
                        "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert "virtual clock: 200 ticks (300000 instructions/tick)" in r.stdout
    hide = re.search(r"^    _HideCursor\s+(\d+)$", r.stdout, re.MULTILINE)
    show = re.search(r"^    _ShowCursor\s+(\d+)$", r.stdout, re.MULTILINE)
    assert hide is not None and int(hide.group(1)) == 1
    assert show is not None and int(show.group(1)) == 1

    image = dump.read_bytes()
    assert len(image) == 12808
    ship = 12808 - 0x2D84
    assert int.from_bytes(image[ship + 0x04:ship + 0x06], "big", signed=True) == 0
    assert int.from_bytes(image[ship + 0x06:ship + 0x08], "big", signed=True) == 0
    assert int.from_bytes(image[ship + 0x70:ship + 0x74], "big", signed=True) == 133

    # Gameplay stopped at the death tick and the main keyboard/mode loop is back
    # in menu state 1; the gameplay clock cache no longer advances to tick 199.
    assert image[12808 - 0x2C96] == 1
    assert int.from_bytes(image[12808 - 0x136C:12808 - 0x1368], "big", signed=True) == 133


def test_input_latency_trace_measures_keydown_to_player_velocity(tmp_path):
    # Input events are applied at GetKeys poll boundaries. The tracer correlates
    # the right-arrow key-down event with the first player horizontal-velocity
    # transition, giving an exact instruction/tick latency measurement. The
    # transition crosses a virtual-tick boundary but remains in the same
    # software-loop frame.
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,2000:124d"
    env = dict(os.environ)
    env["LIFT_INPUT_DEBUG"] = "1"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "30000000", "--input", script,
                        "--watch-memory", "a52b2,4",
                        "--dump-a5", str(tmp_path / "a5.bin")],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    key = re.search(r"\[input\] poll 2000 instruction (\d+) tick (\d+) frame (\d+) key 124 down", r.stderr)
    vel = re.search(r"\[watch\] a52b2 instruction (\d+) tick (\d+) frame (\d+) value 00000000 -> 00000004", r.stderr)
    assert key and vel
    assert int(vel.group(1)) - int(key.group(1)) == 28328
    assert key.group(2) == "93"
    assert vel.group(2) == "94"
    assert vel.group(3) == key.group(3) == "1066"
    assert "  main loop iterations: 1122\n" in r.stdout
    assert "  virtual clock: 100 ticks (300000 instructions/tick)\n" in r.stdout


def test_explicit_frame_pacing_caps_main_loop_without_changing_state(tmp_path):
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"

    def run(paced):
        dump = tmp_path / ("paced.bin" if paced else "unpaced.bin")
        command = [sys.executable, str(ROOT / "scripts/lifted_run.py"),
                   "--limit", "4000000", "--input", script, "--dump-a5", str(dump)]
        if paced:
            command += ["--pace-frames", "60"]
        start = time.monotonic()
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=600)
        return result, dump.read_bytes(), time.monotonic() - start

    unpaced, unpaced_image, _ = run(False)
    paced, paced_image, paced_elapsed = run(True)
    assert unpaced.returncode in (0, 3, 4), unpaced.stdout + unpaced.stderr
    assert paced.returncode in (0, 3, 4), paced.stdout + paced.stderr

    frame_line = re.search(r"^  main loop iterations: (\d+)$", paced.stdout, re.MULTILINE)
    assert frame_line is not None
    frames = int(frame_line.group(1))
    assert frames == 195
    assert f"  frame pacing: 60 Hz cap, {frames} frames," in paced.stdout
    assert "deadline waits" in paced.stdout
    assert "late arrivals" in paced.stdout

    assert paced_elapsed >= (frames - 1) / 60.0 * 0.80
    assert paced_image == unpaced_image


def test_interactive_sdl_mouse_click_reaches_ship_selection(tmp_path):
    # Systemless independently showed that clicking the first toolbar topic
    # enters ship selection. In the machine-lifted host the same click must
    # travel through real SDL mouse events, not direct script mutation.
    script = "500:mouse:20:465,500:buttond,510:buttonu"
    raw = tmp_path / "mouse-screen.indexes"
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--limit", "2500000", "--input", script,
                        "--pace-frames", "240", "--dump-screen", str(raw)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    summary = re.search(
        r"^  interactive host: (\d+) video frames, (\d+) key events, (\d+) mouse events, (\d+) sounds queued$",
        r.stdout, re.MULTILINE,
    )
    assert summary is not None, r.stdout + r.stderr
    assert int(summary.group(3)) >= 3
    palette = lifted_capture.load_clut129(ROOT / "assets/mac/Operation Intercept.rsrc")
    actual = bytearray()
    for index in raw.read_bytes():
        actual.extend(palette[index])
    with Image.open(ROOT / "docs/current-scene-references/shipselection.png") as reference:
        assert bytes(actual) == reference.convert("RGB").tobytes()


def test_interactive_sdl_mouse_selects_additional_toolbar_topics(tmp_path):
    # The original hit-test loop lays out eight 31x22 toolbar rectangles at
    # vertical 456..477 and horizontal 7+34*n. This sequence uses four later
    # topics: overview, settings, key definitions, then high scores. Their
    # dispatch-table effects are visible in the original mode byte at A5-0x2c96.
    script = (
        "500:mouse:88:465,500:buttond,510:buttonu,"
        "1000:mouse:122:465,1000:buttond,1010:buttonu,"
        "1500:mouse:156:465,1500:buttond,1510:buttonu,"
        "2000:mouse:224:465,2000:buttond,2010:buttonu"
    )
    raw = tmp_path / "mouse-highscores.indexes"
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--limit", "450000", "--input", script,
                        "--pace-frames", "1000", "--watch-memory", "a536a,1",
                        "--dump-screen", str(raw)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr

    transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert transitions[-5:] == [("00", "01"), ("01", "03"), ("03", "04"), ("04", "05"), ("05", "02")]

    summary = re.search(
        r"^  interactive host: (\d+) video frames, (\d+) key events, (\d+) mouse events, (\d+) sounds queued$",
        r.stdout, re.MULTILINE,
    )
    assert summary is not None, r.stdout + r.stderr
    assert int(summary.group(3)) >= 12

    palette = lifted_capture.load_clut129(ROOT / "assets/mac/Operation Intercept.rsrc")
    actual = bytearray()
    for index in raw.read_bytes():
        actual.extend(palette[index])
    with Image.open(ROOT / "docs/current-scene-references/highscores.png") as reference:
        assert bytes(actual) == reference.convert("RGB").tobytes()


def test_interactive_sdl_mouse_toolbar_rectangle_edges(tmp_path):
    # Topic 2's original rectangle is horizontal 75..105 inclusive and
    # vertical 456..477 inclusive. PtInRect is top/left-inclusive and
    # bottom/right-exclusive, so x=106 and y=478 are outside.
    cases = (
        (75, 456, True),   # top-left inclusive corner
        (105, 477, True),  # bottom-right inclusive interior corner
        (74, 465, False),
        (106, 465, False),
        (88, 455, False),
        (88, 478, False),
    )
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    for x, y, expected in cases:
        script = f"500:mouse:{x}:{y},500:buttond,510:buttonu"
        r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                            "--interactive", "--timebase", "instructions", "--limit", "450000", "--input", script,
                            "--pace-frames", "1000", "--watch-memory", "a536a,1"],
                           cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
        assert r.returncode in (0, 3, 4), (x, y, r.stdout + r.stderr)
        transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
        assert (("01", "03") in transitions) is expected, (x, y, expected, transitions)


def test_interactive_sdl_mouse_topic1_is_deliberate_noop(tmp_path):
    # Topic 1 hit-tests correctly but its dispatch-table entry is a no-op for
    # the mode byte. A long enough hold lets the original scan detect it;
    # the internal topic state at A5-0x1346 proves the click was processed.
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    script = "500:mouse:54:465,500:buttond,600:buttonu"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--limit", "600000", "--input", script,
                        "--pace-frames", "1000", "--watch-memory", "a536a,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    mode_transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    # Mode byte must stay at 1 after the initial boot transition.
    assert mode_transitions == [("00", "01")]

    # Now prove the click was actually processed by watching the internal
    # topic state. It must transition from 7 (initial) to 1 (topic 1).
    r2 = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                         "--interactive", "--timebase", "instructions", "--limit", "600000", "--input", script,
                         "--pace-frames", "1000", "--watch-memory", "a6cba,2"],
                        cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r2.returncode in (0, 3, 4), r2.stdout + r2.stderr
    topic_transitions = re.findall(r"\[watch\] a6cba instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r2.stderr)
    assert ("0007", "0001") in topic_transitions


def test_interactive_sdl_mouse_topic7_returns_to_mode1(tmp_path):
    # Topic 7 writes mode 1 in the dispatch table. From overview (mode 3)
    # it must return the game to mode 1. Use a long enough hold for the scan.
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    script = (
        "500:mouse:88:465,500:buttond,510:buttonu,"
        "1000:mouse:258:465,1000:buttond,1100:buttonu"
    )
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--limit", "600000", "--input", script,
                        "--pace-frames", "1000", "--watch-memory", "a536a,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert transitions == [("00", "01"), ("01", "03"), ("03", "01")]


def test_interactive_sdl_mouse_key_redefinition_persists_preferences(tmp_path):
    # Topic 5 calls the original key-capture routine. That routine scans the
    # 128-key Macintosh map through repeated GetKeys calls, collects seven
    # distinct keycodes, and waits for Return before copying them into PREF.
    # Holds are deliberately longer than one full scan pass; short taps are
    # not evidence of a host defect because the original scan can miss them.
    key_events = []
    for index, keycode in enumerate(range(7)):
        base = 600 + index * 300
        key_events.extend((f"{base}:{keycode}d", f"{base + 200}:{keycode}u"))
    script = (
        "500:mouse:190:465,500:buttond,510:buttonu,"
        + ",".join(key_events)
        + ",3000:36d,3100:36u,4000:55d,4010:12d,4020:12u,4030:55u"
    )
    rsrc = tmp_path / "key-redefinition.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "2000000",
                        "--rsrc", str(rsrc), "--input", script],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "the game called _ExitToShell" in r.stdout

    summary = re.search(
        r"^  interactive host: (\d+) video frames, (\d+) key events, (\d+) mouse events, (\d+) sounds queued$",
        r.stdout, re.MULTILINE,
    )
    assert summary is not None, r.stdout + r.stderr
    assert int(summary.group(2)) >= 18
    assert int(summary.group(3)) >= 3
    changed = re.search(r"^    _ChangedResource\s+(\d+)$", r.stdout, re.MULTILINE)
    written = re.search(r"^    _WriteResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert changed is not None and int(changed.group(1)) == 1
    assert written is not None and int(written.group(1)) == 1

    # The first six preference bytes are unchanged from the shipped resource.
    # The seven original key slots at offsets 6, 8, ..., 18 are now keycodes 0..6.
    assert _resource_payload(rsrc, b"PREF") == bytes.fromhex(
        "0001000100040000000100020003000400050006"
    )


def test_interactive_sdl_mouse_key_redefinition_rejects_duplicate_keys(tmp_path):
    # The original capture loop keeps a 256-entry used-key table. When a key
    # repeats, it restarts the scan for the same slot instead of advancing.
    # Feed 0,1,0,2,3,4,5,7: the second zero must be ignored and the final
    # seventh binding must be keycode 7 rather than a shifted keycode 6.
    key_sequence = (0, 1, 0, 2, 3, 4, 5, 7)
    key_events = []
    for index, keycode in enumerate(key_sequence):
        base = 600 + index * 300
        key_events.extend((f"{base}:{keycode}d", f"{base + 200}:{keycode}u"))
    script = (
        "500:mouse:190:465,500:buttond,510:buttonu,"
        + ",".join(key_events)
        + ",3300:36d,3400:36u,4300:55d,4310:12d,4320:12u,4330:55u"
    )
    rsrc = tmp_path / "key-duplicates.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "2000000",
                        "--rsrc", str(rsrc), "--input", script,
                        "--watch-memory", "a536a,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode == 0, r.stdout + r.stderr
    transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert transitions[-3:] == [("00", "01"), ("01", "06"), ("06", "01")]

    summary = re.search(
        r"^  interactive host: (\d+) video frames, (\d+) key events, (\d+) mouse events, (\d+) sounds queued$",
        r.stdout, re.MULTILINE,
    )
    assert summary is not None, r.stdout + r.stderr
    assert int(summary.group(2)) >= 20

    assert _resource_payload(rsrc, b"PREF") == bytes.fromhex(
        "0001000100040000000100020003000400050007"
    )


def test_interactive_sdl_mouse_key_definitions_screen_is_not_mouse_aware(tmp_path):
    # Negative closure: the key-definition screens are keyboard-only in the
    # original design. The main frame loop func_seg8_0x3694 dispatches the
    # mouse hit-tests only for mode 4 (settings); modes 5/6 (key definitions
    # and key capture) have no hit-test call, and the capture routine
    # func_seg4_0x3E02 scans only the KeyMap. End-to-end evidence: enter key
    # definitions via toolbar topic 4, then click a grid of interior points
    # away from the toolbar strip (y 456-477). The mode byte must show only
    # the entry transition into mode 5 and nothing afterwards, and the
    # settings-dirty flag at A5-0x139c must never be set by those clicks.
    clicks = []
    poll = 3000
    for x in (100, 250, 400, 520):
        for y in (100, 200, 300, 400):
            clicks.append(f"{poll}:mouse:{x}:{y},{poll}:buttond,{poll + 120}:buttonu")
            poll += 250
    script = (
        "500:mouse:156:465,500:buttond,600:buttonu,"
        + ",".join(clicks)
    )
    rsrc = tmp_path / "keydef-mouse.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "9000000",
                        "--rsrc", str(rsrc), "--input", script,
                        "--watch-memory", "a536a,1", "--watch-memory", "a6c64,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    mode_transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert mode_transitions == [("00", "01"), ("01", "05")], r.stderr[-2000:]
    dirty = re.findall(r"\[watch\] a6c64 ", r.stderr)
    assert dirty == [], r.stderr[-2000:]


def test_interactive_sdl_mouse_topic7_returns_from_highscores(tmp_path):
    # Topic 7 must dispatch back to mode 1 from high-scores mode 2 just as it
    # does from overview mode 3. An earlier probe appeared to show topic-7
    # clicks not dispatching from high scores even with long holds; that
    # negative was a probe artifact (clicks before the mode-2 screen loop
    # became active, or the since-repaired SDL coordinate truncation). The
    # regression enters high scores via toolbar topic 6, waits until the
    # screen loop is active, clicks topic 7, and then clicks topic 2 as a
    # liveness check: the mode byte must walk exactly
    # 00 -> 01 -> 02 -> 01 -> 03.
    script = (
        "500:mouse:224:465,500:buttond,600:buttonu,"
        "4000:mouse:258:465,4000:buttond,4400:buttonu,"
        "6000:mouse:88:465,6000:buttond,6400:buttonu"
    )
    rsrc = tmp_path / "topic7-highscores.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "4000000",
                        "--rsrc", str(rsrc), "--input", script,
                        "--watch-memory", "a536a,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert transitions == [
        ("00", "01"),
        ("01", "02"),
        ("02", "01"),
        ("01", "03"),
    ], r.stderr[-2000:]


def test_interactive_sdl_mouse_ship_selection_arrows_are_player_gated(tmp_path):
    # The ship-selection screen (toolbar topic 0) is the modal loop
    # func_seg5_0x3FE6. Its mouse hit-test covers two arrow rectangles that
    # decrement/increment a per-player counter clamped 1..3 and redraw the
    # selection labels. Rectangle derivation from the window port rect
    # (0,0,480,568): x 205-221; decrement y 211-227, increment y 239-255 for
    # the single-player-count layout.
    #
    # Crucially the mouse path is guarded by ORIGINAL player-index logic:
    # the loop variable d7 is 2 whenever the game-mode word at A5-0x2d28 is
    # not 1, while the player count at A5-0x2c98 stays 1 in the default
    # toolbar-entered state, so the guard `d7 > count` skips mouse clicks
    # entirely. The keyboard arrow path uses the other index d6 (=1) and
    # works unpatched. This is original multiplayer shared-input behavior,
    # not a host defect: keyboard arrows are pixel-proven to redraw in the
    # default state.
    #
    # The regression forces the mode word to 1 with --patch-memory (a
    # documented force-state probe of original code) so d7 becomes a valid
    # player, then clicks the increment arrow center. Four concurrent runs:
    #   patched base          - patched, no clicks
    #   patched increment     - patched, click (213,247)
    #   unpatched base        - no patch, no clicks
    #   unpatched increment   - no patch, click (213,247)
    # The patched increment must differ from patched base only inside the
    # label redraw region (x 164-375, y 200-264); the unpatched increment
    # must be byte-identical to the unpatched base.
    import concurrent.futures

    def run(name, script, patched):
        raw = tmp_path / f"ship-{name}.indexes"
        cmd = [sys.executable, str(ROOT / "scripts/lifted_run.py"),
               "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "3000000",
               "--input", script, "--dump-screen", str(raw)]
        if patched:
            cmd += ["--patch-memory", "a52d8,2,1,250000"]
        env = dict(os.environ)
        env["SDL_VIDEODRIVER"] = "dummy"
        env["SDL_AUDIODRIVER"] = "dummy"
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                           timeout=600, env=env)
        assert r.returncode in (0, 3, 4), name + r.stdout + r.stderr
        return name, raw.read_bytes()

    enter = "500:mouse:20:465,500:buttond,600:buttonu"
    click = ",4000:mouse:213:247,4000:buttond,4150:buttonu"
    jobs = {
        "patched-base": (enter, True),
        "patched-inc": (enter + click, True),
        "unpatched-base": (enter, False),
        "unpatched-inc": (enter + click, False),
    }
    frames = {}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        futures = [pool.submit(run, name, script, patched)
                   for name, (script, patched) in jobs.items()]
        for future in concurrent.futures.as_completed(futures):
            name, data = future.result()
            frames[name] = data

    base = frames["patched-base"]
    inc = frames["patched-inc"]
    assert len(base) == len(inc)
    width = 640
    diffs = [(i % width, i // width) for i in range(len(base)) if base[i] != inc[i]]
    assert len(diffs) > 500, len(diffs)
    assert all(164 <= x <= 375 and 200 <= y <= 264 for x, y in diffs), (
        min(x for x, _ in diffs), max(x for x, _ in diffs),
        min(y for _, y in diffs), max(y for _, y in diffs))

    # Guard evidence: without the forced mode word the very same click is
    # skipped by original code and the frame is byte-identical.
    assert frames["unpatched-inc"] == frames["unpatched-base"]


def test_interactive_sdl_mouse_settings_toggle_sets_dirty_flag(tmp_path):
    # The settings screen runs a second original hit-test, func_seg5_0x0C1C /
    # func_jt071, every frame in mode 4 alongside the four-item loop. It
    # hit-tests five control rectangles with manual compares against the
    # GetMouse point. The two small left-column toggles are x 119-157,
    # y 118-137 (func_seg5_0x0EA0) and y 172-191 (func_seg5_0x0E5E). Every
    # control action sets the settings-dirty flag byte at A5-0x139c (0xA6C64)
    # to 1; the only other writer is the key-capture routine, and the flag is
    # what func_seg5_0x23C8 tests when deciding to rewrite preferences.
    # Clicks: an outside point first (must not set the flag), then both
    # toggle centers. The flag must transition 00 -> 01 exactly once, in the
    # frame window of the first toggle click (polls are ~10 per frame, so the
    # poll-5000 click lands near frame 501; the poll-4000 outside click near
    # frame 401 must produce nothing).
    script = (
        "500:mouse:122:465,500:buttond,600:buttonu,"
        "4000:mouse:300:300,4000:buttond,4150:buttonu,"
        "5000:mouse:138:127,5000:buttond,5150:buttonu,"
        "6000:mouse:138:181,6000:buttond,6150:buttonu"
    )
    rsrc = tmp_path / "settings-toggle.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "4000000",
                        "--rsrc", str(rsrc), "--input", script,
                        "--watch-memory", "a6c64,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    hits = re.findall(
        r"\[watch\] a6c64 instruction \d+ tick \d+ frame (\d+) value ([0-9a-f]+) -> ([0-9a-f]+)",
        r.stderr,
    )
    assert len(hits) == 1, r.stderr[-2000:]
    frame, old, new = hits[0]
    assert (old, new) == ("00", "01")
    assert 470 <= int(frame) <= 560, hits


def test_interactive_sdl_mouse_settings_hit_test_selects_items(tmp_path):
    # Settings mode (toolbar topic 3, mode 4) runs the original four-item
    # hit-test loop func_seg5_0x362C / func_jt059 every frame. The hit
    # rectangles are 56x19, stacked 23 apart, derived from the window port
    # rect (0,0,480,568): x 434..490, item tops 277/300/323/346. Clicking an
    # item writes its index to the word at A5-0x1364; clicking outside must
    # not. The click sequence item2, item4, item1, item3 must therefore walk
    # the control word 1 -> 2 -> 4 -> 1 -> 3 (the initial 0 -> 1 is the
    # startup default). Clicks use center x=462 and item center ys
    # 309/355/286/332, delayed well past the mode-4 transition because the
    # hit-test only runs once the settings screen loop is active.
    script = (
        "500:mouse:122:465,500:buttond,600:buttonu,"
        "4000:mouse:462:309,4000:buttond,4150:buttonu,"
        "5000:mouse:462:355,5000:buttond,5150:buttonu,"
        "6000:mouse:462:286,6000:buttond,6150:buttonu,"
        "7000:mouse:462:332,7000:buttond,7150:buttonu,"
        "8000:mouse:200:332,8000:buttond,8150:buttonu"
    )
    rsrc = tmp_path / "settings-items.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "5000000",
                        "--rsrc", str(rsrc), "--input", script,
                        "--watch-memory", "a6c9c,2"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    transitions = re.findall(r"\[watch\] a6c9c instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert transitions == [
        ("0000", "0001"),
        ("0001", "0002"),
        ("0002", "0004"),
        ("0004", "0001"),
        ("0001", "0003"),
    ], r.stderr[-2000:]


def test_interactive_sdl_mouse_key_redefinition_nonalphabetic_keys(tmp_path):
    # Non-alphabetic keycodes (arrows, Return, Space, Escape) must work in
    # the original capture loop just like alphabetic ones. The scan is
    # generic across all 128 keycodes.
    key_sequence = (123, 124, 125, 126, 36, 49, 53)
    key_events = []
    for index, keycode in enumerate(key_sequence):
        base = 600 + index * 300
        key_events.extend((f"{base}:{keycode}d", f"{base + 200}:{keycode}u"))
    script = (
        "500:mouse:190:465,500:buttond,510:buttonu,"
        + ",".join(key_events)
        + ",3000:36d,3100:36u,4000:55d,4010:12d,4020:12u,4030:55u"
    )
    rsrc = tmp_path / "key-nonalpha.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "2000000",
                        "--rsrc", str(rsrc), "--input", script],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode == 0, r.stdout + r.stderr
    assert _resource_payload(rsrc, b"PREF") == bytes.fromhex(
        "000100010004007b007c007d007e002400310035"
    )


def test_interactive_sdl_mouse_key_redefinition_escape_cancels_write(tmp_path):
    key_events = []
    for index, keycode in enumerate(range(7)):
        base = 600 + index * 300
        key_events.extend((f"{base}:{keycode}d", f"{base + 200}:{keycode}u"))
    script = (
        "500:mouse:190:465,500:buttond,510:buttonu,"
        + ",".join(key_events)
        + ",3000:53d,3100:53u,4000:55d,4010:12d,4020:12u,4030:55u"
    )
    rsrc = tmp_path / "key-cancel.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--pace-frames", "1000", "--limit", "2000000",
                        "--rsrc", str(rsrc), "--input", script,
                        "--watch-memory", "a536a,1"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode == 0, r.stdout + r.stderr
    transitions = re.findall(r"\[watch\] a536a instruction \d+ tick \d+ frame \d+ value ([0-9a-f]+) -> ([0-9a-f]+)", r.stderr)
    assert transitions[-3:] == [("00", "01"), ("01", "06"), ("06", "01")]
    assert not re.search(r"^    _ChangedResource\s+[1-9]", r.stdout, re.MULTILINE)
    assert not re.search(r"^    _WriteResource\s+[1-9]", r.stdout, re.MULTILINE)
    assert _resource_payload(rsrc, b"PREF") == _resource_payload(
        ROOT / "assets/mac/Operation Intercept.rsrc", b"PREF"
    )


def test_interactive_sdl_runtime_boots_to_fire_with_video_input_and_audio(tmp_path):
    # In interactive mode the deterministic input script is deliberately not
    # applied to the emulated KeyMap directly. Each key edge is translated into
    # an SDL keyboard event at the same GetKeys poll boundary, so reaching the
    # fired-shot state proves the real SDL event/state input path as well as
    # the video and audio delivery seams under SDL's dummy drivers.
    script = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"
    dump = tmp_path / "interactive-a5.bin"
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--interactive", "--timebase", "instructions", "--limit", "4000000", "--input", script,
                        "--pace-frames", "60", "--dump-a5", str(dump)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr

    summary = re.search(
        r"^  interactive host: (\d+) video frames, (\d+) key events, (\d+) mouse events, (\d+) sounds queued$",
        r.stdout, re.MULTILINE,
    )
    assert summary is not None, r.stdout + r.stderr
    video_frames, key_events, mouse_events, sounds_queued = map(int, summary.groups())
    assert video_frames >= 100
    assert key_events >= 9
    assert mouse_events >= 0
    assert sounds_queued >= 1

    image = dump.read_bytes()
    assert len(image) == 12808
    ship = 12808 - 0x2D84
    assert int.from_bytes(image[ship + 0x1E:ship + 0x22], "big", signed=True) == 284
    assert int.from_bytes(image[ship + 0x22:ship + 0x26], "big", signed=True) == 468
    assert int.from_bytes(image[ship + 0x36:ship + 0x3A], "big", signed=True) == 4
    assert int.from_bytes(image[ship + 0x3A:ship + 0x3E], "big", signed=True) == 0
    base = 12808 - 0x25C0 + 20 * 0x24
    assert image[base] == 1
    assert int.from_bytes(image[base + 2:base + 6], "big", signed=True) == 246
    assert int.from_bytes(image[base + 6:base + 10], "big", signed=True) == 254
    assert int.from_bytes(image[base + 0x1A:base + 0x1C], "big") == 1
    assert int.from_bytes(image[base + 0x1E:base + 0x20], "big") == 4


def _resource_payload(path, resource_type, resource_id=128):
    data = path.read_bytes()
    be16 = lambda off: int.from_bytes(data[off:off + 2], "big")
    be32 = lambda off: int.from_bytes(data[off:off + 4], "big")
    data_off, map_off = be32(0), be32(4)
    types = map_off + be16(map_off + 24)
    for index in range(be16(types) + 1):
        entry = types + 2 + 8 * index
        if data[entry:entry + 4] != resource_type:
            continue
        refs = types + be16(entry + 6)
        for ref_index in range(be16(entry + 4) + 1):
            ref = refs + 12 * ref_index
            if int.from_bytes(data[ref:ref + 2], "big", signed=True) == resource_id:
                pos = data_off + (be32(ref + 4) & 0xFFFFFF)
                size = be32(pos)
                return data[pos + 4:pos + 4 + size]
    raise AssertionError(f"{resource_type!r} {resource_id} not found")


def _resource_copy_without_types(dst, hidden_types):
    data = bytearray((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    be16 = lambda off: int.from_bytes(data[off:off + 2], "big")
    be32 = lambda off: int.from_bytes(data[off:off + 4], "big")
    map_off = be32(4)
    types = map_off + be16(map_off + 24)
    for index in range(be16(types) + 1):
        entry = types + 2 + 8 * index
        if bytes(data[entry:entry + 4]).decode("latin1") in hidden_types:
            data[entry:entry + 4] = b"XHDN"
    dst.write_bytes(data)


def test_missing_persistent_resources_use_original_add_resource_path(tmp_path):
    # Hide the three persistent resources in a disposable copy. The original
    # startup loaders should allocate replacement PREF/HIGH/STaT handles and
    # install them through UseResFile + AddResource rather than stopping at
    # unimplemented persistence traps.
    rsrc = tmp_path / "hidden.rsrc"
    _resource_copy_without_types(rsrc, {"PREF", "HIGH", "STaT"})
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "1000000", "--rsrc", str(rsrc)],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    use = re.search(r"^    _UseResFile\s+(\d+)$", r.stdout, re.MULTILINE)
    add = re.search(r"^    _AddResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert use is not None and int(use.group(1)) == 3
    assert add is not None and int(add.group(1)) == 3
    param = re.search(r"^    _ParamText\s+(\d+)$", r.stdout, re.MULTILINE)
    alert = re.search(r"^    _Alert\s+(\d+)$", r.stdout, re.MULTILINE)
    assert (int(param.group(1)) if param else 0) == 0
    assert (int(alert.group(1)) if alert else 0) == 0


def test_missing_preference_resource_is_written_into_rebuilt_fork(tmp_path):
    # Hide the persistent resources, then use the original Command-Q shutdown
    # path with only the preference-dirty byte seeded. The replacement PREF
    # contents are initialized by original startup code; the host persistence
    # seam must make room for that genuinely new resource in the fork.
    rsrc = tmp_path / "hidden-mutable.rsrc"
    _resource_copy_without_types(rsrc, {"PREF", "HIGH", "STaT"})
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    script = "500:55d,510:12d,520:12u,530:55u"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "2000000", "--rsrc", str(rsrc), "--input", script,
                        "--patch-memory", "a6c64,1,1,300000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "the game called _ExitToShell" in r.stdout
    written = re.search(r"^    _WriteResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert written is not None and int(written.group(1)) == 1
    persisted = _resource_payload(rsrc, b"PREF")
    assert len(persisted) == 20
    # These are the defaults initialized by original CODE 5/JT041, not the
    # player-customized bytes in the shipped PREF resource.
    assert persisted == bytes.fromhex("000100010000007e007d007b007c00370035000c")
    # Rebuilding for the added resource must preserve the rest of the fork's
    # resource payloads, including resources hidden behind the test type rename.
    assert _resource_payload(rsrc, b"PIC4") == _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"PIC4")
    assert _resource_payload(rsrc, b"PICT") == _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"PICT")

    # A second process can parse the rebuilt map. PREF is now present, so only
    # the still-hidden HIGH and STaT resources use the original AddResource path.
    r2 = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                         "--limit", "1000000", "--rsrc", str(rsrc)],
                        cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r2.returncode in (0, 3, 4), r2.stdout + r2.stderr
    add = re.search(r"^    _AddResource\s+(\d+)$", r2.stdout, re.MULTILINE)
    assert add is not None and int(add.group(1)) == 2


def test_command_q_shutdown_reaches_exit_to_shell():
    # Command-Q is the original quit shortcut. It enters the shutdown chain
    # rather than merely returning to the menu.
    script = "500:55d,510:12d,520:12u,530:55u"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "2000000", "--input", script],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "the game called _ExitToShell" in r.stdout


def test_changed_preference_is_written_and_reloaded_across_processes(tmp_path):
    # Seed one preference byte and the original preference-dirty flag before
    # Command-Q. The shutdown path itself is original code; the patches only
    # create deterministic input state for that path.
    rsrc = tmp_path / "mutable.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    script = "500:55d,510:12d,520:12u,530:55u"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "2000000", "--rsrc", str(rsrc), "--input", script,
                        "--patch-memory", "a6c64,1,1,300000",
                        "--patch-memory", "1d5420,1,2,300000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "the game called _ExitToShell" in r.stdout
    changed = re.search(r"^    _ChangedResource\s+(\d+)$", r.stdout, re.MULTILINE)
    written = re.search(r"^    _WriteResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert changed is not None and int(changed.group(1)) == 1
    assert written is not None and int(written.group(1)) == 1

    original = bytearray(_resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"PREF"))
    expected = bytearray(original)
    expected[0] = 2
    assert _resource_payload(rsrc, b"PREF") == bytes(expected)

    # A second process must load the changed byte back from the resource fork.
    # With Sounds.rsrc present the deterministic heap layout places PREF 128's
    # first byte at 0x1d5420; the peek seam only observes memory.
    r2 = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                         "--limit", "110000", "--rsrc", str(rsrc),
                         "--peek-memory", "1d5420,1,100000"],
                        cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r2.returncode in (0, 3, 4), r2.stdout + r2.stderr
    assert "[peek] 1d5420 instruction 100000" in r2.stderr
    assert "value 02" in r2.stderr


def test_game_over_statistics_are_written_to_resource_fork(tmp_path):
    # Lose the seeded final life, return to the menu, then use the original
    # Command-Q shutdown path. Unlike the escape shortcut, final-life game over
    # runs the original statistics-update routine before shutdown.
    rsrc = tmp_path / "stats.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    script = ("500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,"
              "50000:55d,50010:12d,50020:12u,50030:55u")
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "70000000", "--rsrc", str(rsrc), "--input", script,
                        "--patch-memory", "a5280,2,1,6000000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "the game called _ExitToShell" in r.stdout
    changed = re.search(r"^    _ChangedResource\s+(\d+)$", r.stdout, re.MULTILINE)
    written = re.search(r"^    _WriteResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert changed is not None and int(changed.group(1)) == 1
    assert written is not None and int(written.group(1)) == 1

    original = _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"STaT")
    persisted = _resource_payload(rsrc, b"STaT")
    assert len(persisted) == len(original) == 750

    def longs(data, base, count=8):
        return [int.from_bytes(data[base + i * 4:base + i * 4 + 4], "big", signed=True)
                for i in range(count)]

    # JT060 inserts the finished game at the front of each rolling thirty-entry
    # statistics table and shifts the previous entries down one position.
    assert longs(original, 0x000) == [2560, 4580, 6900, 4480, 1920, 4320, 8840, 320]
    assert longs(persisted, 0x000) == [4580, 6900, 4480, 1920, 4320, 8840, 320, 5120]
    assert longs(persisted, 0x078) == [1, 2, 1, 1, 1, 2, 0, 1]
    assert longs(persisted, 0x0F0) == [51, 80, 51, 24, 54, 93, 4, 64]
    assert longs(persisted, 0x168) == [1, 1, 1, 0, 0, 3, 0, 0]
    assert _resource_payload(rsrc, b"HIGH") == _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"HIGH")
    assert _resource_payload(rsrc, b"PREF") == _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"PREF")

    # Restart in a second process. STaT 128 loads at deterministic data address
    # 0x1d512c; its first rolling-table entry must be the persisted 4580.
    r2 = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                         "--limit", "110000", "--rsrc", str(rsrc),
                         "--peek-memory", "1d512c,4,100000"],
                        cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r2.returncode in (0, 3, 4), r2.stdout + r2.stderr
    assert "[peek] 1d512c instruction 100000" in r2.stderr
    assert "value 000011e4" in r2.stderr


def test_seeded_high_score_is_written_to_resource_fork(tmp_path):
    # Seed lives=1 and score=6000 after game start. The collision, game-over
    # transition, high-score insertion, empty-name acceptance, and write are all
    # original code. Repeated Return taps make the modal input timing robust.
    rsrc = tmp_path / "highscores.rsrc"
    rsrc.write_bytes((ROOT / "assets/mac/Operation Intercept.rsrc").read_bytes())
    (tmp_path / "Sounds.rsrc").write_bytes((ROOT / "assets/mac/Sounds.rsrc").read_bytes())
    events = ["500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u"]
    events.extend(f"{poll}:36d,{poll + 20}:36u" for poll in range(15000, 46000, 2000))
    script = ",".join(events)
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "50000000", "--rsrc", str(rsrc), "--input", script,
                        "--patch-memory", "a5280,2,1,6000000",
                        "--patch-memory", "a5292,4,1770,6000000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    changed = re.search(r"^    _ChangedResource\s+(\d+)$", r.stdout, re.MULTILINE)
    written = re.search(r"^    _WriteResource\s+(\d+)$", r.stdout, re.MULTILINE)
    assert changed is not None and int(changed.group(1)) == 1
    assert written is not None and int(written.group(1)) == 1

    original = _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"HIGH")
    persisted = _resource_payload(rsrc, b"HIGH")
    assert len(persisted) == len(original) == 5460

    def scores(data):
        return [int.from_bytes(data[0x1500 + i * 4:0x1504 + i * 4], "big", signed=True)
                for i in range(21)]

    old_scores = scores(original)
    new_scores = scores(persisted)
    assert old_scores[14:17] == [6040, 5940, 5860]
    assert new_scores[14:18] == [6040, 6000, 5940, 5860]
    # Accepting the prompt immediately stores an empty Pascal string: only its
    # zero length byte is copied, leaving the shifted bytes after it untouched.
    assert persisted[15 * 256] == 0
    assert persisted[15 * 256 + 1:16 * 256] == original[15 * 256 + 1:16 * 256]
    assert persisted[16 * 256:17 * 256] == original[15 * 256:16 * 256]
    assert _resource_payload(rsrc, b"PREF") == _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"PREF")
    assert _resource_payload(rsrc, b"STaT") == _resource_payload(ROOT / "assets/mac/Operation Intercept.rsrc", b"STaT")

    # Restart in a second process. The deterministic heap puts HIGH 128's data
    # at 0x1d3bd4; score 15 begins at +0x153c, so 0x1d5110 must reload as 6000.
    r2 = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                         "--limit", "110000", "--rsrc", str(rsrc),
                         "--peek-memory", "1d5110,4,100000"],
                        cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r2.returncode in (0, 3, 4), r2.stdout + r2.stderr
    assert "[peek] 1d5110 instruction 100000" in r2.stderr
    assert "value 00001770" in r2.stderr


def test_settings_statistics_player_two_branch_uses_fillrect():
    # Seed the settings graph selection, color-mode branch, and first rolling
    # statistics entry's player byte. The menu shortcut and graph traversal are
    # original code; this isolates the branch that uses FillRect for player 2.
    script = "500:1d,510:1u"
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "1000000", "--input", script,
                        "--patch-memory", "a6c9c,2,1,200000",
                        "--patch-memory", "1d53fc,1,2,200000",
                        "--patch-memory", "a6aa4,2,1,200000"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 4), r.stdout + r.stderr
    assert "trap A8A5" not in r.stdout
    count = re.search(r"^    _FillRect\s+(\d+)$", r.stdout, re.MULTILINE)
    assert count is not None and int(count.group(1)) >= 2


def test_color_depth_dialog_path_exercises_dialog_manager_and_user_item():
    # Force the deterministic host PixMap depth away from the native 4-bit case
    # immediately after the device is initialized. Original startup then enters
    # its color-depth dialog branch; the deterministic host chooses item 1.
    r = subprocess.run([sys.executable, str(ROOT / "scripts/lifted_run.py"),
                        "--limit", "1000000",
                        "--patch-memory", "12fd68,2,8,25782"],
                       cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode in (0, 4), r.stdout + r.stderr
    assert "has no host implementation" not in r.stdout
    for name in ("_GetNewDialog", "_GetDItem", "_SetDItem", "_PenSize",
                 "_FrameRoundRect", "_ModalDialog", "_DisposDialog", "_PMgrDispatch"):
        count = re.search(r"^    " + re.escape(name) + r"\s+(\d+)$", r.stdout, re.MULTILINE)
        assert count is not None and int(count.group(1)) >= 1, name + "\n" + r.stdout
