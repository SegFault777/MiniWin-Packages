#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The package repository's tool.

  pkg.py check                      validate every packages/<name>/manifest.toml
  pkg.py build --miniwin DIR        run every package's build.sh, results in out/<name>/<version>/<file>
  pkg.py publish [--from out]       add NEW versions from out/ to dist/ (a published version is never overwritten), then write index.json
  pkg.py index --check              fail if index.json does not match dist/ and the manifests
"""
import argparse, hashlib, json, os, pathlib, re, shutil, subprocess, sys, tomllib

ROOT = pathlib.Path(__file__).resolve().parent.parent
NAME = re.compile(r"[a-z0-9][a-z0-9-]{0,30}")
VERSION = re.compile(r"(0|[1-9]\d{0,3})\.(0|[1-9]\d{0,3})\.(0|[1-9]\d{0,3})")
FILE = re.compile(r"[A-Z0-9_-]{1,26}\.(mwp|MWP)")
SLOT_BYTES = 61440                                  # a program in MiniWin's 60 KB slot
MAX_BYTES = 245760                                  # any one file of a package (mwpm), and a large program (SDK 4.0, "@mwp large")
EXTRA = re.compile(r"([A-Za-z0-9_-][A-Za-z0-9_.-]{0,26}/)?[A-Za-z0-9_-][A-Za-z0-9_.-]{0,26}")   # "name" or "folder/name"
MAX_EXTRA = 8
TEXT = {"name": 31, "version": 14, "title": 31, "description": 120, "author": 60, "license": 40, "file": 31, "min_miniwin": 31}

def die(msg):
    sys.exit("pkg.py: " + msg)

def manifests():
    out = {}
    for d in sorted((ROOT / "packages").iterdir()):
        if not d.is_dir():
            continue
        where = f"packages/{d.name}"
        for need in ("manifest.toml", "build.sh", "src"):
            if not (d / need).exists():
                die(f"{where}: {need} is missing")
        m = tomllib.loads((d / "manifest.toml").read_text(encoding="utf-8"))
        if m.get("schema") != 1:
            die(f"{where}: schema must be 1")
        for key, limit in TEXT.items():
            v = m.get(key)
            if not isinstance(v, str) or not v or len(v) > limit or not (v.isascii() and v.isprintable()) or '"' in v or "\\" in v:
                die(f'{where}: {key} must be 1..{limit} printable ASCII characters without " or \\')
        if m["name"] != d.name or not NAME.fullmatch(d.name):
            die(f"{where}: name must be the folder's name, lower case letters, digits and '-'")
        if not VERSION.fullmatch(m["version"]):
            die(f"{where}: version must be MAJOR.MINOR.PATCH")
        if not FILE.fullmatch(m["file"]):
            die(f"{where}: file must be an upper case name ending in .mwp")
        if not isinstance(m.get("abi"), int) or not 1 <= m["abi"] <= 99:
            die(f"{where}: abi must be a number")
        for key in ("keywords", "dependencies"):
            if not isinstance(m.get(key, []), list) or not all(isinstance(x, str) and NAME.fullmatch(x) for x in m.get(key, [])):
                die(f"{where}: {key} must be a list of lower case names")
        files = m.get("files", [])
        if not isinstance(files, list) or len(files) > MAX_EXTRA or len(set(files)) != len(files) \
                or not all(isinstance(x, str) and len(x) <= 47 and EXTRA.fullmatch(x) and not x.lower().endswith(".mwp") for x in files):
            die(f"{where}: files must be at most {MAX_EXTRA} names like \"lib/x.slb\" or \"data.txt\"")
        out[d.name] = m
    for name, m in out.items():
        for dep in m.get("dependencies", []):
            if dep == name or dep not in out:
                die(f"packages/{name}: unknown dependency {dep}")
    return out

def build(miniwin):
    miniwin = pathlib.Path(miniwin).resolve()
    shutil.rmtree(ROOT / "out", ignore_errors=True)
    for name, m in manifests().items():
        dest = ROOT / "out" / name / m["version"]
        dest.mkdir(parents=True)
        print(f"== {name} {m['version']}", flush=True)
        subprocess.run(["bash", str(ROOT / "packages" / name / "build.sh")], check=True, env=dict(os.environ, MINIWIN=str(miniwin), OUT=str(dest)))
        check_program(dest / m["file"], name)
        for extra in m.get("files", []):
            check_file(dest / extra, name, dest)

def check_file(path, name, base):
    # nothing on the way may be a link: publish holds the write token and copies only real files from its own tree
    p = path
    while p != base:
        if p.is_symlink():
            die(f"{name}: {p.name} is a link")
        p = p.parent
    if not path.is_file():
        die(f"{name}: build.sh did not make {path.relative_to(base)}")
    if not 0 < path.stat().st_size <= MAX_BYTES:
        die(f"{name}: {path.name} is {path.stat().st_size} bytes; a file has 1..{MAX_BYTES}")

def check_program(path, name):
    check_file(path, name, path.parent)
    data = path.read_bytes()
    # a large program says so in its trailer (MWPF, flag 32 of the byte after min_abi)
    trailer = data[-32:]                             # "MWPX", version, then the flags (MiniWin's tools/mwp_pack.py)
    large = len(trailer) == 32 and trailer[:4] == b"MWPX" and trailer[6] & 32
    if len(data) > SLOT_BYTES and not large:
        die(f"{name}: {path.name} is {len(data)} bytes; over {SLOT_BYTES} a program must be built as a large one (\"@mwp large\")")

def index_text():
    packages = []
    for name, m in manifests().items():
        rel = f"dist/{name}/{m['version']}/{m['file']}"
        if not (ROOT / rel).is_file():
            continue                                 # not published yet
        data = (ROOT / rel).read_bytes()
        e = {k: m[k] for k in ("name", "version", "title", "description", "author", "license", "file", "abi", "min_miniwin")}
        extra = []
        for f in m.get("files", []):
            d = (ROOT / "dist" / name / m["version"] / f).read_bytes()
            extra.append({"name": f, "size": len(d), "sha256": hashlib.sha256(d).hexdigest()})
        if extra:
            e["files"] = extra
        e.update(keywords=m.get("keywords", []), dependencies=m.get("dependencies", []), size=len(data), sha256=hashlib.sha256(data).hexdigest(), path=rel)
        packages.append(e)
    return json.dumps({"schema": 1, "packages": packages}, indent=1) + "\n"

def publish(source):
    for name, m in manifests().items():
        src = ROOT / source / name / m["version"] / m["file"]
        dst = ROOT / "dist" / name / m["version"] / m["file"]
        if dst.exists():
            continue                                 # published versions never change: raise the version in the manifest instead
        check_program(src, name)
        for extra in m.get("files", []):
            check_file(src.parent / extra, name, src.parent)
        for extra in m.get("files", []):
            (dst.parent / extra).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src.parent / extra, dst.parent / extra)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)                    # the program last: its presence marks the version as published
        print(f"published {name} {m['version']}")
    (ROOT / "index.json").write_text(index_text(), encoding="utf-8")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("command", choices=["check", "build", "publish", "index"])
    ap.add_argument("--miniwin")
    ap.add_argument("--from", dest="source", default="out")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.command == "check":
        print(f"{len(manifests())} package(s) ok")
    elif a.command == "build":
        build(a.miniwin or die("build needs --miniwin DIR"))
    elif a.command == "publish":
        publish(a.source)
    elif a.check:
        if (ROOT / "index.json").read_text(encoding="utf-8") != index_text():
            die("index.json is out of date (it is written by CI, do not edit it by hand)")
        print("index.json ok")
    else:
        (ROOT / "index.json").write_text(index_text(), encoding="utf-8")

main()
