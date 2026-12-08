"""E140 AL6 + FreeDV RX (port of J140 FD11 to the American/European E-version radio).
Base: 705E140AL6.dat (BI1BIF 1.8.1 + autolevel). Resident code +0x560, strings/tables +0x570;
firmware functions mapped per-address from E's own literal pools. Helper slices built by
e140fd/hbuild.py (each validated by reproducing the J blob byte-for-byte first).
NOT TESTED on an E radio. Recovery: reflash stock 705E140.dat.
"""
import sys,struct,hashlib
sys.path.insert(0,'/home/claude/dl/IC-705-Firmware'); sys.path.insert(0,'/home/claude/e140/build')
from tools.decode_705_main import decode_main
from splice_repack import rebuild
B=0x20005000
src_dat,out_dat,marker=sys.argv[1],sys.argv[2],sys.argv[3].encode(); assert len(marker)==9
src=open(src_dat,'rb').read(); _,main,_=decode_main(src); m=bytearray(main)
ref=bytes(main)
SL='/home/claude/e140fd/build/%s_E.slice'
def patch(addr,new,old):
    o=addr-B
    assert bytes(m[o:o+len(new)])==old,(hex(addr),bytes(m[o:o+len(new)]).hex(),old.hex())
    m[o:o+len(new)]=new
def word(addr,new,old): patch(addr,struct.pack('<I',new),struct.pack('<I',old))
def sl(n): return open(SL%n,'rb').read()
# 1. UI plain_fm  E 0x20368594 (len 0x20)
patch(0x20368594, sl('ui_plainfm'), ref[0x20368594-B:0x203685b4-B])
# 2. DV key block E 0x203687d4 (len 0x24)
patch(0x203687d4, sl('ui_touch')[:0x24], ref[0x203687d4-B:0x203687f8-B])
# 2b. keys: slice at 0x2036886c + 2 nops; plus the two single-insn fixes
keys = sl('ui_keys')[:0x26] + bytes.fromhex('00bf00bf')
patch(0x2036886c, keys, ref[0x2036886c-B:0x2036886c-B+len(keys)])
patch(0x20368840, bytes.fromhex('00bf'), bytes.fromhex('a0b9'))
patch(0x2036884e, bytes.fromhex('0de0'), bytes.fromhex('dc3e'))
# 2c. mode-button text  E 0x20368710 (len 92) + DMR/YSF/P25 table
patch(0x20368710, sl('ui_badge'), ref[0x20368710-B:0x20368710-B+92])
patch(0x20369418, b'DMR\0YSF\0P25\0', b'DMR\0P25\0YSF\0')
# 3. retry guard  E 0x2036892c (len 22)
patch(0x2036892c, sl('ui_retry')[:22], ref[0x2036892c-B:0x2036892c-B+22])
# 4. strings + resident helpers; string area E 0x20369424..0x203694a9, RES_AT 0x20369444
RES_AT=0x20369444; SA=0x20369424; SEND=0x203694a9
res=sl('resident'); assert RES_AT+len(res)<=SEND
assert ref[SA-B:SA-B+14]==b'Check SD card\0'
names={4:b'SD',5:b'ERR',6:b'MODE',7:b'BUSY',8:b'TX',9:b'BUSY',10:b'APRS',11:b'RAM',12:b'ERR'}
blob=bytearray(); at={}
for code in range(4,13):
    s=names[code]
    if s not in at: at[s]=SA+len(blob); blob+=s+b'\0'
assert SA+len(blob)<=RES_AT
blob=blob.ljust(RES_AT-SA,b'\0')+res
blob=blob.ljust(SEND-SA,b'\0')
m[SA-B:SEND-B]=blob
STRTAB=0x203694c0
assert struct.unpack_from('<I',ref,STRTAB-B)[0]==SA
struct.pack_into('<9I',m,STRTAB-B,*[at[names[c]] for c in range(4,13)])
assert bytes(m[SEND-B:SEND-B+19])==b'C:\\IC-705\\DMRRX.BIN'
# 5. station literals -> resident helpers (E resident symbols)
word(0x20368f3c, 0x20369444, 0x203693f8)        # fm_gate
word(0x20368f50, 0x20369458, 0x2023ffac)        # dv_open
word(0x20368f60, 0x20369489, 0x2036917d)        # dv_match|1 (thumb)
# hash slot 0x203695f4 kept as-is (E's own stock DMRRX.BIN hash)
# 6. marker
assert m.count(b'Main AL6:')==1
k=m.find(b'Main AL6:'); m[k:k+9]=marker
out=rebuild(src,bytes(m)); open(out_dat,'wb').write(out)
_,chk,info=decode_main(out); assert chk==bytes(m); assert info['main']['ff_suffix_bytes']<=4  # factory E image itself has 1
print(out_dat,len(out),hashlib.sha256(out).hexdigest())
print('changed main bytes:',sum(1 for a,b in zip(main,m) if a!=b))
