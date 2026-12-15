# DATAPHYSIX bridge sur M-VAVE FM-1 (projet neuf, démarré le 2026-12-15)

Objectif de Nicolas : voir, sur l'appli iOS **RemoteFM1** (qui fait tourner un vrai firmware FM-1, en
virtuel ou en miroir d'un FM-1 réel), le même retour visuel que celui déjà livré sur le pont iPhone du
projet DATAPHYSIX ROTO CONTROL (dépôt séparé : `dataphysix`, fichier `src/DATAPHYSIX_ROTO_CONTROL.js`,
canal 16, table `BRIDGE_CC`) : pas en cours, hauteur, glide/tie, vélocité, CC A/B/C, gate, BEND.

RemoteFM1 n'est pas un contrôleur générique (pas d'URL, pas de WebSocket) : il exécute le firmware
communautaire lui-même. Donc "afficher notre retour dans RemoteFM1" veut dire : écrire un écran dans
un vrai firmware FM-1 qui lit nos CC MIDI sur le canal 16.

## Base choisie

Fork de **DeadActive/hortator** (`https://github.com/DeadActive/hortator`, GPL-3.0, construit sur
Felucca de Leo Kuroshita). Choisi parce qu'il a déjà un séquenceur à grille de pas et un écran, et un
simulateur web (`docs/SIMULATOR.md`) pour itérer sans matériel. Remote `upstream` pointe vers le dépôt
d'origine (lecture seule depuis cette session).

## Ce qui est fait (host-testé uniquement, rien sur un vrai FM-1)

- `firmware/src/dpx_bridge.c` : décode les CC du canal 16 (`ch==15`) exactement comme la table
  `BRIDGE_CC` du script Logic (CC108-126 : pas joué, hauteur, glide, tie, vélocité, CC A/B/C, gate,
  BEND, plus le paquet d'édition indépendant de la lecture CC119-126) dans une petite structure d'état
  `dpx_bridge_t`. Ne touche à rien d'autre : pas de son, pas de séquenceur, pur miroir d'affichage.
- Branché dans `firmware/src/seq.c`, fonction `midi_block()` : un CC canal 16 passe maintenant par
  `dpx_bridge_cc()` avant le circuit générique MIDI LEARN (qui autrement aurait avalé tous les CC,
  peu importe le canal).
- `tests/dpx_bridge_test.c` : test hôte (compile avec `cc` tout seul, pas de toolchain JieLi), rejoue
  les paquets PLAY/EDIT/BEND exactement comme le script Logic les envoie et vérifie l'état décodé.
  `cc -O1 -Wall -o build/host/dpx_bridge_test tests/dpx_bridge_test.c && ./build/host/dpx_bridge_test`.

## Ce qui n'est PAS fait

- **Aucun écran** : `dpx_bridge_t` existe mais rien ne la dessine. Le rendu de l'écran est fait par des
  fonctions `draw_*` (`firmware/src/ui_draw.c`) appelées en cascade selon l'état de `ui.*` (voir
  `ui_draw.c` autour de la ligne 3030 : popup, NAME, PRESETS, `ui.mute` (GLO tenu), `ui.tools` (SEQ
  tenu), sinon l'écran HOME). Ajouter un nouvel écran veut dire : choisir comment on y entre (bouton
  tenu neuf ? entrée de menu ? pas encore décidé, voir ci-dessous), ajouter un `draw_bridge()` dans ce
  fichier, et le câbler dans cette cascade.
- **Convention visuelle** : écran du FM-1 **monochrome** (5 gris + blanc, `firmware/src/gfx.c`), donc
  pas de rouge/noir comme sur l'iPhone. Décidé avec Nicolas (2026-12-15) : case pleine (blanche) =
  actif, vide (noire) = inactif, comme sur l'iPhone mais sans la couleur.
- **Aucune compilation complète du firmware** : le test ci-dessus ne compile que `dpx_bridge.c` isolé.
  La compilation réelle de `felucca.bin` demande la toolchain JieLi + le SDK AC79 (voir
  `BUILDING.md`), pas montée dans cette session. Donc : la syntaxe C est vérifiée dans son contexte
  isolé, **pas encore dans `seq.c` tel qu'il compile vraiment avec tout le reste du firmware**.
- **Entrée dans l'écran** : les combinaisons de boutons tenus existantes (GLO -> MUTE, SEQ -> TOOLS,
  SAVE -> cue, REC -> FILL) sont des machines à états avec des durées de maintien précises
  (`firmware/src/ui_input.c`) ; pas de combinaison libre identifiée sans risque de collision. À
  trancher avec Nicolas avant d'écrire quoi que ce soit côté bouton.
- **Rien sur un vrai FM-1** : par prudence (le firmware de l'auteur prévient lui-même "vous l'installez
  à vos risques"), aucun flash n'a été tenté ni ne doit l'être avant une compilation complète réussie
  et une relecture du code par Nicolas.

## Prochaines étapes proposées

1. Monter la toolchain JieLi + SDK AC79 (ou demander à Nicolas s'il l'a déjà, vu qu'il connaît bien
   l'embarqué côté Scripter) et obtenir une compilation complète propre avec `dpx_bridge.c` inclus.
2. Décider le geste d'entrée dans l'écran bridge (bouton dédié tenu, ou entrée de menu).
3. Écrire `draw_bridge()` dans `ui_draw.c` : grille 16/32 pas, case pleine/vide, curseur en vidéo
   inversée (le pendant monochrome du cadre blanc de la page iPhone).
4. Tester dans le simulateur web (`tools/build_sim.sh`) pour le rendu — attention : le simulateur ne
   simule PAS le MIDI USB/TRS (`docs/SIMULATOR.md`), donc il faudra un moyen de simuler l'arrivée des
   CC bridge dans le simulateur (piste à étudier) pour voir l'écran réagir sans matériel.
