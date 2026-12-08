import sys, hashlib, struct, subprocess
sys.path.insert(0, '/home/claude/dl/IC-705-Firmware'); sys.path.insert(0, '.')
from tools.decode_705_main import decode_main
from splice_repack import rebuild
B = 0x20005000
src = open(sys.argv[1], 'rb').read()
_, main, _ = decode_main(src)
m = bytearray(main)
A = open('A.bin', 'rb').read(); T = open('B.bin', 'rb').read()
# 1) stock converter 0x201202D0 (A32, 184 bytes) -> part A (Thumb)
assert bytes(m[0x201202D0-B:0x201202D8-B]).hex() == 'f0412de9d8051fe5'
assert len(A) <= 0x20120388 - 0x201202D0
m[0x201202D0-B:0x201202D0-B+len(A)] = A
# 2) sole caller 0x201203C4: BL 0x201202D0 -> BLX 0x201202D0 (A32 -> Thumb)
assert struct.unpack_from('<I', m, 0x201203C4-B)[0] == 0xEBFFFFC1
off = 0x201202D0 - (0x201203C4 + 8)
struct.pack_into('<I', m, 0x201203C4-B, 0xFA000000 | ((off >> 2) & 0xFFFFFF) | (((off >> 1) & 1) << 24))
# 3) part B + state into BI1BIF region payload tail (copied to 0x2081F6A0.. at boot)
PAY = lambda ram: 0x20386E40 + (ram - 0x2081F6A0) - B
assert not any(m[PAY(0x20820341):PAY(0x208203A0)]), 'region tail not free'
m[PAY(0x20820344):PAY(0x20820344)+len(T)] = T
assert len(T) <= 0x20820394 - 0x20820344
# 4) visible marker on SET > Others > Information > Version
MARK = sys.argv[3].encode() if len(sys.argv) > 3 else b'Main CPU:'
assert len(MARK) == 9 and m.count(b'Main CPU:') == 1
k = m.find(b'Main CPU:'); m[k:k+9] = MARK
out = rebuild(src, bytes(m))
open(sys.argv[2], 'wb').write(out)
print(sys.argv[2], hashlib.sha256(out).hexdigest())
