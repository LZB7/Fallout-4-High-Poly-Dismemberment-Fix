"""Fail before configuring a different framework or dirty dependency tree."""
import hashlib,json,subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[1]
lib=root/'lib/commonlibf4'
pins=json.loads((root/'dependencies.json').read_text())['commonlibf4']
manifest=root/'dependency-files.json'
if not (root/'.git').exists() and manifest.exists():
    inventory=json.loads(manifest.read_text())
    if inventory['pins']!=pins:raise SystemExit('Dependency pin mismatch')
    for name,digest in inventory['hashes'].items():
        if hashlib.sha256((root/name).read_bytes()).hexdigest()!=digest:
            raise SystemExit('Dependency mismatch '+name)
    raise SystemExit(0)
for folder,sha in {'.':pins['commit'],**pins['submodules']}.items():
    def git(*args):
        return subprocess.check_output(['git','-C',str(lib/folder),*args],text=True).strip()
    if git('rev-parse','HEAD')!=sha or git('status','--porcelain'):
        raise SystemExit('Unexpected dependency revision or local changes in '+folder)
