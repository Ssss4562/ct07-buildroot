"""Bundle only the public boot, unmodified verified JRE and the test MIDlet."""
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
with zipfile.ZipFile(archive, 'w') as bundle:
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
