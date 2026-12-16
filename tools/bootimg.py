#!/usr/bin/env python3
# Ferramenta fiel de (des)empacotar Android boot image v0 (ANDROID!), sem deps.
# unpack: separa kernel/ramdisk/second e grava params.
# repack: remonta reproduzindo header (inclui id=SHA1) e padding por page_size.
import struct, hashlib, sys, os, json

MAGIC = b'ANDROID!'

def parse_hdr(d):
    assert d[:8] == MAGIC, "nao e Android boot image"
    (ksz,kaddr,rsz,raddr,ssz,saddr,tags,page,dtsz,unused) = struct.unpack_from('<10I', d, 8)
    name = d[48:48+16]
    cmdline = d[64:64+512]
    idfield = d[576:576+32]
    extra = d[608:608+1024]
    return dict(ksz=ksz,kaddr=kaddr,rsz=rsz,raddr=raddr,ssz=ssz,saddr=saddr,
                tags=tags,page=page,dtsz=dtsz,unused=unused,
                name=name,cmdline=cmdline,idfield=idfield,extra=extra)

def pad(n, page):
    return (page - (n % page)) % page

def unpack(path, outdir):
    d = open(path,'rb').read()
    h = parse_hdr(d)
    page = h['page']
    os.makedirs(outdir, exist_ok=True)
    off = page  # header ocupa 1 pagina
    kernel = d[off:off+h['ksz']]; off += h['ksz'] + pad(h['ksz'],page)
    ramdisk = d[off:off+h['rsz']]; off += h['rsz'] + pad(h['rsz'],page)
    second = d[off:off+h['ssz']] if h['ssz'] else b''
    open(os.path.join(outdir,'kernel'),'wb').write(kernel)
    open(os.path.join(outdir,'ramdisk'),'wb').write(ramdisk)
    if second: open(os.path.join(outdir,'second'),'wb').write(second)
    meta = {k:(v.hex() if isinstance(v,bytes) else v) for k,v in h.items()}
    meta['content_end'] = page + h['ksz']+pad(h['ksz'],page) + h['rsz']+pad(h['rsz'],page) + (h['ssz']+pad(h['ssz'],page) if h['ssz'] else 0)
    open(os.path.join(outdir,'meta.json'),'w').write(json.dumps(meta,indent=2))
    # id recomputado (varios esquemas) p/ diagnostico
    print("unpacked:", outdir)
    print("kernel", len(kernel), "ramdisk", len(ramdisk), "second", len(second))
    print("id original:", h['idfield'].hex())
    for scheme in ('aosp6','aosp_with_dt'):
        print(" id recalc", scheme, ":", calc_id(kernel,ramdisk,second,h,scheme).hex())

def calc_id(kernel, ramdisk, second, h, scheme='aosp6'):
    s = hashlib.sha1()
    s.update(kernel); s.update(struct.pack('<I', len(kernel)))
    s.update(ramdisk); s.update(struct.pack('<I', len(ramdisk)))
    s.update(second); s.update(struct.pack('<I', len(second)))
    if scheme == 'aosp_with_dt':
        s.update(b''); s.update(struct.pack('<I', h.get('dtsz',0)))
    dig = s.digest()
    return dig + b'\x00'*(32-len(dig))

def build_hdr(h, kernel, ramdisk, second, idscheme):
    page = h['page']
    hdr = bytearray(page)
    hdr[0:8] = MAGIC
    struct.pack_into('<10I', hdr, 8,
        len(kernel), h['kaddr'], len(ramdisk), h['raddr'],
        len(second), h['saddr'], h['tags'], page, h['dtsz'], h['unused'])
    hdr[48:48+16] = h['name']
    hdr[64:64+512] = h['cmdline']
    hdr[576:576+32] = calc_id(kernel,ramdisk,second,h,idscheme)
    hdr[608:608+1024] = h['extra']
    return bytes(hdr)

def repack(indir, outpath, idscheme='aosp6', kernel_path=None):
    meta = json.load(open(os.path.join(indir,'meta.json')))
    h = dict(meta)
    for k in ('name','cmdline','idfield','extra'):
        h[k] = bytes.fromhex(meta[k])
    page = h['page']
    kernel = open(kernel_path if kernel_path else os.path.join(indir,'kernel'),'rb').read()
    ramdisk = open(os.path.join(indir,'ramdisk'),'rb').read()
    sp = os.path.join(indir,'second'); second = open(sp,'rb').read() if os.path.exists(sp) else b''
    out = bytearray()
    out += build_hdr(h, kernel, ramdisk, second, idscheme)
    out += kernel + b'\x00'*pad(len(kernel),page)
    out += ramdisk + b'\x00'*pad(len(ramdisk),page)
    if second: out += second + b'\x00'*pad(len(second),page)
    open(outpath,'wb').write(out)
    print("repacked:", outpath, len(out), "bytes  idscheme=",idscheme)

if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'unpack': unpack(sys.argv[2], sys.argv[3])
    elif cmd == 'repack':
        kp = sys.argv[4] if len(sys.argv)>4 else None
        ids = os.environ.get('IDSCHEME','aosp6')
        repack(sys.argv[2], sys.argv[3], ids, kp)
