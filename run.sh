#!/bin/sh
# ./run.sh fake [demo 1-4] [viewer options]  (no Pico: fake device, speed is NOT USB)
# ./run.sh m1 | m2 | m3 | m4 | m5 (benchmark, headless) | m6 (delta) | any viewer.py options
cd "$(dirname "$0")/host" || exit 1
PY=../.venv/bin/python
case "$1" in
  m1) exec $PY viewer.py --text ;;
  m2) exec $PY viewer.py --demo 1 ;;
  m3) exec $PY viewer.py --demo 2 ;;
  m4) exec $PY viewer.py --demo 3 ;;
  fake) shift; D=${1:-3}; [ $# -gt 0 ] && shift; rm -f /tmp/fakepico.port; $PY fake_pico.py /tmp/fakepico.port & FP=$!; trap 'kill $FP' EXIT INT; while [ ! -s /tmp/fakepico.port ]; do sleep 0.1; done; $PY viewer.py --port "$(cat /tmp/fakepico.port)" --demo $D "$@" ;;
  m5) exec $PY bench.py --out ../BENCH_RESULTS.md ;;
  m6) shift; exec $PY viewer.py --demo 4 --delta "$@" ;;
  *) exec $PY viewer.py "$@" ;;
esac
