import sys,zlib,struct
def dec(path):
    d=open(path,'rb').read(); assert d[:8]==b'\x89PNG\r\n\x1a\n'
    p=8; idat=b''; w=h=ct=None
    while p<len(d):
        n=struct.unpack('>I',d[p:p+4])[0]; t=d[p+4:p+8]; c=d[p+8:p+8+n]; p+=12+n
        if t==b'IHDR': w,h,bd,ct,_,_,il=struct.unpack('>IIBBBBB',c); assert bd==8 and il==0
        elif t==b'IDAT': idat+=c
        elif t==b'IEND': break
    bpp={2:3,6:4}[ct]; raw=zlib.decompress(idat); st=w*bpp; out=bytearray(h*st); prev=bytearray(st); i=0
    for y in range(h):
        f=raw[i]; i+=1; line=bytearray(raw[i:i+st]); i+=st
        for x in range(st):
            a=line[x-bpp] if x>=bpp else 0; b=prev[x]; c=prev[x-bpp] if x>=bpp else 0
            if f==1: line[x]=(line[x]+a)&255
            elif f==2: line[x]=(line[x]+b)&255
            elif f==3: line[x]=(line[x]+((a+b)>>1))&255
            elif f==4:
                pp=a+b-c; pa=abs(pp-a); pb=abs(pp-b); pc=abs(pp-c)
                line[x]=(line[x]+(a if pa<=pb and pa<=pc else b if pb<=pc else c))&255
        out[y*st:(y+1)*st]=line; prev=line
    return w,h,bpp,out
w,h,bpp,px=dec(sys.argv[1]); assert (w,h)==(1024,600),(w,h)
o=bytearray(w*h*4)
for k in range(w*h):
    r,g,b=px[k*bpp],px[k*bpp+1],px[k*bpp+2]; o[k*4]=b; o[k*4+1]=g; o[k*4+2]=r
open(sys.argv[2],'wb').write(o); print(sys.argv[2],len(o))
