import sys
def decompress(inp):
    out=bytearray()
    ip=0; n=len(inp)
    while ip < n:
        c=inp[ip]; ip+=1
        litcount = c & 3
        if litcount==0:
            litcount = inp[ip]+3; ip+=1
        matchlen = c>>4
        if matchlen==0xf:
            matchlen = inp[ip]+0xf; ip+=1
        # copy litcount-1 literals
        for _ in range(litcount-1):
            if ip>=n: break
            out.append(inp[ip]); ip+=1
        if matchlen!=0:
            if ip>=n: break
            dlow=inp[ip]; ip+=1
            dhi=(c & 0xf)>>2
            if dhi==3:
                dhi=inp[ip]; ip+=1
            distance = dlow + dhi*0x100
            src=len(out)-distance
            if src<0:
                # error
                sys.stderr.write("neg src at out=%d dist=%d ip=%d\n"%(len(out),distance,ip))
                break
            for _ in range(matchlen+2):
                out.append(out[src]); src+=1
    return out

if __name__=="__main__":
    fn=sys.argv[1]; off=int(sys.argv[2],0); length=int(sys.argv[3],0); outfn=sys.argv[4]
    d=open(fn,'rb').read()
    comp=d[off:off+length]
    res=decompress(comp)
    open(outfn,'wb').write(res)
    print("compressed %d bytes -> decompressed %d bytes (expected 0x1706a=%d)"%(len(comp),len(res),0x1706a))
