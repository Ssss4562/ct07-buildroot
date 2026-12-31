"""Generate clean, matching flash images from a validated public build."""
from pathlib import Path
import gzip, hashlib, os, re, shutil, struct, subprocess, sys, tarfile, zlib
os.chdir(Path(__file__).resolve().parents[2])
sys.path.insert(0,str(Path.home()/'pmos-ct07/check-release/pmos-ct07/boot'))
from image import split_image, align, digest, replace_files

base = Path('work/install-release').resolve()
stage = base/'tree'
if sys.argv[1:] not in ([], ['--with-firmware'], ['--with-firmware','--online']):
    raise SystemExit('Usage: images.py [--with-firmware [--online]]')
complete = '--with-firmware' in sys.argv
online = '--online' in sys.argv
release = Path('dist/v0.5.6' if online else 'dist/v0.2.1' if complete else 'dist/install')
release.mkdir(parents=True,exist_ok=True)
if stage.exists(): shutil.rmtree(stage)
system, data = stage/'system', stage/'userdata'
for d in (system, data, stage/'extra/etc', system/'os/current', system/'ct07-runtime',
          system/'ct07-player', system/'ct07-mre', system/'ct07-gnss', data/'files'):
    d.mkdir(parents=True,exist_ok=True)
def copy(src,dst):
    shutil.copy2(src,dst)

def sha(path):
    with open(path,'rb') as f: return hashlib.file_digest(f,'sha256').hexdigest()

subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd='dist/public',check=True)
original=Path('dist/public/ct07-buildroot-test.img').read_bytes()
kernel, ram = split_image(original)
decoder=zlib.decompressobj(31)
linux=decoder.decompress(kernel)
assert b'mtkfb.ct07_frames' in linux and decoder.unused_data.startswith(bytes.fromhex('d00dfeed'))
files=set(subprocess.check_output(['cpio','--quiet','-it'],input=gzip.decompress(ram)).decode().splitlines())
assert {'etc/ct07-live.sha256','etc/wmt-local','etc/volume','usr/share/ct07/java/me.jar'} <= files
assert not any(f.startswith(('root/.ssh/authorized','opt/wmt/fw/', 'userdata/', 'etc/ct07-uuid','etc/ct07-volumes')) for f in files)
# Keep first-boot /usr and the rescue copy in lockstep. Do not copy anything
# from a handset, a private build, or the user's previous filesystem.
changes = {dst:Path(src).read_bytes() for dst,src in [
    ('etc/wmt-start','release/wmt-start'),('usr/share/ct07/fm/start','fm/start'),
    ('usr/lib/ct07-camera/from-system','camera/capture/from-system')]}
init=Path('overlay/etc/ct07-init').read_text()
init=init.replace('if [ -x /etc/ct07-live-media ]; then /etc/ct07-live-media; fi; ', '')
changes['etc/ct07-init']=init.encode()
if online:
    changes["usr/bin/ct07"] = Path("work/public/ct07").read_bytes()
raw=gzip.decompress(replace_files(ram,changes))
subprocess.run(['cpio','--quiet','-idu','--no-preserve-owner','usr','usr/*','etc/epoch','etc/wmt.sha256','etc/modem','etc/ct07-live.sha256'],cwd=system/'os/current',input=raw,check=True)
extras=stage/'extra'
copy('release/install/volumes',extras/'etc/ct07-volumes')
ids=(extras/'etc/ct07-volumes').read_text().splitlines()
assert len(set(ids))==2
for vol,root,id in zip(['system','userdata'],[system,data],ids):
    (root/f'.ct07-{vol}-v1').write_text(id+'\n')
    (root/f'.ct07-{vol}-v1').chmod(0o600)
etc=system/'os/current/etc'
usr=system/'os/current/usr'
assert sha(usr/'bin/ct07')==sha('work/public/ct07')
assert sha(usr/'share/ct07/java/me.jar')==sha('work/j/me.jar')
copy(etc/'epoch',system/'os/current/.build')
manifest={}
for prefix,path in [('etc/firmware',etc/'wmt.sha256'),('etc/firmware/mt6627',usr/'share/ct07/fm/firmware.sha256'),('',usr/'lib/ct07-camera/camera-files.sha256')]:
    for line in path.read_text().splitlines():
        h,f=line.split()
        manifest[str(Path(prefix)/f)]=h
for h,name in re.findall(r'^([0-9a-f]{64})  (\S+)$',(etc/'modem').read_text(),re.M):
    manifest['etc/firmware/'+name]=h
manifest['lib/libmnl.so']='71b3b84fd17045b1aa3122ce38e38873100e676133ee51d57890bb8d97b126bc'
assert len(manifest)==123 and 'bin/linker' in manifest and 'etc/firmware/modem_1_lwg_n.img' in manifest
assert all(re.fullmatch(r'[a-zA-Z0-9.+_/-]+',f) and '..' not in f and not f.startswith('/') and re.fullmatch('[a-f0-9]{64}',h) for f,h in manifest.items())
((base if complete else release)/'hardware.sha256').write_text(''.join(f'{h}  {f}\n' for f,h in sorted(manifest.items())))
for name in manifest: (system/name).parent.mkdir(parents=True,exist_ok=True)
if complete:
    # Only selected platform files from the original factory image, never handset partitions.
    factory=Path(os.environ.get('CT07_STOCK',Path.home()/'ctyon/system.img')).resolve()
    if not factory.is_file(): raise SystemExit('CT07_STOCK must point to a raw factory system.img')
    subprocess.run(['debugfs','-f','-',factory],cwd=system,check=True,text=True,
        input=''.join(f'dump /{name} {name}\n' for name in manifest),stdout=subprocess.DEVNULL)
    for name,h in manifest.items():
        path=system/name
        if not path.is_file() or path.is_symlink() or sha(path)!=h:
            raise SystemExit(f'Unexpected factory component: {name}')
        path.chmod(0o755 if name=='bin/linker' else 0o644)
(system/'ct07-gnss/libmnl.so').symlink_to('../lib/libmnl.so')
for line in (etc/'ct07-live.sha256').read_text().splitlines():
    h,size,name=line.split()
    folder='mre' if name=='ct07-mre' else 'player'
    src=Path('work')/folder/name
    assert sha(src)==h and src.stat().st_size==int(size)
    copy(src,system/('ct07-'+folder)/name)
shutil.rmtree(etc)
copy('audio/wired.conf',system/'ct07-player/wired.conf')
(system/'ct07-mre/saves').mkdir(mode=0o700)
jre=Path('work/j/jre.tar.gz')
assert sha(jre)=='67d1d3b9c9fc90d0c99b9d501fe609d32774814bc965afe049f097cb5e754486'
rt=system/'ct07-runtime'
with tarfile.open(jre) as tar: tar.extractall(rt,filter='data')
single,=rt.iterdir()
single.rename(rt/'jre')
fonts=rt/'jre/lib/fonts'
fonts.mkdir(exist_ok=True)
for font in (usr/'share/ct07/java').glob('*.ttf'): copy(font,fonts)
copy('work/j/me.jar',rt/'me.jar')
assert os.access(rt/'jre/bin/java',os.X_OK)
storage=system/'ct07-storage'
storage.mkdir(mode=0o700)
for folder in ('Pictures','Downloads','Documents','Java','JavaData','Music','Videos','Themes'):
    (storage/folder).mkdir(mode=0o700)
copy('work/j/Keys.jar',storage/'Java/Keys.jar')
(storage/'Apps').mkdir(mode=0o700)
for app in Path('ctapp/examples').glob('*.ctapp'):
    copy(app,storage/'Apps'/app.name)
for folder in ('Pictures','Downloads','Documents','Music','Videos','Themes','Recordings'):
    (data/'files'/folder).mkdir()
copy('work/mre/Pixel.vxp',data/'files/Pixel.vxp')
if online:
    from bundle import bundle
    bundle(system)
    assert sha(usr/'bin/ct07')==sha('work/ct07')
    assert sha(usr/'bin/cell')==sha('work/cell')
    assert sha(usr/'bin/picture')==sha('work/picture')
    assert sha(system/'ct07-player/ct07-play')==sha('work/player/ct07-play')
    assert (usr/'bin/ct07-app').is_file()
    assert (system/'os/current/.build').read_bytes()==subprocess.check_output(
        ['cpio','--quiet','-i','--to-stdout','etc/epoch'],input=raw)
rd=base/'installed.cpio'
trailer=raw.rindex(b'TRAILER!!!\0')-110
assert raw[trailer:trailer+6]==b'070701' and trailer%4==0
extra=subprocess.check_output(['cpio','--quiet','-o','-H','newc','--owner=0:0'],cwd=extras,input=b'etc/ct07-volumes\n')
rd.write_bytes(raw[:trailer]+extra)
ram=gzip.compress(rd.read_bytes(),9,mtime=0)
assert subprocess.check_output(['cpio','--quiet','-i','--to-stdout','etc/ct07-volumes'],input=gzip.decompress(ram))==(extras/'etc/ct07-volumes').read_bytes()
hdr=bytearray(original[:2048])
struct.pack_into('<I',hdr,16,len(ram))
hdr[576:596]=digest(kernel,ram)
boot=bytes(hdr)+kernel.ljust(align(len(kernel)),b'\0')+ram.ljust(align(len(ram)),b'\0')
assert len(boot)<=16777216 and split_image(boot)==(kernel,ram)
(release/'boot.img').write_bytes(boot)
(base/'initrd.gz').write_bytes(ram)
subprocess.run(['fakeroot','release/install/filesystems'],check=True)
for name,size in [('system',1291845632),('userdata',1878523904)]:
    path=base/(name+'.ext4')
    assert path.stat().st_size == size
    subprocess.run(['e2fsck','-fn',path],check=True)
    subprocess.run(['img2simg',path,release/(name+'.img')],check=True)
    print(name, size, (release/(name+'.img')).stat().st_size)

if complete:
    files=['boot.img','system.img','userdata.img']
    (release/'SHA256SUMS').write_text(''.join(f'{sha(release/f)}  {f}\n' for f in files))
