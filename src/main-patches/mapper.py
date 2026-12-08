import sys,struct
sys.path.insert(0,'/home/claude/dl/IC-705-Firmware')
from tools.decode_705_main import decode_main
B=0x20005000
J=open('/home/claude/dv/main_al6.bin','rb').read()
_,E,_=decode_main(open('/home/claude/e140/build/705E140AL6.dat','rb').read())
def ctx(img,a,before=24,after=24):
    o=a-B; return img[o-before:o+after]
def map_code(ja,before=24,after=24,span=0x4000):
    """Find E address of J code at ja by matching a byte window; search near +0x560."""
    w=ctx(J,ja,before,after)
    # search whole image but prefer nearest to ja+0x560
    hits=[]; i=E.find(w)
    while i>=0: hits.append(B+i+before); i=E.find(w,i+1)
    if not hits: return None,0,len(w)
    guess=ja+0x560
    hits.sort(key=lambda x:abs(x-guess))
    return hits[0], len(hits), len(w)
if __name__=='__main__':
    tests=[('ui_plainfm',0x20368034,0x20368594),('dvkey',0x20368274,0x203687d4),
           ('badge',0x203681b0,0x20368710),('badge2',0x2036820c,0x2036876c),
           ('tapnotice 0x2036830c',0x2036830c,None),('retry 0x203683cc',0x203683cc,None),
           ('0x203682e0',0x203682e0,None),('0x203682ee',0x203682ee,None),
           ('0x203689dc',0x203689dc,None),('0x203689f0',0x203689f0,None),('0x20368a00',0x20368a00,None),
           ('hashslot 0x20369084',0x20369084,None),('strtab 0x20368f50',0x20368f50,None)]
    for name,ja,exp in tests:
        ea,n,wl=map_code(ja)
        ok='' if n==1 else f'  (hits={n})'
        chk=''
        if exp is not None: chk=' OK' if ea==exp else f' EXPECTED {hex(exp)}'
        print(f'{name:22} J {hex(ja)} -> E {hex(ea) if ea else None} shift {hex(ea-ja) if ea else "?"}{ok}{chk}')

def map_fn(fa, win=40):
    """Map a J function/code address to E by matching forward bytes at fa."""
    o=fa-B
    w=J[o:o+win]
    hits=[]; i=E.find(w)
    while i>=0: hits.append(B+i); i=E.find(w,i+1)
    if len(hits)==1: return hits[0]
    # shrink or widen to disambiguate
    for ww in (56,72,96):
        w=J[o:o+ww]; hits=[]; i=E.find(w)
        while i>=0: hits.append(B+i); i=E.find(w,i+1)
        if len(hits)==1: return hits[0]
    return None if not hits else ('MULTI',hits[:4])
