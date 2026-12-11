import sys
data=open(sys.argv[1],'rb').read()
funcs=set(int(x,16) for x in open(sys.argv[2]).read().split())
STUB=0xa682
read_base=0x10511  # 0x10510+1
def u32(o): return int.from_bytes(data[o:o+4],'little')
def resolve(p):
    if p==0: return "(null)"
    a=p&~1
    if a==STUB: return "STUB/NAK"
    if a in funcs: return "FUN_%06x"%a
    below=[f for f in funcs if f<=a and a-f<0x600]
    if below:
        f=max(below); return "FUN_%06x+0x%x"%(f,a-f)
    return "?%08x"%p
documented={0x00,0x09,0x0B,0x0C,0x10,0x12,0x14,0x15,0x16,0x18,0x19,0x1B,0x40,0x58,0x6F,0x7E}
for cmd in range(0,0x80):
    o=read_base+cmd*9
    r=u32(o); w=u32(o+4); fl=data[o-1]
    if r==0 and w==0: continue
    real=((r&~1)!=STUB and r!=0) or ((w&~1)!=STUB and w!=0)
    tag="" if cmd in documented else ("  <UNDOC%s>"%(" REAL" if real else ""))
    print("%02x  R=%-18s W=%-18s fl=%02x%s"%(cmd,resolve(r),resolve(w),fl,tag))
