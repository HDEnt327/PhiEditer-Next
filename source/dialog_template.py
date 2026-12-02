"""Emit a standard, DWORD-aligned Win32 dialog template as C data."""

import struct


def wide(text):
    return text.encode("utf-16-le") + b"\0\0"


def make_dialog(kind):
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
    if kind in ("alpha", "speed"):
        is_alpha = kind == "alpha"
        description = ("Approximate the selected fade with linear alpha events." if is_alpha
                       else "Ease from the preceding speed marker to the selected one.")
        controls[0] = ("static", 0xFFFF, 9, 8, 222, 18, description, 0)
        controls[1] = ("static", 0xFFFF, 9, 31, 140, 10, "Easing ID (1-29)", 0)
        del controls[3:5]
        controls[6] = ("static", 0xFFFF, 9, 101, 222, 20,
                       "Save a copy first if you need to revert.", 0)
    if kind == "lines":
        controls = [
            ("static", 0xFFFF, 9, 9, 225, 14, "Line IDs start at 0. Added lines are saved in the PEC chart.", 0),
            ("static", 0xFFFF, 9, 32, 105, 12, "Active lines", 0),
            ("static", 104, 122, 32, 70, 12, "", 0),
            ("static", 0xFFFF, 9, 53, 105, 12, "Line ID to select", 0),
            ("edit", 101, 122, 50, 42, 14, "", 0x00812080),
            ("button", 1, 174, 50, 53, 15, "Select", 0x10001),
            ("static", 0xFFFF, 9, 79, 220, 24,
             "Add up to 50 lines. Only a blank last added line can be removed.", 0),
            ("button", 105, 9, 122, 61, 16, "Add Line", 0x10000),
            ("button", 106, 78, 122, 88, 16, "Remove Last Line", 0x10000),
            ("button", 2, 174, 122, 53, 16, "Close", 0x10000),
        ]
    if kind == "parent":
        controls = [
            ("static", 0xFFFF, 9, 8, 220, 18, "Leave both beats blank to use the selected event.", 0),
            ("static", 0xFFFF, 9, 31, 140, 10, "Parent line ID", 0),
            ("edit", 101, 162, 28, 66, 14, "", 0x00812080),
            ("button", 107, 9, 49, 211, 12, "Follow movement", 0x10003),
            ("button", 108, 9, 66, 211, 12, "Follow rotation (orbit and turn)", 0x10003),
            ("button", 109, 9, 83, 94, 12, "Follow alpha", 0x10003),
            ("button", 110, 110, 83, 100, 12, "Follow speed", 0x10003),
            ("static", 0xFFFF, 9, 105, 145, 10, "Steps per beat (8 = 1/8 beat)", 0),
            ("edit", 103, 162, 102, 66, 14, "", 0x00812080),
            ("static", 0xFFFF, 9, 127, 53, 10, "Start beat", 0),
            ("edit", 111, 59, 124, 48, 14, "", 0x00812080 & ~0x2000),
            ("static", 0xFFFF, 115, 127, 56, 10, "End beat", 0),
            ("edit", 112, 176, 124, 52, 14, "", 0x00812080 & ~0x2000),
            ("button", 113, 9, 144, 220, 12, "Use selected event as range only (ignore its motion)", 0x10003),
            ("static", 0xFFFF, 9, 165, 222, 19, "Writes ordinary PEC events. Save a copy to keep the original.", 0),
            ("button", 1, 118, 190, 53, 15, "Apply", 0x10001),
            ("button", 2, 176, 190, 52, 15, "Cancel", 0x10000),
        ]
    title = {"move": "Independent axis easing", "alpha": "Alpha easing", "speed": "Speed easing",
             "lines": "Judge Lines", "parent": "Line parenting"}[kind]
    classes = {"button": 0x80, "edit": 0x81, "static": 0x82}
    height = 213 if kind == "parent" else 151
    data = bytearray(struct.pack("<IIHhhhh", 0x80C800C0, 0, len(controls), 0, 0, 237, height))
    data.extend(b"\0" * 4 + wide("PhiEditer - " + title))
    data.extend(struct.pack("<H", 9) + wide("Segoe UI"))
    for kind, ident, x, y, width, height, label, extra_style in controls:
        data.extend(b"\0" * (-len(data) % 4))
        data.extend(struct.pack("<IIhhhhHHH", 0x50000000 | extra_style, 0,
                                x, y, width, height, ident, 0xFFFF, classes[kind]))
        data.extend(wide(label) + b"\0\0")
    return data


if __name__ == "__main__":
    for kind in ("move", "alpha", "speed", "lines", "parent"):
        data = make_dialog(kind)
        print(f"static const unsigned char {kind}_dialog[] __attribute__((aligned(4))) = {{")
        for start in range(0, len(data), 16):
            print("    " + ", ".join(f"0x{byte:02x}" for byte in data[start:start + 16]) + ",")
        print("};")
