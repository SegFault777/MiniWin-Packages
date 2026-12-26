#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Called by tools/pkg.py with: MINIWIN = a checkout of MiniWin (its SDK), OUT = the folder to put the program in.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$MINIWIN"
tools/build_mwp.sh "$here/src/editplus.c" >/dev/null
cp build/editplus.mwp "$OUT/EDITPLUS.MWP"
