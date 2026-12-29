"""Pack only the released ARM64 kernel and DTB with our minimal sensor diagnostic."""
import sys,struct,hashlib,gzip,subprocess,zipfile
from pathlib import Path
sys.path.insert(0,str(Path.home()/'pmos-ct07/check-release/pmos-ct07/boot'))
from image import align,digest,split_image
d=Path('work/r8j')
with (d/'r8j.zip').open('rb') as src:
    assert hashlib.file_digest(src,'sha256').hexdigest()=='a0537126c33a9187ccba7f54a5d1c0787501afac06ce7ef08dcb54591a211750'
with zipfile.ZipFile(d/'r8j.zip') as z:
    stock=z.read('boot.img')
assert stock[:8]==b'ANDROID!' and struct.unpack_from('<I',stock,36)[0]==2048
kernel=stock[2048:2048+struct.unpack_from('<I',stock,8)[0]]
header=bytearray(Path('dist/ct07-buildroot-live.img').read_bytes()[:2048])
assert stock[12:16]==header[12:16] and stock[20:40]==header[20:40]
cc='work/buildroot-2026.02.3/output/host/bin/aarch64-linux-gcc'
subprocess.run([cc,'-DR8J','-Wall','-Wextra','-static','-Os','-s','camera/factory/init.c','-o',d/'init'],check=True)
raw=subprocess.run(['cpio','--quiet','--owner=0:0','-o','-H','newc'],cwd=d,input=b'init\n',stdout=subprocess.PIPE,check=True).stdout
assert subprocess.check_output(['cpio','--quiet','-t'],input=raw).strip()==b'init'
rd=gzip.compress(raw,9,mtime=0)
struct.pack_into('<I',header,8,len(kernel))
struct.pack_into('<I',header,16,len(rd))
header[576:596]=digest(kernel,rd)
img=header+kernel.ljust(align(len(kernel)),b'\0')+rd.ljust(align(len(rd)),b'\0')
assert len(img)<=len(stock) and split_image(bytes(img))==(kernel,rd)
(d/'diag.img').write_bytes(img)
print('R8j ARM64 kernel + minimal RAM probe',len(img))
