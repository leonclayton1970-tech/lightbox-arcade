#!/bin/bash
# check_all.sh : every game's checks side by side (make check-GAME does one, slowly). Build the checker cores first:
#   for g in games/*/; do make asan-$(basename $g); done
# Each game: every mode played by the computer for 6000 frames, the title for 4000, then three runs of 20000 frames of
# random sticks, all under the address and undefined-behaviour checkers. Results in build/chk/GAME.out; a clean game
# ends every run with "exit 0" and prints no checker report.
cd "$(dirname "$0")/.." || exit 1
mkdir -p build/chk
one() { g=$1; O=build/chk/$g.out; : > $O
  case $g in sounding|gather|pair) modes="0 1 2";; *) modes="0 1";; esac
  run() { n=$1; shift; env "$@" K_LOG=/dev/null ASAN_OPTIONS=detect_leaks=0 build/asan/lrbench build/asan/${g}_libretro.so build/$g.game 0 $n >> $O 2>&1; echo "exit $? ($*)" >> $O; }
  for m in $modes; do run 6000 K_MODE=$m K_DEMO=1; done
  run 4000 K_DEMO=1
  for s in 1 2 3; do run 20000 K_FUZZ=1 K_SEED=$s; done
  echo finished >> $O; }
for g in ${@:-oneshell counterflip pendula hourglass pilotlight groove handhold sounding gather pair blackout}; do one $g & done
wait
for f in build/chk/*.out; do echo "$(basename $f .out): $(grep -c '^exit 0' $f) clean runs, $(grep -c '^exit [1-9]' $f) failed, $(grep -c -E 'ERROR|runtime error' $f) checker reports"; done
