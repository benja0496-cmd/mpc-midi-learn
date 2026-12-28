# MIDI Learn for the MPC Live III (beta)

> **This is a beta.** It works for its author but is still being tested: expect bugs and changes. Save your project first, and try it at home before a gig. [Tell me what you find](../../issues).

**Every learn in one place, sorted by controller. Learn live, without reloading the project.**

The MPC's own MIDI Learn puts everything in one long list. This one shows which controller drives what, finds the duplicates, and lets you map a knob to a plugin parameter while the music plays.

By **ABRACADABJA**. The interface is in French for now. [Version française plus bas](#en-français).

![The list of learns](images/list.png)

*Pictures made on a computer with the real module.*

## What it does

- **By controller:** one card per connected controller, plus **ALL** to see everything together.
- **Live learn:** press LEARN, move a knob, touch a parameter in a plugin, move the next knob. No need to come back to the page.
- **A LEARN banner** stays on top of the MPC's screen while LEARN is on, with the control you moved and its parameter.
- **Settings follow the plugin:** they are stored per controller and per plugin, not per track. Load the plugin again and its controls come back.
- **Duplicates:** tap "2 commandes" to see every control on the same parameter, and delete one or not.
- **Detects the control type:** button, pot or encoder. Encoders are set to relative.
- **Reads the MPC's own learns** from the saved project. They are marked **MPC** in red. The project file is never changed.
- **Always running:** the engine starts with the MPC. No plugin needs to be on a track.

| Duplicates | LEARN banner |
| --- | --- |
| ![Duplicates window](images/duplicates.png) | ![LEARN banner](images/banner.png) |

## Requirements

- An **MPC Live III** with MPC OS 3.11. The installer and the module refuse other machines.
- **Addin Restore**, from [Open MPC](https://open-mpc.github.io), and SSH access as root.
- Enhancements turned on in the MPC's Preferences, to see the launcher and the plugin.

## Install

1. Download [MIDI-Learn-0.8.0-MPC-Live-III.zip](https://github.com/benja0496-cmd/mpc-midi-learn/raw/main/download/MIDI-Learn-0.8.0-MPC-Live-III.zip) and unzip it.
2. With no music playing, send the folder to the MPC and run the installer (use your MPC's address):

```
scp -O -r MIDI-Learn-0.8.0 root@MPC_ADDRESS:/data/
ssh root@MPC_ADDRESS sh /data/MIDI-Learn-0.8.0/installer.sh
```

3. Save your project, then turn the MPC off and on again.

## Open the page

- The **MIDI Learn** icon in MENU. It can make a slight crackle when a launcher starts while music plays.
- Or the "MIDI Learn" view of [MPC Remap Control](https://github.com/benja0496-cmd/mpc-remap-control), by default a **double press on Locate**. It opens this page instead of the MPC's own, with no crackle. The same gesture closes it.

## Limits

- Works with external (VST) plugins. Akai's own plugins, track mutes and volumes are listed but not driven.
- The MPC's own learns can be seen here, but are deleted in the MPC's MIDI Learn page.
- Two copies of the same plugin share their settings: the last one shown on screen is driven.

## Status

**Beta.** Used by its author on one MPC Live III with MPC OS 3.11: the learn, the launcher, the Locate shortcut and the banner were tried up to version 0.7. Version 0.8 adds the red MPC mark and has passed the simulations. Reports are welcome: open an [issue](../../issues).

**Use it at your own risk.** It loads a library into the MPC program and draws over its screen, which Akai does not support: an MPC OS update can break it. After three failed starts in a row, the module switches itself off. It is not made or supported by Akai / inMusic. Save your project first.

## Uninstall

```
ssh root@MPC_ADDRESS sh /data/mpc-addins/midi-learn/retirer.sh
```

Then delete `/nvme/Launchers/MIDI Learn` and `/nvme/VST2 Plugins/ABRACADABJA - VST - MIDI Learn`, and restart the MPC.

## Build

`MPC_SDK=<path to mpc-plugin-builder-sdk> sh build.sh`, with Python 3, Pillow and `aarch64-linux-gnu-gcc` / `g++`. The result is in `dist/`.

## Credits

- [Open MPC Plugin Manager](https://github.com/open-mpc/plugin-manager) by poloq (MIT): showing a page over the MPC's screen, touch and data wheel.
- [mpc-addin-commander](https://github.com/jacob-sabella/mpc-addin-commander) by jacob-sabella (MIT): following the plugins loaded by the MPC.
- [mpc-plugin-builder-sdk](https://github.com/inmusic-software/mpc-plugin-builder-sdk) by inMusic, and the Titillium Web font (OFL).

MIT licence, see [LICENSE](LICENSE) and [licenses](licenses).

---

## En français

> **Version bêta.** Elle marche chez son auteur, mais elle est encore en test : attendez-vous à des bugs et à des changements. Enregistrez d'abord votre projet, et essayez-la chez vous avant une soirée. [Dites-moi ce que vous trouvez](../../issues).

**Tous vos learns au même endroit, rangés par contrôleur. On apprend en direct, sans recharger le projet.**

- **Par contrôleur :** une carte par contrôleur branché, et **ALL** pour tout voir ensemble.
- **Learn en direct :** LEARN, bougez un bouton, touchez un paramètre dans un plugin, puis passez au bouton suivant sans revenir à la page.
- **Bandeau LEARN :** il reste en haut de l'écran tant que LEARN est actif, avec la commande bougée et son paramètre.
- **Les réglages suivent le plugin :** ils sont gardés par contrôleur et par plugin, pas par piste.
- **Doublons :** touchez « 2 commandes » pour voir toutes les commandes du même paramètre, et en supprimer une ou non.
- **Type de commande reconnu :** bouton, potentiomètre ou encodeur (en relatif).
- **Learns d'origine de la MPC :** lus dans le projet enregistré et marqués **MPC** en rouge. Le projet n'est jamais modifié.
- **Toujours actif :** le moteur démarre avec la MPC, sans plugin sur une piste.

**Il faut** une MPC Live III en MPC OS 3.11, Addin Restore (Open MPC), l'accès SSH en root et les Enhancements activés.

**Installation :** téléchargez [le zip](https://github.com/benja0496-cmd/mpc-midi-learn/raw/main/download/MIDI-Learn-0.8.0-MPC-Live-III.zip), décompressez-le, puis, sans musique en cours, lancez les deux commandes de la partie [Install](#install). Enregistrez votre projet, éteignez et rallumez la MPC.

**Ouvrir la page :** l'icône **MIDI Learn** dans MENU, ou la vue « MIDI Learn » de MPC Remap Control (double appui sur Locate au départ), qui évite le léger craquement de l'icône.

**Limites :** seuls les plugins externes (VST) sont pilotés. Les plugins d'Akai, les mutes et les volumes sont affichés mais pas pilotés. Les learns d'origine se suppriment dans la page MIDI Learn de la MPC.

**À vos risques.** Le module se charge dans le programme de la MPC et dessine par-dessus son écran, ce qu'Akai ne prévoit pas : une mise à jour peut le casser. Enregistrez d'abord votre projet.
