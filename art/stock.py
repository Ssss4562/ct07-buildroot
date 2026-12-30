"""Extract the ARM runtime from a local CT07 factory system image in a clean directory."""
import re
import subprocess
import sys
from pathlib import Path

def extract(path):
    out = Path("system") / path
    if not out.exists():
        out.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["debugfs", "-R", f"dump /{path} {out}", sys.argv[1]],
                       stderr=subprocess.DEVNULL, check=True)
    if not out.is_file() or not out.stat().st_size:
        raise RuntimeError(path)
    out.chmod(0o755 if path.startswith("bin/") else 0o644)
    return out

todo = {"libart.so", "libjavacore.so", "libjavacrypto.so",
        "libandroid_runtime.so", "libjnigraphics.so"}
seen = set()
def deps(elf):
    dynamic = subprocess.check_output(["readelf", "-d", elf], text=True)
    todo.update(set(re.findall(r"NEEDED.*?\[([^]]+)\]", dynamic)) - seen)

for exe in ["linker", "dalvikvm32"]:
    deps(extract("bin/" + exe))
while todo:
    name = todo.pop()
    seen.add(name)
    try:
        lib = extract("lib/" + name)
    except RuntimeError:
        lib = extract("vendor/lib/" + name)
    deps(lib)

for path in ["framework/mediatek-res/mediatek-res.apk", "framework/arm/boot.art", "framework/arm/boot.oat", "framework/framework-res.apk",
             "usr/icu/icudt55l.dat", "usr/share/zoneinfo/tzdata", "etc/fonts.xml",
             "fonts/Roboto-Regular.ttf", "fonts/Roboto-Bold.ttf", "fonts/Roboto-Italic.ttf",
             "fonts/Roboto-BoldItalic.ttf", "fonts/Roboto-Medium.ttf"]:
    extract(path)
header = Path("system/framework/arm/boot.oat").read_bytes()[:65536]
jars = re.findall(rb"--dex-location=(/system/framework/[\w.-]+\.jar)", header)
if not jars or jars[0] != b"/system/framework/core-libart.jar":
    raise ValueError("Unexpected boot class path")
for jar in jars:
    extract(jar.decode()[8:])
Path("system/bootclasspath").write_bytes(b":".join(jars))
print(len(seen), "libraries,", len(jars), "boot jars")
