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
FILE = re.compile(r"[A-Z0-9_-]{1,26}\.MWP")
MAX_BYTES = 61440                                   # PROG_MAX_BYTES of MiniWin: a program's whole memory slot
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
            die(f"{where}: file must be an upper case 8.x name ending in .MWP")
        if not isinstance(m.get("abi"), int) or not 1 <= m["abi"] <= 99:
            die(f"{where}: abi must be a number")
        for key in ("keywords", "dependencies"):
            if not isinstance(m.get(key, []), list) or not all(isinstance(x, str) and NAME.fullmatch(x) for x in m.get(key, [])):
                die(f"{where}: {key} must be a list of lower case names")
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

def check_program(path, name):
    if path.is_symlink() or not path.is_file():
        die(f"{name}: build.sh did not make {path.name}")
    if not 0 < path.stat().st_size <= MAX_BYTES:
        die(f"{name}: {path.name} is {path.stat().st_size} bytes; a program has at most {MAX_BYTES}")

def index_text():
    packages = []
    for name, m in manifests().items():
        rel = f"dist/{name}/{m['version']}/{m['file']}"
        if not (ROOT / rel).is_file():
            continue                                 # not published yet
        data = (ROOT / rel).read_bytes()
        e = {k: m[k] for k in ("name", "version", "title", "description", "author", "license", "file", "abi", "min_miniwin")}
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
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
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
