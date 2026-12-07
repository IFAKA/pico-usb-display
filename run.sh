#!/bin/sh
# ./run.sh sim  [demo 1-5] [opts]  (REAL firmware C code on the Mac, link throttled to an assumed 1 MB/s)
# ./run.sh fake [demo 1-4] [viewer options]  (no Pico: fake device, speed is NOT USB)
# ./run.sh lightkeep  (play LIGHTKEEP through the bridge, no Pico)
# ./run.sh m1 | m2 | m3 | m4 | m5 (benchmark, headless) | m6 (delta) | any viewer.py options
cd "$(dirname "$0")/host" || exit 1
PY=../.venv/bin/python
case "$1" in
  m1) exec $PY viewer.py --text ;;
  m2) exec $PY viewer.py --demo 1 ;;
  m3) exec $PY viewer.py --demo 2 ;;
  m4) exec $PY viewer.py --demo 3 ;;
  fake|sim) K=$1; shift; D=${1:-3}; [ $# -gt 0 ] && shift; rm -f /tmp/pico.port
    if [ "$K" = sim ]; then ../sim.sh >/dev/null || exit 1; PICO_SIM_PORTFILE=/tmp/pico.port ../firmware/build-sim/pico_sim & else $PY fake_pico.py /tmp/pico.port & fi
    FP=$!; trap 'kill $FP' EXIT INT; while [ ! -s /tmp/pico.port ]; do sleep 0.1; done
    $PY viewer.py --port "$(cat /tmp/pico.port)" --demo $D "$@" ;;
  lightkeep) shift; rm -f /tmp/pico.port; ../lightkeep.sh >/dev/null || exit 1
    PICO_SIM_PORTFILE=/tmp/pico.port ../firmware/build-sim/lk_sim & FP=$!; trap 'kill $FP' EXIT INT
    while [ ! -s /tmp/pico.port ]; do sleep 0.1; done
    $PY viewer.py --port "$(cat /tmp/pico.port)" --game --fmt 16 --size 320x240 "$@" ;;
  m5) exec $PY bench.py --out ../BENCH_RESULTS.md ;;
  m6) shift; exec $PY viewer.py --demo 4 --delta "$@" ;;
  *) exec $PY viewer.py "$@" ;;
esac
