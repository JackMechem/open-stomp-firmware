# mkelf.py in out off len base : wrap raw slice as ARM ELF32 .text at base
import sys,struct
src,out,off,ln,base=sys.argv[1],sys.argv[2],int(sys.argv[3],0),int(sys.argv[4],0),int(sys.argv[5],0)
data=open(src,'rb').read()[off:off+ln]
shstr=b'\0.text\0.shstrtab\0'
ehsz=52; phoff=ehsz; dataoff=0x100
shoff=dataoff+len(data)+len(shstr); shoff=(shoff+3)&~3
eh=b'\x7fELF\x01\x01\x01'+b'\0'*9+struct.pack('<HHIIIIIHHHHHH',2,40,1,base|1,phoff,shoff,0x05000000,ehsz,32,1,40,3,2)
ph=struct.pack('<8I',1,dataoff,base,base,len(data),len(data),5,4)
sh0=b'\0'*40
sh1=struct.pack('<10I',1,1,6,base,dataoff,len(data),0,0,4,0)
sh2=struct.pack('<10I',7,3,0,0,dataoff+len(data),len(shstr),0,0,1,0)
b=bytearray(eh+ph); b+=b'\0'*(dataoff-len(b)); b+=data+shstr; b+=b'\0'*(shoff-len(b)); b+=sh0+sh1+sh2
open(out,'wb').write(b)
