#!/bin/sh
# Run on the MPC: updates the plugin and the module, adds the launcher. Your learns are kept.
# A lancer sur la MPC : met a jour le plugin et le module, ajoute le launcher. Vos learns sont gardes (et copies par securite).
set -e
cd "$(dirname "$0")"
R=${RACINE:-}; N="ABRACADABJA - VST - MIDI Learn"; A="$R/data/mpc-addins/midi-learn"; V="$R/nvme/VST2 Plugins"; L="$R/nvme/Launchers"
grep -q "MPC LIVE III" "${CARTES:-/proc/asound/cards}" || { echo "ERREUR : pour la MPC Live III seulement. / ERROR: for the MPC Live III only. Nothing was changed."; exit 1; }
[ -d "$R/nvme" ] || { echo "ERREUR : disque /nvme introuvable, rien n'a ete change. / drive /nvme not found, nothing was changed."; exit 1; }
[ -f "$N/Module/midi_learn.bin" ] && [ -f "MIDI Learn/launcher.json" ] || { echo "ERREUR : dossier incomplet, rien n'a ete change. / incomplete folder, nothing was changed."; exit 1; }
S="$R/data/midi-learn-avant-0.10.1-$(date +%s)"; mkdir -p "$S" "$V" "$L" "$A"
[ ! -f "$A/learns.txt" ] || cp "$A/learns.txt" "$S/"
[ ! -f "$A/midi_learn.so" ] || cp "$A/midi_learn.so" "$S/"
[ ! -d "$V/$N" ] || mv "$V/$N" "$S/plugin"
[ ! -d "$L/MIDI Learn" ] || mv "$L/MIDI Learn" "$S/launcher"
cp -r "$N" "$V/"; cp -r "MIDI Learn" "$L/"
pose() { cp "$1" "$2.new"; chmod "$3" "$2.new"; mv "$2.new" "$2"; }
pose "$N/Module/addin.manifest" "$A/addin.manifest" 644
pose "$N/Module/retirer.sh" "$A/retirer.sh" 755
pose "$N/Module/midi_learn.bin" "$A/midi_learn.so" 755
sync
echo "MIDI Learn 0.10.1 installe. Ancienne version gardee dans $S"
echo "Enregistrez votre projet, puis eteignez et rallumez la MPC."
echo "Installed. Save your project, then turn the MPC off and on again. The old version is kept in the folder above."
