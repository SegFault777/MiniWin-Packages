#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of the markup layout (ASan + UBSan). Run by the repository's check workflow.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d) && trap 'rm -rf "$T"' EXIT
gcc -std=gnu11 -g -O1 -Wall -Wno-unused-function -fsanitize=address,undefined -fno-sanitize-recover=all -o "$T/t" test/host_test.c
"$T/t"
