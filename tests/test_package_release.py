#!/usr/bin/env python3
"""Release package contract for the machine-lifted Windows runtime."""

import hashlib
import json
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def test_machine_lifted_release_package_is_clean_and_smoke_tested(tmp_path):
    package = tmp_path / "operation-intercept-windows-x86_64"
    result = subprocess.run(
        [sys.executable, str(ROOT / "scripts/package_release.py"), "--out", str(package)],
        cwd=ROOT,
        capture_output=True,
        text=True,
        timeout=180,
    )
    assert result.returncode == 0, result.stdout + result.stderr

    expected = {
        "OperationIntercept.exe",
        "SDL2.dll",
        "libgcc_s_seh-1.dll",
        "libstdc++-6.dll",
        "libwinpthread-1.dll",
        "README-RUNTIME.txt",
        "systemless_fonts_OFL.txt",
        "manifest.json",
        "assets/mac/Operation Intercept.rsrc",
        "assets/mac/Sounds.rsrc",
        "assets/mac/manifest.json",
        "resources/code/CODE_1.bin",
        "resources/code/CODE_2.bin",
        "resources/code/CODE_4.bin",
        "resources/code/CODE_5.bin",
        "resources/code/CODE_7.bin",
        "resources/code/CODE_8.bin",
    }
    actual = {path.relative_to(package).as_posix() for path in package.rglob("*") if path.is_file()}
    assert actual == expected
    forbidden = [name for name in actual if name.endswith((".o", ".obj")) or "lifted_seg" in name or name == "input.sha256"]
    assert forbidden == []

    manifest = json.loads((package / "manifest.json").read_text(encoding="utf-8"))
    assert manifest["package_kind"] == "operation-intercept-machine-lifted-windows-x86_64"
    assert manifest["generated_artifact_audit"]["passed"] is True
    assert manifest["smoke"]["passed"] is True
    assert manifest["smoke"]["interactive_video_frames"] >= 100
    assert manifest["smoke"]["interactive_key_events"] >= 9
    assert manifest["smoke"]["interactive_sounds_queued"] >= 1

    files = manifest["files"]
    assert files["assets/mac/Operation Intercept.rsrc"]["sha256"] == sha256(ROOT / "assets/mac/Operation Intercept.rsrc")
    assert files["assets/mac/Sounds.rsrc"]["sha256"] == sha256(ROOT / "assets/mac/Sounds.rsrc")
    assert files["resources/code/CODE_1.bin"]["sha256"] == sha256(ROOT / "resources/code/CODE_1.bin")

    archive = Path(str(package) + ".zip")
    assert archive.is_file()
    with zipfile.ZipFile(archive) as zipped:
        assert {name for name in zipped.namelist() if not name.endswith("/")} == actual

    readme = (package / "README-RUNTIME.txt").read_text(encoding="utf-8")
    assert "Operation Intercept.rsrc" in readme
    assert "Sounds.rsrc" in readme
    assert "CODE_1.bin" in readme
    assert "not pixel- or timing-authentic" in readme
    assert "Systemless Kurrajong" in readme
    assert "not Apple-original Geneva" in readme
