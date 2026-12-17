import sys,importlib.util
spec=importlib.util.spec_from_file_location("p",sys.argv[1]); 
src=open(sys.argv[1]).read().split("w,h,bpp,px=dec")[0]; ns={}; exec(src,ns)
w,h,bpp,px=ns["dec"](sys.argv[2]); N=14
def crop(top,cw,ch,out):
    o=bytearray()
    for i in range(N):
        for y in range(ch):
            for x in range(cw):
                o.append(px[((top+y)*w+i*cw+x)*bpp])
    open(out,"wb").write(o); print(out,len(o))
crop(0,30,52,sys.argv[3]); crop(60,15,26,sys.argv[4])
