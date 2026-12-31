#!/usr/bin/env bash
# Writes source/core/m68k.inc anew. Needs Node.js; only necessary after a change to mk68.cjs.
set -euo pipefail
cd "$(dirname "$0")"; f=${1:-../../source/core/m68k.inc}; node mk68.cjs "$f"; node order68.cjs "$f"
