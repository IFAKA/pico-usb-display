#!/bin/sh
# ./run.sh m1 | m2 | m3 | m4 | m5 (benchmark, headless) | m6 (delta) | any viewer.py options
cd "$(dirname "$0")/host" || exit 1
PY=../.venv/bin/python
case "$1" in
  m1) exec $PY viewer.py --text ;;
  m2) exec $PY viewer.py --demo 1 ;;
  m3) exec $PY viewer.py --demo 2 ;;
  m4) exec $PY viewer.py --demo 3 ;;
  m5) exec $PY bench.py --out ../BENCH_RESULTS.md ;;
  m6) shift; exec $PY viewer.py --demo 4 --delta "$@" ;;
  *) exec $PY viewer.py "$@" ;;
esac
