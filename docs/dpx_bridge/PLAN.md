# DATAPHYSIX bridge sur M-VAVE FM-1 (projet neuf, démarré le 2026-12-15)

Objectif de Nicolas, révisé le 2026-12-15 : un vrai écran du firmware FM-1 (pas un retour vers le
Roto-Control, abandonné pour ce canal), qui affichera le même retour visuel que celui déjà livré sur
le pont iPhone du projet DATAPHYSIX ROTO CONTROL (dépôt séparé : `dataphysix`, fichier
`src/DATAPHYSIX_ROTO_CONTROL.js`, canal 16, table `BRIDGE_CC`) : pas en cours, hauteur, glide/tie,
vélocité, CC A/B/C, gate, BEND. Il s'importera simplement quand Nicolas recevra son FM-1 (prévu
janvier 2027) ; aucun test sur l'appli RemoteFM1 (iOS ou Mac) n'est prévu avant ça, voir ci-dessous.

Abandonné / mis de côté le 2026-12-15 après vérification : RemoteFM1 (développeur Quixotic7, iOS/Mac/
web) ne charge pas un dépôt GitHub ni un fichier local quelconque. C'est un lecteur qui exécute des
firmwares `.rfm1` déjà publiés dans son catalogue communautaire ("The Firmware Hub") ; "View source on
GitHub" n'est qu'un lien de sortie vers le dépôt du firmware déjà choisi. Produire un `.rfm1` suppose
un firmware basé sur `fm1-base`/`FM1VST` (voir le skill `add-remotefm1` de Quixotic7) : notre fork
(Hortator, basé sur Felucca) n'est pas construit là-dessus et n'a aucune commande `.rfm1` (vérifié :
aucune occurrence de `rfm1`/`fm1-base`/`fm1vst` dans tout le dépôt). Porter le moteur vers ce format
serait un chantier à part, plus gros que celui du vrai firmware ; pas engagé pour l'instant. La version
Mac de RemoteFM1 fonctionne pareil (même catalogue), donc elle ne débloque rien de plus que l'iOS pour
charger notre fork : elle sert seulement, plus tard, à lire les firmwares déjà catalogués.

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

- `firmware/src/ui_input.c`, `dpx_bridge_input()` : geste d'entrée choisi avec Nicolas (2026-12-15) :
  GLO + SEQ tenus ensemble, 300 ms (`DPX_HOLD_MS`, plus court que les 400 ms de GLO_HOLD_MS/TL_HOLD_MS
  pour gagner la course et empêcher MUTE/TOOLS de s'ouvrir aussi). `glo_dead()` et `tools_dead()`
  listent maintenant `ui.dpx_bridge`, par le même mécanisme d'exclusion mutuelle qui existait déjà entre
  MUTE et TOOLS. Inerte si un autre écran/dialogue est déjà ouvert quand le geste commence.
- `firmware/src/ui_draw.c`, `draw_dpx_bridge()` : écran câblé dans la cascade `ui_draw()` au même
  niveau que `ui.mute`/`ui.tools`. 32 pas, 8 colonnes x 4 lignes, case pleine (`C_INK`) = pas actif
  (`dpx.steps[i].type != 0`), vide (`C_BG`) = inactif ; le pas en cours de lecture (`dpx.cur_step`) est
  la même case en vidéo inversée (le pendant monochrome du cadre blanc de la page iPhone). Ligne BEND
  ON/OFF en pied d'écran. Redessine tout à chaque appel (pas de suivi de dommage comme le reste de
  l'UI) : choix volontaire pour une première version, à revoir si trop lent une fois mesurable sur le
  vrai matériel.

## Ce qui n'est PAS fait

- **Aucune compilation complète du firmware** : tout ce qui précède est écrit par lecture attentive du
  code existant (mêmes conventions que `glo_input`/`tools_input`/`draw_mute`/`draw_tools`), jamais
  compilé dans `felucca.c` tel qu'il compile vraiment avec tout le reste. La compilation réelle demande
  la toolchain JieLi + le SDK AC79 (voir `BUILDING.md`), pas montée dans cette session.
- **Aucun test hôte pour le geste bouton ni pour l'écran** : `tests/dpx_bridge_test.c` ne couvre que le
  décodage CC (`dpx_bridge_cc()`), pas `dpx_bridge_input()` ni `draw_dpx_bridge()`, qui dépendent de
  `panel.btn`/`fm1_in.buttons`/`lcd_fill` : pas de harnais hôte pour ça dans ce dépôt pour l'instant.
- **Rien sur un vrai FM-1** : par prudence (le firmware de l'auteur prévient lui-même "vous l'installez
  à vos risques"), aucun flash n'a été tenté ni ne doit l'être avant une compilation complète réussie
  et une relecture du code par Nicolas.

## Prochaines étapes proposées

1. Monter la toolchain JieLi + SDK AC79 (ou demander à Nicolas s'il l'a déjà, vu qu'il connaît bien
   l'embarqué côté Scripter) et obtenir une compilation complète propre avec `dpx_bridge.c` inclus.
2. Une fois que ça compile : relecture par Nicolas, puis `.fwsc` prêt à installer dès réception du FM-1
   en janvier 2027 (`fm1_install.py` ou le web installer, comme pour tout firmware de ce dépôt).
3. Si on veut un retour visuel avant janvier, il faudrait un vrai portage vers `fm1-base`/`FM1VST` pour
   produire un `.rfm1` testable dans RemoteFM1 (iOS ou Mac) : chantier distinct, pas commencé, pas
   demandé pour l'instant.
