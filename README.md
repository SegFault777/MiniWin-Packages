# MiniWin-Packages

The package repository of [MiniWin](https://github.com/SegFault777/Canary-MiniWin), for `mwpm`, the MiniWin Package Manager.

**State: stage 3.** MiniWin 1.1-alpha-15-ae has `mwpm update`, `search`, `info`, `install` and `remove`. `upgrade` and dependencies are not in yet (see the stages below).

## Layout

```
index.json                 the list mwpm reads (written by CI, never by hand)
packages/<name>/           manifest.toml, src/, build.sh
libs/<name>/               code shared by packages
dist/<name>/<version>/     the built programs (written by CI)
tools/pkg.py               check, build, publish
```

On MiniWin a package will be installed into `/progs/<name>/`.

## Adding a package (pull request)

1. Make `packages/<name>/` with `manifest.toml`, `build.sh` and `src/`; copy `packages/hello/` to start.
2. Try it: `python3 tools/pkg.py check && python3 tools/pkg.py build --miniwin ../Canary-MiniWin` (gcc with 32-bit support, nasm, Python 3.11 or newer).
3. Open a pull request with only your package folder (and `libs/` if needed). CI checks and builds it. Do not edit `index.json` or `dist/`.

After the merge CI builds the package, adds it to `dist/` and rewrites `index.json`. A published version never changes: to ship a change, raise `version`.

### manifest.toml

| key | meaning |
|---|---|
| `schema` | 1 |
| `name` | the folder's name: `a-z 0-9 -`, at most 31 |
| `version` | `MAJOR.MINOR.PATCH` |
| `title`, `description`, `author`, `license` | printable ASCII |
| `file` | the program's file name, `NAME.MWP`; at most 61440 bytes |
| `abi` | the oldest MiniWin program ABI it needs |
| `min_miniwin` | the oldest MiniWin version |
| `keywords`, `dependencies` | lists of names; `keywords` is what `mwpm search` also looks at |

Packages are programs that run on other people's machines: they are reviewed before merging, and must be built from the source in the pull request (no prebuilt binaries).

## Stages

1. **Repository** (done): format, `hello`, checks and publishing.
2. `mwpm update`, `search`, `info` in MiniShell (reads `index.json` over HTTPS) (done).
3. `mwpm install`, `remove` into `/progs/<name>/`, with size and SHA-256 verification. (done; names up to 24 characters can be installed)
4. `mwpm upgrade`, dependencies; kept on an installed drive, gone after a reboot from the Live CD.
5. More packages.
