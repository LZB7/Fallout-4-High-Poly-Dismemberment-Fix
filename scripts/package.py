"""Create a local review pair in a new folder. No game installation or publishing."""
import argparse,zipfile
from pathlib import Path
from source_bundle import ROOT,collect,sha
from verify_dll import verify

def archive(path,files):
    with zipfile.ZipFile(path,'x',zipfile.ZIP_DEFLATED,6) as z:
        for name,data in sorted(files.items()):z.writestr(name,data)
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
    version='1.1.1-experimental' if args.experimental else '1.1.0'
    dll=ROOT/'build'/variant/'HighPolyDismembermentFix.dll'
    verify(dll,args.experimental)
    sources=collect(args.spdlog)
    name='HPDF-'+version+'-local-review'
    out=args.destination/name
    out.mkdir(parents=True,exist_ok=False)
    src=out/(name+'-source.zip')
    archive(src,sources)
    binaries={'Data/F4SE/Plugins/'+dll.name:dll.read_bytes(),
              'Data/F4SE/Plugins/'+dll.stem+'.ini':sources['config/'+dll.stem+'.ini'],
              'LICENSE':sources['LICENSE'],'THIRD_PARTY_NOTICES.txt':sources['THIRD_PARTY_NOTICES.txt'],
              'LICENSING.md':sources['docs/LICENSING.md'],
              'README.txt':sources['docs/Nexus-'+variant.capitalize()+'.txt'],
              'SOURCE.txt':sources['revision.txt']+('Adjacent corresponding source archive '+src.name+' SHA256 '+sha(src.read_bytes())).encode()}
    prefix='ThirdPartyNotices/'
    for folder,files in [('commonlibf4',['LICENSE','EXCEPTIONS','res/license/MIT']),
                         ('commonlibf4/lib/commonlib-shared',['LICENSE','EXCEPTIONS']),
                         ('commonlibf4/lib/dearmoddingui-api',['LICENSE'])]:
        for file in files:
            binaries[prefix+folder.split('/')[-1]+'-'+file.split('/')[-1]+'.txt']=sources['lib/'+folder+'/'+file]
    with zipfile.ZipFile(args.spdlog) as z:binaries[prefix+'spdlog.txt']=z.read('spdlog-1.16.0/LICENSE')
    binaries[prefix+'DXBCChecksum.txt']=sources['vendor/dxbc-checksum/DXBCChecksum.cpp'].split(b'#include')[0]
    binaries['SHA256SUMS.txt']=''.join(sha(data)+'  '+key+chr(10) for key,data in sorted(binaries.items())).encode()
    archive(out/(name+'.zip'),binaries)
if __name__=='__main__':main()
