"""Build the position-independent x86 extension with GCC and GNU binutils."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


SOURCE = Path(__file__).resolve().parent


def build(destination):
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        with (work / "dialog_data.h").open("w", encoding="ascii") as header:
            subprocess.run([sys.executable, str(SOURCE / "dialog_template.py")],
                           stdout=header, check=True)
        for name in ("editor", "movement", "lines", "parenting"):
            subprocess.run([
                "gcc", "-m32", "-std=c11", "-Os", "-ffreestanding", "-fPIE",
                "-fno-stack-protector", "-fno-asynchronous-unwind-tables", "-fno-jump-tables",
                "-fno-builtin", "-msse2", "-mfpmath=sse", "-Wall", "-Wextra", "-Werror",
                "-I", str(work), "-c", str(SOURCE / (name + ".c")), "-o", name + ".o",
            ], cwd=work, check=True)
        subprocess.run(["as", "--32", str(SOURCE / "hooks.S"), "-o", "hooks.o"],
                       cwd=work, check=True)
        subprocess.run(["ld", "-m", "elf_i386", "-T", str(SOURCE / "layout.ld"),
                        "hooks.o", "editor.o", "movement.o", "lines.o", "parenting.o", "-o", "payload.elf"],
                       cwd=work, check=True)
        relocs = subprocess.check_output(["readelf", "-r", "payload.elf"], cwd=work, text=True)
        if "There are no relocations" not in relocs:
            raise RuntimeError(relocs)
        symbols = subprocess.check_output(["nm", "-n", "payload.elf"], cwd=work, text=True)
        addresses = {}
        for name in ("tick_hook", "marker_hook", "alpha_marker_hook", "speed_marker_hook",
                     "alpha_jump_marker_hook", "rotation_marker_hook", "position_marker_hook",
                     "direction_marker_hook", "key_down_hook", "key_up_hook", "sample_curve",
                     "line_read_hook", "line_post_read_hook", "line_save_hook", "line_select_hook",
                     "line_prefix_hook", "scan_line_5", "scan_line_6", "scan_line_7", "scan_line_8"):
            match = re.search(r"^([0-9a-f]+) [Tt] " + name + "$", symbols, re.M)
            if match is None:
                raise RuntimeError(f"Missing symbol {name}")
            addresses[name] = int(match[1], 16)
        subprocess.run(["objcopy", "-O", "binary", "-j", ".payload", "payload.elf",
                        str(destination)], cwd=work, check=True)
        destination.with_suffix(".json").write_text(json.dumps(addresses, indent=2) + "\n", encoding="ascii")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python3 source/build.py payload.bin")
    build(Path(sys.argv[1]).resolve())
