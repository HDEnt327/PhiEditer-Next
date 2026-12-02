"""Install the axis-easing extension into a copy of the exact stock EXE."""

import argparse
import hashlib
import json
from pathlib import Path
import struct


STOCK_SHA256 = "616123f5d69f3085d9a2f3207df2ffc75feec0e9c4661764c955e4c892931307"
CODE = 0x87000
STATE = 0x8F000
STATE_SIZE = 0x4000
BUNDLE = Path(__file__).resolve().parent


def aligned(value, alignment):
    return (value + alignment - 1) & -alignment


def patch(original, payload, symbols):
    if hashlib.sha256(original).hexdigest() != STOCK_SHA256:
        raise ValueError("Use the unmodified PhiEditer.exe from the supplied v0.1.9.2 ZIP.")
    if not (0 < len(payload) <= STATE - CODE):
        raise ValueError("The extension code exceeds its reserved address range.")

    output = bytearray(original)
    u16 = lambda offset: struct.unpack_from("<H", output, offset)[0]
    u32 = lambda offset: struct.unpack_from("<I", output, offset)[0]
    pe = u32(0x3C)
    coff = pe + 4
    header = coff + 20
    count = u16(coff + 2)
    table = header + u16(coff + 16)
    extra = table + 40 * count
    if any(output[extra:extra + 80]) or extra + 80 > u32(header + 60):
        raise ValueError("There is no space for both extension section headers.")

    sections = [struct.unpack_from("<IIII", output, table + 40 * i + 8)
                for i in range(count)]

    def file_offset(rva):
        for _, start, raw_size, raw_pointer in sections:
            if start <= rva < start + raw_size:
                return raw_pointer + rva - start
        raise ValueError(f"Unmapped original address {rva:#x}")

    def call_bytes(site, target):
        return b"\xe8" + struct.pack("<i", target - site - 5)

    # Two fixed arguments (FILE*, format), then one pointer per PEC field.
    # cr has five fields, cf has four, and cm has six.
    record_sites = {
        0x825C: 7, 0x8317: 8, 0x8401: 7, 0x84B9: 7,
        0x8565: 5, 0x85BB: 6, 0x8615: 5, 0x8675: 7,
        0x86DD: 5, 0x8731: 6, 0x87A6: 8,
    }
    code_hooks = (
        (0xDA44, b"\xa1\x08\xf0\x46\x00", 0xDA45, 0xE8, symbols["tick_hook"]),
        (0x2BC20, b"\x55\x8b\xec\x83\xec\x08", None, 0xE9, symbols["key_down_hook"]),
        (0x2BBC0, b"\x55\x8b\xec\x83\xec\x08", None, 0xE9, symbols["key_up_hook"]),
        (0x24397, b"\xb9\x1c\xa8\x47\x00", 0x24398, 0xE9, symbols["marker_hook"]),
        (0x24BCB, b"\xb9\x1c\xa8\x47\x00", 0x24BCC, 0xE9, symbols["alpha_marker_hook"]),
        (0x23FDE, b"\xb9\xdc\xa8\x47\x00", 0x23FDF, 0xE9, symbols["speed_marker_hook"]),
        (0x23CDF, b"\xb9\xdc\xa8\x47\x00", 0x23CE0, 0xE9, symbols["alpha_jump_marker_hook"]),
        (0x247AF, b"\xb9\x1c\xa8\x47\x00", 0x247B0, 0xE9, symbols["rotation_marker_hook"]),
        (0x232E6, b"\x51\x8d\x85\xd8\xfe\xff\xff", None, 0xE9, symbols["position_marker_hook"]),
        (0x238A9, b"\x51\x8d\x85\xd8\xfe\xff\xff", None, 0xE9, symbols["direction_marker_hook"]),
        (0xD6E9, call_bytes(0xD6E9, 0x7EC0), None, 0xE8, symbols["line_read_hook"]),
        (0xD6EE, b"\x8a\x45\xb0\x8b\x15\x54\xaa\x47\x00",
         0xD6F3, 0xE8, symbols["line_post_read_hook"]),
        (0x8880, b"\x55\x8b\xec\x83\xe4\xc0", None, 0xE9, symbols["line_save_hook"]),
        (0x1B5D3, b"\xa3\x24\xf9\x46\x00", 0x1B5D4, 0xE9, symbols["line_select_hook"]),
        (0x1B6EF, b"\xe9\xee\xfe\xff\xff", None, 0xE9, symbols["line_prefix_hook"]),
        (0x1B742, b"\xe9\x9b\xfe\xff\xff", None, 0xE9, symbols["line_prefix_hook"]),
    ) + tuple(
        (site, call_bytes(site, 0x2890), None, 0xE8, symbols[f"scan_line_{count}"])
        for site, count in record_sites.items()
    )
    if (symbols["tick_hook"] != CODE or
        any(not CODE <= target < CODE + len(payload) for _, _, _, _, target in code_hooks)):
        raise ValueError("The extension build has an unexpected entry-point layout.")
    removed = {reloc for _, _, reloc, _, _ in code_hooks if reloc is not None}
    reloc_rva, reloc_len = struct.unpack_from("<II", output, header + 96 + 5 * 8)
    pos = file_offset(reloc_rva)
    end = pos + reloc_len
    while pos < end:
        page, size = struct.unpack_from("<II", output, pos)
        if size < 8 or size % 2 or pos + size > end:
            raise ValueError("Unexpected base relocation block.")
        for at in range(pos + 8, pos + size, 2):
            entry = u16(at)
            address = page + (entry & 0xFFF)
            if entry >> 12 == 3 and address in removed:
                struct.pack_into("<H", output, at, entry & 0xFFF)
                removed.remove(address)
        pos += size
    if removed:
        raise ValueError("An original instruction's base relocation could not be removed.")

    for rva, expected, _, opcode, target in code_hooks:
        at = file_offset(rva)
        if output[at:at + len(expected)] != expected:
            raise ValueError(f"Unexpected original instruction at {rva:#x}.")
        replacement = bytes([opcode]) + struct.pack("<i", target - (rva + 5))
        output[at:at + len(expected)] = replacement.ljust(len(expected), b"\x90")

    alignment = u32(header + 36)
    raw_start = aligned(len(output), alignment)
    raw_size = aligned(len(payload), alignment)
    output.extend(b"\0" * (raw_start - len(output)))
    output.extend(payload.ljust(raw_size, b"\0"))
    # Reserve the full virtual range up to .phidata. Windows requires
    # adjacent section RVAs. The file only needs the bytes of the payload.
    struct.pack_into("<8sIIIIIIHHI", output, extra, b".phicode", STATE - CODE, CODE,
                     raw_size, raw_start, 0, 0, 0, 0, 0x60000020)
    struct.pack_into("<8sIIIIIIHHI", output, extra + 40, b".phidata", STATE_SIZE, STATE,
                     0, 0, 0, 0, 0, 0, 0xC0000080)
    struct.pack_into("<H", output, coff + 2, count + 2)
    struct.pack_into("<I", output, header + 4, u32(header + 4) + raw_size)
    struct.pack_into("<I", output, header + 12, u32(header + 12) + STATE_SIZE)
    struct.pack_into("<I", output, header + 56, STATE + STATE_SIZE)
    return bytes(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("output", type=Path, help="new EXE path")
    parser.add_argument("--payload", type=Path, default=BUNDLE / "payload.bin",
                        help="compiled payload and its neighboring JSON symbol file")
    args = parser.parse_args()
    try:
        symbols = json.loads(args.payload.with_suffix(".json").read_text(encoding="ascii"))
        modified = patch(args.original.read_bytes(), args.payload.read_bytes(), symbols)
        with args.output.open("xb") as destination:
            destination.write(modified)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"error: {error}\n")
    print(f"Created {args.output}")


if __name__ == "__main__":
    main()
