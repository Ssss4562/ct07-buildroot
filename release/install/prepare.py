#!/usr/bin/env python3
"""Build a local sparse system image using only verified CT07 factory files. No device I/O."""
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

def sha(path):
    digest=hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1024*1024),b''):
            digest.update(chunk)
    return digest.hexdigest()

def run(*cmd, cwd=None, script=None):
    result=subprocess.run(cmd,cwd=cwd,text=True,input=script,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    if result.returncode:
        raise SystemExit(result.stdout[-2000:])

def dump(img,folder,files):
    folder.mkdir()
    for f in files:
        (folder/f).parent.mkdir(exist_ok=True,parents=True)
    run('debugfs','-f','-',img,cwd=folder,script=''.join(f'dump /{f} {f}\n' for f in files))
    for f,h in files.items():
        if not (folder/f).is_file() or sha(folder/f)!=h:
            raise SystemExit('Missing or incompatible CT07 component: '+f)

def main():
    if len(sys.argv)!=2: raise SystemExit('Usage: python3 prepare.py /path/to/stock/system.img')
    root=Path(__file__).resolve().parent
    original=Path(sys.argv[1]).resolve(strict=True)
    dest=root/'system-local.img'
    if not original.is_file() or original.samefile(root/'system.img'):
        raise SystemExit('Supply the original factory CT07 system.img as a separate regular file')
    if dest.exists() or dest.is_symlink(): raise SystemExit('Move the existing system-local.img first')
    for cmd in ['debugfs','e2fsck','img2simg','simg2img']:
        if not shutil.which(cmd): raise SystemExit('Missing tool: '+cmd)
    sums={f:h for h,f in (s.split() for s in (root/'SHA256SUMS').read_text().splitlines())}
    for f in ['system.img','hardware.sha256','boot.img','userdata.img','prepare.py']:
        if sha(root/f)!=sums[f]: raise SystemExit('Checksum mismatch: '+f)
    files={f:h for h,f in (s.split() for s in (root/'hardware.sha256').read_text().splitlines())}
    if len(files)!=123 or any(not re.fullmatch(r'(?:lib|bin|etc/firmware)/[A-Za-z0-9._+/-]+',f)
        or '..' in f for f in files): raise SystemExit('Invalid hardware manifest')
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        tmp=Path(tmp)
        with original.open('rb') as source:
            sparse=source.read(4)==bytes.fromhex('3aff26ed')
        if sparse:
            run('simg2img',original,tmp/'stock.raw')
            original=tmp/'stock.raw'
        raw=tmp/'system.raw'
        dump(original,tmp/'components',files)
        run('simg2img',root/'system.img',raw)
        if raw.stat().st_size!=1291845632: raise SystemExit('Invalid system size')
        commands=[]
        for f in files:
            mode='0100755' if f=='bin/linker' else '0100644'
            commands.extend([f'write {f} /{f}',f'sif /{f} uid 0',f'sif /{f} gid 0',f'sif /{f} mode {mode}'])
        run('debugfs','-w','-f','-',raw,cwd=tmp/'components',script='\n'.join(commands)+'\n')
        run('e2fsck','-fn',raw)
        run('img2simg',raw,tmp/'system.img')
        run('simg2img',tmp/'system.img',tmp/'verify.raw')
        if sha(raw)!=sha(tmp/'verify.raw'): raise SystemExit('Sparse conversion failed')
        dump(tmp/'verify.raw',tmp/'checked',files)
        (tmp/'system.img').rename(dest)
        print('Verified 123 components. Keep this image local.')
        print(sha(dest),dest.name)
if __name__=='__main__': main()
