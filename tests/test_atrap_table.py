#!/usr/bin/env python3
"""Regression tests for canonical QuickDraw A-Trap assignments."""

import json
import unittest
from pathlib import Path

from scripts.atrap_table import resolve_trap


class QuickDrawTrapTests(unittest.TestCase):
    def assert_traps(self, expected):
        for opcode, name in expected.items():
            with self.subTest(opcode=f"0x{opcode:04X}"):
                self.assertEqual(resolve_trap(opcode), name)

    def test_sound_manager_traps(self):
        self.assert_traps({
            0xA801: "_SndDisposeChannel",
            0xA803: "_SndDoCommand",
            0xA804: "_SndDoImmediate",
            0xA805: "_SndPlay",
            0xA807: "_SndNewChannel",
        })

    def test_graphics_port_traps(self):
        self.assert_traps({
            0xA86D: "_InitPort",
            0xA86E: "_InitGraf",
            0xA86F: "_OpenPort",
            0xA870: "_LocalToGlobal",
            0xA871: "_GlobalToLocal",
            0xA872: "_GrafDevice",
            0xA873: "_SetPort",
            0xA874: "_GetPort",
            0xA875: "_SetPortBits",
            0xA876: "_PortSize",
            0xA877: "_MovePortTo",
            0xA878: "_SetOrigin",
            0xA879: "_SetClip",
            0xA87A: "_GetClip",
            0xA87B: "_ClipRect",
            0xA87C: "_BackPat",
            0xA87D: "_ClosePort",
        })

    def test_text_traps(self):
        self.assert_traps({
            0xA882: "_StdText",
            0xA883: "_DrawChar",
            0xA884: "_DrawString",
            0xA885: "_DrawText",
            0xA886: "_TextWidth",
            0xA887: "_TextFont",
            0xA888: "_TextFace",
            0xA889: "_TextMode",
            0xA88A: "_TextSize",
            0xA88B: "_GetFontInfo",
            0xA88C: "_StringWidth",
            0xA88D: "_CharWidth",
            0xA88E: "_SpaceExtra",
        })

    def test_color_traps(self):
        self.assert_traps({
            0xA862: "_ForeColor",
            0xA863: "_BackColor",
            0xAA00: "_OpenCPort",
            0xAA05: "_CopyPixMap",
            0xAA06: "_SetPortPix",
            0xAA14: "_RGBForeColor",
            0xAA15: "_RGBBackColor",
            0xAA16: "_SetCPixel",
            0xAA18: "_GetCTable",
            0xAA2A: "_GetMainDevice",
            0xAA31: "_SetGDevice",
            0xAA46: "_GetNewCWindow",
            0xAA91: "_NewPalette",
            0xAA94: "_ActivatePalette",
            0xAA95: "_SetPalette",
            0xAA97: "_PmForeColor",
            0xAA98: "_PmBackColor",
            0xAAA2: "_PMgrDispatch",
            0xAB1D: "_QDExtensions",
        })

    def test_region_and_package_traps(self):
        self.assert_traps({
            0xA830: "_Pack14",
            0xA8D7: "_BitMapToRegion",
        })

    def test_cursor_and_pen_traps_are_not_conflated(self):
        self.assert_traps({
            0xA852: "_HideCursor",
            0xA853: "_ShowCursor",
            0xA896: "_HidePen",
            0xA897: "_ShowPen",
        })

    def test_adjacent_system_dispatch_traps(self):
        self.assert_traps({
            0xA88F: "_OSDispatch",
            0xA89F: "_Unimplemented",
        })

    def test_application_startup_traps(self):
        self.assert_traps({
            0xA8FE: "_InitFonts",
            0xA912: "_InitWindows",
            0xA930: "_InitMenus",
            0xA9CC: "_TEInit",
            0xA97B: "_InitDialogs",
        })

    def test_vertical_retrace_installation_traps(self):
        self.assert_traps({
            0xA033: "_VInstall",
            0xA034: "_VRemove",
            0xA06F: "_SlotVInstall",
            0xA070: "_SlotVRemove",
        })

    def test_toolbox_auto_pop_bit_is_ignored(self):
        self.assertEqual(resolve_trap(0xAC87), "_TextFont")

    def test_generated_instruction_traps_match_the_table(self):
        instructions_path = Path(__file__).parents[1] / "disassembly" / "instructions.json"
        instructions = json.loads(instructions_path.read_text(encoding="utf-8"))
        for instruction in instructions:
            opcode_text = instruction.get("trap_opcode")
            if opcode_text is None:
                continue
            with self.subTest(segment=instruction["segment"], offset=instruction["offset"]):
                self.assertEqual(
                    instruction["trap_name"],
                    resolve_trap(int(opcode_text, 16)),
                )


if __name__ == "__main__":
    unittest.main()
