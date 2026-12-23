"""Verify committed runtime contracts against privately supplied clean EXEs."""
import argparse,hashlib,re,struct
from pathlib import Path
from pe import PE
ROOT=Path(__file__).resolve().parents[1]
EXPECTED={'240':'fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8','221':'428f9996cc4248e26c0f62f9fdd3eaf0e5eb305834b67ee5996538e593218b61'}
def fnv(data):
    h=14695981039346656037
    for b in data:h=((h^b)*1099511628211)&0xffffffffffffffff
    return h
def verify_og(path,text):
    raw=path.read_bytes()
    assert hashlib.sha256(raw).hexdigest()=='d37e79b5c5c1ced73d98bd0e4ec6df16f23dace2217454aa08e2573d38128070'
    block=text.split('contracts163[]={')[1].split('};')[0]
    spans=re.findall(r'\{"[^"]+",(0x[0-9a-f]+),(0x[0-9a-f]+),(0x[0-9a-f]+)ull',block)
    assert len(spans)==12
    for r,n,h in spans:
        start=int(r,16)
        assert fnv(raw[start:start+int(n,16)])==int(h,16)
    print('PASS OG decoded reference SHA-256 and 12 contracts')

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--reference240',type=Path,required=True);ap.add_argument('--reference221',type=Path,required=True);ap.add_argument('--og',type=Path,required=True);a=ap.parse_args();text=(ROOT/'src/RuntimeProfiles.h').read_text()
    verify_og(a.og,text)
    for v,path in [('240',a.reference240),('221',a.reference221)]:
        raw=path.read_bytes();assert hashlib.sha256(raw).hexdigest()==EXPECTED[v]
        pe=PE(raw);block=re.search(r'contracts'+v+r'\[\]=\{(.*?)\n\};',text,re.S)[1]
        spans=re.findall(r'\{"[^"]+",(0x[0-9a-f]+),(0x[0-9a-f]+),(0x[0-9a-f]+)ull\}',block);assert len(spans)==26
        for addr,size,digest in spans:
            r,n,h=int(addr,16),int(size,16),int(digest,16);off=pe.offset(r);assert fnv(raw[off:off+n])==h
        print('PASS runtime',v,': 26 exact executable contracts and reference SHA-256')
if __name__=='__main__':main()
