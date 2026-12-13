import unittest

from chipid import classify


class ChipIDTests(unittest.TestCase):
    def test_revision_nibble(self):
        for nibble in "0123456789abcdef":
            self.assertEqual(classify(f"0x035A06{nibble}1"), "CH32X033F8P")
            self.assertEqual(classify(f"035706{nibble}1"), "CH32X035F7P")

    def test_other_packages(self):
        for digit, package in zip("01E6B", ("R8T", "C8T", "F8U", "G8U", "G8R")):
            self.assertEqual(classify(f"035{digit}0601"), "CH32X035" + package)

    def test_unknown_or_malformed(self):
        for value in (None, "", "035A061", "1035A0601", "035A0601 ", "0x035A06x1",
                      "035A0600", "035A0701", "135A0601", "035C0601", "1A86FE0C",
                      "00000000", "FFFFFFFF", "035A0601" * 3):
            with self.subTest(value=value), self.assertRaises(ValueError):
                classify(value)
