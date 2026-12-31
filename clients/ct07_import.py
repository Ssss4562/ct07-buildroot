"""Install credentials via a trusted USB connection without command-line secrets."""
import os
import subprocess
import tempfile
from pathlib import Path

def phone(script):
    result = subprocess.check_output(['adb', 'shell', 'set -e; ' + script + '; echo CT07_OK'])
    if not result.rstrip().endswith(b'CT07_OK'):
        raise SystemExit('Ошибка на CT07. Проверьте ADB и установку клиента.')

def install(filename, value):
    if filename not in ("telegram.api", "ya.app", "ya.token", "ya.redirect"):
        raise ValueError("Invalid credential type")
    store = '/ct07-system/ct07-accounts'
    phone('test -x /usr/bin/ct07-clients; test -f /etc/ct07-buildroot; '
          'test -e /run/system-ready; umask 077; mkdir -p ' + store +
          '; test ! -L ' + store + '; chmod 700 ' + store + '; chown 11015:3003 ' + store)
    with tempfile.TemporaryDirectory() as folder:
        local = Path(folder) / filename
        local.write_text(value + "\n")
        local.chmod(0o600)
        temp = '/run/ct07-api-' + os.urandom(10).hex()
        try:
            subprocess.run(['adb', 'push', str(local), temp], check=True, stdout=subprocess.DEVNULL)
            phone('chmod 600 ' + temp + '; chown 11015:3003 ' + temp +
                  '; mv -f ' + temp + ' ' + store + '/' + filename + '; sync')
        finally:
            subprocess.run(['adb', 'shell', 'rm -f ' + temp], stdout=subprocess.DEVNULL)
