"""Emit a standard, DWORD-aligned Win32 dialog template as C data."""

import struct


def wide(text):
    return text.encode("utf-16-le") + b"\0\0"


def make_dialog():
    controls = [
        ("static", 0xFFFF, 9, 8, 222, 18, "Choose a separate easing for each axis (1-29).", 0),
        ("static", 0xFFFF, 9, 31, 140, 10, "X easing ID", 0),
        ("edit", 101, 162, 28, 66, 14, "", 0x00812080),
        ("static", 0xFFFF, 9, 50, 140, 10, "Y easing ID", 0),
        ("edit", 102, 162, 47, 66, 14, "", 0x00812080),
        ("static", 0xFFFF, 9, 69, 140, 10, "Steps per beat (8 = 1/8 beat)", 0),
        ("edit", 103, 162, 66, 66, 14, "", 0x00812080),
        ("static", 0xFFFF, 9, 88, 222, 10, "1 Linear    2 Out Sine    3 In Sine    4 Out Quad    5 In Quad", 0),
        ("static", 0xFFFF, 9, 101, 222, 20, "Replaces the selected move. Save a copy first if you need to revert.", 0),
        ("button", 1, 118, 128, 53, 15, "Linearize", 0x10001),
        ("button", 2, 176, 128, 52, 15, "Cancel", 0x10000),
    ]
    classes = {"button": 0x80, "edit": 0x81, "static": 0x82}
    data = bytearray(struct.pack("<IIHhhhh", 0x80C800C0, 0, len(controls), 0, 0, 237, 151))
    data.extend(b"\0" * 4 + wide("PhiEditer - Independent axis easing"))
    data.extend(struct.pack("<H", 9) + wide("Segoe UI"))
    for kind, ident, x, y, width, height, label, extra_style in controls:
        data.extend(b"\0" * (-len(data) % 4))
        data.extend(struct.pack("<IIhhhhHHH", 0x50000000 | extra_style, 0,
                                x, y, width, height, ident, 0xFFFF, classes[kind]))
        data.extend(wide(label) + b"\0\0")
    return data


if __name__ == "__main__":
    data = make_dialog()
    print("static const unsigned char dialog_template[] __attribute__((aligned(4))) = {")
    for start in range(0, len(data), 16):
        print("    " + ", ".join(f"0x{byte:02x}" for byte in data[start:start + 16]) + ",")
    print("};")
