"""Classify synthetic WCH ChipID values only. No device access."""
import argparse
import re

# DBGMCU_GetCHIPID, openwch/ch32x035 af1c85f. Only bits 7..4 vary.
PATTERNS = {
    0x035A0601: "CH32X033F8P",
    0x03500601: "CH32X035R8T",
    0x03510601: "CH32X035C8T",
    0x035E0601: "CH32X035F8U",
    0x03560601: "CH32X035G8U",
    0x035B0601: "CH32X035G8R",
    0x03570601: "CH32X035F7P",
}


def classify(value):
    if not isinstance(value, str) or not re.fullmatch(r"(?:0[xX])?[0-9A-Fa-f]{8}", value):
        raise ValueError("expected exactly eight hexadecimal digits, optionally prefixed by 0x")
    model = PATTERNS.get(int(value, 16) & 0xFFFFFF0F)
    if model is None:
        raise ValueError("unrecognized ChipID pattern")
    return model


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("synthetic_id")
    try:
        print("Synthetic pattern only:", classify(parser.parse_args().synthetic_id))
    except ValueError as error:
        parser.error(str(error))
