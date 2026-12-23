"""Create a binary and corresponding source pair in a new folder. No game installation or publishing."""
import argparse,zipfile
from pathlib import Path
from source_bundle import ROOT,collect,sha
from verify_dll import verify

def archive(path,files):
    with zipfile.ZipFile(path,'x',zipfile.ZIP_DEFLATED,6) as z:
        for name,data in sorted(files.items()):
            z.writestr(zipfile.ZipInfo(name),data,compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(path) as z:
        if z.testzip() or set(z.namelist())!=set(files):raise ValueError(path)
    print('Verified',path,len(files),'files')

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--experimental',action='store_true')
    parser.add_argument('--destination',type=Path,required=True)
    parser.add_argument('--spdlog',type=Path,required=True)
    args=parser.parse_args()
    variant='experimental' if args.experimental else 'primary'
    version='1.2.1-experimental-HOLD-NG-disabled' if args.experimental else '1.2.0'
    dll=ROOT/'build'/variant/'HighPolyDismembermentFix.dll'
    verify(dll,args.experimental)
    sources=collect(args.spdlog)
    name='High-Poly Dismemberment Fix - '+version
    out=args.destination/name
    out.mkdir(parents=True,exist_ok=False)
    src=out/(name+'-source.zip')
    archive(src,sources)
    binaries={'Data/F4SE/Plugins/'+dll.name:dll.read_bytes(),
              'Data/F4SE/Plugins/'+dll.stem+'.ini':sources['config/'+dll.stem+'.ini'],
              'Documentation/HighPolyDismembermentFix/README.txt':sources['docs/Nexus-'+variant.capitalize()+'.txt']}
    notices=[sources['THIRD_PARTY_NOTICES.txt'],sources['revision.txt'],
             ('Corresponding source alongside this download: '+src.name+' SHA256 '+sha(src.read_bytes())).encode(),
             b'Original project - MIT',sources['LICENSE'],
             b'Combined plugin - GNU GPLv3 with the following additional permissions',
             b'CommonLibF4 and commonlib-shared']
    lib='lib/commonlibf4/'
    for file in ['LICENSE','EXCEPTIONS']:
        if sources[lib+file]!=sources[lib+'lib/commonlib-shared/'+file]:
            raise ValueError('Dependency terms diverged')
        notices.append(sources[lib+file])
    notices.extend([b'CommonLibF4 inherited MIT notice',sources[lib+'res/license/MIT']])
    with zipfile.ZipFile(args.spdlog) as z:
        notices.extend([b'spdlog',z.read('spdlog-1.16.0/LICENSE')])
    notices.extend([b'AMD GPUOpen',sources['vendor/dxbc-checksum/LICENSE'],
                    sources['vendor/dxbc-checksum/DXBCChecksum.cpp'].split(b'#include')[0]])
    binaries['Documentation/HighPolyDismembermentFix/NOTICE.txt']=b'\n\n'.join(notices)
    target=out/(name+'.zip')
    archive(target,binaries)
    (out/'SHA256SUMS.txt').write_text(''.join(sha(f.read_bytes())+'  '+f.name+chr(10) for f in (target,src)))
if __name__=='__main__':main()
