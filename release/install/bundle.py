"""Add only named runtime artifacts. No device dumps, downloaded media or user profiles."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tarfile

def bundle_updates(system):
    usr = system/'os/current/usr'
    updater = usr/'bin/ct07-update'
    shutil.copy2('work/symlinux/ct07-update', updater)
    updater.chmod(0o755)
    tools = Path('work/fastfetch/pkg')
    for subdir in ('share/terminfo', 'share/licenses/fastfetch', 'share/licenses/htop', 'share/licenses/ncurses'):
        shutil.copytree(tools/subdir, usr/subdir, dirs_exist_ok=True)
    (usr/'bin/share').mkdir(exist_ok=True)
    for name in ('htop', 'fastfetch'):
        shutil.copy2(tools/'bin/share'/name, usr/'bin/share'/name)
        (usr/'bin'/name).symlink_to('share/'+name)
    state = system/'.symlinux-ota'
    state.mkdir(mode=0o700)
    (state/'version').write_text('8 0.5.7\n')

def bundle(system):
    bundle_updates(system)
    ports = Path('work/ports')
    net = system / 'ct07-online'
    net.mkdir(mode=0o700)
    web = net / 'web'
    web.mkdir()
    art = system / 'ct07-art'
    art.mkdir(mode=0o700)
    pipe = art / 'notpipe'
    pipe.mkdir()
    for src,dst in [('vpn',net/'vpn'),('chrome',net/'chrome'),('webctl',web/'webctl'),
                    ('ct07-clients',system/'os/current/usr/bin/ct07-clients'),
                    ('ct07-vnc',system/'os/current/usr/bin/ct07-vnc')]:
        shutil.copy2(ports/src,dst)
        dst.chmod(0o755)
    happ = ports/'happ.tar.zst'
    with happ.open('rb') as f:
        if hashlib.file_digest(f,'sha256').hexdigest()!='38f7c0a65e5ea7ee50c6b0e6783427d442360c7a7f3676a06623f77e52d1a613':
            raise ValueError("Expected Happ ARM64 4.8.17")
    for folder,name in [('core','xray'),('tun','sing-box')]:
        for entry,dest in [(name,name),('LICENSE','LICENSE.'+name)]:
            with (net/dest).open('wb') as f:
                subprocess.run(['tar','-xOf',happ,'opt/happ/bin/'+folder+'/'+entry],stdout=f,check=True)
            (net/dest).chmod(0o755 if entry==name else 0o644)
    with tarfile.open('work/art6/runtime.tgz') as ar:
        ar.extractall(art,members=[m for m in ar if m.name.startswith('system/') or m.name=='system'],filter='data')
    for name in ['notpipe.apk','bridge.jar','media','launch','manifest.sha256']:
        shutil.copy2(Path('work/notpipe')/name,pipe/name)
    subprocess.run(['sha256sum','-c','manifest.sha256'],cwd=pipe,check=True)
    # The locally built Debian archive has absolute links in /etc/fonts.
    # Resolve them relative to the browser root so they stay inside it.
    with tarfile.open(ports/'web.tgz') as ar:
        def web_member(m,dest):
            if m.issym() and m.linkname.startswith('/'):
                import posixpath
                m=m.replace(linkname=posixpath.relpath(m.linkname,'/'+posixpath.dirname(m.name)))
            return tarfile.data_filter(m,dest)
        ar.extractall(web,filter=web_member)
    web.chmod(0o755)
    for exe in [art/'system/bin/dalvikvm32',pipe/'launch',pipe/'media',web/'usr/lib/chromium/chromium-headless-shell']:
        if not exe.is_file() or not exe.stat().st_mode & 0o111:
            raise ValueError(f'Missing executable {exe}')
    assert not (net/'profile').exists()
    assert not (web/'etc/resolv.conf').stat().st_size
