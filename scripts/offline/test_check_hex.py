import hashlib
import unittest

from check_hex import inspect


def line(offset, data=b"", kind=0):
    raw = bytes([len(data), offset >> 8, offset & 255, kind]) + data
    return b":" + (raw + bytes([-sum(raw) & 255])).hex().encode() + b"\r\n"


MAIN = line(0, b"\x08\x00", 4)
DATA = line(0, b"abc")
EOF = b":00000001FF\n"


class HexTests(unittest.TestCase):
    def test_addresses_and_digests(self):
        image = DATA + line(3, b"d") + EOF
        for head, alias, start in [(MAIN, False, 0x08000000), (b"", True, 0)]:
            result = inspect(head + image, zero_alias=alias)
            self.assertEqual(result["bytes"], 4)
            self.assertEqual(result["start"], hex(start))
            self.assertEqual(result["end_exclusive"], hex(start + 4))
            self.assertEqual(result["image_sha256"], hashlib.sha256(b"abcd").hexdigest())
            self.assertEqual(result["file_sha256"], hashlib.sha256(head + image).hexdigest())

    def test_no_auto_remap(self):
        with self.assertRaises(ValueError):
            inspect(DATA + EOF)
        with self.assertRaises(ValueError):
            inspect(MAIN + DATA + EOF, zero_alias=True)

    def test_end_exclusive(self):
        full = MAIN + b"".join(line(i, bytes(128)) for i in range(0, 0xF800, 128))
        self.assertEqual(inspect(full + EOF)["bytes"], 63488)
        with self.assertRaisesRegex(ValueError, "outside"):
            inspect(full + line(0xF800, b"x") + EOF)
        with self.assertRaisesRegex(ValueError, "outside"):
            inspect(MAIN + line(0xF7FF, b"xy") + EOF)

    def test_syntax_and_structure(self):
        for payload in [b"", EOF, DATA, DATA + EOF + EOF, DATA + EOF + DATA,
                        DATA + EOF + b"\n", b":00000001FE", b":00000001GG",
                        b":01000001FF", b":00000001F", b" :00000001FF",
                        DATA + line(1, kind=1), DATA + line(0, b"x", 1),
                        line(0, b"x", 4) + DATA + EOF, line(1, b"xx", 4) + DATA + EOF,
                        line(0) + EOF, DATA + b":00000001FE", DATA + b":01000001FF",
                        DATA + line(0, b"abcd", 5) + EOF, DATA + line(0, b"xx", 2) + EOF]:
            with self.subTest(payload=payload), self.assertRaises(ValueError):
                inspect(MAIN + payload)

    def test_discontinuity_and_out_of_range(self):
        for record in [DATA, line(2, b"c"), line(4, b"x"), line(65535, b"xx"),
                       line(0, b"\x1f\xff", 4), line(0, b"\xff\xff", 4),
                       line(0, b"\x00\x00", 4)]:
            with self.subTest(record=record), self.assertRaises(ValueError):
                inspect(MAIN + DATA + record + EOF)
