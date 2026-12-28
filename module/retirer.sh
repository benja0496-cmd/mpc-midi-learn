#!/bin/sh
# Retire le module et ses reglages. Le dossier du plugin, dans "VST2 Plugins", se supprime a la main.
A=/data/mpc-addins/midi-learn
[ -f "$A/learns.txt" ] && cp "$A/learns.txt" /data/midi-learn-reglages.txt && echo "Reglages gardes dans /data/midi-learn-reglages.txt"
rm -rf "$A"
echo "Module retire. Eteignez puis rallumez la MPC."
