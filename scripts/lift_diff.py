#!/usr/bin/env python3
"""Differential test: machine-lifted C++ versus the original 68k code.

Generates the lifted sources (scripts/lift68k.py), builds tests/lift_diff.cpp
against the vendored Musashi emulator, runs every function from randomised
machine states and reports, per function, whether the two sides agreed and
how many of its instructions the random states reached.

    python scripts/lift_diff.py                    # all functions, both modes
    python scripts/lift_diff.py --only 5:0x36DC    # one function
    python scripts/lift_diff.py --trials 2000      # more random states
    python scripts/lift_diff.py --mode strict      # only the all-flags build
    python scripts/lift_diff.py --uncovered 5:0x36DC   # list unreached code
    python scripts/lift_diff.py --self-test        # wrong lifters must fail

Modes: `strict` computes and compares every condition code after every
instruction; `lean` is the readable output with unobservable flag updates
removed. Both must agree with the emulator. Exit code 0 only when no function
diverges. Results: artifacts/lift-diff-report.json.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from musashi_generator import ensure_generated  # noqa: E402
MINGW = r"C:\msys64\mingw64\bin"
MUSASHI = ROOT / "tests/vendor/musashi"
MUSASHI_DEFS = ["-DM68K_EMULATE_010=0", "-DM68K_EMULATE_EC020=0", "-DM68K_EMULATE_020=0",
                "-DM68K_EMULATE_030=0", "-DM68K_EMULATE_040=0", "-DM68K_EMULATE_PMMU=0"]
SEGMENTS = [1, 2, 4, 5, 7, 8]


def env():
    e = dict(os.environ)
    if os.path.isdir(MINGW):
        e["PATH"] = MINGW + os.pathsep + e.get("PATH", "")
    return e


def tool(name):
    """Use the MSYS2 MinGW compiler explicitly: the gcc on PATH may be broken."""
    full = os.path.join(MINGW, name + ".exe")
    return full if os.path.exists(full) else name


def run(cmd):
    cmd = [str(c) for c in cmd]
    if cmd[0] in ("gcc", "g++"):
        cmd[0] = tool(cmd[0])
    r = subprocess.run(cmd, cwd=ROOT, env=env(), capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(" ".join(cmd[-4:]) + "\n" + (r.stdout + r.stderr)[-3000:])
    return r


def stale(target, sources):
    return not target.exists() or any(Path(s).stat().st_mtime > target.stat().st_mtime for s in sources)


def build(mode, opt, mutate=None):
    ensure_generated(ROOT)
    out = ROOT / "build/lift_diff" / (mode if not mutate else "mutant-" + mutate)
    out.mkdir(parents=True, exist_ok=True)
    gen = [sys.executable, ROOT / "scripts/lift68k.py", "gen", "--out", out.relative_to(ROOT).as_posix()]
    if mode == "strict":
        gen.append("--full-flags")
    if mutate:
        gen += ["--mutate", mutate]
    run(gen)
    jobs = []
    common = ROOT / "build/lift_diff"
    for name in ("m68kcpu", "m68kops"):
        obj = common / (name + ".o")
        if stale(obj, [MUSASHI / (name + ".c"), MUSASHI / "m68kconf.h"]):
            jobs.append(["gcc", "-O2", "-w", *MUSASHI_DEFS, "-I", MUSASHI, "-c", MUSASHI / (name + ".c"), "-o", obj])
    obj = common / "softfloat.o"
    if stale(obj, [MUSASHI / "softfloat/softfloat.c"]):
        jobs.append(["gcc", "-O2", "-w", *MUSASHI_DEFS, "-I", MUSASHI, "-c", MUSASHI / "softfloat/softfloat.c", "-o", obj])
    flags = ["g++", opt, "-std=c++20", "-w", "-DM68K_INSTRUMENT", "-I", out, "-I", ROOT / "src/lifted", "-I", MUSASHI]
    if mode == "strict":
        flags.append("-DLIFT_FULL_FLAGS")
    objs = [common / "m68kcpu.o", common / "m68kops.o", common / "softfloat.o"]
    units = [out / ("lifted_seg%d.cpp" % s) for s in SEGMENTS] + [out / "lifted_dispatch.cpp", ROOT / "tests/lift_diff.cpp"]
    for src in units:
        obj = out / (src.stem + ".o")
        objs.append(obj)
        jobs.append([*flags, *MUSASHI_DEFS, "-c", src, "-o", obj])
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
        try:
            list(pool.map(run, jobs))
        except RuntimeError as e:
            raise SystemExit("build step failed: %s" % e)
    exe = out / "lift_diff.exe"
    run(["g++", "-static", "-o", exe, *objs])
    return exe, json.loads((out / "manifest.json").read_text())


def parse(output, manifest):
    by_id = {"%d:0x%04x" % (f["segment"], f["start"]): f for f in manifest["functions"]}
    results, failures = {}, {}
    for line in output.splitlines():
        if line.startswith("FAIL "):
            fid = line.split()[1]
            failures.setdefault(fid, []).append(line[5 + len(fid) + 1:])
        elif line.startswith("  ") and failures:
            failures[list(failures)[-1]].append(line.strip())
        elif line.startswith("FN "):
            parts = line.split()
            fid = parts[1]
            kv = dict(p.split("=", 1) for p in parts[2:])
            hit = {int(x, 16) for x in kv.pop("hit").split(",") if x}
            f = by_id[fid]
            insns = f["instructions"]
            missed = [o for o in insns if o not in hit]
            results[fid] = dict({k: int(v) for k, v in kv.items()}, covered=len(insns) - len(missed),
                                missed=missed, jt=f["jt"], failure=failures.get(fid))
    return results


def self_test(args):
    """Each deliberately wrong lifter must be caught by the harness."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import lift68k
    missed = 0
    for mutation in lift68k.Emitter.MUTATIONS:
        exe, manifest = build("lean", args.opt, mutation)
        r = subprocess.run([str(exe), "--trials", str(args.trials), "--budget", str(args.budget)],
                           cwd=ROOT, env=env(), capture_output=True, text=True)
        failing = sum(1 for v in parse(r.stdout, manifest).values() if v["fail"])
        print("mutation %-13s detected in %3d functions%s" % (mutation, failing, "" if failing else "   <-- NOT DETECTED"))
        missed += failing == 0
    print("self-test:", "FAILED" if missed else "every deliberate mis-translation was detected")
    return 1 if missed else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", help="one function, e.g. 5:0x36DC or func_jt059")
    ap.add_argument("--trials", type=int, default=300)
    ap.add_argument("--budget", type=int, default=4000, help="instruction steps per trial")
    ap.add_argument("--mode", choices=["strict", "lean", "both"], default="both")
    ap.add_argument("--opt", default="-O0", help="optimisation level for the lifted code")
    ap.add_argument("--uncovered", metavar="FUNC", help="list the instructions random states did not reach")
    ap.add_argument("--quiet", action="store_true", help="print only failures and the summary")
    ap.add_argument("--self-test", action="store_true",
                    help="prove the harness is sensitive: build wrong lifters and require a failure for each")
    args = ap.parse_args()
    if args.self_test:
        return self_test(args)

    only = args.only or args.uncovered
    if only:
        sys.path.insert(0, str(ROOT / "scripts"))
        import lift68k
        seg, off = lift68k.resolve_function(lift68k.Program(), only)
        only = "%d:0x%04x" % (seg, off)

    modes = ["strict", "lean"] if args.mode == "both" else [args.mode]
    report, bad = {}, 0
    for mode in modes:
        exe, manifest = build(mode, args.opt)
        cmd = [str(exe), "--trials", str(args.trials), "--budget", str(args.budget)]
        if only:
            cmd += ["--only", only]
        r = subprocess.run(cmd, cwd=ROOT, env=env(), capture_output=True, text=True)
        if "DONE" not in r.stdout:
            sys.stderr.write(r.stdout[-4000:] + r.stderr[-4000:])
            raise SystemExit("lift_diff crashed in %s mode (exit %d)" % (mode, r.returncode))
        results = parse(r.stdout, manifest)
        report[mode] = results
        failing = {k: v for k, v in results.items() if v["fail"]}
        bad += len(failing)
        total = sum(v["insns"] for v in results.values())
        covered = sum(v["covered"] for v in results.values() if not v["fail"])
        print("[%s] functions agreeing with the original: %d/%d   instructions exercised and agreeing: %d/%d (%.1f%%)"
              % (mode, len(results) - len(failing), len(results), covered, total, 100.0 * covered / max(total, 1)))
        for fid, v in sorted(failing.items()):
            print("  FAIL %s %s: %d/%d trials diverged" % (fid, ",".join(v["jt"]), v["fail"], v["trials"]))
            for line in (v["failure"] or [])[:8]:
                print("      " + line)
        if not args.quiet and mode == modes[-1]:
            for fid, v in sorted(results.items()):
                print("  %-10s %-6s %4d/%-4d insns  ret=%d budget=%d wild=%d exc=%d%s"
                      % (fid, ",".join(v["jt"])[:6], v["covered"], v["insns"], v["return"], v["budget"],
                         v["wild"], v["exception"], "  FAIL" if v["fail"] else ""))
    if args.uncovered:
        v = report[modes[-1]][only]
        print("unreached instructions in %s: %s" % (only, " ".join("0x%x" % o for o in v["missed"]) or "none"))
    if not only:
        out = ROOT / "artifacts/lift-diff-report.json"
        out.write_text(json.dumps(dict(trials=args.trials, budget=args.budget, modes=report), indent=1), newline="\n")
        print("report:", out.relative_to(ROOT).as_posix())
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
