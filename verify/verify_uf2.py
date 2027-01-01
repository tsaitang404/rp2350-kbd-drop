"""Check RP2350 Arm-S UF2 integrity relative to the matching raw binary."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
import sys

def check(condition, message):
    if not condition:
        raise ValueError(message)

def verify(path, binary):
    data = path.read_bytes()
    raw = binary.read_bytes()
    check(data and raw and len(data) % 512 == 0, 'bad file size')
    pages = []
    for pos in range(0, len(data), 512):
        b = data[pos:pos+512]
        m0, m1, flags, addr, count, seq, total, family = unpack_from('<8I', b)
        check((m0,m1,unpack_from('<I',b,508)[0]) == (0x0a324655,0x9e5d5157,0x0ab16f30), 'UF2 magic')
        check(count==256 and addr%256==0, 'payload size or alignment')
        payload = b[32:32+count]
        if family == 0xe48bff57:
            # picotool gen_abs_block / RP2350-E10
            check(pos==0 and flags==0xa000 and seq==0 and total==2, 'unexpected absolute block')
            check(payload==b'\xef'*256 and unpack_from('<I',b,288)[0]==0x9957e304, 'wrong ignore marker')
            check(addr==0x100fef00 and len(raw)<=0xfe000, 'compatibility block location')
            print(f'RP2350-E10 compatibility block at {addr:#010x}, ignore marker valid')
            continue
        check(family==0xe48bff59 and flags==0x2000, 'expected RP2350 Arm-S')
        check(seq==len(pages) and total==(len(raw)+255)//256, 'sequence/total')
        check(addr==0x10000000+seq*256 and addr+count<=0x100fe000, 'unexpected address')
        pages.append(payload)
    check(len(data)//512==len(pages)+1, 'missing RP2350-E10 compatibility block')
    check(b''.join(pages)==raw+b'\0'*(-len(raw)%256), 'raw BIN mismatch')
    stack, entry = unpack_from('<2I',raw)
    check(0x20000000 < stack <= 0x20082000 and stack%8==0, 'stack pointer')
    check(entry%2==1 and 0x10000000 <= (entry&~1) < 0x10000000+len(raw), 'reset vector')
    print(f'{path.name} {len(data)} bytes, SHA256 {sha256(data).hexdigest()}')
    print(f'RP2350 Arm-S 0xe48bff59, {len(pages)} pages, 0x10000000..{0x10000000+256*len(pages)-1:#010x}')
    print(f'BIN {len(raw)} bytes match with zero padding, SP {stack:#010x}, reset {entry:#010x}')
    print('PASS')
if __name__=='__main__':
    uf2=Path(sys.argv[1])
    verify(uf2,Path(sys.argv[2]) if len(sys.argv)>2 else uf2.with_suffix('.bin'))
