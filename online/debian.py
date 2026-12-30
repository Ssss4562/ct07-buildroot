"""Stage an AArch64 Chromium runtime. Extract only the browser, fonts and runtime libraries."""
import hashlib, pathlib, subprocess, concurrent.futures, lzma, re, requests, os
from pathlib import Path
os.chdir(Path(__file__).resolve().parents[1])
wd = Path("work/ports")
wd.mkdir(parents=True,exist_ok=True)
os.chdir(wd)
packages={}
for index,repo,dist in [('main','debian','trixie'),('security','debian-security','trixie-security')]:
    archive=Path(index+'.xz')
    base='https://deb.debian.org/'+repo+'/'
    if not archive.exists():
        r=requests.get(base+'dists/'+dist+'/main/binary-arm64/Packages.xz',timeout=50)
        r.raise_for_status()
        archive.write_bytes(r.content)
    for entry in lzma.decompress(archive.read_bytes()).decode().split('\n\n'):
        if not entry.startswith('Package: '):continue
        name=entry.split('\n',1)[0][9:]
        pkg=dict(re.findall(r'^(Package|Filename|Depends|SHA256|Size): (.+)$',entry,re.M))
        pkg['url']=base+pkg['Filename']
        packages[name]=pkg
want=set()
def add(n):
    if n in want or n not in packages:return
    want.add(n)
    if n=='chromium-common':return
    for dep in packages[n].get('Depends','').split(','):
        dep=dep.strip().split(' ')[0].split(':')[0]
        if dep.startswith(('lib','zlib')) and dep not in ['libgl1-mesa-dri','libgl1','libglx-mesa0']:add(dep)
for n in ['chromium-headless-shell','chromium-common','fonts-dejavu-core','fontconfig-config','libnss3','libatomic1','libstdc++6','libgcc-s1','libasound2-data','libxkbcommon0','libexpat1','libnss-mdns','libc6']:add(n)
print(len(want),sum(int(packages[n]['Size']) for n in want)//1048576,'MiB',flush=True)
Path('debs').mkdir(exist_ok=True)
root=Path('chroot')
root.mkdir(exist_ok=True)
def fetch(n):
    p=packages[n]
    f=Path('debs')/(n+'.deb')
    if not f.exists() or hashlib.sha256(f.read_bytes()).hexdigest()!=p['SHA256']:
        r=requests.get(p['url'],timeout=120)
        r.raise_for_status()
        assert hashlib.sha256(r.content).hexdigest()==p['SHA256']
        f.write_bytes(r.content)
    return f
with concurrent.futures.ThreadPoolExecutor(6) as ex:
    jobs={n:ex.submit(fetch,n) for n in sorted(want)}
    for n,t in jobs.items():
        try: f=t.result()
        except Exception as e: print('FAILED',n,str(e)[:170],flush=True);continue
        member=next(x for x in subprocess.check_output(['ar','t',str(f)],text=True).splitlines() if x.startswith('data.tar'))
        with subprocess.Popen(['ar','p',str(f),member],stdout=subprocess.PIPE) as ar:
            subprocess.run(['bsdtar','-xf','-','--no-same-owner','-C',str(root),'--exclude','*/usr/share/man','--exclude','*/usr/share/locale'],stdin=ar.stdout,check=True)
print('extracted')
