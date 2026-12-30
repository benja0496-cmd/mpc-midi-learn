# MIDI Learn for the MPC Live III (beta)

> **This is a beta.** It works for its author but is still being tested: expect bugs and changes. Save your project first, and try it at home before a gig. [Tell me what you find](../../issues).

**Learn while the music plays, find your learns again each time you load the plugin, and see at a glance which controller does what.**

By **ABRACADABJA**. In English and French, with a button on the page. [Version française plus bas](#en-français).

![The list of learns](images/list.png)

*Pictures made on a computer with the real module.*

## Why use it

- **The sound does not cut out while you learn.** Map your controls in the middle of a jam.
- **Your learns come back with the plugin.** They are kept per controller and per type of plugin, not per track or per project. Remove a plugin, load it again later, on another track or in another project: the learns you made for it are active again.
- **Fast.** Press LEARN, move a knob, touch a parameter, move the next knob. No need to come back to the page: a LEARN banner stays on the MPC's screen and tells you what is linked.
- **Clear.** One card per controller, plus **ALL** to see everything together.
- **Duplicates in view.** Tap "2 controls" to see every control on the same parameter, and delete one or not.
- **Detects the control type.** Button, pot or encoder; encoders are set to relative.
- **A web page for your computer.** Keep the list open on the PC while you learn, and leave the MPC's screen to your plugins. See [below](#web-page-for-the-computer).
- **Always running.** It starts with the MPC. No plugin needs to be on a track.

| Duplicates | LEARN banner |
| --- | --- |
| ![Duplicates window](images/duplicates.png) | ![LEARN banner](images/banner.png) |

## What it cannot do

**It drives external (VST) plugins only.** For everything else, use the MPC's own MIDI Learn, which still works next to this one:

- track mutes, pad mutes, volumes and the other functions of the MPC;
- Akai's own plugins.

Learns made in the MPC are read from the saved project and shown in the list, marked **MPC** in red, but they are deleted in the MPC's own page. The project file is never changed. Two copies of the same plugin share their settings: the last one shown on screen is driven.

## Requirements

- An **MPC Live III** with MPC OS 3.11. The installer and the module refuse other machines.
- **Addin Restore**, from [Open MPC](https://open-mpc.github.io), and SSH access as root.
- Enhancements turned on in the MPC's Preferences, to see the launcher and the plugin.
- Optional, for a shortcut on a button: [MPC Remap Control](https://github.com/benja0496-cmd/mpc-remap-control).

## Install

1. Download [MIDI-Learn-0.10.1-MPC-Live-III.zip](https://github.com/benja0496-cmd/mpc-midi-learn/raw/main/download/MIDI-Learn-0.10.1-MPC-Live-III.zip) and unzip it.
2. With no music playing, send the folder to the MPC and run the installer (use your MPC's address):

```
scp -O -r MIDI-Learn-0.10.1 root@MPC_ADDRESS:/data/
ssh root@MPC_ADDRESS sh /data/MIDI-Learn-0.10.1/installer.sh
```

3. Save your project, then turn the MPC off and on again.

To update, do the same: your learns are kept.

## Open the page

**With the launcher:** tap the **MIDI Learn** icon in MENU. If music is playing, you may hear a slight crackle when it opens, because the MPC starts a launcher.

**To avoid this crackle, open it with a button of the MPC.** There are two ways, both with [MPC Remap Control](https://github.com/benja0496-cmd/mpc-remap-control):

1. **Locate opens the page (the simplest).** Put the function **MIDI Learn** on **Locate**. On the Live III it is already there by default, on the **double press**. The page opens directly, with no crackle, and the same gesture closes it.
2. **The plugin on a track.** Load the **MIDI Learn** plugin on a track you do not use, for example track 33. In MPC Remap Control, give **Track 33 > Plugin** to a button: it takes you straight to it.

**And the MPC's own MIDI Learn?** The MIDI Learn function of MPC Remap Control now opens this page. To get the original on a button, make a **macro** in MPC Remap Control with only **MIDI Learn** in it, and give that macro to the button.

## Web page for the computer

![The web page](images/web.png)

It is off by default. To turn it on, open MIDI Learn on the MPC and tap **WEB** at the top: the address appears next to it, for example `192.168.1.20:8377`. Type it in the browser of a computer, tablet or phone on the same network.

You see the whole list with a search, start LEARN with the button or the **L** key, see the duplicates, delete a learn or change its mode. You still move the control and touch the parameter on the MPC.

**There is no password:** while it is on, anyone on your network can open it. Turn it off with the same **WEB** button before a gig. Your choice is kept after a restart.

If the address does not open, run `ssh -L 8377:localhost:8377 root@MPC_ADDRESS`, keep that window open and go to `http://localhost:8377`.

## Status

Used by its author on one MPC Live III with MPC OS 3.11, up to version 0.9. Version 0.10 adds the web page, tested in a browser with a simulated MPC. Version 0.10.1 corrects the controller shown for the MPC's own learns: the last one you move is right. Reports are welcome: open an [issue](../../issues).

**Use it at your own risk.** It loads a library into the MPC program and draws over its screen, which Akai does not support: an MPC OS update can break it. After three failed starts in a row, the module switches itself off. It is not made or supported by Akai / inMusic.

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

**Faites vos learns pendant que la musique joue, retrouvez-les à chaque chargement du plugin, et voyez d'un coup d'œil quel contrôleur fait quoi.**

### Les avantages

- **Le son ne coupe pas pendant un learn.** Vous assignez vos commandes en plein jam.
- **Vos learns reviennent avec le plugin.** Ils sont gardés par contrôleur et par type de plugin, pas par piste ni par projet. Supprimez un plugin, rechargez-le plus tard, sur une autre piste ou dans un autre projet : les learns déjà faits pour lui sont de nouveau actifs.
- **Rapide.** LEARN, bougez un bouton, touchez un paramètre, passez au bouton suivant, sans revenir à la page. Un bandeau LEARN reste à l'écran et dit ce qui est relié.
- **Clair.** Une carte par contrôleur, et **ALL** pour tout voir ensemble.
- **Les doublons se voient.** Touchez « 2 commandes » pour voir toutes les commandes du même paramètre, et en supprimer une ou non.
- **Type de commande reconnu.** Bouton, potentiomètre ou encodeur (en relatif).
- **Une page web pour le PC.** Gardez la liste ouverte sur le PC pendant vos learns : l'écran de la MPC reste libre pour vos plugins.
- **Toujours actif.** Il démarre avec la MPC, sans plugin sur une piste.

### Les limites

**Il pilote seulement les plugins externes (VST).** Pour le reste, passez par le MIDI Learn normal de la MPC, qui continue de marcher à côté :

- les mutes de pistes et de pads, les volumes et les autres fonctions de la MPC ;
- les plugins d'Akai.

Les learns faits dans la MPC sont lus dans le projet enregistré et affichés dans la liste, marqués **MPC** en rouge, mais ils se suppriment dans la page de la MPC. Le projet n'est jamais modifié. Deux exemplaires du même plugin partagent leurs réglages : le dernier affiché à l'écran est piloté.

### Installation

Il faut une **MPC Live III** en MPC OS 3.11, **Addin Restore** (Open MPC), l'accès SSH en root et les Enhancements activés.

Téléchargez [le zip](https://github.com/benja0496-cmd/mpc-midi-learn/raw/main/download/MIDI-Learn-0.10.1-MPC-Live-III.zip), décompressez-le, puis, sans musique en cours, lancez les deux commandes de la partie [Install](#install). Enregistrez votre projet, éteignez et rallumez la MPC. Pour une mise à jour, faites pareil : vos learns sont gardés.

### Ouvrir la page

**Avec le launcher :** touchez l'icône **MIDI Learn** dans MENU. Si la musique joue, on peut entendre un léger craquement à l'ouverture, car la MPC démarre un launcher.

**Pour éviter ce craquement, ouvrez-la avec un bouton de la MPC.** Il y a deux façons, toutes les deux avec [MPC Remap Control](https://github.com/benja0496-cmd/mpc-remap-control) :

1. **Locate ouvre la page (le plus simple).** Mettez la fonction **MIDI Learn** sur **Locate**. Sur la Live III, elle y est déjà au départ, sur le **double appui**. La page s'ouvre directement, sans craquement, et le même geste la referme.
2. **Le plugin sur une piste.** Chargez le plugin **MIDI Learn** sur une piste que vous n'utilisez pas, par exemple la 33. Dans MPC Remap Control, donnez **Piste 33 > Plugin** à un bouton : il vous y amène directement.

**Et le vrai MIDI Learn de la MPC ?** La fonction MIDI Learn de MPC Remap Control ouvre maintenant cette page. Pour garder l'original sur un bouton, faites une **macro** dans MPC Remap Control qui contient seulement **MIDI Learn**, et donnez cette macro au bouton.

### La page web pour le PC

Elle est éteinte au départ. Pour l'allumer, ouvrez MIDI Learn sur la MPC et touchez **WEB** en haut : l'adresse s'affiche à côté, par exemple `192.168.1.20:8377`. Tapez-la dans le navigateur d'un PC, d'une tablette ou d'un téléphone sur le même réseau.

Vous y voyez toute la liste avec une recherche, vous lancez LEARN avec le bouton ou la touche **L**, vous voyez les doublons, vous supprimez un learn ou changez son mode. La commande se bouge et le paramètre se touche toujours sur la MPC.

**Il n'y a pas de mot de passe :** quand elle est allumée, toute personne sur votre réseau peut l'ouvrir. Éteignez-la avec le même bouton **WEB** avant une soirée. Votre choix est gardé après un redémarrage.

Si l'adresse ne s'ouvre pas, lancez `ssh -L 8377:localhost:8377 root@ADRESSE_MPC`, laissez cette fenêtre ouverte et allez sur `http://localhost:8377`.

### À vos risques

Le module se charge dans le programme de la MPC et dessine par-dessus son écran, ce qu'Akai ne prévoit pas : une mise à jour peut le casser.
