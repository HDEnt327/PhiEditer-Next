"""Exercise the patched event hook using original timing code and mocked Win32 APIs."""

import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


# Ground the test's field counts in PEC record types, independent of patch_editor.py.
RECORDS = {
    "n1": (0x825C, 5), "n2": (0x8317, 6), "n3": (0x8401, 5), "n4": (0x84B9, 5),
    "cv": (0x8565, 3), "cp": (0x85BB, 4), "cd": (0x8615, 3), "cr": (0x8675, 5),
    "ca": (0x86DD, 3), "cf": (0x8731, 4), "cm": (0x87A6, 6),
}


def verify(root, tests, data, symbols, charts):
    cases = [(site, 49, fields) for site, fields in RECORDS.values()]
    for chart in charts:
        for row in chart.read_text(encoding="utf-8-sig").splitlines():
            words = row.split()
            if not words or words[0] not in RECORDS:
                continue
            site, fields = RECORDS[words[0]]
            if len(words) != fields + 1:
                raise SystemExit(f"{chart}: expected {fields} fields for {words[0]}")
            cases.append((site, int(words[1]), fields))
    (root / "scan_cases.h").write_text("".join(
        f"    {{{site}, {line}, {fields}}},\n" for site, line, fields in cases
    ), encoding="ascii")
    p=struct.unpack_from('<I',data,0x3c)[0]
    n=struct.unpack_from('<H',data,p+6)[0]
    pe=p+24
    optional_size=struct.unpack_from('<H',data,p+20)[0]
    section_alignment=struct.unpack_from('<I',data,pe+32)[0]
    image_size, headers_size=struct.unpack_from('<II',data,pe+56)
    im=bytearray(image_size)

    def page_end(value):
        return (value + section_alignment - 1) & -section_alignment

    expected_rva=page_end(headers_size)
    for i in range(n):
        name,size,va,length,at=struct.unpack_from('<8sIIII',data,pe+optional_size+i*40)
        if va != expected_rva:
            section=name.rstrip(b"\0").decode("ascii")
            raise SystemExit(f"{section} starts at {va:#x}; expected {expected_rva:#x}")
        expected_rva=page_end(va+max(size,length))
        im[va:va+length]=data[at:at+length]
    if expected_rva != image_size:
        raise SystemExit(f"Section layout ends at {expected_rva:#x}; SizeOfImage is {image_size:#x}")
    if struct.unpack_from("<I", im, 0xB2A0)[0] != 30:
        raise SystemExit("Stock scene initialization must retain its 30-line count")
    print("PE section layout passed")

    subprocess.run(['gcc','-m32','-Os','-fno-pie','-ffreestanding','-fno-stack-protector',
                    '-fno-asynchronous-unwind-tables','-mno-sse','-I',str(root),'-S',str(tests / "test.c"),'-o','test-gcc.s'],
                   cwd=root,check=True)

    for address in (0x400000,0x1000000):
        memory=bytearray(im)
        rel, size=struct.unpack_from('<II',data,pe+96+5*8)
        stop=rel+size
        while rel<stop:
            page, length=struct.unpack_from('<II',memory,rel)
            for at in range(rel+8,rel+length,2):
                entry=struct.unpack_from('<H',memory,at)[0]
                if entry>>12==3:
                    offset=page+(entry&0xfff)
                    old=struct.unpack_from('<I',memory,offset)[0]
                    struct.pack_into('<I',memory,offset,old+address-0x400000)
            rel+=length

        memory[0xda49]=0xc3  # Return just after the displaced cookie load.
        for rva in (0x2bc26,0x2bbc6):
            memory[rva:rva+4]=b'\xc9\xc2\x08\x00'  # Mock the stock callback body.
        for rva, result in [(0x2439c,1),(0x2461f,2),(0x24bd0,1),(0x24e5f,2),(0x23fe3,1),(0x241d8,2)]:
            memory[rva:rva+6]=b'\xb8'+struct.pack('<I',result)+b'\xc3'
        for rva, stub in ((0x6020,0x8100000),(0x61a0,0x8100100),(0x5d60,0x8100200)):
            memory[rva:rva+7]=b'\xb8'+struct.pack('<I',stub)+b'\xff\xe0'
        # Stop before the Windows SEH epilog, after native prefix and refresh writes.
        for rva in (0x6b00,0x8f80,0x7ec0,0x1b5bb,0x1b5e9,0x5e10):
            memory[rva]=0xc3
        # The read wrapper is tested independently from the next hook.
        memory[0xcfff:0xcfff+6]=b'\xe8'+struct.pack('<i',symbols["line_read_hook"]-0xd004)+b'\xc3'
        # Validate both replayed loads before returning to the harness.
        memory[0xd6f7:0xd706]=bytes.fromhex("3c5a 0f94c0 85d2 0f94c1 20c8 0fb6c0")
        memory[0xd706]=0xc3
        memory[0x8886:0x8888]=b'\xc9\xc3'
        for site, fields in RECORDS.values():
            start = site + 5
            # Check the caller's genuine argument cleanup before unwinding.
            stack_cleanup = 4 * (fields + 2)
            memory[start:start+7] = bytes((0x83, 0xC4, stack_cleanup, 0x5B, 0xC9, 0xC3, 0x90))
        memory[0x87fb:0x8800]=bytes.fromhex("31c0 5b c9 c3")
        for rva, stub in ((0x2890,0x8100300),(0x2ec0,0x8100400),(0x5ec0,0x8100200),
                          (0x60e0,0x8100500),(0x5f70,0x8100600)):
            memory[rva:rva+7]=b'\xb8'+struct.pack('<I',stub)+b'\xff\xe0'
        (root/'memory.bin').write_bytes(memory)

        source=f'''
    .text
    .code64
    .global _start
    _start:
        lea stack_end, %rsp
        pushq $0x23
        pushq $run32
        lretq
    .code32
    run32:
        mov $0x2b, %ax
        mov %ax, %ds
        mov %ax, %es
        push ${symbols["speed_marker_hook"]}
        push ${symbols["alpha_marker_hook"]}
        push ${symbols["marker_hook"]}
        push ${address}
        call run
        mov %eax,%edi
        ljmp $0x33, $finish
    .code64
    finish:
        mov $60,%eax
        syscall
    .code32
    .global tick_entry
    tick_entry:
        mov 4(%esp),%eax
        call *%eax
        ret
    .global key_entry
    key_entry:
        mov 4(%esp),%eax
        lea 8(%esp),%edx
        push $0
        push %edx
        call *%eax
        ret
    .global marker_entry
    marker_entry:
        jmp *4(%esp)
    .global read_test, post_read_test, save_test, scan_test, select_test
    read_test:
        mov 4(%esp),%eax
        sub $0x6ea,%eax
        jmp *%eax
    post_read_test:
        push %ebp
        mov %esp,%ebp
        sub $0x50,%esp
        movb $0x5a,-0x50(%ebp)
        mov $17,%edx
        call *8(%ebp)
        leave
        ret
    save_test:
        jmp *4(%esp)
    select_test:
        mov 8(%esp),%eax
        jmp *4(%esp)
    scan_test:
        push %ebp
        mov %esp,%ebp
        sub $4,%esp
        push %ebx
        mov 8(%ebp),%ecx
        mov 16(%ebp),%eax
        mov 20(%ebp),%edx
        cmp $1,%eax
        jle 2f
    1:
        push %edx
        dec %edx
        dec %eax
        cmp $1,%eax
        jg 1b
    2:
        lea -4(%ebp),%edx
        push %edx
        push 16(%ebp)
        push 12(%ebp)
        jmp *%ecx
    .include "test-gcc.s"
    .bss
    .align 16
    .space 32768
    stack_end:
    .section .old,"awx"
    .incbin "memory.bin"
    .section .add,"ax"
    add_stubs:
    .global add_move_entry
    add_move_entry:
        mov %esp,%edx
        push 16(%edx)
        push 12(%edx)
        push 8(%edx)
        push 4(%edx)
        sub $24,%esp
        movsd %xmm3,16(%esp)
        movsd %xmm2,8(%esp)
        movsd %xmm1,0(%esp)
        push %ecx
        call mock_insert
        add $44,%esp
        ret $16
    .org add_stubs + 0x100
    add_alpha_entry:
        mov %esp,%edx
        push 8(%edx)
        push 4(%edx)
        sub $16,%esp
        movsd %xmm2,8(%esp)
        movsd %xmm1,0(%esp)
        push %ecx
        call mock_alpha
        add $28,%esp
        ret $8
    .org add_stubs + 0x200
    add_speed_entry:
        sub $16,%esp
        movsd %xmm2,8(%esp)
        movsd %xmm1,0(%esp)
        push %ecx
        call mock_speed
        add $20,%esp
        ret
    .org add_stubs + 0x300
        jmp mock_scan
    .org add_stubs + 0x400
        jmp mock_save_blocked
    .org add_stubs + 0x500
        mov %esp,%edx
        push 8(%edx)
        push 4(%edx)
        sub $24,%esp
        movsd %xmm3,16(%esp)
        movsd %xmm2,8(%esp)
        movsd %xmm1,0(%esp)
        push %ecx
        call mock_rotate
        add $36,%esp
        ret $8
    .org add_stubs + 0x600
        push 4(%esp)
        sub $8,%esp
        movsd %xmm1,(%esp)
        push %ecx
        call mock_opacity_jump
        add $16,%esp
        ret $4
    '''
        (root/'test.s').write_text(source)
        subprocess.run(['as','--64','test.s','-o','test.o'],cwd=root,check=True)
        subprocess.run(['ld','-Ttext=0x8000000',f'--section-start=.old={address:#x}',
                        '--section-start=.add=0x8100000','test.o','-o','test'],cwd=root,check=True)
        ret=subprocess.run([str(root/'test')],cwd=root).returncode
        if ret:
            raise SystemExit(f"Fixture failed at image base {address:#x} with status {ret}")
        print(f"Fixture passed at image base {address:#x}")

def main():
    tests = Path(__file__).resolve().parent
    bundle = tests.parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=bundle / "PhiEditer-Event-Easing-v10.exe")
    parser.add_argument("--symbols", type=Path, default=bundle / "payload.json")
    parser.add_argument("--chart", type=Path, action="append", default=[])
    args = parser.parse_args()
    data = args.exe.read_bytes()
    symbols = json.loads(args.symbols.read_bytes())
    with tempfile.TemporaryDirectory() as work:
        verify(Path(work), tests, data, symbols, args.chart)


if __name__ == "__main__":
    main()
