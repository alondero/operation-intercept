#!/usr/bin/env python3
"""Native-resolution screenshot comparison for Operation Intercept.

The original application's WIND 128 resource defines a 640 x 480 QuickDraw
window. This verifier compares native pixels only: captures must be exactly
640 x 480 and references are cropped according to the checked-in manifest.
It never rescales either image.

There are two deliberately separate outcomes:

* PIXEL-EXACT means every compared RGB pixel is identical and the reference
  covers the complete 640 x 480 canvas. This is a strict visual gate. A
  separate flag records whether the reference itself has authoritative
  provenance; none of the current legacy screenshots does.
* REGRESSION-GATE PASS is available only when the caller supplies an explicit
  ``--threshold``. It is a development guard, not evidence of authenticity.

Exit codes:
  0 = the selected gate passed
  1 = images differ, the regression threshold failed, or --all is incomplete
  2 = invalid input, unsupported reference, or missing dependency
"""

import argparse
from collections import Counter
import hashlib
import json
import sys
from pathlib import Path


PROJECT_ROOT = Path(__file__).parent.parent.resolve()
REFERENCE_DIR = PROJECT_ROOT / "docs" / "reference-screens"
REFERENCE_MANIFEST = REFERENCE_DIR / "manifest.json"
ARTIFACTS_DIR = PROJECT_ROOT / "artifacts"
SCREENSHOTS_DIR = ARTIFACTS_DIR / "screenshots"
BASELINE_FILE = ARTIFACTS_DIR / "baselines.json"

NATIVE_WIDTH = 640
NATIVE_HEIGHT = 480
NATIVE_RECT = (0, 0, NATIVE_WIDTH, NATIVE_HEIGHT)
BASELINE_SCHEMA_VERSION = 2

STATE_TO_REF = {
    "title": "titlescreen.png",
    "gameplay": "gameplay.png",
    "shipselection": "shipselection.png",
    "highscores": "highscores.png",
    "opening": "opening.png",
    "overview": "overview.png",
    "settings": "settings.png",
    "keybindings": "keybindings.png",
    "setkeybindings": "setkeybindings.png",
    "shipselection2": "shipselection2.png",
    "shipselection3": "shipselection3.png",
}
ALL_STATES = sorted(STATE_TO_REF)

# Kept as a public name for callers that imported it. The old thresholds were
# calibrated against proportionally resampled 1024 x 684 captures, so none is
# valid for the native comparison metric.
THRESHOLDS = {}

# Native QuickDraw coordinates. These diagnostics supplement the full-frame
# comparison; they do not replace it.
P1_REGION = (568, 0, 72, 162)
P2_REGION = (568, 318, 72, 162)
TITLE_TOOLBAR_REGION = (0, 448, 568, 32)
SHIP_REGION = (140, 170, 290, 150)


class VerificationError(ValueError):
    """An image cannot participate in a native, one-to-one comparison."""


class DiagnosticReferenceSkipped(VerificationError):
    """A partial or uncertain reference was intentionally not treated as truth."""


def _load_rgba(filepath):
    """Load an image into a row-major list of RGBA tuples."""
    try:
        from PIL import Image
    except ImportError as exc:
        raise VerificationError("Pillow is required to compare screenshots") from exc

    with Image.open(filepath) as image:
        rgba = image.convert("RGBA")
        width, height = rgba.size
        get_pixels = getattr(rgba, "get_flattened_data", rgba.getdata)
        flat = list(get_pixels())
    return [flat[y * width:(y + 1) * width] for y in range(height)]


def load_bmp(filepath):
    """Compatibility wrapper used by older tooling and tests."""
    return _load_rgba(filepath)


def load_png_px(filepath):
    """Compatibility wrapper used by older tooling and tests."""
    return _load_rgba(filepath)


def image_size(pixels):
    height = len(pixels)
    width = len(pixels[0]) if height else 0
    if any(len(row) != width for row in pixels):
        raise VerificationError("image rows have inconsistent widths")
    return width, height


def _validate_rect(pixels, rect, label):
    x, y, width, height = rect
    image_width, image_height = image_size(pixels)
    if min(x, y, width, height) < 0 or width == 0 or height == 0:
        raise VerificationError(f"{label} has invalid rectangle {rect}")
    if x + width > image_width or y + height > image_height:
        raise VerificationError(
            f"{label} rectangle {rect} exceeds {image_width}x{image_height}"
        )


def get_region_pixels(pixels, x, y, width, height):
    """Return an exact image region; clipping is intentionally forbidden."""
    rect = (x, y, width, height)
    _validate_rect(pixels, rect, "image")
    return [row[x:x + width] for row in pixels[y:y + height]]


def _intersect(left, right):
    lx, ly, lw, lh = left
    rx, ry, rw, rh = right
    x0 = max(lx, rx)
    y0 = max(ly, ry)
    x1 = min(lx + lw, rx + rw)
    y1 = min(ly + lh, ry + rh)
    if x1 <= x0 or y1 <= y0:
        return None
    return x0, y0, x1 - x0, y1 - y0


def _diff_metrics(capture_px, ref_px, capture_rect, reference_rect):
    _validate_rect(capture_px, capture_rect, "capture")
    _validate_rect(ref_px, reference_rect, "reference")
    _, _, width, height = capture_rect
    if reference_rect[2:] != (width, height):
        raise VerificationError(
            "native comparison requires equal region sizes; "
            f"capture={capture_rect[2:]} reference={reference_rect[2:]}"
        )

    cap_x, cap_y, _, _ = capture_rect
    ref_x, ref_y, _, _ = reference_rect
    total_delta = 0
    different_pixels = 0
    max_pixel_delta = 0
    for dy in range(height):
        capture_row = capture_px[cap_y + dy]
        reference_row = ref_px[ref_y + dy]
        for dx in range(width):
            cr, cg, cb, _ = capture_row[cap_x + dx]
            rr, rg, rb, _ = reference_row[ref_x + dx]
            pixel_delta = abs(cr - rr) + abs(cg - rg) + abs(cb - rb)
            total_delta += pixel_delta
            if pixel_delta:
                different_pixels += 1
                max_pixel_delta = max(max_pixel_delta, pixel_delta)

    pixel_count = width * height
    return {
        "mean_rgb_delta": total_delta / pixel_count,
        "different_pixels": different_pixels,
        "compared_pixels": pixel_count,
        "max_pixel_delta": max_pixel_delta,
    }


def diff_score(capture_px, ref_px, cap_x, cap_y, ref_x, ref_y, width, height,
               ref_w=None, ref_h=None):
    """Return mean RGB delta for equal-sized regions, with no resampling.

    ``ref_w`` and ``ref_h`` remain accepted for source compatibility, but must
    equal ``width`` and ``height``. A request for proportional sampling is an
    error instead of a silent authenticity downgrade.
    """
    if ref_w is not None and ref_w != width:
        raise VerificationError("proportional reference resampling is disabled")
    if ref_h is not None and ref_h != height:
        raise VerificationError("proportional reference resampling is disabled")
    metrics = _diff_metrics(
        capture_px,
        ref_px,
        (cap_x, cap_y, width, height),
        (ref_x, ref_y, width, height),
    )
    return metrics["mean_rgb_delta"]


def compute_panel_width(region):
    """90th percentile of the rightmost non-black column per populated row."""
    rightmost_per_row = []
    for row in region:
        for column in range(len(row) - 1, -1, -1):
            if max(row[column][:3]) > 10:
                rightmost_per_row.append(column)
                break
    if not rightmost_per_row:
        return 0
    rightmost_per_row.sort()
    index = min(int(len(rightmost_per_row) * 0.9), len(rightmost_per_row) - 1)
    return rightmost_per_row[index]


def compute_left_edge(region):
    """10th percentile of the leftmost non-black column per populated row."""
    leftmost_per_row = []
    for row in region:
        for column, pixel in enumerate(row):
            if max(pixel[:3]) > 10:
                leftmost_per_row.append(column)
                break
    if not leftmost_per_row:
        return 0
    leftmost_per_row.sort()
    index = min(int(len(leftmost_per_row) * 0.1), len(leftmost_per_row) - 1)
    return leftmost_per_row[index]


def detect_fuel_bar(region):
    """Return the widest horizontal non-black run in a panel (diagnostic only)."""
    best = None
    for y, row in enumerate(region):
        run_start = None
        for x, pixel in enumerate(row + [(0, 0, 0, 255)]):
            populated = max(pixel[:3]) > 30
            if populated and run_start is None:
                run_start = x
            elif not populated and run_start is not None:
                run = (run_start, x - run_start, y)
                if best is None or run[1] > best[1]:
                    best = run
                run_start = None
    return best


def color_histogram(region):
    """16-bin histogram per RGB channel for non-black pixels."""
    bins = [Counter(), Counter(), Counter()]
    for row in region:
        for pixel in row:
            if max(pixel[:3]) > 10:
                for channel in range(3):
                    bins[channel][pixel[channel] // 16] += 1
    return tuple(dict(channel) for channel in bins)


def load_reference_manifest(path=REFERENCE_MANIFEST):
    if not path.exists():
        raise VerificationError(f"reference manifest not found: {path}")
    with path.open(encoding="utf-8") as handle:
        manifest = json.load(handle)
    if manifest.get("schema_version") != 1:
        raise VerificationError("unsupported reference manifest schema")
    if manifest.get("native_canvas") != [NATIVE_WIDTH, NATIVE_HEIGHT]:
        raise VerificationError(
            f"manifest native_canvas must be {NATIVE_WIDTH}x{NATIVE_HEIGHT}"
        )
    return manifest


def _sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _capture_provenance(capture_path, require_authenticity=False):
    """Validate an optional runner sidecar and return its evidence status."""
    manifest_path = Path(f"{capture_path}.json")
    if not manifest_path.is_file():
        if require_authenticity:
            raise VerificationError(
                "release authenticity requires a capture provenance sidecar"
            )
        return {
            "capture_manifest": None,
            "capture_kind": "unmanifested",
            "capture_authenticity_eligible": False,
        }
    with manifest_path.open(encoding="utf-8") as handle:
        manifest = json.load(handle)
    if manifest.get("schema_version") != 1:
        raise VerificationError(
            f"unsupported capture manifest schema: {manifest_path}"
        )
    capture = manifest.get("capture", {})
    if capture.get("sha256") != _sha256(capture_path):
        raise VerificationError(
            f"capture does not match its manifested SHA-256: {capture_path}"
        )
    if [capture.get("width"), capture.get("height")] != [
        NATIVE_WIDTH, NATIVE_HEIGHT
    ]:
        raise VerificationError(
            f"capture manifest does not declare {NATIVE_WIDTH}x{NATIVE_HEIGHT}"
        )
    if require_authenticity:
        source = manifest.get("source")
        binary = manifest.get("binary")
        inputs = manifest.get("inputs")
        provenance = manifest.get("provenance")
        source = source if isinstance(source, dict) else {}
        binary = binary if isinstance(binary, dict) else {}
        inputs = inputs if isinstance(inputs, dict) else {}
        provenance = provenance if isinstance(provenance, dict) else {}
        missing = [
            name for name, value in (
                ("harness_version", manifest.get("harness_version")),
                ("source", source),
                ("source.head", source.get("head")),
                ("binary.sha256", binary.get("sha256")),
                ("inputs", inputs),
                ("inputs.original_resource_fork_sha256",
                 inputs.get("original_resource_fork_sha256")),
                ("inputs.converted_asset_tree_sha256",
                 inputs.get("converted_asset_tree_sha256")),
                ("provenance", provenance),
                ("provenance.fixture_sha256",
                 provenance.get("fixture_sha256")),
                ("runtime", manifest.get("runtime")),
                ("command", manifest.get("command")),
            ) if not value
        ]
        random_policy = provenance.get("random")
        clock_policy = provenance.get("clock")
        input_policy = provenance.get("input")
        random_policy = random_policy if isinstance(random_policy, dict) else {}
        clock_policy = clock_policy if isinstance(clock_policy, dict) else {}
        input_policy = input_policy if isinstance(input_policy, dict) else {}
        if not (random_policy.get("seed") or random_policy.get("tape_sha256")):
            missing.append("provenance.random.seed_or_tape_sha256")
        if not clock_policy.get("sequence_sha256"):
            missing.append("provenance.clock.sequence_sha256")
        if not input_policy.get("sequence_sha256"):
            missing.append("provenance.input.sequence_sha256")
        display = provenance.get("display")
        display = display if isinstance(display, dict) else {}
        if not display.get("pixel_format"):
            missing.append("provenance.display.pixel_format")
        if not manifest.get("authenticity_eligible", False):
            missing.append("authenticity_eligible=true")
        if missing:
            raise VerificationError(
                "release authenticity sidecar is not eligible; missing/false: "
                + ", ".join(missing)
            )
    return {
        "capture_manifest": str(manifest_path),
        "capture_kind": manifest.get("capture_kind", "unknown"),
        "capture_authenticity_eligible": bool(
            manifest.get("authenticity_eligible", False)
        ),
    }


def _reference_spec(state, ref_path):
    """Return a manifest entry only when it describes this exact reference."""
    expected_path = REFERENCE_DIR / STATE_TO_REF.get(state, "")
    try:
        if ref_path.resolve() != expected_path.resolve():
            return None
    except OSError:
        return None
    manifest = load_reference_manifest()
    spec = manifest.get("references", {}).get(state)
    if spec and spec.get("file") == ref_path.name:
        return spec
    return None


def _prepare_comparison(capture_path, ref_path, state,
                        allow_diagnostic_reference=False,
                        require_authenticity=False):
    capture = load_bmp(capture_path)
    capture_size = image_size(capture)
    if capture_size != (NATIVE_WIDTH, NATIVE_HEIGHT):
        raise VerificationError(
            f"capture must be exactly {NATIVE_WIDTH}x{NATIVE_HEIGHT}; "
            f"got {capture_size[0]}x{capture_size[1]} ({capture_path}). "
            "Scaled captures are invalid; generate a fresh native screenshot."
        )
    capture_provenance = _capture_provenance(
        capture_path, require_authenticity=require_authenticity
    )

    reference_image = load_png_px(ref_path)
    actual_ref_size = image_size(reference_image)
    spec = _reference_spec(state, Path(ref_path))
    if spec is None:
        if require_authenticity:
            raise VerificationError(
                "release authenticity requires a manifest-backed authoritative reference"
            )
        if actual_ref_size != (NATIVE_WIDTH, NATIVE_HEIGHT):
            raise VerificationError(
                "an unmanifested reference must be exactly "
                f"{NATIVE_WIDTH}x{NATIVE_HEIGHT}; got "
                f"{actual_ref_size[0]}x{actual_ref_size[1]}"
            )
        return {
            "capture": capture,
            "reference": reference_image,
            "native_rect": NATIVE_RECT,
            "reference_status": "unmanifested-native",
            "reference_authoritative": False,
            "comparison_mode": "native-full-frame",
            **capture_provenance,
        }

    expected_size = tuple(spec["image_size"])
    if actual_ref_size != expected_size:
        raise VerificationError(
            f"reference {ref_path.name} is {actual_ref_size[0]}x{actual_ref_size[1]}, "
            f"but manifest records {expected_size[0]}x{expected_size[1]}"
        )
    expected_hash = spec.get("sha256", "")
    if len(expected_hash) != 64 or _sha256(ref_path) != expected_hash.lower():
        raise VerificationError(
            f"reference {ref_path.name} does not match its manifested SHA-256"
        )

    status = spec["comparison_status"]
    if require_authenticity and status != "authoritative-native":
        raise VerificationError(
            f"release authenticity requires an authoritative-native reference; "
            f"{ref_path.name} is {status}"
        )
    if status == "diagnostic-partial" and not allow_diagnostic_reference:
        native_rect = tuple(spec["native_rect"])
        raise DiagnosticReferenceSkipped(
            f"{ref_path.name} covers only {native_rect[2]}x{native_rect[3]} "
            "native pixels; its missing rows or columns are not recoverable. "
            "Use --allow-diagnostic-reference only for an intersection score."
        )
    if status not in {
        "authoritative-native",
        "diagnostic-native-crop",
        "diagnostic-partial",
    }:
        raise VerificationError(
            f"reference {ref_path.name} has unsupported status {status!r}"
        )

    content_rect = tuple(spec["content_rect"])
    native_rect = tuple(spec["native_rect"])
    _validate_rect(reference_image, content_rect, "manifest reference")
    if content_rect[2:] != native_rect[2:]:
        raise VerificationError(
            f"manifest rectangles differ in size for {ref_path.name}; "
            "resampling is not allowed"
        )
    _validate_rect(capture, native_rect, "manifest native")
    reference = get_region_pixels(reference_image, *content_rect)

    full_coverage = native_rect == NATIVE_RECT
    if status in {"authoritative-native", "diagnostic-native-crop"} and not full_coverage:
        raise VerificationError(
            f"full-frame reference {ref_path.name} does not cover the native canvas"
        )
    return {
        "capture": capture,
        "reference": reference,
        "native_rect": native_rect,
        "reference_status": status,
        "reference_authoritative": status == "authoritative-native",
        "comparison_mode": (
            "native-full-frame" if full_coverage else "diagnostic-intersection"
        ),
        **capture_provenance,
    }


def _compare_requested(prepared, requested_rect):
    native_rect = prepared["native_rect"]
    intersection = _intersect(native_rect, requested_rect)
    if intersection is None:
        return None
    nx, ny, width, height = intersection
    ref_rect = (
        nx - native_rect[0],
        ny - native_rect[1],
        width,
        height,
    )
    return _diff_metrics(
        prepared["capture"],
        prepared["reference"],
        intersection,
        ref_rect,
    )


def _base_metrics(prepared):
    compared = _compare_requested(prepared, NATIVE_RECT)
    canvas_pixels = NATIVE_WIDTH * NATIVE_HEIGHT
    full_coverage = compared["compared_pixels"] == canvas_pixels
    exact = full_coverage and compared["different_pixels"] == 0
    authoritative = prepared["reference_authoritative"]
    capture_eligible = prepared["capture_authenticity_eligible"]
    return {
        "diff_overall": compared["mean_rgb_delta"],
        "different_pixels": compared["different_pixels"],
        "compared_pixels": compared["compared_pixels"],
        "coverage_fraction": compared["compared_pixels"] / canvas_pixels,
        "max_pixel_delta": compared["max_pixel_delta"],
        "comparison_mode": prepared["comparison_mode"],
        "reference_status": prepared["reference_status"],
        "reference_authoritative": authoritative,
        "capture_manifest": prepared["capture_manifest"],
        "capture_kind": prepared["capture_kind"],
        "capture_authenticity_eligible": capture_eligible,
        "pixel_exact": exact,
        # Compatibility name: this is visual-reference readiness only. Full
        # product authenticity also requires behavioral, timing, and audio
        # oracles that are outside this screenshot verifier.
        "authenticity_ready": exact and authoritative and capture_eligible,
    }


def verify_gameplay(capture_path, ref_path, verbose=False,
                    allow_diagnostic_reference=False,
                    require_authenticity=False):
    """Compare the full gameplay frame and report native HUD diagnostics."""
    prepared = _prepare_comparison(
        capture_path, ref_path, "gameplay", allow_diagnostic_reference,
        require_authenticity,
    )
    metrics = _base_metrics(prepared)
    p1 = _compare_requested(prepared, P1_REGION)
    p2 = _compare_requested(prepared, P2_REGION)
    p1_capture = get_region_pixels(prepared["capture"], *P1_REGION)
    p2_capture = get_region_pixels(prepared["capture"], *P2_REGION)
    metrics.update({
        "diff_p1": p1["mean_rgb_delta"],
        "diff_p2": p2["mean_rgb_delta"],
        "p1_different_pixels": p1["different_pixels"],
        "p2_different_pixels": p2["different_pixels"],
        "p1_width": compute_panel_width(p1_capture),
        "p1_left": compute_left_edge(p1_capture),
        "p2_width": compute_panel_width(p2_capture),
        "fuel_bar": detect_fuel_bar(p1_capture),
    })
    if verbose:
        print("  Native gameplay regions: "
              f"P1={P1_REGION}, P2={P2_REGION}")
    return metrics


def verify_title(capture_path, ref_path, verbose=False,
                 allow_diagnostic_reference=False,
                 require_authenticity=False):
    """Compare the full title frame and report the native bottom toolbar."""
    prepared = _prepare_comparison(
        capture_path, ref_path, "title", allow_diagnostic_reference,
        require_authenticity,
    )
    metrics = _base_metrics(prepared)
    toolbar = _compare_requested(prepared, TITLE_TOOLBAR_REGION)
    metrics.update({
        "diff_toolbar": toolbar["mean_rgb_delta"],
        "toolbar_different_pixels": toolbar["different_pixels"],
    })
    if verbose:
        print(f"  Native title toolbar: {TITLE_TOOLBAR_REGION}")
    return metrics


def verify_shipselection(capture_path, ref_path, verbose=False,
                         allow_diagnostic_reference=False,
                         require_authenticity=False):
    """Compare the full ship-selection frame and report its dialog region."""
    prepared = _prepare_comparison(
        capture_path, ref_path, "shipselection", allow_diagnostic_reference,
        require_authenticity,
    )
    metrics = _base_metrics(prepared)
    ship = _compare_requested(prepared, SHIP_REGION)
    metrics.update({
        "diff_ship": ship["mean_rgb_delta"],
        "ship_different_pixels": ship["different_pixels"],
    })
    if verbose:
        print(f"  Native ship-selection diagnostic: {SHIP_REGION}")
    return metrics


def verify_full_frame(capture_path, ref_path, verbose=False, state=None,
                      allow_diagnostic_reference=False,
                      require_authenticity=False):
    """Compare a native frame 1:1, optionally over a declared partial reference."""
    if state is None:
        state = next(
            (name for name, filename in STATE_TO_REF.items()
             if filename == Path(ref_path).name),
            "custom",
        )
    prepared = _prepare_comparison(
        capture_path, ref_path, state, allow_diagnostic_reference,
        require_authenticity,
    )
    metrics = _base_metrics(prepared)
    if verbose:
        width, height = image_size(prepared["reference"])
        print(
            f"  Comparison: {prepared['comparison_mode']} ({width}x{height}), "
            "no resampling"
        )
    return metrics


def dispatch_verify(capture_path, ref_path, state, verbose=False,
                    allow_diagnostic_reference=False,
                    require_authenticity=False):
    if state == "gameplay":
        return verify_gameplay(
            capture_path, ref_path, verbose, allow_diagnostic_reference,
            require_authenticity
        )
    if state == "title":
        return verify_title(
            capture_path, ref_path, verbose, allow_diagnostic_reference,
            require_authenticity
        )
    if state == "shipselection":
        return verify_shipselection(
            capture_path, ref_path, verbose, allow_diagnostic_reference,
            require_authenticity
        )
    return verify_full_frame(
        capture_path,
        ref_path,
        verbose,
        state=state,
        allow_diagnostic_reference=allow_diagnostic_reference,
        require_authenticity=require_authenticity,
    )


def load_baselines():
    """Load only baselines generated by this native-comparison schema."""
    if not BASELINE_FILE.exists():
        return {}
    with BASELINE_FILE.open(encoding="utf-8") as handle:
        payload = json.load(handle)
    if not isinstance(payload, dict):
        return {}
    if payload.get("schema_version") != BASELINE_SCHEMA_VERSION:
        # Legacy scores came from scaled screenshots and a different metric.
        return {}
    if payload.get("native_canvas") != [NATIVE_WIDTH, NATIVE_HEIGHT]:
        return {}
    return payload.get("states", {})


def save_baselines(baselines):
    """Save explicitly non-authenticity development baselines."""
    ARTIFACTS_DIR.mkdir(parents=True, exist_ok=True)
    payload = {
        "schema_version": BASELINE_SCHEMA_VERSION,
        "native_canvas": [NATIVE_WIDTH, NATIVE_HEIGHT],
        "metric": "mean absolute RGB-channel sum, 1:1 native pixels",
        "purpose": "development regression comparison; not authenticity proof",
        "states": baselines,
    }
    with BASELINE_FILE.open("w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2)
        handle.write("\n")


def _is_current_capture_candidate(path):
    """Return true only for native captures with a matching runner sidecar.

    Legacy screenshots in the shared artifacts directory are unmanifested or
    scaled. They must never win automatic selection merely because they are
    newest; an explicit --capture path remains the way to inspect one.
    """
    manifest_path = Path(f"{path}.json")
    if not manifest_path.is_file():
        return False
    try:
        with manifest_path.open(encoding="utf-8") as handle:
            manifest = json.load(handle)
        capture = manifest.get("capture", {})
        return (
            manifest.get("schema_version") == 1
            and capture.get("sha256") == _sha256(path)
            and [capture.get("width"), capture.get("height")]
                == [NATIVE_WIDTH, NATIVE_HEIGHT]
        )
    except (OSError, json.JSONDecodeError, AttributeError):
        return False


def find_latest_capture(state):
    """Find the newest automatically trustworthy current-state capture."""
    if not SCREENSHOTS_DIR.exists():
        return None
    candidates = sorted(
        (path for path in SCREENSHOTS_DIR.glob(f"{state}_*.bmp")
         if _is_current_capture_candidate(path)),
        key=lambda path: path.stat().st_mtime,
    )
    return candidates[-1] if candidates else None


def compute_diff_for_capture(capture_path, state,
                             allow_diagnostic_reference=False):
    ref_path = REFERENCE_DIR / STATE_TO_REF.get(state, f"{state}.png")
    if not ref_path.exists():
        return None
    metrics = dispatch_verify(
        capture_path,
        ref_path,
        state,
        allow_diagnostic_reference=allow_diagnostic_reference,
    )
    return metrics["diff_overall"]


def _state_result(state, verbose=False, threshold=None, baseline_override=None,
                  capture_path=None, ref_path=None,
                  allow_diagnostic_reference=False,
                  require_authenticity=False):
    capture_path = Path(capture_path) if capture_path else find_latest_capture(state)
    if capture_path is None:
        return {"state": state, "status": "SKIP", "reason": "no capture"}
    ref_path = Path(ref_path) if ref_path else REFERENCE_DIR / STATE_TO_REF[state]
    if not ref_path.exists():
        return {"state": state, "status": "SKIP", "reason": "no reference"}
    if not capture_path.exists():
        return {
            "state": state,
            "status": "INVALID",
            "reason": f"capture not found: {capture_path}",
        }

    try:
        metrics = dispatch_verify(
            capture_path,
            ref_path,
            state,
            verbose,
            allow_diagnostic_reference,
            require_authenticity,
        )
    except DiagnosticReferenceSkipped as exc:
        return {"state": state, "status": "SKIP", "reason": str(exc)}
    except (VerificationError, OSError, json.JSONDecodeError) as exc:
        return {"state": state, "status": "INVALID", "reason": str(exc)}

    diff = metrics["diff_overall"]
    authenticity_ready = metrics["authenticity_ready"]
    if threshold is None:
        passed = metrics["pixel_exact"]
        status = "PIXEL-EXACT" if passed else "DIFFERENT"
        gate_kind = "pixel-exact-reference"
    else:
        passed = diff <= threshold
        status = "REGRESSION-PASS" if passed else "REGRESSION-FAIL"
        gate_kind = "explicit-regression-threshold"

    baseline = baseline_override
    if baseline is None:
        baseline = load_baselines().get(state)
    return {
        "state": state,
        "status": status,
        "passed": passed,
        "gate_kind": gate_kind,
        "capture": str(capture_path),
        "reference": str(ref_path),
        "diff": diff,
        "baseline": baseline,
        "threshold": threshold,
        "authenticity_ready": authenticity_ready,
        "metrics": metrics,
    }


def verify_one_state(state, verbose=False, threshold_override=None,
                     baseline_override=None):
    """Compatibility API returning (passed, diff, baseline, threshold)."""
    result = _state_result(
        state,
        verbose=verbose,
        threshold=threshold_override,
        baseline_override=baseline_override,
        require_authenticity=False,
    )
    return (
        result.get("passed", False),
        result.get("diff"),
        result.get("baseline"),
        result.get("threshold"),
    )


def _json_safe_metrics(metrics):
    return {
        key: list(value) if isinstance(value, tuple) else value
        for key, value in metrics.items()
    }


def _print_single_result(result):
    status = result["status"]
    if status in {"SKIP", "INVALID"}:
        print(f"{status}: {result['reason']}")
        return

    diff = result["diff"]
    metrics = result["metrics"]
    print(f"Comparison: {metrics['comparison_mode']} (1:1, no resampling)")
    print(
        f"Difference: mean RGB delta={diff:.4f}; "
        f"different pixels={metrics['different_pixels']}/"
        f"{metrics['compared_pixels']}"
    )
    baseline = result.get("baseline")
    if baseline is not None:
        if baseline > 0:
            change = ((diff - baseline) / baseline) * 100
            print(f"Native regression baseline: {baseline:.4f} ({change:+.1f}%)")
        else:
            print(f"Native regression baseline: {baseline:.4f}")

    if result["gate_kind"] == "explicit-regression-threshold":
        print(
            f"{status}: diff={diff:.4f}, explicit threshold="
            f"{result['threshold']:.4f}"
        )
        if not result["authenticity_ready"]:
            print("AUTHENTICITY NOT ESTABLISHED: a regression threshold is not pixel parity.")
    elif metrics["pixel_exact"]:
        if result["authenticity_ready"]:
            print("PIXEL-EXACT TO AUTHORITATIVE REFERENCE: the complete native frame matches.")
        else:
            print("PIXEL-EXACT TO DIAGNOSTIC REFERENCE: the complete native frame matches.")
            print("REFERENCE PROVENANCE NOT ESTABLISHED: this is not an authenticity pass.")
        print("Pixel parity alone does not prove behavioral authenticity.")
    else:
        print("AUTHENTICITY NOT ESTABLISHED: native pixels differ from the reference.")


def main():
    parser = argparse.ArgumentParser(
        description="Compare native 640x480 screenshots 1:1 with manifested references"
    )
    parser.add_argument("--state", choices=ALL_STATES)
    parser.add_argument("--all", action="store_true",
                        help="Compare every state; skips make the suite incomplete")
    parser.add_argument("--set-baseline", action="store_true",
                        help="Record native diagnostic scores (not authenticity proof)")
    parser.add_argument("--baseline", type=float,
                        help="Override the informational native baseline")
    parser.add_argument("--capture", type=Path,
                        help="Specific capture (default: newest state_*.bmp)")
    parser.add_argument("--reference", type=Path,
                        help="Specific reference; non-manifested files must be 640x480")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--json", action="store_true")
    parser.add_argument(
        "--threshold",
        type=float,
        help="Explicit development regression threshold; never proves authenticity",
    )
    parser.add_argument(
        "--allow-diagnostic-reference",
        action="store_true",
        help="Permit intersection scoring for a manifest-declared partial reference",
    )
    parser.add_argument(
        "--require-authenticity",
        action="store_true",
        help=(
            "Release mode: reject unprovenanced/ineligible captures and "
            "non-authoritative references"
        ),
    )
    args = parser.parse_args()

    if args.threshold is not None and args.threshold < 0:
        parser.error("--threshold must be non-negative")

    if args.set_baseline:
        baselines = load_baselines()
        recorded = 0
        for state in ALL_STATES:
            result = _state_result(
                state,
                verbose=args.verbose,
                allow_diagnostic_reference=args.allow_diagnostic_reference,
                require_authenticity=args.require_authenticity,
            )
            if result["status"] in {"SKIP", "INVALID"}:
                print(f"  {state}: {result['status']} - {result['reason']}")
                continue
            baselines[state] = result["diff"]
            recorded += 1
            print(f"  {state}: native diagnostic baseline={result['diff']:.4f}")
        if recorded:
            save_baselines(baselines)
            print(f"\nNative regression baselines saved to {BASELINE_FILE}")
            print("These baselines measure change; they do not establish authenticity.")
            return
        print("ERROR: no valid native captures; no baselines written")
        sys.exit(2)

    if args.all:
        results = [
            _state_result(
                state,
                verbose=args.verbose,
                threshold=args.threshold,
                allow_diagnostic_reference=args.allow_diagnostic_reference,
                require_authenticity=args.require_authenticity,
            )
            for state in ALL_STATES
        ]
        complete = all(result.get("passed", False) for result in results)
        if args.json:
            serializable = []
            for result in results:
                result = dict(result)
                if "metrics" in result:
                    result["metrics"] = _json_safe_metrics(result["metrics"])
                serializable.append(result)
            print(json.dumps({
                "native_canvas": [NATIVE_WIDTH, NATIVE_HEIGHT],
                "gate_kind": (
                    "explicit-regression-threshold" if args.threshold is not None
                    else "pixel-exact-reference"
                ),
                "complete": complete,
                "results": serializable,
            }, indent=2))
        else:
            print(f"\n{'State':<18} {'Status':<17} {'Diff':>10} {'Coverage':>10}")
            print("-" * 59)
            for result in results:
                diff = result.get("diff")
                diff_text = f"{diff:.2f}" if diff is not None else "-"
                metrics = result.get("metrics", {})
                coverage = metrics.get("coverage_fraction")
                coverage_text = f"{coverage:.1%}" if coverage is not None else "-"
                print(
                    f"{result['state']:<18} {result['status']:<17} "
                    f"{diff_text:>10} {coverage_text:>10}"
                )
                if result["status"] in {"SKIP", "INVALID"}:
                    print(f"  {result['reason']}")
            print("-" * 59)
            if complete and args.threshold is None:
                authoritative = all(
                    result.get("metrics", {}).get("reference_authoritative", False)
                    for result in results
                )
                print("PIXEL-PARITY SUITE READY: every full native reference is pixel-exact.")
                if not authoritative:
                    print("REFERENCE PROVENANCE NOT ESTABLISHED: this is not an authenticity pass.")
                print("Pixel parity alone does not prove behavioral authenticity.")
            elif complete:
                print("REGRESSION GATE PASS (authenticity evaluated separately per state).")
            else:
                print("INCOMPLETE/FAILED: authenticity has not been established.")
        sys.exit(0 if complete else 1)

    if not args.state:
        parser.error("--state is required (or use --set-baseline / --all)")

    capture_path = args.capture or find_latest_capture(args.state)
    if capture_path is None:
        print(
            f"ERROR: no capture found for '{args.state}' in {SCREENSHOTS_DIR}; "
            "run game_runner.py first"
        )
        sys.exit(2)
    ref_path = args.reference or REFERENCE_DIR / STATE_TO_REF[args.state]

    if not args.json:
        print(f"Verifying: {capture_path}")
        print(f"Reference: {ref_path}")
    result = _state_result(
        args.state,
        verbose=args.verbose and not args.json,
        threshold=args.threshold,
        baseline_override=args.baseline,
        capture_path=capture_path,
        ref_path=ref_path,
        allow_diagnostic_reference=args.allow_diagnostic_reference,
        require_authenticity=args.require_authenticity,
    )
    if args.json:
        payload = dict(result)
        if "metrics" in payload:
            payload["metrics"] = _json_safe_metrics(payload["metrics"])
        print(json.dumps(payload, indent=2))
    else:
        _print_single_result(result)

    if result["status"] in {"SKIP", "INVALID"}:
        sys.exit(2)
    sys.exit(0 if result["passed"] else 1)


if __name__ == "__main__":
    main()
