#!/bin/sh
# MPC_SDK=<mpc-plugin-builder-sdk> sh build.sh  ->  dist/portable/ABRACADABJA - VST - MIDI Learn
set -e
cd "$(dirname "$0")"; : "${MPC_SDK:?}"; export MPC_SDK
OUT="ABRACADABJA - VST - MIDI Learn"; P=$MPC_SDK/plugins/MidiLearn
mkdir -p "$P/src" "$MPC_SDK/plugins/module"
cp plugin/plugin.json plugin/README.md "$P/"; cp plugin/src/* "$P/src/"; sed -i 's#../../module/api.h#api.h#' "$P/src/MidiLearn.cpp"; cp module/api.h "$P/src/"
python3 skin.py
(cd "$MPC_SDK" && python3 tools/build.py plugins/MidiLearn)
python3 paquet.py "$P/skins" /tmp/page.dat
rm -rf dist; D="dist/portable/$OUT"; mkdir -p "$D"; cp -r "$P/build/$OUT/." "$D/"; mkdir "$D/Module"
X=aarch64-linux-gnu-; F="-O2 -Wall -Wextra -Werror -fPIC -fvisibility=hidden"; O=$(mktemp -d)
for f in learn hook json affiche web; do ${X}gcc -std=gnu11 $F -Wno-format-truncation -DWEB_PAGE='"web/index.html"' -c module/$f.c -o $O/$f.o; done
${X}g++ -std=c++17 $F -Imodule -DPAGE_DAT='"/tmp/page.dat"' -c module/page.cpp -o $O/page.o
${X}g++ -shared -s -Wl,-z,defs -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL -o "$D/Module/midi_learn.bin" $O/*.o -ldl -lpthread
cp module/addin.manifest module/retirer.sh "$D/Module/"; cp LICENSE module/LICENSE-commander.txt module/LICENSE-plugin-manager.txt "$D/Module/"
cp "$MPC_SDK/tools/fonts/OFL-TitilliumWeb.txt" "$D/Module/"
mkdir -p "dist/Launchers/MIDI Learn"; cp -r "$D/Module" launcher/* "dist/Launchers/MIDI Learn/"
find dist -type f | wc -l
