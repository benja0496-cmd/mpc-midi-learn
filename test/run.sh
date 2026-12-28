#!/bin/sh
# sh test/run.sh [aarch64-linux-gnu-gcc]
set -e
cd "$(dirname "$0")/.."; CC=${1:-gcc}; T=/tmp/mlt; rm -rf $T; mkdir -p $T/d $T/r/data/TempProjects; Q=""; L=""; SAN=$SAN
[ "$CC" = gcc ] || { Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; L="-E LD_LIBRARY_PATH=$T"; }
F="-std=gnu11 -O1 -g -Wall -Wextra -Wno-format-truncation -fPIC"
$CC $F -shared -Wl,-soname,libasound.so.2 -o $T/libasound.so.2 test/fake_alsa.c
$CC $F -shared -DNOM='"GaiaXXL"' -DUID=0x47616961 -DNOMS='"Cutoff","Resonance","Reverb Level"' -o $T/gaia.so test/plug.c
$CC $F -shared -DNOM='"DroneXXL"' -DUID=0x44726f6e -DNOMS='"Cutoff","Drive","A","B","C","D","E"' -o $T/drone.so test/plug.c
$CC $F -shared -DNOM='"TR-MPC"' -DUID=0x54524d50 -DNOMS='"S1 Decay","S2 Decay","S3 Decay"' -o $T/tr.so test/plug.c
$CC $F -shared -fvisibility=hidden -Wl,-z,defs -DATTENTE_MS=300 -DSUR_MS=3000 -o $T/ml.so module/learn.c module/hook.c module/json.c -ldl -lpthread
$CC $F -o $T/t test/t.c $T/libasound.so.2 -ldl -Wl,-rpath,$T
cp "$PROJET" $T/r/essai.xpj; printf 'essai\n%s\n' "$T/r" > $T/r/data/TempProjects/original_project_data.txt
cd $T; export ML_TEST=1 ML_DIR=$T/d ML_RACINE=$T/r
go() { if [ -n "$Q" ]; then $Q -E LD_PRELOAD=$T/ml.so -E LD_LIBRARY_PATH=$T:/usr/aarch64-linux-gnu/lib ./t "$@"; else LD_LIBRARY_PATH=$T LD_PRELOAD=$T/ml.so ./t "$@"; fi; }
go; cat d/learns.txt; go relire; cat d/journal.txt | cut -d' ' -f2- | head -30
