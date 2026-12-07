#!/bin/sh
# One-time: Python 3.13 venv with pygame + pyserial + numpy (pygame has no wheel for 3.15).
set -e
cd "$(dirname "$0")"
/opt/homebrew/bin/python3.13 -m venv .venv
.venv/bin/pip install -q pygame pyserial numpy
echo "venv ready"
