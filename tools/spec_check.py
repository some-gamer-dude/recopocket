# Builds encodings from the Appendix B/C code tables independently of the decoder sources,
# decodes them with build/dumpdec.exe and compares op, size, length, operands and state count.
import subprocess, itertools, sys, struct
K_REG,K_IMM,K_MEM,K_CR=1,2,3,4
M_ABS,M_R,M_R_D,M_R_R8,M_R_R16,M_PREDEC,M_POSTINC,M_PCREL=range(8)
R8=[0xE1,0xE0,0xE5,0xE4,0xE9,0xE8,0xED,0xEC]
def rc(sz,i): return R8[i] if sz==1 else 0xE0+4*i
def le(v,n): return list((v & ((1<<(8*n))-1)).to_bytes(n,'little'))
def sgn(v,n): v&=(1<<(8*n))-1; return v-(1<<(8*n)) if v>>(8*n-1) else v
ALU=['ADD','ADC','SUB','SBC','AND','XOR','OR','CP']
SH=['RLC','RRC','RL','RR','SLA','SRA','SLL','SRL']
CC_SAMPLES=range(16)
def reg(sz,code): return ('reg',sz,code)
def imm(sz,v): return ('imm',sz,v)
# ---- operand-source generators: yield (prefix/extra bytes, descriptor)
def regsrc(sz):
    base={1:0xC8,2:0xD8,4:0xE8}[sz]; ext={1:0xC7,2:0xD7,4:0xE7}[sz]
    for r in range(8): yield [base+r], reg(sz,rc(sz,r))
    codes={1:[0xE0,0xE5,0x01,0x34,0xD4,0xF3,0xFC,0xDD],2:[0xE0,0xF0,0x04,0x38,0xD8,0xFC,0xE4],4:[0xE0,0xF0,0x04,0x38,0xD8,0xFC,0xE4]}[sz]
    for c in codes: yield [ext,c], reg(sz,c)
def memgen(cls,sz):
    """cls 'src' (size selects prefix) or 'dst'. yields (prefix, extra bytes, desc)"""
    b = {'src':{1:0x80,2:0x90,4:0xA0}[sz] if cls=='src' else 0xB0,'dst':0xB0}[cls] if cls=='src' else 0xB0
    for i in range(8):
        yield [b+i],[],('mem',M_R,0xE0+4*i,0,0,0)
        yield [b+8+i],[0xFE],('mem',M_R_D,0xE0+4*i,0,0,-2)
        yield [b+8+i],[0x7F],('mem',M_R_D,0xE0+4*i,0,0,127)
    if cls=='src': c={1:0xC0,2:0xD0,4:0xE0}[sz]
    else: c=0xF0
    yield [c],[0x6F],('mem',M_ABS,0,0,0,0x6F)
    yield [c+1],[0x34,0x12],('mem',M_ABS,0,0,0,0x1234)
    yield [c+2],[0x56,0x34,0x12],('mem',M_ABS,0,0,0,0x123456)
    yield [c+3],[0xF0],('mem',M_R,0xF0,0,0,0)
    yield [c+3],[0xE4],('mem',M_R,0xE4,0,0,0)
    yield [c+3],[0xF1,0xF0,0xFF],('mem',M_R_D,0xF0,0,0,-16)
    yield [c+3],[0xE5,0x00,0x80],('mem',M_R_D,0xE4,0,0,-32768)
    yield [c+3],[0x03,0xE8,0xE1],('mem',M_R_R8,0xE8,0xE1,0,0)
    yield [c+3],[0x07,0xEC,0xE4],('mem',M_R_R16,0xEC,0xE4,0,0)
    for cd,st in ((0xF0,1),(0xF1,2),(0xF2,4),(0xE4,1),(0xEA,4)):
        yield [c+4],[cd],('mem',M_PREDEC,cd&0xFC,0,st if cd&3!=2 or True else 0,0) if False else ('mem',M_PREDEC,cd&0xFC,0,{0:1,1:2,2:4}[cd&3],0)
        yield [c+5],[cd],('mem',M_POSTINC,cd&0xFC,0,{0:1,1:2,2:4}[cd&3],0)
cases=[]   # (bytes, expected dict)
def add(bs,op,sz,a=None,b=None,ordered=True,cc=None,cyc=None):
    cases.append((bs,dict(op=op,size=sz,a=a,b=b,ordered=ordered,cc=cc)))
SZ={1:'B',2:'W',4:'L'}
# ---------------- register class
for sz in (1,2,4):
    for pre,r in regsrc(sz):
        L=len(pre)
        for R in range(8):
            add(pre+[0x88+R],'LD',sz,reg(sz,rc(sz,R)),r)
            add(pre+[0x98+R],'LD',sz,r,reg(sz,rc(sz,R)))
            add(pre+[0xA8+R],'LD',sz,r,imm(sz,R))
            for k,n in enumerate(ALU):
                if n=='CP' : add(pre+[0xF0+R],'CP',sz,reg(sz,rc(sz,R)),r)
                else: add(pre+[0x80+0x10*k+R if n!='AND' and n!='XOR' and n!='OR' else {'AND':0xC0,'XOR':0xD0,'OR':0xE0}[n]+R],n,sz,reg(sz,rc(sz,R)),r) if False else None
            for n,base in (('ADD',0x80),('ADC',0x90),('SUB',0xA0),('SBC',0xB0),('AND',0xC0),('XOR',0xD0),('OR',0xE0)):
                add(pre+[base+R],n,sz,reg(sz,rc(sz,R)),r)
            if sz<4:
                add(pre+[0xB8+R],'EX',sz,reg(sz,rc(sz,R)),r)
                add(pre+[0xD8+R],'CP',sz,r,imm(sz,R))
            add(pre+[0x60+R],'INC',sz,imm(1,R or 8),r,False)
            add(pre+[0x68+R],'DEC',sz,imm(1,R or 8),r,False)
        for k,n in enumerate(ALU):
            add(pre+[0xC8+k]+le(0x12345678,sz),n,sz,r,imm(sz,sgn(0x12345678,sz) if sz<4 else sgn(0x12345678,4)))
        for k,n in enumerate(SH):
            for c in (0,1,7,15):
                add(pre+[0xE8+k,c],n,sz,r,imm(1,c),False)
            add(pre+[0xF8+k],n,sz,r,reg(1,0xE0),False)
        add(pre+[0x03]+le(0x12345678,sz),'LD',sz,r,imm(sz,sgn(0x12345678,sz)))
        add(pre+[0x04],'PUSH',sz,r); add(pre+[0x05],'POP',sz,r)
        if sz<4:
            add(pre+[0x06],'CPL',sz,r); add(pre+[0x07],'NEG',sz,r)
            for n,o in (('RES',0x30),('SET',0x31),('CHG',0x32),('BIT',0x33),('TSET',0x34)):
                add(pre+[o,9 if sz==2 else 5],n,sz,imm(1,9 if sz==2 else 5),r,False)
            for n,o in (('ANDCF',0x20),('ORCF',0x21),('XORCF',0x22),('LDCF',0x23),('STCF',0x24)):
                add(pre+[o,9 if sz==2 else 5],n,sz,imm(1,9 if sz==2 else 5),r,False)
                add(pre+[o+8],n,sz,reg(1,0xE0),r,False)
            for cc in CC_SAMPLES: add(pre+[0x70+cc],'SCC',sz,r,None,True,cc)
            add(pre+[0x1C,0xFB],'DJNZ',sz,r,imm(1,-5))
            # MUL family
            for n,o in (('MUL',0x08),('MULS',0x09),('DIV',0x0A),('DIVS',0x0B)):
                code=r[2]
                ok = (code&3)==0
                if ok: add(pre+[o]+le(0x55,sz),n,sz,reg(2*sz,code),imm(sz,0x55))
            if sz==2:
                for nm,o in (('MINC1',0x38),('MINC2',0x39),('MINC4',0x3A),('MDEC1',0x3C),('MDEC2',0x3D),('MDEC4',0x3E)):
                    add(pre+[o,0x3F,0x00],nm,2,r,imm(2,0x3F),False)
                add(pre+[0x0E],'BS1F',2,reg(1,0xE0),r); add(pre+[0x0F],'BS1B',2,reg(1,0xE0),r)
                add(pre+[0x16],'MIRR',2,r)
                if (r[2]&3)==0: add(pre+[0x19],'MULA',2,r)
        if sz==1: add(pre+[0x10],'DAA',1,r)
        if sz>=2:
            add(pre+[0x12],'EXTZ',sz,r); add(pre+[0x13],'EXTS',sz,r); add(pre+[0x14],'PAA',sz,r)
        if sz==4:
            add(pre+[0x0C,0xF0,0xFF],'LINK',4,r,imm(2,-16)); add(pre+[0x0D],'UNLK',4,r)
        add(pre+[0x2E,0x80],'LDC',sz,('cr',sz,0x80),r,False)
        add(pre+[0x2F,0x84],'LDC',sz,r,('cr',sz,0x84),False)
    # MUL/DIV RR,r (R in second byte)
    if sz<4:
        for pre,r in regsrc(sz):
            for n,o in (('MUL',0x40),('MULS',0x48),('DIV',0x50),('DIVS',0x58)):
                for R in range(8):
                    if sz==1:
                        if R&1: add(pre+[o+R],n,1,reg(2,rc(2,R>>1)),r)
                    else: add(pre+[o+R],n,2,reg(4,rc(4,R)),r)
# ---------------- source memory class
for sz in (1,2,4):
    for pf,ex,m in memgen('src',sz):
        mm=('mem',)+m[1:]
        for R in range(8):
            add(pf+ex+[0x20+R],'LD',sz,reg(sz,rc(sz,R)),m)
            for k,n in enumerate(ALU):
                base={'ADD':0x80,'ADC':0x90,'SUB':0xA0,'SBC':0xB0,'AND':0xC0,'XOR':0xD0,'OR':0xE0,'CP':0xF0}[n]
                add(pf+ex+[base+R],n,sz,reg(sz,rc(sz,R)),m)
                add(pf+ex+[base+8+R],n,sz,m,reg(sz,rc(sz,R)))
        if sz<4:
            for R in range(8):
                add(pf+ex+[0x30+R],'EX',sz,m,reg(sz,rc(sz,R)))
                add(pf+ex+[0x60+R],'INC',sz,m,imm(1,R or 8)) if False else add(pf+ex+[0x60+R],'INC',sz,m,imm(1,R or 8),False)
                add(pf+ex+[0x68+R],'DEC',sz,m,imm(1,R or 8),False)
                add(pf+ex+[0x78+R],SH[R],sz,m,None)
                n=ALU[R]
                add(pf+ex+[0x38+R]+le(0x55,sz),n,sz,m,imm(sz,0x55))
                for nn,o in (('MUL',0x40),('MULS',0x48),('DIV',0x50),('DIVS',0x58)):
                    if sz==1:
                        if R&1: add(pf+ex+[o+R],nn,1,reg(2,rc(2,R>>1)),m)
                    else: add(pf+ex+[o+R],nn,2,reg(4,rc(4,R)),m)
            add(pf+ex+[0x04],'PUSH',sz,m)
            add(pf+ex+[0x19,0x34,0x12],'LD',sz,('mem',M_ABS,0,0,0,0x1234),m)
        if sz==1:
            add(pf+ex+[0x06],'RLD',1,reg(1,0xE0),m,False); add(pf+ex+[0x07],'RRD',1,reg(1,0xE0),m,False)
# ---------------- destination memory class
for pf,ex,m in memgen('dst',1):
    add(pf+ex+[0x00,0x5A],'LD',1,m,imm(1,0x5A)); add(pf+ex+[0x02,0x34,0x12],'LD',2,m,imm(2,0x1234))
    add(pf+ex+[0x04],'POP',1,m); add(pf+ex+[0x06],'POP',2,m)
    add(pf+ex+[0x14,0x34,0x12],'LD',1,m,('mem',M_ABS,0,0,0,0x1234)); add(pf+ex+[0x16,0x34,0x12],'LD',2,m,('mem',M_ABS,0,0,0,0x1234))
    for R in range(8):
        add(pf+ex+[0x20+R],'LDA',2,reg(2,rc(2,R)),m); add(pf+ex+[0x30+R],'LDA',4,reg(4,rc(4,R)),m)
        add(pf+ex+[0x40+R],'LD',1,m,reg(1,rc(1,R))); add(pf+ex+[0x50+R],'LD',2,m,reg(2,rc(2,R))); add(pf+ex+[0x60+R],'LD',4,m,reg(4,rc(4,R)))
        for n,o in (('ANDCF',0x80),('ORCF',0x88),('XORCF',0x90),('LDCF',0x98),('STCF',0xA0),('TSET',0xA8),('RES',0xB0),('SET',0xB8),('CHG',0xC0),('BIT',0xC8)):
            add(pf+ex+[o+R],n,1,imm(1,R),m,False)
    for n,o in (('ANDCF',0x28),('ORCF',0x29),('XORCF',0x2A),('LDCF',0x2B),('STCF',0x2C)):
        add(pf+ex+[o],n,1,reg(1,0xE0),m,False)
    for cc in CC_SAMPLES:
        add(pf+ex+[0xD0+cc],'JP',0,m,None,True,cc); add(pf+ex+[0xE0+cc],'CALL',0,m,None,True,cc)
# RET cc
for cc in CC_SAMPLES: add([0xB0,0xF0+cc],'RET',0,None,None,True,cc)
# LDA/LDAR
add([0xF3,0x13,0x10,0x00,0x20],'LDA',2,reg(2,0xE0),('mem',M_PCREL,0,0,0,0x1000+4+0x10))
add([0xF3,0x13,0xF0,0xFF,0x31],'LDA',4,reg(4,0xE4),('mem',M_PCREL,0,0,0,0x1000+4-0x10))
# ---------------- single-byte / short
add([0x00],'NOP',0); add([0x02],'PUSH_SR',2); add([0x03],'POP_SR',2); add([0x05],'HALT',0)
add([0x07],'RETI',0); add([0x0C],'INCF',0); add([0x0D],'DECF',0); add([0x0E],'RET',0)
for n,o in (('RCF',0x10),('SCF',0x11),('CCF',0x12),('ZCF',0x13)): add([o],n,0)
add([0x14],'PUSH_A',1); add([0x15],'POP_A',1); add([0x16],'EX_FF',0); add([0x18],'PUSH_F',1); add([0x19],'POP_F',1)
add([0x06,0x03],'EI',0,imm(1,3)); add([0x06,0x07],'EI',0,imm(1,7)); add([0x17,0x02],'LDF',0,imm(1,2))
add([0x09,0x80],'PUSH',1,imm(1,0x80)); add([0x0B,0x34,0x12],'PUSH',2,imm(2,0x1234))
add([0x08,0x6F,0x4E],'LD',1,('mem',M_ABS,0,0,0,0x6F),imm(1,0x4E))
add([0x0A,0x70,0x34,0x12],'LD',2,('mem',M_ABS,0,0,0,0x70),imm(2,0x1234))
add([0x0F,0x04,0x00],'RETD',0,imm(2,4))
add([0x1A,0x34,0x12],'JP',0,imm(4,0x1234)); add([0x1B,0x56,0x34,0x12],'JP',0,imm(4,0x123456))
add([0x1C,0x34,0x12],'CALL',0,imm(4,0x1234)); add([0x1D,0x56,0x34,0x12],'CALL',0,imm(4,0x123456))
add([0x1E,0x10,0x00],'CALR',0,imm(4,0x1000+3+0x10))
for cc in CC_SAMPLES:
    add([0x60+cc,0xFE],'JR',0,imm(4,0x1000+2-2),None,True,cc)
    add([0x70+cc,0x00,0x01],'JRL',0,imm(4,0x1000+3+0x100),None,True,cc)
for n in range(8): add([0xF8+n],'SWI',0,imm(1,n))
for R in range(8):
    add([0x20+R,0x5A],'LD',1,reg(1,rc(1,R)),imm(1,0x5A))
    add([0x30+R,0x34,0x12],'LD',2,reg(2,rc(2,R)),imm(2,0x1234))
    add([0x40+R,0x78,0x56,0x34,0x12],'LD',4,reg(4,rc(4,R)),imm(4,0x12345678))
    add([0x28+R],'PUSH',2,reg(2,rc(2,R))); add([0x38+R],'PUSH',4,reg(4,rc(4,R)))
    add([0x48+R],'POP',2,reg(2,rc(2,R))); add([0x58+R],'POP',4,reg(4,rc(4,R)))
add([0xF7,0x00,0x6F,0x00,0x4E,0x00],'LDX',1,('mem',M_ABS,0,0,0,0x6F),imm(1,0x4E))
# LDI/CP family
for pfx,(da,sa) in ((0x80,(None,None)),):
    pass
for zz,sz in ((0,1),(0x10,2)):
    for k,n in enumerate(['LDI','LDIR','LDD','LDDR']):
        add([0x83+zz,0x10+k],n,sz); add([0x85+zz,0x10+k],n,sz)
    for k,n in enumerate(['CPI','CPIR','CPD','CPDR']):
        for R in range(8): add([0x80+zz+R,0x14+k],n,sz)

# ---------------- state counts from the Appendix B state column + addressing-mode adders (p.CPU900H-167)
def adder(bs,pl):
    """bytes consumed by the memory-operand specifier after the prefix, mapped to the reference adder"""
    p=bs[0]
    if 0x80<=p<=0xBF: return 1 if (p&8) else 0
    lo=p&0xF
    if lo==0: return 1
    if lo==1: return 2
    if lo==2: return 3
    if lo==3:
        c=bs[1]
        if c&3==0: return 1
        if c&3==1: return 3
        if c==0x13: return 0
        return 3
    return 1
def idx(sz): return {1:0,2:1,4:2}[sz]
def exp_cycles(bs,e):
    p=bs[0]; sz=e['size']; op=e['op']
    regcls = p in (0xC7,0xD7,0xE7) or 0xC8<=p<=0xCF or 0xD8<=p<=0xDF or 0xE8<=p<=0xEF
    if p in (0xC7,0xD7,0xE7): pl,ext=2,1
    else: pl,ext=1,0
    if regcls:
        sub=bs[pl]; i=idx(sz)
        if sub>=0x80:
            hi=sub&0xF8
            if hi in (0x88,0x98,0xA8,0xD8): c=2
            elif hi==0xB8: c=3
            elif hi==0xC8: c=(3,4,6)[i]
            elif hi in (0xE8,0xF8): c=3
            else: c=2
        elif sub==0x03: c=(3,4,6)[i]
        elif sub==0x04: c=(4,4,6)[i]
        elif sub==0x05: c=(5,5,7)[i]
        elif sub in (6,7): c=2
        elif sub in (8,9): c=((12,15) if sub==8 else (10,13))[i]
        elif sub==0x0A: c=(15,23)[i]
        elif sub==0x0B: c=(18,26)[i]
        elif sub==0x0C: c=8
        elif sub==0x0D: c=7
        elif sub in (0x0E,0x0F,0x12,0x13,0x16): c=3
        elif sub in (0x10,0x14,0x1C): c=4
        elif sub==0x19: c=19
        elif 0x20<=sub<=0x2C or sub in (0x2E,0x2F) or 0x30<=sub<=0x33: c=3
        elif sub==0x34: c=4
        elif 0x38<=sub<=0x3A: c=5
        elif 0x3C<=sub<=0x3E: c=4
        elif 0x40<=sub<=0x47: c=(11,14)[i]
        elif 0x48<=sub<=0x4F: c=(9,12)[i]
        elif 0x50<=sub<=0x57: c=(15,23)[i]
        elif 0x58<=sub<=0x5F: c=(18,26)[i]
        else: c=2
        return c+ext
    memcls = 0x80<=p<=0xBF or 0xC0<=p<=0xC5 or 0xD0<=p<=0xD5 or 0xE0<=p<=0xE5 or 0xF0<=p<=0xF5
    if memcls:
        ad=adder(bs,0); n=1+{0:0,1:0,2:0}.get(0,0)
        # locate sub-opcode: after prefix and specifier bytes
        q=bs[0]
        if 0x80<=q<=0xBF: k=1
        else:
            lo=q&0xF
            k=1+{0:1,1:2,2:3,4:1,5:1}.get(lo,0)
            if lo==3:
                c0=bs[1]; k=2+(0 if c0&3==0 else 2 if c0&3==1 else 2 if c0 in (3,7) else 2)
                if c0 in (0x03,0x07): k=4
                elif c0&3==1: k=4
                elif c0==0x13: k=4
                else: k=2
        if 0x80<=q<=0xBF: k=1+(1 if (q&8) else 0)
        sub=bs[k]
        if q>=0xB0 and q<=0xBF or 0xF0<=q<=0xF5:
            # destination class
            if sub in (0x00,): c=5
            elif sub==0x02: c=6
            elif sub in (4,6): c=7
            elif sub in (0x14,0x16): c=8
            elif 0x20<=sub<=0x27 or 0x30<=sub<=0x37: c=4
            elif 0x28<=sub<=0x2B: c=6
            elif sub==0x2C: c=7
            elif 0x40<=sub<=0x5F: c=4
            elif 0x60<=sub<=0x67: c=6
            elif sub>=0x80 and sub<=0x9F: c=7 if (sub&0xF8)==0xA0 else 6
            elif sub>=0xA0 and sub<=0xA7: c=7
            elif 0xA8<=sub<=0xAF: c=7
            elif 0xB0<=sub<=0xC7: c=7
            elif 0xC8<=sub<=0xCF: c=6
            else: c=4
            if q==0xB0 and sub>=0xF0: return 4   # RET cc: no mem operand
            if q==0xF3 and bs[1]==0x13 and (0x20<=sub<=0x37): return 7   # LDAR
            return c+ad
        i=idx(sz)
        if sub==0x04: c=6
        elif sub in (6,7): c=14
        elif sub==0x19: c=8
        elif 0x10<=sub<=0x13:
            return (8 if sub in (0x10,0x12) else 7)
        elif 0x14<=sub<=0x17: return 6
        elif 0x20<=sub<=0x27: c=(4,4,6)[i]
        elif 0x30<=sub<=0x37: c=6
        elif 0x38<=sub<=0x3E: c=(7,8)[i]
        elif sub==0x3F: c=(5,6)[i]
        elif 0x40<=sub<=0x47: c=(13,16)[i]
        elif 0x48<=sub<=0x4F: c=(11,14)[i]
        elif 0x50<=sub<=0x57: c=(16,24)[i]
        elif 0x58<=sub<=0x5F: c=(19,27)[i]
        elif 0x60<=sub<=0x6F or 0x78<=sub<=0x7F: c=6
        elif sub>=0x80:
            if sub&8:
                c=(4,4,6)[i] if (sub&0xF8)==0xF8 else (6,6,10)[i]
            else: c=(4,4,6)[i]
        else: c=2
        return c+ad
    return None
SING={'NOP':2,'PUSH_SR':3,'POP_SR':4,'HALT':6,'RETI':12,'INCF':2,'DECF':2,'RET':9,'RCF':2,'SCF':2,'CCF':2,'ZCF':2,'PUSH_A':3,'POP_A':4,'EX_FF':2,'PUSH_F':3,'POP_F':4,'LDF':2,'RETD':11,'CALR':10,'JR':2,'JRL':2,'SWI':19,'LDX':8}

def desc_str(d):
    return d
def fields(tok):
    return [int(x) for x in tok.strip().split(',')]
def check(exp,out):
    errs=[]
    if out[0]=='UNDEF': return ['undefined']
    head,a,b=out.split('|') if False else (None,None,None)
    return errs
out=subprocess.run([r'build\dumpdec.exe'],input='\n'.join(' '.join('%02X'%x for x in bs) for bs,_ in cases)+'\n',capture_output=True,text=True).stdout.strip().split('\n')
assert len(out)==len(cases),(len(out),len(cases))
def match(d,o):
    if d is None: return True
    k,s,rg,mm,mr,mr2,st,v=o
    if d[0]=='reg': return k==K_REG and s==d[1] and rg==d[2]
    if d[0]=='cr':  return k==K_CR and rg==d[2]
    if d[0]=='imm':
        m=(1<<(8*d[1]))-1 if d[1]<4 else 0xFFFFFFFF
        return k==K_IMM and (v&0xFFFFFFFF)&(m if d[1]<4 else 0xFFFFFFFF)==(d[2]&(m if d[1]<4 else 0xFFFFFFFF)) if d[1]<4 or True else False
    if d[0]=='mem':
        return k==K_MEM and mm==d[1] and mr==d[2] and mr2==d[3] and st==d[4] and (v&0xFFFFFFFF)==(d[5]&0xFFFFFFFF)
bad=0
for (bs,e),line in zip(cases,out):
    hx=' '.join('%02X'%x for x in bs)
    if line=='UNDEF': print('UNDEF',hx,e['op']); bad+=1; continue
    h,rest=line.split('|',1); a,b=rest.split('|')
    t=h.split(); op=t[0]; size=int(t[1]); ln=int(t[2]); cc=int(t[3])
    A=fields(a.replace(' ','')); B=fields(b.replace(' ',''))
    why=[]
    if op!=e['op']: why.append('op %s'%op)
    if e['size'] and size!=e['size']: why.append('size %d'%size)
    if ln!=len(bs): why.append('len %d!=%d'%(ln,len(bs)))
    if e['cc'] is not None and cc!=e['cc']: why.append('cc %d'%cc)
    if e['ordered']:
        if not match(e['a'],A) or not match(e['b'],B): why.append('operands')
    else:
        if not ((match(e['a'],A) and match(e['b'],B)) or (match(e['a'],B) and match(e['b'],A))): why.append('operands')
    ec=exp_cycles(bs,e)
    if ec is None:
        o=e['op']; f=bs[0]
        if o in SING: ec=SING[o]
        elif o=='EI': ec=4 if bs[1]==7 else 3
        elif o=='PUSH' and f==0x09: ec=4
        elif o=='PUSH' and f==0x0B: ec=5
        elif o=='PUSH': ec=(3 if f<0x38 else 5)
        elif o=='POP': ec=(4 if f<0x58 else 6)
        elif o=='LD' and f in (0x08,): ec=5
        elif o=='LD' and f in (0x0A,): ec=6
        elif o=='LD': ec=(2,3,5)[idx(size)]
        elif o=='JP': ec=5 if f==0x1A else 6
        elif o=='CALL': ec=9 if f==0x1C else 10
    if ec is not None and int(t[4])!=ec: why.append('states %s!=%d'%(t[4],ec))
    if why: bad+=1; print('FAIL',hx,e['op'],e['size'],why,line) if bad<40 else None
print(len(cases),'encodings,',bad,'mismatches')

# ---- negative check: for selected prefixes every sub-opcode 00..FF must decode iff the spec-built set contains it
def subs_for(first,idx_sub):
    return {bs[idx_sub] for bs,e in cases if bs[0]==first and len(bs)>idx_sub}
neg_inputs=[]; neg_exp=[]
classes=[(0xC9,1),(0xD8,1),(0xE8,1),(0x83,1),(0x93,1),(0xA3,1),(0xB3,1),(0xF3,None)]
for first,ix in classes:
    if ix is None: continue
    exp=subs_for(first,ix)
    for sub in range(256):
        neg_inputs.append([first,sub]+[0]*8); neg_exp.append((first,sub,sub in exp))
# extension-prefix classes: first byte C7/D7/E7 with code E0 (A/WA/XWA) -> sub at index 2
for first in (0xC7,0xD7,0xE7):
    ex={bs[2] for bs,e in cases if bs[0]==first and bs[1]==0xE0}
    for sub in range(256):
        neg_inputs.append([first,0xE0,sub]+[0]*8); neg_exp.append((first,sub,sub in ex))
out2=subprocess.run([r'build\dumpdec.exe'],input='\n'.join(' '.join('%02X'%x for x in b) for b in neg_inputs)+'\n',capture_output=True,text=True).stdout.strip().split('\n')
nbad=0
for (first,sub,want),line in zip(neg_exp,out2):
    got = line!='UNDEF'
    if got!=want:
        nbad+=1
        if nbad<=40: print('DEFINEDNESS %02X %02X want=%s got=%s %s'%(first,sub,want,got,line))
print(len(neg_exp),'definedness checks,',nbad,'mismatches')

import os
if os.environ.get('FUZZ_OUT'):
    # differential-test image: one case per 32-byte slot (encoding, NOP pad, JP #24 to the sink)
    slots=[]
    for bs,e in cases:
        bs=list(bs)
        if e['op']=='HALT': continue
        if e['op']=='CALR': bs[1]=0x05; bs[2]=0x00
        if e['op']=='JR': bs[1]=0x04
        if e['op']=='JRL': bs[1]=0x04; bs[2]=0x00
        slots.append((bs,e['op']))
    base=0x200000; sink=base+32*len(slots)
    img=bytearray(32*len(slots)+64)
    for k,(bs,op) in enumerate(slots):
        o=32*k; img[o:o+len(bs)]=bytes(bs)
        img[o+16:o+20]=bytes([0x1B,sink&0xFF,(sink>>8)&0xFF,(sink>>16)&0xFF])
    open(os.environ['FUZZ_OUT']+'.bin','wb').write(img)
    open(os.environ['FUZZ_OUT']+'.txt','w').write('\n'.join('%06X %s'%(base+32*k,op) for k,(bs,op) in enumerate(slots))+'\n')
    print(len(slots),'fuzz slots')
