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


def test_sync_generated_game_data_copies_missing_without_overwriting(tmp_path):
    """Linked worktrees receive missing gitignored game data from the main checkout."""
    sys.path.insert(0, str(ROOT / "scripts"))
    from setup_worktree import sync_generated_game_data  # noqa: PLC0415

    main_root = tmp_path / "main"
    worktree_root = tmp_path / "worktree"

    (main_root / "resources/code").mkdir(parents=True)
    (main_root / "resources/code/CODE_0.bin").write_bytes(b"code0")
    (main_root / "resources/code/CODE_0_jumptable.json").write_text("{}")
    (main_root / "assets/mac").mkdir(parents=True)
    (main_root / "assets/mac/Operation Intercept.rsrc").write_bytes(b"rsrc")
    (main_root / "disassembly").mkdir(parents=True)
    (main_root / "disassembly/instructions.json").write_text("[]")
    (main_root / "disassembly/unrelated.txt").write_text("skip")

    (worktree_root / "resources/code").mkdir(parents=True)
    (worktree_root / "resources/code/CODE_0.bin").write_bytes(b"existing")

    copied = sync_generated_game_data(worktree_root, source_root=main_root, quiet=True)

    assert "resources/code/CODE_0.bin" not in copied
    assert (worktree_root / "resources/code/CODE_0.bin").read_bytes() == b"existing"
    assert "resources/code/CODE_0_jumptable.json" in copied
    assert "assets/mac/Operation Intercept.rsrc" in copied
    assert "disassembly/instructions.json" in copied
    assert not (worktree_root / "disassembly/unrelated.txt").exists()


def _init_git_repo_with_worktree(tmp_path: Path) -> tuple[Path, Path]:
    main_root = tmp_path / "main"
    worktree_root = tmp_path / "linked"
    main_root.mkdir()
    subprocess.run(["git", "init", "-b", "main"], cwd=main_root, check=True, capture_output=True)
    subprocess.run(["git", "config", "user.email", "test@example.com"], cwd=main_root, check=True)
    subprocess.run(["git", "config", "user.name", "Test User"], cwd=main_root, check=True)
    (main_root / "README.md").write_text("hello\n")
    subprocess.run(["git", "add", "README.md"], cwd=main_root, check=True)
    subprocess.run(["git", "commit", "-m", "init"], cwd=main_root, check=True, capture_output=True)
    subprocess.run(
        ["git", "worktree", "add", "--detach", str(worktree_root)],
        cwd=main_root,
        check=True,
        capture_output=True,
    )
    return main_root, worktree_root


def test_primary_checkout_root_and_auto_discovery(tmp_path):
    """Auto-discovery resolves linked worktrees and ignores primary/non-git dirs."""
    sys.path.insert(0, str(ROOT / "scripts"))
    from setup_worktree import primary_checkout_root, same_path, sync_generated_game_data  # noqa: PLC0415

    non_git = tmp_path / "plain"
    non_git.mkdir()
    assert primary_checkout_root(non_git) is None

    main_root, worktree_root = _init_git_repo_with_worktree(tmp_path)
    assert primary_checkout_root(main_root) is None
    discovered = primary_checkout_root(worktree_root)
    assert discovered is not None
    assert same_path(discovered, main_root.resolve())

    (main_root / "resources/code").mkdir(parents=True)
    (main_root / "resources/code/CODE_0.bin").write_bytes(b"code0")
    copied = sync_generated_game_data(worktree_root, quiet=True)
    assert copied == ["resources/code/CODE_0.bin"]
    assert (worktree_root / "resources/code/CODE_0.bin").read_bytes() == b"code0"


def test_primary_checkout_root_returns_none_when_git_unavailable(tmp_path, monkeypatch):
    """Missing/unrunnable git degrades gracefully to a no-op."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import setup_worktree  # noqa: PLC0415

    fake_wt = tmp_path / "wt"
    fake_wt.mkdir()
    (fake_wt / ".git").write_text("gitdir: ../main/.git/worktrees/wt\n")

    def raise_oserror(*args, **kwargs):
        raise OSError("git not found")

    monkeypatch.setattr(setup_worktree.subprocess, "run", raise_oserror)
    assert setup_worktree.primary_checkout_root(fake_wt) is None


def test_prepare_check_only_does_not_copy_generated_data(tmp_path, monkeypatch):
    """--check mode must not mutate a linked worktree by copying generated data."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import setup_worktree  # noqa: PLC0415

    main_root, worktree_root = _init_git_repo_with_worktree(tmp_path)
    (worktree_root / "Pomme/src").mkdir(parents=True)
    (worktree_root / "Pomme/CMakeLists.txt").write_text("")
    (main_root / "resources/code").mkdir(parents=True)
    (main_root / "resources/code/CODE_0.bin").write_bytes(b"code0")

    monkeypatch.setattr(setup_worktree, "ROOT", worktree_root)
    setup_worktree.prepare(legacy=False, production=False, check_only=True, quiet=True)

    assert not (worktree_root / "resources/code/CODE_0.bin").exists()
