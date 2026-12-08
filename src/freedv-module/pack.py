"""Pack the two link-base builds into a DMRRX.BIN-layout card image.

Layout (BI1BIF DV loader): IMAGE_BYTES image, then NREL u16 word indices the
loader adds (base - LINK_BASE) to. Unused slots all point at the dummy word
at +4 (in .head), which nothing reads."""
import struct, hashlib, sys
IMAGE, RES, NREL, MEM, LINK = 0x293A8, 0x297CA, 529, 0x41E18, 0x20700000
a = open('fdv_0x20700000.bin', 'rb').read()
b = open('fdv_0x20710000.bin', 'rb').read()
assert len(a) == len(b) and len(a) <= IMAGE, len(a)
a = a.ljust(len(a) + (-len(a)) % 4, b'\0'); b = b.ljust(len(a), b'\0')
rel = []
for i in range(0, len(a), 4):
    x = struct.unpack_from('<I', a, i)[0]; y = struct.unpack_from('<I', b, i)[0]
    if x != y:
        assert y - x == 0x10000 and LINK <= x < LINK + MEM, (hex(i), hex(x), hex(y))
        rel.append(i // 4)
assert struct.unpack_from('<I', a, 4)[0] == 0 and 1 not in rel
print('relocations:', len(rel))
assert len(rel) <= NREL
rel += [1] * (NREL - len(rel))
img = a.ljust(IMAGE, b'\0')
card = img + struct.pack('<%dH' % NREL, *rel)
assert len(card) == RES
out = sys.argv[1] if len(sys.argv) > 1 else 'FDVRX.BIN'
assert img[:4] == b'AFDV'
open(out, 'wb').write(card)
h = hashlib.sha256(card).hexdigest()
print(out, len(card), h)
open(out + '.sha256', 'w').write(h + '\n')
