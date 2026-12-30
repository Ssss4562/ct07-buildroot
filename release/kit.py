"""Package the public image and the verified optional microSD components."""
from pathlib import Path
import hashlib, zipfile, tarfile, os
os.chdir(Path(__file__).resolve().parents[1])
root = Path("dist/public")
image = root / "ct07-buildroot-test.img"
archive = root / "ct07-buildroot-kit.zip"
jre = Path("work/j/jre.tar.gz")
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
if sha(jre) != '67d1d3b9c9fc90d0c99b9d501fe609d32774814bc965afe049f097cb5e754486':
    raise ValueError('Unexpected Zulu archive')
if (root / "SHA256SUMS").read_text().split() != [sha(image), image.name]:
    raise ValueError('Run the public image build first')
files = {image.name: image, "ct07-java.tgz": jre, "Keys.jar": Path("work/j/Keys.jar"),
         "START.txt": Path("release/START.txt"), "FreeJ2ME-LICENSE.txt": Path("work/j/freej2me/LICENSE")}
for line in Path("work/buildroot-2026.02.3/output/target/etc/ct07-live.sha256").read_text().splitlines():
    digest, size, name = line.split()
    component = Path("work/mre" if name == "ct07-mre" else "work/player") / name
    assert sha(component) == digest and int(size) == component.stat().st_size
    files["CT07/" + name] = component
assert sha(files["CT07/TimGM6mb.sf2"]) == 'c5378b62028c920cb11e4803327983fee2f2cdff5dc89c708e39da417e51c854'
def license_file(spdx, debian):
    path = Path("/usr/share/licenses/spdx") / (spdx + ".txt")
    return path if path.is_file() else Path("/usr/share/common-licenses") / debian
files.update({
    "Pixel.vxp": Path("work/mre/Pixel.vxp"),
    "Licenses/BTstack.txt": Path("work/bt/LICENSE"),
    "Licenses/Apache-2.0.txt": license_file("Apache-2.0", "Apache-2.0"),
    "Licenses/FFmpeg-LGPL.txt": Path("work/player/ffmpeg-6.1.5/COPYING.LGPLv2.1"),
    "Licenses/VxpEmu.txt": Path("work/mre/vxp/LICENSE"),
    "Licenses/GPL-3.txt": license_file("GPL-3.0-only", "GPL-3"),
    "Licenses/GPL-2.txt": license_file("GPL-2.0-only", "GPL-2"),
    "Licenses/TinySoundFont.h": Path("work/player/tsf.h"),
})
with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=5) as bundle:
    for name, file in files.items():
        bundle.write(file, name)
    bundle.writestr('SHA256SUMS', ''.join(f'{sha(file)}  {name}\n' for name, file in files.items()))
    with tarfile.open(jre) as tar:
        for name in ['LICENSE', 'DISCLAIMER', 'ASSEMBLY_EXCEPTION', 'THIRD_PARTY_README']:
            item, = [f for f in tar if f.name.count('/') == 1 and f.name.endswith('/' + name)]
            bundle.writestr('Zulu/' + name, tar.extractfile(item).read())
with zipfile.ZipFile(archive) as check:
    if check.testzip() is not None:
        raise ValueError('Invalid kit')
archive.with_suffix('.zip.sha256').write_text(f'{sha(archive)}  {archive.name}\n')
print(archive, archive.stat().st_size)
