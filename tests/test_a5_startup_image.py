import hashlib
import sys
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from scripts.dump_data_resource import expand_a5_image


class A5StartupImageTests(unittest.TestCase):
    def test_original_resources_expand_to_canonical_image(self):
        data = (ROOT / "assets" / "data_resource_0.bin").read_bytes()
        zero = (ROOT / "assets" / "zero_resource_0.bin").read_bytes()
        image = expand_a5_image(data, zero)

        self.assertEqual(12808, len(image))
        self.assertEqual(
            "52c0de2eaf5d26c34642a85299772664d52d243c240942313e8d13943deec9c7",
            hashlib.sha256(image).hexdigest(),
        )

    def test_known_pascal_strings_land_at_original_a5_offsets(self):
        data = (ROOT / "assets" / "data_resource_0.bin").read_bytes()
        zero = (ROOT / "assets" / "zero_resource_0.bin").read_bytes()
        image = expand_a5_image(data, zero)

        def pascal(a5_offset: int) -> bytes:
            index = len(image) + a5_offset
            length = image[index]
            return image[index + 1:index + 1 + length]

        self.assertEqual(b"Start a new game.", pascal(-0xB06))
        self.assertEqual(b"Highscores.", pascal(-0xA7A))
        self.assertEqual(b"Velocex-11/750       ", pascal(-0x498))
        self.assertEqual(b"Press return to begin playing.", pascal(-0x318))


if __name__ == "__main__":
    unittest.main()
