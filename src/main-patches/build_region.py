"""J140 FD11 -> FD11 with the transmit/receive ranges of another IC-705 version.

The J140 firmware contains the shared region logic of all versions, but its region
function (0x200984a0) is 'mov r0,#0; bx lr' (Japan), and its per-region transmit
lists for regions 1..3 are empty. The E140 firmware takes the region from the radio's
option bits (E140 0x20098408; map 0x2030091c = 00 01 02 02 03 04) and has full lists.

Patch:
  1. region function returns REG (1 = USA list, 2 = Europe list of E140);
  2. the E140 transmit list for REG is copied over the J-only band-edge list at
     0x203007ac (used only when the region is 0, by 0x20098ccc), and the J140
     transmit pointer for REG (0x20300844 + 4*REG) points to it.
Receive ranges for regions 1..3 are already the full 0.03-200 / 400-470 MHz in J140.
"""
import sys, struct, hashlib
sys.path.insert(0, '/home/claude/dl/IC-705-Firmware'); sys.path.insert(0, '/home/claude/autolvl')
from tools.decode_705_main import decode_main
from splice_repack import rebuild
B = 0x20005000
src_dat, out_dat, reg, marker = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4].encode()
assert len(marker) == 9 and reg in (1, 2)
src = open(src_dat, 'rb').read()
_, main, _ = decode_main(src)
m = bytearray(main)
E = open('/home/claude/e140/stock_main.bin', 'rb').read()
def u32(buf, a): return struct.unpack_from('<I', buf, a - B)[0]

# J140 state as expected
assert m.count(b'Main F11:') == 1, 'source is not FD11'
assert u32(m, 0x200984a0) == 0xe3a00000 and u32(m, 0x200984a4) == 0xe12fff1e
assert u32(m, 0x20099214) == 0x203007ac and u32(m, 0x20098ccc) == 0xe59f1540   # only user of the J list
assert [u32(m, 0x20300844 + 4 * k) for k in range(5)] == [0x20300eec, 0x20300f48, 0x20300f4c, 0x20300f50, 0x20300fc8]
assert [u32(m, 0x20300830 + 4 * k) for k in range(5)] == [0x20300780, 0x20300ea4, 0x20300ea4, 0x20300ea4, 0x20300ec8]
assert u32(m, 0x203007ac) == 1800000 and u32(m, 0x20300828) == 54000000 and u32(m, 0x2030082c) == 0xffffffff
# E140 lists
assert E[0x2030091c - B:0x2030091c - B + 6] == bytes([0, 1, 2, 2, 3, 4])
p = u32(E, 0x20300908 + 4 * reg)
lst = []
while True:
    v = u32(E, p + 4 * len(lst)); lst.append(v)
    if v == 0xffffffff: break
if reg == 1:   # 68-74.8 MHz is not an amateur band in the USA (E140 enables it only by option flag)
    i = lst.index(68000000); assert 74790000 <= lst[i + 1] <= 74800000, lst[i + 1]; del lst[i:i + 2]
blob = struct.pack('<%dI' % len(lst), *lst)
assert len(blob) <= 0x20300830 - 0x203007ac, len(blob)
print('region', reg, 'TX:', ' '.join('%.4f-%.4f' % (lst[i] / 1e6, lst[i + 1] / 1e6) for i in range(0, len(lst) - 1, 2)))
m[0x203007ac - B:0x20300830 - B] = blob.ljust(0x20300830 - 0x203007ac, b'\xff')
struct.pack_into('<I', m, 0x20300844 + 4 * reg - B, 0x203007ac)
struct.pack_into('<I', m, 0x200984a0 - B, 0xe3a00000 | reg)
# Auto repeater ranges (RAM 0x203870c8, 120 bytes, kept at EEPROM 0x370e0). The normal start
# (0x2007b4d0) reads them from EEPROM, which on a Japanese radio holds the Japanese table (439-440 MHz,
# minus). Load the firmware default of the current region instead (0x2000a69c: region != 0 ->
# 0x202d7ad2: 51.62-54, 145.2-145.5 -, 146.61-147.0 -, 147.0-147.39 +, 442-445 +, 447-450 -).
# Nothing is written to EEPROM, so the Japanese firmware still finds its own table there.
def bl(at, to): return 0xeb000000 | (((to - (at + 8)) >> 2) & 0xffffff)
assert u32(m, 0x2007b4d0) == bl(0x2007b4d0, 0x2000a67c) and u32(m, 0x2000a6b4) == 0xe59f1550
struct.pack_into('<I', m, 0x2007b4d0 - B, bl(0x2007b4d0, 0x2000a69c))
# Applying the offset (0x2000aa34) also requires option bit 6 of 0x203804c3, which the Japanese
# radio may not have set (the Japanese firmware never needed it for region 0 defaults). Drop that test.
assert u32(m, 0x2000aa50) == 0xe3110040 and u32(m, 0x2000aa54) == 0x0a000069
struct.pack_into('<I', m, 0x2000aa54 - B, 0xe1a00000)      # beq 0x2000ac00 -> nop
# Offset value: kept per band in the VFO (+0xa); defaults per region and offset group
# (0x20300aec: Japan 0.1 / 0 / 5 MHz, USA 0.5 / 0.6 / 5 MHz). The Japanese radio keeps 0 for 2 m.
# cave2.S: the region is constant here, so the helpers region==0 / ==1 / ==4 become constants and
# their bodies hold the fix, called from the apply function (0x2000ab94): on a repeater range, an
# offset still equal to the Japanese default becomes the default of the current region.
# (.rodata is not executable: a first try at 0x202d7b4c stopped the auto repeater.)
import os
NOFIX = os.environ.get('NOFIX') == '1'
HELP = {0x200984a8: 0, 0x200984d4: 1, 0x20098500: 4}
for a, k in HELP.items():
    assert u32(m, a + 0x04) == 0xe3a01000 and u32(m, a + 0x18) == 0xe3500000 + k, hex(a)
for a, nm in (() if NOFIX else ((0x200984a8, 'h0'), (0x200984d4, 'h1'), (0x20098500, 'h4'))):
    blob = open('/home/claude/fdv/fw/c%d_%s.bin' % (reg, nm), 'rb').read()
    assert len(blob) <= 44
    m[a - B:a - B + len(blob)] = blob
assert u32(m, 0x2000ab94) == 0xe5d60005
if not NOFIX: struct.pack_into('<I', m, 0x2000ab94 - B, bl(0x2000ab94, 0x200984b0))
k = m.find(b'Main F11:'); m[k:k + 9] = marker

out = rebuild(src, bytes(m))
open(out_dat, 'wb').write(out)
_, chk, info = decode_main(out)
assert chk == bytes(m) and info['main']['ff_suffix_bytes'] == 0
print(out_dat, len(out), hashlib.sha256(out).hexdigest(), 'changed bytes', sum(1 for a, b in zip(main, m) if a != b))
