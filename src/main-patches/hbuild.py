import subprocess,struct,sys,os,re,json
B=0x20005000
WD='/home/claude/fdv/fw'; OUT='/home/claude/e140fd/build'
# J->E address map (pinned & cross-verified)
M={0x203e2100:0x203e2100,0x203e2110:0x203e2110,
 0x203680e5:0x20368645,0x20368f09:0x20369479,0x20368055:0x203685b5,0x2036841f:0x2036897f,
 0x2023fec8:0x2023ffac,0x20368ea0:0x20369410,0x20368ea4:0x20369414,
 0x20080a34:0x2008099c,0x20368c1d:0x2036917d,0x20178938:0x20178a1c,
 0x2036910c:0x2036967c,0x202e7490:0x202e7570}
def E(a): return M[a]
def asm(src_text,base,arch,defs,out):
    s=os.path.join(OUT,out+'.s'); open(s,'w').write(src_text)
    tri='armv7a-none-eabi' if arch=='arm' else 'thumbv7a-none-eabi'
    subprocess.run(['clang','--target='+tri,'-c',s,'-o',s+'.o'],check=True,capture_output=True)
    link=['ld.lld','-Ttext='+hex(base),'-e','0']+['--defsym=%s=%s'%(k,hex(v)) for k,v in defs.items()]+[s+'.o','-o',s+'.elf']
    r=subprocess.run(link,capture_output=True,text=True)
    if r.returncode: raise SystemExit('link '+out+': '+r.stderr)
    subprocess.run(['llvm-objcopy','-O','binary','--only-section=.text',s+'.elf',s+'.bin'],check=True)
    return open(s+'.bin','rb').read()
def remap_words(text):
    def rep(m):
        v=int(m.group(0),16)
        return hex(E(v)) if v in M else m.group(0)
    return re.sub(r'0x20[0-9a-fA-F]{6}',rep,text)
# helper table: name, base_J, arch, slice(lo,hi or None), defsyms(J)
H=[
 ('ui_plainfm',0x20368034,'thumb',(0,0x20),{}),
 ('ui_touch',0x20368274,'thumb',(0,0x24),{'stop_fn':0x203680e5,'to_usb_fn':0x20368f09}),
 ('ui_keys',0x20368250,'thumb',(0xbc,0xbc+0x26),{'stop_fn':0x203680e5}),
 ('ui_badge',0x203681b0,'thumb',(0,92),{'active_fn':0x20368055}),
 ('ui_retry',0x203683cc,'thumb',(0,22),{'stop_tail':0x2036841f}),
 ('resident',0x20368ed4,'arm',None,{'sd_open':0x2023fec8,'fm_lit':0x20368ea0,'resume_lit':0x20368ea4}),
]
def shift(base): return 0x570 if base>=0x20368e6e else 0x560
report={}
for name,baseJ,arch,sl,defs in H:
    src=open(os.path.join(WD,name+'.S')).read()
    # strip comment-only lines that start with @ (keep inline)
    # J reproduce
    jbin=asm(src,baseJ,arch,defs,name+'_J')
    orig=open(os.path.join(WD,name+'.bin'),'rb').read()
    def slc(b): return b[sl[0]:sl[1]] if sl else b
    okJ = slc(jbin)==slc(orig) or jbin==orig
    # E build
    baseE=baseJ+shift(baseJ)
    defsE={k:E(v) for k,v in defs.items()}
    ebin=asm(remap_words(src),baseE,arch,defsE,name+'_E')
    report[name]={'baseJ':hex(baseJ),'baseE':hex(baseE),'J_repro':okJ,
                  'jbin':slc(jbin).hex(),'ebin':slc(ebin).hex(),
                  'diff':sum(1 for a,b in zip(slc(jbin),slc(ebin)) if a!=b)}
    open(os.path.join(OUT,name+'_E.slice'),'wb').write(slc(ebin))
print(json.dumps({k:{kk:vv for kk,vv in v.items() if kk not in ('jbin','ebin')} for k,v in report.items()},indent=1))
for k,v in report.items():
    if not v['J_repro']: print('  !! J reproduction FAILED for',k)
