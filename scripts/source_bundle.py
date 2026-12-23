"""Collect the source for a local review build. Never include Git state or private fixtures."""
from pathlib import Path
import hashlib,json,subprocess,sys,zipfile
ROOT=Path(__file__).resolve().parents[1]
LIB=ROOT/'lib/commonlibf4'
spec=json.loads((ROOT/'dependencies.json').read_text())
def sha(data):
    return hashlib.sha256(data).hexdigest()
def collect(spdlog):
    subprocess.run([sys.executable,str(ROOT/'scripts/check_pins.py')],check=True)
    if subprocess.check_output(['git','status','--porcelain'],cwd=ROOT):
        raise SystemExit('Commit the reviewed source before packaging')
    sources={}
    hashes={}
    for repo in [ROOT,LIB,*(LIB/p for p in spec['commonlibf4']['submodules'])]:
        names=subprocess.check_output(['git','ls-files','-z'],cwd=repo).decode().split(chr(0))
        for name in filter(None,names):
            file=repo/name
            if file.is_dir():continue
            if file.is_symlink() or file.suffix.lower() in ('.dll','.bin','.exe','.pdb','.nif','.dxbc','.ssf','.ba2','.log','.jsonl'):
                raise ValueError(name)
            key=file.relative_to(ROOT).as_posix()
            sources[key]=file.read_bytes()
            if repo!=ROOT:hashes[key]=sha(sources[key])
    data=spdlog.read_bytes()
    if sha(data)!=spec['build']['spdlog_zip_sha256']:raise ValueError('spdlog source mismatch')
    sources['third-party/spdlog-v1.16.0.zip']=data
    sources['dependency-files.json']=json.dumps(dict(pins=spec['commonlibf4'],hashes=hashes),indent=2).encode()
    sources['revision.txt']=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT)
    return sources
