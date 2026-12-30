#!/bin/sh
# MPC_SDK=... sh test/page.sh [aarch64-linux-gnu-]   (apres run.sh, qui prepare les faux plugins)
set -e
cd "$(dirname "$0")/.."; X=$1; T=/tmp/mlt; Q=""; [ -z "$X" ] || { T=/tmp/mla; Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; }
S="-O1 -g -Wall -Wextra -fPIC $SAN"; O=$(mktemp -d)
for f in learn hook json affiche web; do ${X}gcc -std=gnu11 $S -Wno-format-truncation -fvisibility=hidden -DATTENTE_MS=300 -DSUR_MS=3000 -DWEB_PAGE='"web/index.html"' -c module/$f.c -o $O/$f.o; done
${X}g++ -std=c++17 $S -fvisibility=hidden -Imodule -DPAGE_DAT='"/tmp/page.dat"' -c module/page.cpp -o $O/page.o
${X}g++ -shared $SAN -Wl,-z,defs -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL -o $T/mlp.so $O/*.o -ldl -lpthread
${X}gcc -std=gnu11 $S -shared -Wl,-soname,libecran.so -o $T/libecran.so test/fake_ecran.c -ldl
${X}gcc -std=gnu11 $S -shared -Wl,-soname,boutons_pistes.so -o $T/boutons_pistes.so test/boutons_pistes.c -ldl
${X}gcc -std=gnu11 $S -o $T/page_t test/page_t.c $T/mlp.so $T/boutons_pistes.so $T/libecran.so $T/libasound.so.2 -ldl -lpthread -Wl,-rpath,$T
cd $T; export ML_PORT=${ML_PORT:-8399} ML_TEST=1 ML_RACINE=$T/r ML_DIR=$(mktemp -d) ML_PAGE=$(mktemp -d) ML_INPUT=$(mktemp -d); export ML_DIR ML_PAGE ML_INPUT
[ -n "$NEUF" ] || printf "midi-learn\t1\nG\tfr\n" > $ML_DIR/learns.txt
if [ -n "$Q" ]; then $Q -E LD_PRELOAD=$T/mlp.so -E LD_LIBRARY_PATH=$T:/usr/aarch64-linux-gnu/lib ./page_t; else LD_LIBRARY_PATH=$T LD_PRELOAD="$ASAN $T/mlp.so" ./page_t; fi
cat $ML_DIR/journal.txt | cut -d' ' -f2- | grep "bandeau\|page"
