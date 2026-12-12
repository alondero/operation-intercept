"""Versioned deterministic gameplay-slice scenarios and their binary transport."""
from __future__ import annotations

import hashlib
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
A5_SIZE = 12808
HEAP_SIZE = 65536
HEAP_BASE = 0x00F00000
ORACLE_FILES = {f"resources/code/CODE_{i}.bin" for i in (1, 2, 4, 5, 7, 8)} | {
    "resources/code/CODE_0_jumptable.json"}
KEYBOARD_ADAPTER_KEYS = {0,1,4,9,14,15,36,45,49,53,123,124,125,126}
BINDINGS = {"up": 6, "down": 8, "left": 10, "right": 12, "fire": 14, "pause": 16}
FIELD_TYPES = {"u8": (1, False), "s8": (1, True), "u16": (2, False),
               "s16": (2, True), "u32": (4, False), "s32": (4, True)}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def integer(value, low: int, high: int, label: str) -> int:
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f"{label} must be an integer in [{low}, {high}]")
    return value


def images(spec: dict) -> tuple[bytes, bytes, bytes]:
    fixture = spec["fixture"]
    if fixture["kind"] != "synthetic_secondary_tick":
        raise ValueError("This runner requires an explicitly synthetic secondary-tick start")
    a5, heap = bytearray(A5_SIZE), bytearray(HEAP_SIZE)
    for seed in fixture["a5_seeds"]:
        width = integer(seed["width"], 1, 4, "seed width")
        if width not in (1, 2, 4):
            raise ValueError("seed width must be 1, 2, or 4")
        offset = integer(seed["offset"], -A5_SIZE, -width, "A5 offset")
        value = integer(seed["value"], -(1 << (width * 8 - 1)), (1 << (width * 8)) - 1, "seed value")
        a5[A5_SIZE + offset:A5_SIZE + offset + width] = (value & ((1 << (width * 8)) - 1)).to_bytes(width, "big")
    for seed in fixture.get("heap_seeds", []):
        width = integer(seed["width"], 1, 4, "heap seed width")
        if width not in (1, 2, 4):
            raise ValueError("heap seed width must be 1, 2, or 4")
        offset = integer(seed["offset"], 0, HEAP_SIZE - width, "heap seed offset")
        if offset < 0x6112 and offset + width > 0x6000:
            raise ValueError("Heap seeds cannot overlap the preference fixture")
        value = integer(seed["value"], -(1 << (width * 8 - 1)), (1 << (width * 8)) - 1, "heap seed value")
        heap[offset:offset + width] = (value & ((1 << (width * 8)) - 1)).to_bytes(width, "big")
    preferences = bytearray(18)
    preferences[2:4] = integer(fixture["preferences"]["sound_effects"], 0, 3, "sound effects").to_bytes(2, "big")
    keys = fixture["preferences"]["bindings"]
    if set(keys) != set(BINDINGS):
        raise ValueError("Preferences must define all six original bindings")
    for name, offset in BINDINGS.items():
        preferences[offset:offset + 2] = integer(keys[name], 0, 127, name).to_bytes(2, "big")
    heap[0x6000:0x6004] = (HEAP_BASE + 0x6100).to_bytes(4, "big")
    heap[0x6100:0x6100 + len(preferences)] = preferences
    a5[A5_SIZE - 0x13A0:A5_SIZE - 0x139C] = (HEAP_BASE + 0x6000).to_bytes(4, "big")
    return bytes(a5), bytes(heap), bytes(preferences)


def validate(spec: dict, root: Path = ROOT) -> tuple[bytes, bytes, bytes]:
    if spec["profile"] != "macintosh_4bit_colour":
        raise ValueError("V1 replay supports only the 4-bit colour Macintosh profile")
    scopes = ("secondary_tick", "spawn_pool_and_secondary_tick", "spawn_pool_secondary_and_projectile_tick")
    if type(spec["version"]) is not int or spec["version"] not in (1, 2) or spec["scope"] not in scopes:
        raise ValueError("Only version 1/2 declared gameplay-slice replay is implemented")
    if spec["scope"] == scopes[2] and spec["version"] != 2:
        raise ValueError("Projectile replay requires version 2 RNG transport")
    adapter = spec.get("keyboard_capture", "direct_mac_keymap")
    if adapter not in ("direct_mac_keymap", "sdl_scancode_fixture"):
        raise ValueError("Unsupported keyboard capture adapter")
    if spec["oracle"]["kind"] != "musashi_toolbox_harness":
        raise ValueError("This runner is a Musashi/Toolbox oracle, not an original emulator")
    rng = spec["rng"]
    if spec["version"] == 1:
        if rng != {"kind": "tape", "values": []}:
            raise ValueError("Version 1 requires an empty RNG tape")
    else:
        if set(rng) != {"kind", "values", "calls_per_step"} or rng["kind"] != "tape":
            raise ValueError("Version 2 RNG requires values and calls_per_step")
        if not isinstance(rng["values"], list) or len(rng["values"]) > 10000:
            raise ValueError("RNG tape must contain at most 10000 WORDs")
        for value in rng["values"]:
            integer(value, 0, 65535, "raw RNG WORD")
        if not isinstance(rng["calls_per_step"], list) or len(rng["calls_per_step"]) != len(spec["virtual_tick_count"]):
            raise ValueError("RNG call checkpoints must cover every step")
        for calls in rng["calls_per_step"]:
            integer(calls, 0, 10000, "RNG calls per step")
        if sum(rng["calls_per_step"]) != len(rng["values"]):
            raise ValueError("RNG call checkpoints must consume the complete tape")
    if spec["expected_mode_transitions"] or spec["framebuffer_checkpoints"] or spec["persistence_mutations"]:
        raise ValueError("Mode transitions, pixels, and persistence require a fuller runtime oracle")
    fixtures = spec["resource_fixtures"]
    if set(fixtures) != ORACLE_FILES:
        raise ValueError("Declare hashes for all six CODE files and CODE 0 jump-table metadata")
    for name, digest in fixtures.items():
        if sha256((root / name).read_bytes()) != digest:
            raise ValueError(f"Resource fixture hash mismatch: {name}")
    a5, heap, preferences = images(spec)
    for name, blob in (("a5", a5), ("heap", heap), ("preferences", preferences)):
        if sha256(blob) != spec["fixture"]["sha256"][name]:
            raise ValueError(f"Initial {name} fixture hash mismatch")
    if int.from_bytes(a5[A5_SIZE - 0x155C:A5_SIZE - 0x155A], "big") != 0:
        raise ValueError("V1 fixture must use the original 4-bit colour selector zero")
    integer(spec["toolbox"]["text_width"], -32768, 32767, "TextWidth fixture")
    clocks = spec["virtual_tick_count"]
    if not 1 <= len(clocks) <= 10000:
        raise ValueError("Replay requires 1..10000 virtual ticks")
    for tick in clocks:
        integer(tick, 0, 0xFFFFFFFF, "TickCount")
    previous = -1
    for event in spec["inputs"]:
        step = integer(event["at_step"], 0, len(clocks) - 1, "input step")
        integer(event["at_tick"], 0, 0xFFFFFFFF, "input tick")
        if step < previous or event["at_tick"] != clocks[step]:
            raise ValueError("Inputs must preserve step order and their virtual tick timestamp")
        previous = step
        kind = event["kind"]
        if kind in ("key_down", "key_up"):
            integer(event["keycode"], 0, 127, "Mac keycode")
            if adapter == "sdl_scancode_fixture" and event["keycode"] not in KEYBOARD_ADAPTER_KEYS:
                raise ValueError("Scancode fixture cannot represent this Mac keycode")
        elif kind == "mouse_move":
            integer(event["v"], -32768, 32767, "Point.v")
            integer(event["h"], -32768, 32767, "Point.h")
        elif kind not in ("mouse_down", "mouse_up"):
            raise ValueError(f"Unsupported input kind: {kind}")
    fields = spec["state_fields"]
    if not fields:
        raise ValueError("Declare per-tick state fields")
    for name, field in fields.items():
        if field["type"] not in FIELD_TYPES:
            raise ValueError(f"Unsupported field type: {name}")
        width, _ = FIELD_TYPES[field["type"]]
        integer(field["offset"], -A5_SIZE, -width, name)
    seen_steps = set()
    for expected in spec["expected"]:
        integer(expected["step"], 0, len(clocks) - 1, "expected step")
        if expected["step"] in seen_steps:
            raise ValueError("Expected checkpoints must have unique steps")
        seen_steps.add(expected["step"])
        if not set(expected["fields"]) <= set(fields):
            raise ValueError("An expected checkpoint names an undeclared state field")
        for name, value in expected["fields"].items():
            width, signed = FIELD_TYPES[fields[name]["type"]]
            bits = width * 8
            integer(value, -(1 << (bits - 1)) if signed else 0,
                    (1 << (bits - (1 if signed else 0))) - 1, name)
    if spec["sound_events"] != []:
        raise ValueError("This initial fixture expects no sound; active event expectations are not implemented")
    return a5, heap, preferences


def packet(spec: dict) -> bytes:
    a5, heap, _ = validate(spec)
    ticks = spec["virtual_tick_count"]
    output = bytearray(b"OISC" + bytes((spec["version"], 0, 0, 0)))
    output += struct.pack(">IIIhH", A5_SIZE, HEAP_SIZE, len(ticks), spec["toolbox"]["text_width"], int(spec.get("keyboard_capture") == "sdl_scancode_fixture") | (2 if spec["scope"] != "secondary_tick" else 0) | (4 if spec["scope"] == "spawn_pool_secondary_and_projectile_tick" else 0))
    if spec["version"] == 2:
        output += struct.pack(">I", len(spec["rng"]["values"]))
    output += a5 + heap
    if spec["version"] == 2:
        for value in spec["rng"]["values"]:
            output += struct.pack(">H", value)
    keys, v, h, button, cursor = set(), 100, 100, False, 0
    inputs = spec["inputs"]
    for step, tick in enumerate(ticks):
        while cursor < len(inputs) and inputs[cursor]["at_step"] == step:
            event = inputs[cursor]
            if event["kind"] == "key_down":
                keys.add(event["keycode"])
            elif event["kind"] == "key_up":
                keys.discard(event["keycode"])
            elif event["kind"] == "mouse_move":
                v, h = event["v"], event["h"]
            elif event["kind"] in ("mouse_down", "mouse_up"):
                button = event["kind"] == "mouse_down"
            cursor += 1
        keymap = bytearray(16)
        for key in keys:
            keymap[key // 8] |= 1 << (key & 7)
        output += struct.pack(">I", tick) + keymap + struct.pack(">hhB", v, h, button)
    return bytes(output)


def field_value(a5: bytes, field: dict) -> int:
    width, signed = FIELD_TYPES[field["type"]]
    start = A5_SIZE + field["offset"]
    return int.from_bytes(a5[start:start + width], "big", signed=signed)
