import sys, hashlib, struct
sys.path.insert(0, '/home/claude/dl/IC-705-Firmware'); sys.path.insert(0, '.')
from tools.decode_705_main import decode_main
from splice_repack import rebuild
B = 0x20005000
src = open(sys.argv[1], 'rb').read(); _, main, _ = decode_main(src); m = bytearray(main)
opts = set(sys.argv[3:])
A = open('cE.bin','rb').read()
CONV, CALL, TAIL, ST = 0x201203B4, 0x201204A8, 0x2081FDB4, 0x2081FDF0
RP, RR = 0x20387440, 0x2081F100
# 0) FT8/FT4 English default (same payload layout as J)
assert m[0x20386DED-B] == 0; m[0x20386DED-B] = 1
# 1) converter -> part A
assert bytes(m[CONV-B:CONV-B+8]).hex() == 'f0412de9d8051fe5'
assert len(A) <= 0xBC                      # stock converter 0x201203B4..0x20120470
m[CONV-B:CONV-B+len(A)] = A
# 2) caller BL -> BLX
assert struct.unpack_from('<I', m, CALL-B)[0] == 0xEBFFFFC1
off = CONV - (CALL + 8)
struct.pack_into('<I', m, CALL-B, 0xFA000000 | ((off >> 2) & 0xFFFFFF) | (((off >> 1) & 1) << 24))
# 3) part B + state in the free tail of the BI1BIF region (E: 0x2081FDB1..0x2081FE00)
PAY = lambda ram: RP + (ram - RR) - B
assert not any(m[PAY(0x2081FDB1):PAY(0x2081FE00)])
# state {f,b,mov} at ST (zero RAM, nothing to write)
# 4) REF text +0..+40 (E formatter 0x20091848)
F = 0x20091848 - 0x200918E0
for a,(o,n) in {0x20091908:(0xE35000C8,0xE3500000),0x2009190C:(0x0A000005,0xE320F000),0x20091948:(0xE24000C8,0xE2400000)}.items():
    assert struct.unpack_from('<I', m, a+F-B)[0] == o; struct.pack_into('<I', m, a+F-B, n)
if 'zerofmt' in opts:   # dead "exactly 0 dB" branch (J 0x20091928..0x20091940), unreachable after the beq->nop
    # after cmp r0,#0 + nop, 'bhs 0x20091940' is always taken: the '-' path 0x20091914..0x20091928 and
    # the '0 dB' path 0x20091928..0x20091940 are unreachable (nothing else branches into them)
    assert struct.unpack_from('<I', m, 0x20091914+F-B)[0] == 0xE3A0102D and struct.unpack_from('<I', m, 0x2009193C+F-B)[0] == 0xEA000014
    m[0x20091914+F-B:0x20091940+F-B] = bytes(44)
# 5) marker
if 'nomark' not in opts:
    k = m.find(b'Main CPU:'); m[k:k+9] = b'Main AL6:'
out = rebuild(src, bytes(m))
open(sys.argv[2], 'wb').write(out); print(sys.argv[2], hashlib.sha256(out).hexdigest())
