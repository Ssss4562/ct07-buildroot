"""Generate an opt-in Go overlay for a distributor's application registrations."""
import json
import re
import sys
from pathlib import Path


def registration(folder, name, pattern):
    path = folder / name
    if not path.exists():
        return ""
    value = path.read_text().strip()
    if not re.fullmatch(pattern, value):
        raise SystemExit("Invalid application registration in " + name)
    return value


def overlay(folder, temp):
    telegram = registration(folder, 'telegram.api', r'[1-9][0-9]{0,9} [a-fA-F0-9]{32}')
    if telegram and int(telegram.split()[0]) > 2147483647:
        raise SystemExit("Invalid Telegram app ID")
    yandex = registration(folder, 'ya.app', r'[a-zA-Z0-9_-]{8,128}')
    if not telegram and not yandex:
        raise SystemExit("No application registrations")
    source = Path(__file__).resolve().with_name('registration.go')
    generated = temp / 'registration.go'
    generated.write_text('package main\nconst buildTelegram = ' + json.dumps(telegram)
                         + '\nconst buildYandex = ' + json.dumps(yandex) + '\n')
    (temp / 'overlay.json').write_text(json.dumps({'Replace': {str(source): str(generated)}}))


if __name__ == '__main__':
    overlay(Path(sys.argv[1]), Path(sys.argv[2]).resolve())
