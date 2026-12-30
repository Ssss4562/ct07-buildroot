"""Keep the v3 PCM boot geometry and device tree, optionally replace the console kernel."""
from pathlib import Path
import re,gzip,sys,hashlib,struct,subprocess,zlib
p=Path.home()/'pmos-ct07'
sys.path.insert(0,str(p/'check-release/pmos-ct07/boot'))
from image import split_image,digest,align
public='--public' in sys.argv
src=(Path('work/ct07-boot64-v3-pcm.img') if public else p/'mainline/private/ct07-v3-pcm-boot.img').read_bytes()
assert hashlib.sha256(src).hexdigest()==('3addf626b05983642c54bbfbd62f7ee18745e0662854fa02621b176c39bbb6f3' if public else 'a3450cc2951f26c0ff4e0bae3a7db782f806e27c919997d3167ed1fdc228eff0')
kernel,_=split_image(src)
if '--power' in sys.argv:
    if not public:
        raise ValueError('The power test kernel is for the public image only')
    decoder = zlib.decompressobj(31)
    original = decoder.decompress(kernel)
    dtb = decoder.unused_data
    assert decoder.eof and dtb.startswith(bytes.fromhex('d00dfeed'))
    assert hashlib.sha256(original).hexdigest() == 'bd36dee336c9004bfffa1318e39b14f8505b390ab1c13845c3e63327e38298c3'
    replacement = Path('work/kpower/arch/arm64/boot/Image').read_bytes()
    assert replacement[56:60] == b'ARM\x64' and replacement != original
    assert b'[CT07v2] console -> SPI OK' in replacement
    assert ' ct07_console_backlight' in Path('work/kpower/System.map').read_text()
    kernel = gzip.compress(replacement,9,mtime=0) + dtb
rd=Path('work/buildroot-2026.02.3/output/images/rootfs.cpio.gz').read_bytes()
raw=gzip.decompress(rd)
for name in [b'etc/ct07-buildroot',b'usr/bin/ct07',b'etc/ct07-init',b'usr/bin/adbd',b'etc/usb-mode',b'usr/sbin/dropbear',b'bin/busybox']:
    assert name+b'\0' in raw,name
# Dropbear includes PEM delimiters as strings. Reject actual encoded key material.
assert not re.search(rb"-----BEGIN [^\n\0]{0,40}PRIVATE KEY-----\r?\n[A-Za-z0-9+/]{32}",raw)
assert b'wifi.conf\0' not in raw
files=set(subprocess.check_output(['cpio','--quiet','-it'],input=raw).splitlines())
if public:
    blocked={b'etc/ct07-volumes', b'root/.ssh/authorized_keys', b'etc/ct07-uuid', b'etc/ct07-adb.pem', b'etc/wifi.conf'}
    for path in files:
        if path.startswith(b'usr/share/ct07/fm/') and path.endswith(b'.bin'):
            raise ValueError('FM firmware belongs on the handset')
        if path in blocked or path.endswith(b'/.adb-trusted') or path.startswith((b'opt/wmt/fw/', b'userdata/')):
            raise ValueError(f'Unexpected private file {path!r}')
    if b'ssh-ed25519 AAAA' in raw or re.search(rb'-----BEGIN PUBLIC KEY-----\r?\n[A-Za-z0-9/+]{36}',raw):
        raise ValueError('Embedded public key')
    uuid = Path('private/userdata.uuid')
    if uuid.is_file() and uuid.read_bytes().strip() in raw:
        raise ValueError('Personal storage identifier')
else:
    assert {b'root/.ssh/authorized_keys', b'etc/ct07-uuid'} <= files
hdr=bytearray(src[:2048])
struct.pack_into('<I',hdr,8,len(kernel))
struct.pack_into('<I',hdr,16,len(rd))
hdr[576:596]=digest(kernel,rd)
img=bytes(hdr)+kernel.ljust(align(len(kernel)),b'\0')+rd.ljust(align(len(rd)),b'\0')
assert len(img)<=16*1024**2 and split_image(img)==(kernel,rd)
out=Path('dist/public/ct07-buildroot-test.img' if public else 'dist/ct07-buildroot-live.img')
out.parent.mkdir(parents=True,exist_ok=True)
out.write_bytes(img)
out.chmod(0o600)
out.with_name('SHA256SUMS').write_text(hashlib.sha256(img).hexdigest()+'  '+out.name+'\n')
print(out,len(img),'bytes, ramdisk',len(rd))
