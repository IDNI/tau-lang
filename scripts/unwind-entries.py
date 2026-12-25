#!/usr/bin/env python3
"""unwind-entries.py <Mach-O x86_64 file>...: checks the compact unwind entries that take the stack size of a function
from its code. Such an entry must point to the operand of `sub $size, %rsp` (48 81 ec). Fails when one does not."""
import struct
import sys


def sections(b):
    """Name -> (address, size, file offset) of the sections, and the address of __TEXT."""
    assert struct.unpack_from('<2I', b, 0) == (0xfeedfacf, 0x1000007), 'not a Mach-O x86_64 file'
    found, text, off = {}, 0, 32
    for _ in range(struct.unpack_from('<I', b, 16)[0]):
        cmd, size = struct.unpack_from('<2I', b, off)
        if cmd == 0x19:  # LC_SEGMENT_64
            name = b[off + 8:off + 24].rstrip(b'\0').decode()
            if name == '__TEXT':
                text = struct.unpack_from('<Q', b, off + 24)[0]
            for i in range(struct.unpack_from('<I', b, off + 64)[0]):
                o = off + 72 + 80 * i
                found[name, b[o:o + 16].rstrip(b'\0').decode()] = \
                    struct.unpack_from('<2Q', b, o + 32) + struct.unpack_from('<I', b, o + 48)
        off += size
    return found, text


def entries(u):
    """(offset of the function in __TEXT, encoding) of every entry of __unwind_info."""
    common_at, common_n, _, _, index_at, index_n = struct.unpack_from('<6I', u, 4)
    common = struct.unpack_from(f'<{common_n}I', u, common_at)
    for k in range(index_n - 1):
        base, page = struct.unpack_from('<2I', u, index_at + 12 * k)
        kind = struct.unpack_from('<I', u, page)[0]
        if kind == 2:  # a regular page
            at, n = struct.unpack_from('<2H', u, page + 4)
            for i in range(n):
                yield struct.unpack_from('<2I', u, page + at + 8 * i)
        elif kind == 3:  # a compressed page
            at, n, enc_at, enc_n = struct.unpack_from('<4H', u, page + 4)
            own = struct.unpack_from(f'<{enc_n}I', u, page + enc_at)
            for i in range(n):
                w = struct.unpack_from('<I', u, page + at + 4 * i)[0]
                x = w >> 24
                yield base + (w & 0xffffff), common[x] if x < common_n else own[x - common_n]


wrong_files = 0
for path in sys.argv[1:]:
    b = open(path, 'rb').read()
    found, text = sections(b)
    addr, _, at = found['__TEXT', '__text']
    _, size, uat = found['__TEXT', '__unwind_info']
    right, wrong = 0, []
    for f, e in entries(b[uat:uat + size]):
        if e >> 24 & 0xf != 3:
            continue
        code = at + text + f - addr
        o = e >> 16 & 0xff
        if b[code + o - 3:code + o] == b'\x48\x81\xec':
            right += 1
        else:
            wrong.append(f'{f:#x}: {b[code:code + 24].hex(" ")}')
    if right or wrong:
        print(f'  {path.split("/")[-1]}: {right} right, {len(wrong)} wrong')
    for w in wrong:
        print(f'    {w}')
    wrong_files += bool(wrong)
sys.exit(1 if wrong_files else 0)
