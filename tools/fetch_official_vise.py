"""Fetch checksum-pinned, UNMODIFIED official VISE binaries for tests/local setup.

These are dependencies, not included in the VI-Stance release archive.
"""
from pathlib import Path
import argparse,hashlib,urllib.request,zipfile,json

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--archive',type=Path)
args=parser.parse_args()
work=root/'work/official-vise';work.mkdir(parents=True,exist_ok=True)
archive=args.archive or work/'VISE-Runner-Bundle-0.3.2-windows-x64.zip'
digest='0041315ed9634add93ee2ebeb27105f3e9d0e62cf5c114d355ac969be8e21c42'
if not archive.exists():
    urllib.request.urlretrieve('https://github.com/letilav0/VISE/releases/download/v0.3.2/VISE-Runner-Bundle-0.3.2-windows-x64.zip',archive)
if hashlib.sha256(archive.read_bytes()).hexdigest()!=digest:raise RuntimeError('Official VISE archive checksum mismatch')
out=root/'build/official-vise'
members=('plugins/vise-luau.asi','plugins/vise-menu.asi','vise_core.dll','licenses/VISE.txt','licenses/Luau.txt')
with zipfile.ZipFile(archive) as z:
    prefix='VISE-Runner-Bundle-0.3.2-windows-x64/'
    report={}
    for member in members:
        target=out/member;target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(z.read(prefix+member));report[member]=hashlib.sha256(target.read_bytes()).hexdigest()
print(json.dumps({'official_version':'v0.3.2','archive_sha256':digest,'unmodified_files':report},indent=2))
