"""Generate an optional diagnostic RAM image. Never access a connected phone."""
import sys,struct,hashlib,gzip,subprocess
from pathlib import Path
pm=Path.home()/'pmos-ct07'
sys.path.insert(0,str(pm/'check-release/pmos-ct07/boot'))
from image import align,digest,split_image
stock=(Path.home()/'ctyon/boot.img').read_bytes()
assert hashlib.sha256(stock).hexdigest()=='066af38a18422a6087e2cfae91150d8203021b5ea57b4ecfd6fca375f7c959cc'
kernel,original=split_image(stock)
assert b'bootopt=64S3,32N2,32N2' in stock[:2048]
d=Path('work/factory/diag')
d.mkdir(parents=True,exist_ok=True)
cc=pm/'gcc-linaro-4.9.4-2017.01-x86_64_arm-linux-gnueabi/bin/arm-linux-gnueabi-gcc'
subprocess.run([cc,'-std=gnu99','-Wall','-Wextra','-static','-Os','-s','camera/factory/init.c','-o',d/'init'],check=True)
raw=subprocess.run(['cpio','--quiet','--owner=0:0','-o','-H','newc'],cwd=d,input=b'init\n',stdout=subprocess.PIPE,check=True).stdout
assert subprocess.check_output(['cpio','--quiet','-t'],input=raw).strip()==b'init'
rd=gzip.compress(raw,9,mtime=0)
head=bytearray(stock[:2048])
struct.pack_into('<I',head,16,len(rd))
head[576:596]=digest(kernel,rd)
img=head+kernel.ljust(align(len(kernel)),b'\0')+rd.ljust(align(len(rd)),b'\0')
assert len(img)<=len(stock) and split_image(bytes(img))==(kernel,rd)
(d/'ct07-stock-id.img').write_bytes(img)
print('ARM32 factory kernel and DTB unchanged, isolated initramfs',len(rd))
