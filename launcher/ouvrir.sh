#!/bin/sh
# Launcher MIDI Learn : demande au module, deja charge dans la MPC, d'afficher sa page. La MPC n'est jamais arretee.
P=${ML_PAGE:-/run/abra-midi-learn}; A=${ML_ADDIN:-/data/mpc-addins/midi-learn}; D=$(cd "$(dirname "$0")" && pwd)
pid=''; [ -f "$P/pret" ] && read -r pid < "$P/pret"
if [ -n "$pid" ] && [ -d "/proc/$pid" ]; then : > "$P/ouvrir"; exit 0; fi
# Le module n'est pas charge : on le met en place pour le prochain allumage (Addin Restore, Open MPC, le charge).
[ -f "$D/Module/midi_learn.bin" ] && grep -q "MPC LIVE III" "${CARTES:-/proc/asound/cards}" || exit 1
mkdir -p "$A" || exit 1
rm -f "$A/demarrages"
pose() { cmp -s "$1" "$2" || { cp "$1" "$2.new" && chmod "$3" "$2.new" && mv "$2.new" "$2"; }; }
pose "$D/Module/addin.manifest" "$A/addin.manifest" 644 && pose "$D/Module/retirer.sh" "$A/retirer.sh" 755 && pose "$D/Module/midi_learn.bin" "$A/midi_learn.so" 755 && sync
