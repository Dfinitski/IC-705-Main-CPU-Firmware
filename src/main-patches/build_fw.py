"""J140 AL6 + FreeDV RX firmware, FD8 layout: two module files on the card.

  C:\\IC-705\\DMRRX.BIN  original BI1BIF DMR/YSF/P25 module (stock SHA-256 check)
  C:\\IC-705\\FDVRX.BIN  FreeDV module (checked by its "AFDV" header word and size)

Changes to the AL6 main image (all in place, no size change):
  1. UI plain_fm()  0x20368034: mode-aware: DMR/YSF/P25 need FM (DATA off), FreeDV needs LSB/USB.
  2. DV key (MODE menu) 0x20368274: FM -> DMR cycle, AM -> SSB + FreeDV cycle,
     anything else -> stock D-STAR. With FreeDV active the SSB key leaves FreeDV (ui_keys.S).
  2c. Mode button shows DMR/YSF/P25 or the FreeDV mode (first word of the status row).
  3. Retry guard 0x203683cc: keeps retrying in DV/FM/AM/LSB/USB.
  4. Reason-string area 0x20368eb4..0x20368f39: short strings + resident helpers
     (resident.S): fm_gate, dv_open, ssb_select, dv_match.
  5. Station literals: factory_fm_available -> fm_gate, sd_open -> dv_open,
     dmr_resource_matches -> dv_match.
  6. Version marker "Main FD8:".
The station's SHA-256 table is untouched, so the original DMRRX.BIN is used as is,
and FDVRX.BIN can be rebuilt without reflashing.
"""
import sys, struct, hashlib, subprocess
sys.path.insert(0, '/home/claude/dl/IC-705-Firmware'); sys.path.insert(0, '/home/claude/autolvl')
from tools.decode_705_main import decode_main
from splice_repack import rebuild
B = 0x20005000

src_dat, out_dat, marker = sys.argv[1], sys.argv[2], sys.argv[3].encode()
assert len(marker) == 9
src = open(src_dat, 'rb').read()
_, main, _ = decode_main(src)
ref = open('/home/claude/dv/main_al6.bin', 'rb').read()   # the image disassembled for these patches
assert main == ref, 'source .dat is not J140 AL6'
m = bytearray(main)

def patch(addr, new, old):
    o = addr - B
    assert bytes(m[o:o + len(new)]) == old, (hex(addr), bytes(m[o:o + len(new)]).hex())
    m[o:o + len(new)] = new

def word(addr, new, old): patch(addr, struct.pack('<I', new), struct.pack('<I', old))

def sym(elf):
    out = subprocess.run(['llvm-nm', elf], capture_output=True, text=True, check=True).stdout
    return {l.split()[2]: int(l.split()[0], 16) for l in out.splitlines() if len(l.split()) == 3}

res = open('resident.bin', 'rb').read(); rs = sym('resident.elf')
RES_AT = 0x20368ed4
assert rs['fm_gate'] == RES_AT and RES_AT + len(res) <= 0x20368f39

# 1. UI plain_fm
ui_pf = open('ui_plainfm.bin', 'rb').read(); assert len(ui_pf) == 0x20
assert ref[0x20368034 - B:0x20368038 - B].hex() == '064a92f8' and ref[0x20368050 - B:0x20368054 - B] == struct.pack('<I', 0x203e2100)
patch(0x20368034, ui_pf, ref[0x20368034 - B:0x20368054 - B])
# 2. DV key block (built by build.sh against ssb_select)
ui_t = open('ui_touch.bin', 'rb').read()[:0x24]
assert ref[0x20368274 - B:0x2036827c - B].hex() == '0568032d06d06db9'
patch(0x20368274, ui_t, ref[0x20368274 - B:0x20368298 - B])
# 2b. keys while a DV module is active: the tap-on-notice code (0x2036830c..0x20368336)
#     becomes the key-row logic (ui_keys.S): FM key -> stop + stock key; SSB key with
#     FreeDV -> leave FreeDV, close the menu, keep the sideband.
keys = open('ui_keys.bin', 'rb').read()[0xbc:0xbc + 0x26] + bytes.fromhex('00bf00bf')
assert ref[0x20368336 - B:0x20368338 - B] == bytes.fromhex('00bf')
assert struct.unpack_from('<I', ref, 0x2036835c - B)[0] == 0x2007d478 and struct.unpack_from('<I', ref, 0x20368348 - B)[0] == 0x200f0954
patch(0x2036830c, keys, ref[0x2036830c - B:0x20368336 - B])
patch(0x203682e0, bytes.fromhex('00bf'), bytes.fromhex('a0b9'))      # no jump into the old code
patch(0x203682ee, bytes.fromhex('0de0'), bytes.fromhex('dc3e'))      # b 0x2036830c
# 2c. mode-button text (ui_badge.S): DMR/YSF/P25 from a table, FreeDV from the first
#     word of the module's status row
badge = open('ui_badge.bin', 'rb').read(); assert len(badge) == 92
assert ref[0x203681b0 - B:0x203681b4 - B].hex() == '072970b5' and ref[0x2036820c - B:0x20368210 - B].hex() == '4a4b70b5'
patch(0x203681b0, badge, ref[0x203681b0 - B:0x2036820c - B])
patch(0x20368ea8, b'DMR\0YSF\0P25\0', b'DMR\0P25\0YSF\0')   # indexed by mode 1..3
# 3. retry guard
retry = open('ui_retry.bin', 'rb').read()[:22]
assert ref[0x20368490 - B:0x20368494 - B] == struct.pack('<I', 0x203e2100)
patch(0x203683cc, retry, ref[0x203683cc - B:0x203683e2 - B])
# 4. strings + helpers
names = {4: b'SD', 5: b'ERR', 6: b'MODE', 7: b'BUSY', 8: b'TX', 9: b'BUSY', 10: b'APRS', 11: b'RAM', 12: b'ERR'}
old_tab = struct.unpack_from('<9I', ref, 0x20368f50 - B)
assert old_tab[0] == 0x20368eb4 and ref[0x20368eb4 - B:0x20368ec2 - B] == b'Check SD card\0'
blob = bytearray(); at = {}
for code in range(4, 13):
    s = names[code]
    if s not in at: at[s] = 0x20368eb4 + len(blob); blob += s + b'\0'
assert 0x20368eb4 + len(blob) <= RES_AT, len(blob)
blob = blob.ljust(RES_AT - 0x20368eb4, b'\0') + res
blob = blob.ljust(0x20368f39 - 0x20368eb4, b'\0')
m[0x20368eb4 - B:0x20368f39 - B] = blob
struct.pack_into('<9I', m, 0x20368f50 - B, *[at[names[c]] for c in range(4, 13)])
assert bytes(m[0x20368f39 - B:0x20368f4d - B]) == b'C:\\IC-705\\DMRRX.BIN\0'
# 5. station literals (each used by exactly one call in dmr_rx_set_enabled)
word(0x203689dc, rs['fm_gate'], 0x20368e88)
word(0x203689f0, rs['dv_open'], 0x2023fec8)
word(0x20368a00, rs['dv_match'] | 1, 0x20368c1d)
# the stock SHA-256 of the original DMRRX.BIN stays
assert struct.unpack_from('<8I', m, 0x20369084 - B) == (0x48bef243, 0xd0ba678a, 0x4626fb66, 0xb4508148,
                                                        0x749474a2, 0x3fa65b14, 0xbfe81dbf, 0x9675bbd0)
# 6. marker
assert m.count(b'Main AL6:') == 1
k = m.find(b'Main AL6:'); m[k:k + 9] = marker

out = rebuild(src, bytes(m))
open(out_dat, 'wb').write(out)
_, chk, info = decode_main(out)
assert chk == bytes(m) and info['main']['ff_suffix_bytes'] == 0
print(out_dat, len(out), hashlib.sha256(out).hexdigest())
print('changed main bytes:', sum(1 for a, b in zip(main, m) if a != b))
