"""Exercise the patched event hook using original timing code and mocked Win32 APIs."""

import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def verify(root, tests, data, symbols):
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
    print("PE section layout passed")

    subprocess.run(['gcc','-m32','-Os','-fno-pie','-ffreestanding','-fno-stack-protector',
                    '-fno-asynchronous-unwind-tables','-mno-sse','-S',str(tests / "test.c"),'-o','test-gcc.s'],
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
        for rva, result in [(0x2439c,1),(0x2461f,2)]:
            memory[rva:rva+6]=b'\xb8'+struct.pack('<I',result)+b'\xc3'
        memory[0x6020:0x6027]=b'\xb8'+struct.pack('<I',0x8100000)+b'\xff\xe0'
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
    .include "test-gcc.s"
    .bss
    .align 16
    .space 32768
    stack_end:
    .section .old,"awx"
    .incbin "memory.bin"
    .section .add,"ax"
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
    parser.add_argument("--exe", type=Path, default=bundle / "PhiEditer-Axis-Easing-v3.exe")
    parser.add_argument("--symbols", type=Path, default=bundle / "payload.json")
    args = parser.parse_args()
    data = args.exe.read_bytes()
    symbols = json.loads(args.symbols.read_bytes())
    with tempfile.TemporaryDirectory() as work:
        verify(Path(work), tests, data, symbols)


if __name__ == "__main__":
    main()
