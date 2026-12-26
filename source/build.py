#!/usr/bin/env python3
"""Builds the installers on Linux or a Mac. Needs: pip install ziglang

python3 build.py [output folder]
"""
import base64
import gzip
import hashlib
import pathlib
import subprocess
import sys
import textwrap

HERE = pathlib.Path(__file__).resolve().parent
OUT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else HERE / "out")
CC = [sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-macos.11.0", "-O2", "-Wall", "-Wextra", "-s"]
QUIET = ["unused-parameter", "sign-compare", "empty-body", "misleading-indentation", "parentheses",
         "missing-field-initializers", "format-truncation", "four-char-constants", "multichar"]

# folder: (installer name, version, build number, programs to compile, files to pack in order)
APPS = {
    "hp-connect": ("trcc.sh", "4.1", 20,
                   {"TRCC": "main.c", "hpsys": "hpsys.c"},
                   {"mac": "TRCC", "bteng": "btengine.sh", "btroot": "btroot.sh", "net": "hpnet",
                    "ui": "popup.html", "set": "settings.html", "engine": "engine.sh", "icon": "icon.icns",
                    "bt": "hpbt", "root": "root.sh", "sys": "hpsys", "media": "hpmedia.dylib",
                    "syeng": "syengine.sh"}),
    "hp-files": ("hp-files.sh", "1.5", 6,
                 {"HP Files": "mac.c"},
                 {"mac": "HP Files", "html": "ui.html", "js": "ui.js", "icon": "icon.icns"}),
}


def pack(folder, files):
    blocks, checks = [], []
    for name, file in files.items():
        data = (folder / file).read_bytes()
        text = base64.b64encode(gzip.compress(data, 9, mtime=0)).decode()
        blocks.append(f"un {name} <<'P'\n" + "\n".join(textwrap.wrap(text, 76)) + "\nP\n")
        checks.append(f"ck {name} {hashlib.sha256(data).hexdigest()}\n")
    return "".join(blocks + checks)


OUT.mkdir(parents=True, exist_ok=True)
for app, (name, version, build, programs, files) in APPS.items():
    folder = HERE / app
    if not folder.is_dir():
        continue
    for program, source in programs.items():
        subprocess.run(CC + ["-Wno-" + w for w in QUIET] + ["-o", program, source, "-lm"], cwd=folder, check=True)
    script = (folder / "install.sh").read_text()
    script = script.replace("@VERSION@", version).replace("@BUILD@", str(build))
    script = script.replace("@PAYLOAD@\n", pack(folder, files))
    (OUT / name).write_text(script)
    print(f"{name} {version}: {len(script) // 1024} KB")
