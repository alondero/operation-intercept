#!/usr/bin/env python3
"""Focused unit tests for scripts/game_runner.py."""

import subprocess
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from PIL import Image


REPO_ROOT = Path(__file__).resolve().parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from scripts import game_runner  # noqa: E402


class ExecutableResolutionTests(unittest.TestCase):
    def test_resolves_windows_exe_in_build_root(self):
        with tempfile.TemporaryDirectory() as temp:
            build_dir = Path(temp)
            expected = build_dir / "OperationIntercept.exe"
            expected.write_bytes(b"exe")

            self.assertEqual(
                game_runner.resolve_binary(build_dir, windows=True),
                expected.resolve(),
            )

    def test_resolves_requested_multi_config_directory(self):
        with tempfile.TemporaryDirectory() as temp:
            build_dir = Path(temp)
            expected = build_dir / "RelWithDebInfo" / "OperationIntercept.exe"
            expected.parent.mkdir()
            expected.write_bytes(b"exe")

            self.assertEqual(
                game_runner.resolve_binary(
                    build_dir, config="RelWithDebInfo", windows=True
                ),
                expected.resolve(),
            )


class LaunchConstructionTests(unittest.TestCase):
    def test_windows_never_selects_xvfb(self):
        which = mock.Mock(return_value="C:/tools/xvfb-run")
        self.assertIsNone(game_runner.find_xvfb("win32", which))
        which.assert_not_called()

    def test_linux_selects_xvfb_only_when_available(self):
        self.assertEqual(
            game_runner.find_xvfb("linux", lambda name: f"/usr/bin/{name}"),
            "/usr/bin/xvfb-run",
        )
        self.assertIsNone(game_runner.find_xvfb("linux", lambda name: None))

    def test_capture_environment_forces_dummy_sdl_drivers(self):
        env = game_runner.capture_environment(
            {"KEEP": "yes", "SDL_VIDEODRIVER": "windows"}
        )
        self.assertEqual(env["KEEP"], "yes")
        self.assertEqual(env["SDL_AUDIODRIVER"], "dummy")
        self.assertEqual(env["SDL_VIDEODRIVER"], "dummy")
        self.assertEqual(env["SDL_RENDER_DRIVER"], "software")

    def test_game_command_can_run_directly_or_under_xvfb(self):
        direct = game_runner.game_command(
            Path("game.exe"), Path("capture.bmp"), ["--force-gameplay"]
        )
        self.assertEqual(direct[0], "game.exe")
        self.assertEqual(direct[-1], "--force-gameplay")

        wrapped = game_runner.game_command(
            Path("game"), Path("capture.bmp"), [], "/usr/bin/xvfb-run"
        )
        self.assertEqual(wrapped[:3], ["/usr/bin/xvfb-run", "-a", "game"])

    def test_game_command_keeps_evidence_flags_before_state_flags(self):
        command = game_runner.game_command(
            Path("game.exe"),
            Path("capture.bmp"),
            ["--force-state=title"],
            extra_flags=["--dump-a5", "artifacts/a5.bin"],
        )
        self.assertEqual(
            command,
            [
                "game.exe", "--profile=diagnostic", "--screenshot", "capture.bmp",
                "--dump-a5", "artifacts/a5.bin", "--force-state=title",
            ],
        )


class BuildTests(unittest.TestCase):
    def test_configured_ninja_tree_uses_project_build_script(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            build_dir = root / "build"
            build_dir.mkdir()
            (build_dir / "CMakeCache.txt").write_text(
                "CMAKE_GENERATOR:INTERNAL=Ninja\n", encoding="utf-8"
            )
            (build_dir / "build.ninja").touch()
            completed = subprocess.CompletedProcess([], 0, "", "")

            with mock.patch.multiple(
                game_runner,
                PROJECT_ROOT=root,
                BUILD_DIR=build_dir,
            ), mock.patch.object(
                game_runner.subprocess, "run", return_value=completed
            ) as run:
                self.assertTrue(game_runner.build_project())

            command = run.call_args.args[0]
            self.assertEqual(command, [sys.executable, str(game_runner.BUILD_SCRIPT)])
            self.assertEqual(run.call_args.kwargs["cwd"], root)

    def test_fresh_tree_configures_ninja_then_uses_build_script(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            build_dir = root / "build"
            completed = subprocess.CompletedProcess([], 0, "", "")

            with mock.patch.multiple(
                game_runner,
                PROJECT_ROOT=root,
                BUILD_DIR=build_dir,
                SRC_DIR=root / "src",
            ), mock.patch.object(
                game_runner.shutil, "which", return_value="ninja"
            ), mock.patch.object(
                game_runner.subprocess, "run", return_value=completed
            ) as run:
                self.assertTrue(game_runner.build_project())

            self.assertEqual(run.call_count, 2)
            configure = run.call_args_list[0].args[0]
            build = run.call_args_list[1].args[0]
            self.assertEqual(configure[0], "cmake")
            self.assertIn("Ninja", configure)
            self.assertEqual(build, [sys.executable, str(game_runner.BUILD_SCRIPT)])


class CaptureFreshnessTests(unittest.TestCase):
    def test_run_replaces_old_explicit_capture_and_checks_context(self):
        with tempfile.TemporaryDirectory() as temp:
            temp_dir = Path(temp)
            binary = temp_dir / "OperationIntercept.exe"
            binary.write_bytes(b"exe")
            capture = temp_dir / "stable.bmp"
            capture.write_bytes(b"old screenshot")

            def fake_run(cmd, **kwargs):
                self.assertFalse(capture.exists(), "old capture was not removed")
                output = Path(cmd[cmd.index("--screenshot") + 1])
                Image.new("RGB", (640, 480), (1, 2, 3)).save(output)
                self.assertEqual(kwargs["cwd"], game_runner.PROJECT_ROOT)
                self.assertEqual(kwargs["env"]["SDL_AUDIODRIVER"], "dummy")
                self.assertEqual(kwargs["env"]["SDL_VIDEODRIVER"], "dummy")
                return subprocess.CompletedProcess(cmd, 0, "", "")

            with mock.patch.object(
                game_runner, "find_xvfb", return_value=None
            ), mock.patch.object(
                game_runner,
                "_git_capture_identity",
                return_value={"head": "test-head", "dirty": False},
            ), mock.patch.object(game_runner.subprocess, "run", side_effect=fake_run):
                result = game_runner.run_game(
                    "gameplay",
                    temp_dir,
                    screenshot_path=capture,
                    binary_path=binary,
                )

            self.assertEqual(result, capture.resolve())
            self.assertEqual(game_runner.inspect_native_bmp(capture)["width"], 640)
            metadata = json.loads(Path(f"{capture}.json").read_text(encoding="utf-8"))
            self.assertFalse(metadata["authenticity_eligible"])
            self.assertEqual(metadata["capture_kind"], "forced-state-diagnostic")
            self.assertEqual(metadata["capture"]["width"], 640)
            self.assertEqual(metadata["state"], "gameplay")
            self.assertEqual(metadata["harness_version"], game_runner.CAPTURE_HARNESS_VERSION)
            self.assertEqual(metadata["provenance"]["scenario_id"], "gameplay")
            self.assertFalse(metadata["provenance"]["clock"]["virtualized"])
            self.assertIsNone(metadata["provenance"]["random"]["seed"])
            self.assertIn("pixel_format", metadata["provenance"]["display"])

    def test_run_rejects_empty_capture(self):
        with tempfile.TemporaryDirectory() as temp:
            temp_dir = Path(temp)
            binary = temp_dir / "OperationIntercept.exe"
            binary.write_bytes(b"exe")
            capture = temp_dir / "empty.bmp"

            def fake_run(cmd, **kwargs):
                Path(cmd[cmd.index("--screenshot") + 1]).touch()
                return subprocess.CompletedProcess(cmd, 0, "", "")

            with mock.patch.object(
                game_runner, "find_xvfb", return_value=None
            ), mock.patch.object(game_runner.subprocess, "run", side_effect=fake_run):
                result = game_runner.run_game(
                    "title",
                    temp_dir,
                    screenshot_path=capture,
                    binary_path=binary,
                )

            self.assertIsNone(result)

    def test_run_rejects_non_native_bmp(self):
        with tempfile.TemporaryDirectory() as temp:
            temp_dir = Path(temp)
            binary = temp_dir / "OperationIntercept.exe"
            binary.write_bytes(b"exe")
            capture = temp_dir / "scaled.bmp"

            def fake_run(cmd, **kwargs):
                output = Path(cmd[cmd.index("--screenshot") + 1])
                Image.new("RGB", (1024, 684), (0, 0, 0)).save(output)
                return subprocess.CompletedProcess(cmd, 0, "", "")

            with mock.patch.object(
                game_runner, "find_xvfb", return_value=None
            ), mock.patch.object(game_runner.subprocess, "run", side_effect=fake_run):
                result = game_runner.run_game(
                    "title",
                    temp_dir,
                    screenshot_path=capture,
                    binary_path=binary,
                )

            self.assertIsNone(result)

    def test_run_forwards_extra_evidence_flags(self):
        with tempfile.TemporaryDirectory() as temp:
            temp_dir = Path(temp)
            binary = temp_dir / "OperationIntercept.exe"
            binary.write_bytes(b"exe")
            capture = temp_dir / "capture.bmp"
            observed = {}

            def fake_run(cmd, **kwargs):
                observed["command"] = cmd
                output = Path(cmd[cmd.index("--screenshot") + 1])
                Image.new("RGB", (640, 480), (1, 2, 3)).save(output)
                return subprocess.CompletedProcess(cmd, 0, "", "")

            with mock.patch.object(
                game_runner, "find_xvfb", return_value=None
            ), mock.patch.object(
                game_runner,
                "_git_capture_identity",
                return_value={"head": "test-head", "dirty": False},
            ), mock.patch.object(game_runner.subprocess, "run", side_effect=fake_run):
                result = game_runner.run_game(
                    "title",
                    temp_dir,
                    screenshot_path=capture,
                    binary_path=binary,
                    extra_flags=["--dump-a5", "startup.bin"],
                )

            self.assertEqual(result, capture.resolve())
            command = observed["command"]
            self.assertIn("--dump-a5", command)
            self.assertLess(command.index("--dump-a5"), command.index("--force-state=title"))


if __name__ == "__main__":
    unittest.main()
