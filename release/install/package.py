"""Store the images uncompressed. Compile their exact extents and hashes into update-binary."""
import hashlib, os, shutil, struct, subprocess, zipfile
from pathlib import Path
os.chdir(Path(__file__).resolve().parents[2])
out=Path('dist/install')
base=Path('work/install-release')
src=Path('release/install')
zip_path=out/'ct07-0.2.0-twrp-WIPE.zip'
update=base/'update-binary'
def sha(path):
    with open(path,'rb') as f: return hashlib.file_digest(f,'sha256').hexdigest()

def chunks(path,offset,sectors):
    with path.open('rb') as f:
        h=struct.unpack('<IHHHHIIII',f.read(28))
        assert h[:7]==(0xed26ff3a,1,0,28,12,4096,sectors//8)
        written=0
        for _ in range(h[7]):
            kind,_,blocks,size=struct.unpack('<HHII',f.read(12))
            count=4096*blocks
            assert 0<count<=sectors*512-written
            written+=count
            if kind==0xcac1 and size==12+count:
                yield (offset+f.tell(),count,0)
                f.seek(count,1)
            elif kind==0xcac2 and size==16:
                yield (0,count,int.from_bytes(f.read(4),'little'))
            else: raise ValueError('Unsupported sparse chunk')
        assert written==sectors*512 and f.tell()==path.stat().st_size

def license_file(spdx,debian):
    path=Path('/usr/share/licenses/spdx')/(spdx+'.txt')
    return path if path.is_file() else Path('/usr/share/common-licenses')/debian

images=[]
extra=['hardware.sha256','prepare.py','INSTALL.md']
for name in extra[1:]: shutil.copyfile(src/name,out/name)
with zipfile.ZipFile(zip_path,'w',zipfile.ZIP_STORED) as z, (base/'images.h').open('w') as header:
    for name,num,start,sectors in [('boot',7,60416,32768),('system',20,360448,2523136),('userdata',22,3702784,3668992)]:
        path=out/(name+'.img')
        images.append(path.name)
        z.write(path,path.name)
        entry=z.getinfo(path.name)
        assert not entry.extra and entry.compress_type==0
        offset=entry.header_offset+30+len(path.name)
        length=entry.file_size
        assert offset+length<2**31 and length<=sectors*512
        layout=[(offset,length,0)] if name=='boot' else chunks(path,offset,sectors)
        print(f'static const struct chunk {name}_chunks[] = {{',file=header)
        for chunk in layout: print('    {%u,%u,%uu},'%chunk,file=header)
        print('    {0}};',file=header)
        print(f'static struct payload {name}_image = {{"{name}","/dev/block/mmcblk0p{num}","{sha(path)}",'
              f'{start},{sectors},{offset},{length},{name}_chunks,-1}};',file=header)
    print('static struct component hardware[] = {',file=header)
    for line in (out/'hardware.sha256').read_text().splitlines():
        digest,path=line.split()
        print(f'    {{"{path}","{digest}",NULL,0}},',file=header)
    print('    {0}};',file=header)
    header.flush()
    mbed=Path('work/buildroot-2026.02.3/output/build/mbedtls-3.6.6')
    (base/'ct07-sha.h').write_text('#define MBEDTLS_SHA256_C\n')
    cc=os.environ.get('ARM_CC',str(Path.home()/'pmos-ct07/gcc-linaro-4.9.4-2017.01-x86_64_arm-linux-gnueabi/bin/arm-linux-gnueabi-gcc'))
    subprocess.run([cc,'-std=gnu11','-static','-Os','-Wall','-s','-D_FILE_OFFSET_BITS=64','-march=armv7-a',
        '-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-I'+str(base),'-I'+str(mbed/'include'),
        '-DMBEDTLS_CONFIG_FILE="ct07-sha.h"',src/'update.c',mbed/'library/sha256.c',mbed/'library/platform_util.c','-o',update],check=True)
    prefix='META-INF/com/google/android/'
    z.write(update,prefix+'update-binary')
    z.writestr(prefix+'updater-script','# Full CT07 install and data wipe handled by update-binary\n')
    for f in extra: z.write(out/f,f)
    for name,file in {
        'FreeJ2ME.txt':'work/j/freej2me/LICENSE','BTstack.txt':'work/bt/LICENSE',
        'Apache-2.0.txt':license_file('Apache-2.0','Apache-2.0'),
        'FFmpeg-LGPL.txt':'work/player/ffmpeg-6.1.5/COPYING.LGPLv2.1','VxpEmu.txt':'work/mre/vxp/LICENSE',
        'GPL-3.txt':license_file('GPL-3.0-only','GPL-3'),'GPL-2.txt':license_file('GPL-2.0-only','GPL-2'),
        'TinySoundFont.h':'work/player/tsf.h'}.items(): z.write(file,'Licenses/'+name)
with zipfile.ZipFile(zip_path) as z: assert z.testzip() is None
subprocess.run(['qemu-arm',update,'--check-zip',zip_path],check=True)
(out/'SHA256SUMS').write_text(''.join(f'{sha(out/f)}  {f}\n' for f in images+extra+[zip_path.name]))
print(zip_path,zip_path.stat().st_size)
