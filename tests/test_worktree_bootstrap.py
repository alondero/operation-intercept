"""Clean-worktree bootstrap regressions.

A git worktree contains only tracked files plus whatever bootstrap scripts can
regenerate. These tests pin the repository properties that keep the differential
and production builds usable without copying local state from another checkout.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]


def test_pomme_is_vendored_as_normal_tracked_source():
    """Pomme must not be a gitlink whose pinned commit lives only locally."""
    index = subprocess.check_output(["git", "ls-files", "-s", "Pomme"], cwd=ROOT, text=True)
    assert "\n160000 " not in "\n" + index, "Pomme is still an uninitialisable submodule gitlink"
    tracked = subprocess.check_output(["git", "ls-files", "Pomme"], cwd=ROOT, text=True)
    assert "Pomme/CMakeLists.txt" in tracked.splitlines()
    assert "Pomme/src/Files/Resources.cpp" in tracked.splitlines()
    assert "Pomme/LICENSE.md" in tracked.splitlines()


@pytest.mark.skipif(shutil.which("gcc") is None and not Path(r"C:\msys64\mingw64\bin\gcc.exe").is_file(),
                    reason="gcc is required to run the Musashi code generator")
def test_musashi_generator_recreates_missing_header_in_clean_tree(tmp_path):
    """m68kops.h is ignored; a clean worktree must be able to regenerate it."""
    sys.path.insert(0, str(ROOT / "scripts"))
    from musashi_generator import ensure_generated  # noqa: PLC0415

    musashi = tmp_path / "tests/vendor/musashi"
    musashi.mkdir(parents=True)
    for name in ("m68kmake.c", "m68k_in.c"):
        shutil.copyfile(ROOT / "tests/vendor/musashi" / name, musashi / name)

    ensure_generated(tmp_path)

    assert (musashi / "m68kops.h").is_file()
    assert (musashi / "m68kops.c").is_file()
    assert "m68ki_instruction_jump_table" in (musashi / "m68kops.h").read_text(errors="ignore")


def test_setup_worktree_check_recognizes_a_configured_checkout():
    """The bootstrap command must be a no-op in the primary checkout."""
    result = subprocess.run(
        [sys.executable, str(ROOT / "scripts/setup_worktree.py"), "--check"],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=60,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "legacy harness build" in result.stdout
    assert "production application build" in result.stdout


@pytest.mark.skipif(os.name != "nt", reason="Windows CMake selection regression")
def test_cmake_candidates_prefer_native_windows_cmake_over_msys(tmp_path, monkeypatch):
    """devkitPro's MSYS CMake is first on Adam's PATH but cannot drive native Ninja."""
    sys.path.insert(0, str(ROOT / "scripts"))
    from setup_worktree import cmake_candidates  # noqa: PLC0415

    msys_cmake = tmp_path / "devkitPro/msys2/usr/bin/cmake.exe"
    native_cmake = tmp_path / "pythonroot/Lib/site-packages/cmake/data/bin/cmake.exe"
    msys_cmake.parent.mkdir(parents=True)
    native_cmake.parent.mkdir(parents=True)
    msys_cmake.write_text("")
    native_cmake.write_text("")
    monkeypatch.delenv("OI_CMAKE", raising=False)
    monkeypatch.setenv("PATH", str(msys_cmake.parent) + os.pathsep + str(native_cmake.parent))

    first = str(cmake_candidates()[0]).lower().replace("/", "\\")
    assert "site-packages\\cmake\\data\\bin" in first
    assert "devkitpro\\msys2\\usr\\bin" not in first
