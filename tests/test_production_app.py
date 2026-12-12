"""Production application (CMake cross-platform build) regression tests.

The production OperationIntercept executable is the pixel-faithful
cross-platform application built by the root CMakeLists.txt: optimized, GUI
subsystem on Windows, interactive by default when launched without harness
arguments. These tests pin the behaviors that distinguish it from the
development harness while proving the harness contract is preserved whenever
explicit flags are present.
"""
import os
import re
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
if os.name == "nt":
    PROD_EXE = ROOT / "build/app/OperationIntercept.exe"
else:
    PROD_EXE = ROOT / "build/app/OperationIntercept"

pytestmark = pytest.mark.skipif(not PROD_EXE.is_file(), reason="production CMake build not present")

BOOT_TO_FIRE = "500:124d,510:124u,700:36d,710:36u,1000:36d,1010:36u,1100:49d,1110:49u,1115:124d"


def dummy_env():
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "dummy"
    env["SDL_AUDIODRIVER"] = "dummy"
    return env


def test_bare_launch_plays_interactively_and_does_not_self_exit():
    # With no arguments the application must play the game: an interactive,
    # frame-paced session that stays open rather than a deterministic tracer
    # run that exits by itself. Interactive pacing means the process cannot
    # reach the default 200M instruction cap in fifteen seconds, so survival
    # at the timeout is the positive witness; absence of tracer output is the
    # negative witness.
    proc = subprocess.Popen([str(PROD_EXE)], cwd=ROOT, env=dummy_env(),
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        proc.wait(timeout=15)
        detail = (proc.stdout.read() or "")[:400]
        pytest.fail(f"bare launch self-exited rc={proc.returncode}: not interactive play; " + detail)
    except subprocess.TimeoutExpired:
        pass
    proc.kill()
    out, err = proc.communicate(timeout=10)
    assert "instruction limit reached" not in out + err
    assert "unimplemented" not in (out + err).lower()


def test_explicit_limit_preserves_deterministic_harness_behavior():
    # Explicit harness flags keep the exact deterministic tracer contract:
    # instruction cap reached, tracer report on stdout.
    r = subprocess.run([str(PROD_EXE), "--limit", "2000000"],
                       cwd=ROOT, env=dummy_env(), capture_output=True, text=True, timeout=120)
    assert r.returncode == 4, r.stdout + r.stderr
    assert "instruction limit reached" in r.stdout


def test_interactive_play_uses_real_time_for_game_timers_sound_and_waves(tmp_path):
    # Regression for the user-visible production timing defect: one real-time
    # second of presented gameplay must also be one second on the Macintosh
    # TickCount clock. The instruction-counted regression clock advanced only
    # 13 ticks in 195 presented frames, so sound-completion callbacks, enemy
    # wave timers, and wave-end timers all ran about fifteen times too slowly.
    dump = tmp_path / "timed-a5.bin"
    r = subprocess.run([str(PROD_EXE), "--interactive",
                        "--pace-frames", "60", "--limit", "8000000",
                        "--input", BOOT_TO_FIRE,
                        "--dump-a5", str(dump)],
                       cwd=ROOT, env=dummy_env(), capture_output=True, text=True, timeout=120)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr

    tick_match = re.search(r"^  virtual clock: (\d+) ticks", r.stdout, re.MULTILINE)
    frame_match = re.search(r"^  main loop iterations: (\d+)$", r.stdout, re.MULTILINE)
    callback_match = re.search(r"^  sound-completion callbacks: (\d+)$", r.stdout, re.MULTILINE)
    assert tick_match and frame_match and callback_match, r.stdout + r.stderr
    ticks = int(tick_match.group(1))
    frames = int(frame_match.group(1))
    callbacks = int(callback_match.group(1))

    assert frames >= 150
    # The instruction-counted regression clock can reach only about 26 ticks
    # under this 8M-instruction cap (8M / 300K instructions per tick). Real
    # frame-paced interactive playback lasts several seconds even when a loaded
    # test host misses frame deadlines, so this threshold robustly separates a
    # wall-clock timebase from the original defect without depending on exact
    # process startup, shutdown, or scheduling timing.
    assert ticks >= 150, (
        f"game timers advanced only {ticks} ticks; music retrigger, enemy "
        "waves, and wave completion all appear stalled")
    # The looping music resource takes about 3.7 seconds. In this roughly
    # five-second run its completion callback must be delivered and the original
    # sound service must play resource 4101 again; without that callback the
    # tune plays once and then leaves a long silence.
    assert callbacks >= 2, "asynchronous sound completions were not delivered in real time"
    music_plays = len(re.findall(r"play channel=\d+ snd=4101 ", r.stdout))
    assert music_plays >= 2, "the looping music was not retriggered after completion"

    # A5-0x1558 is the initial wave-inhibit timer and A5-0x155a the wave
    # number. The inhibit clears 90 real ticks (1.5 seconds) into gameplay;
    # with the broken clock it remained set for tens of seconds, so no enemies
    # appeared. Enemy records at A5-0x2c3c have stride 0x54 and byte +0x20 is
    # their active flag.
    image = dump.read_bytes()
    inhibit = int.from_bytes(image[12808 - 0x1558:12808 - 0x1558 + 4], "big", signed=True)
    wave = int.from_bytes(image[12808 - 0x155A:12808 - 0x155A + 2], "big", signed=True)
    enemy_base = 12808 - 0x2C3C
    active_enemies = sum(image[enemy_base + slot * 0x54 + 0x20] == 1 for slot in range(8))
    assert inhibit == 0 and wave == 1 and active_enemies >= 1, (
        f"wave state inhibit={inhibit} wave={wave} active_enemies={active_enemies}")


def test_production_boot_to_fire_state_matches_oracle(tmp_path):
    dump = tmp_path / "prod-a5.bin"
    r = subprocess.run([str(PROD_EXE), "--interactive", "--timebase", "instructions",
                        "--pace-frames", "1000", "--limit", "4000000",
                        "--input", BOOT_TO_FIRE, "--dump-a5", str(dump)],
                       cwd=ROOT, env=dummy_env(), capture_output=True, text=True, timeout=300)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    image = dump.read_bytes()

    def r32be(offset):
        return int.from_bytes(image[offset:offset + 4], "big", signed=True)

    ship = 12808 - 0x2D84
    projectile = 12808 - 0x25C0 + 20 * 0x24
    assert r32be(ship + 0x1E) == 284
    assert r32be(ship + 0x22) == 468
    assert r32be(ship + 0x36) == 4
    assert r32be(ship + 0x3A) == 0
    assert image[projectile] == 1
    assert r32be(projectile + 2) == 246
    assert r32be(projectile + 6) == 254


def test_fullscreen_and_integer_scale_flags_are_accepted(tmp_path):
    # Presentation flags must parse cleanly and still boot to the fire state.
    dump = tmp_path / "prod-fs-a5.bin"
    r = subprocess.run([str(PROD_EXE), "--interactive", "--timebase", "instructions",
                        "--fullscreen", "--no-integer-scale",
                        "--pace-frames", "1000", "--limit", "4000000",
                        "--input", BOOT_TO_FIRE, "--dump-a5", str(dump)],
                       cwd=ROOT, env=dummy_env(), capture_output=True, text=True, timeout=300)
    assert r.returncode in (0, 3, 4), r.stdout + r.stderr
    assert dump.is_file()


def test_modal_screens_still_present_frames(tmp_path):
    # Regression for the reported hang: clicking the first toolbar topic enters
    # the ship-selection screen, which is a modal original-code loop that never
    # returns to the main-loop head. Frame presentation must not depend on the
    # game passing through the main loop: the window has to keep repainting
    # (and input pumping) while the modal runs. Before the repair, video frames
    # froze permanently at the count reached before the click.
    proc = subprocess.run(
        [str(PROD_EXE), "--interactive", "--timebase", "instructions",
         "--pace-frames", "1000", "--limit", "8000000",
         "--input", "500:mouse:20:465,500:buttond,510:buttonu"],
        cwd=ROOT, env=dummy_env(), capture_output=True, text=True, timeout=300)
    output = proc.stdout + proc.stderr
    match = re.search(r"(\d+) video frames", output)
    assert match, output[-400:]
    frames = int(match.group(1))
    # The frozen defect is budget-independent: the frame count stalls at exactly
    # 51 no matter how large the instruction budget, because presentation stops
    # dead once the modal is entered. The repaired host presents one fallback
    # frame per virtual tick inside modals, so frames scale with the budget
    # (76 at 8M instructions). 65 discriminates the two with margin.
    assert frames > 65, (
        f"video frames froze at {frames} inside the modal ship-selection screen: "
        "the window can never repaint, which is the user-reported hang")
