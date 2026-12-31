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
- **2026-12-22 : nom du morceau + BPM.** À la demande de l'auteur, après la découverte que le script
  `DATAPHYSIX_ROTO_CONTROL.js` (dépôt séparé `dataphysix`) n'envoyait jusque-là que la grille de pas et
  le BEND, aucun texte. Nouvelle version du script (20.224, `bridgeSongFeedback()`) envoie, sur le même
  canal 16 dédié, plage **CC80-97** (libre, vérifiée comme pour 108-124 en son temps) : CC80-95 un
  caractère ASCII par CC (nom court du morceau, complété d'espaces à 16 caractères), CC96/97 le BPM
  courant (poids fort/poids faible, base 128). Décodé ici dans `dpx_bridge_cc()` (`dpx_name_trim()`
  reconstruit la chaîne affichable à chaque caractère reçu, espaces de fin retirés) et affiché par
  `ui_draw.c` `draw_dpx_bridge()` sur la ligne de pied d'écran, devant « BEND ON/OFF CH n » existant
  (dégrade proprement vers l'ancien affichage bend/canal seul si le script est une version antérieure à
  20.224 ou juste après un changement de canal, `dpx.name` étant alors vide). Effacé par
  `dpx_bridge_clear()` comme le reste de l'état à chaque changement de canal (PRESET), pour ne jamais
  laisser le nom ou le tempo d'une autre instance en place. Test étendu `tests/dpx_bridge_test.c`
  (troncature des espaces de fin, nom qui utilise les 16 caractères, nom vide, caractère isolé reçu
  après coup, BPM avec et sans octet de poids fort, remise à zéro au changement de canal). **Non vu à
  l'écran** : aucune compilation WebAssembly ni affichage réel n'a tourné dans cette session (souci gcc
  de l'environnement, voir « Ce qui n'est PAS fait » plus bas). Vérifié autrement : largeur réelle du
  texte calculée hors-ligne (police `md_font`/`MD_F3`, `tools/gen_font.py`, déjà générée dans
  `build/sim/gen/felucca_font.h` d'une tentative précédente) — le format initial dépassait largement les
  240 px de l'écran (« LES CHIENS 118 BPM  BEND OFF  CH16 » faisait 270 px). Le nom est maintenant
  tronqué caractère par caractère selon la place réellement laissée par le BPM/BEND/canal
  (`dpx_bridge_footer_text()`, extraite de `draw_dpx_bridge()` pour être testable) ; une première version
  de ce calcul se trompait de 2×2 px dans l'addition des largeurs de sous-chaînes et laissait encore
  passer 246 px — corrigé, test dédié `tests/dpx_footer_width_test.c` (balayage noms 0 à 16 caractères ×
  BPM à 1/2/3 chiffres × BEND ON/OFF × canaux 9-16, pire cas mesuré 238 px sur 240). Ce test mesure la
  largeur avec `md_text_w()`, la même fonction que le firmware utilise pour dessiner : fiable tant que
  cette fonction et la police ne changent pas, mais le rendu pixel lui-même (polices, alignement) reste à
  confirmer une fois le simulateur WebAssembly ou le vrai FM-1 disponibles.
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

## Vu avec Nicolas le soir du 2026-12-15 : prévisualisation avant janvier

RemoteFM1 écarté (voir ci-dessus). À la place : le **simulateur web** du dépôt (`docs/SIMULATOR.md`,
`tools/build_sim.sh`), qui compile les sources réelles du firmware en WebAssembly et les fait tourner
dans un navigateur (écran 240×240, panneau de boutons cliquable, audio) - aucune réécriture, aucune
copie : c'est le même code que le vrai firmware, à jour à chaque reconstruction. Ne demande que Docker +
Emscripten (`emsdk`), pas la toolchain JieLi propriétaire : largement plus simple à monter chez lui.

Ajouté ce soir pour nourrir ce simulateur avec le MIDI réel de Logic, sans attendre le FM-1 :
- `tests/sim_core.c`, `sim_dpx_cc(cc, v)` : appelle `dpx_bridge_cc()` directement (le simulateur ne mime
  aucun MIDI USB/TRS/BLE, donc pas de message 0xB0 fabriqué : juste le décodeur qu'on veut tester).
  Exportée (`tools/build_sim.sh`, `_sim_dpx_cc`), relayée par `web/sim/engine.js` (`dpxCc`) et
  `web/sim/worklet.js` (message `'dpxcc'`).
- `web/sim/dpx_midi.js` (nouveau) : écoute un port Web MIDI (Chrome/Edge ; Safari et Firefox n'ont pas
  cette API), filtre le canal 16, transmet les CC 108-126 au worklet. Accroché dans `web/sim/app.js`.
  Workflow visé : Logic -> bus IAC du Mac -> ce port -> l'écran du simulateur, en direct, dans le
  navigateur. **Pas encore essayé contre Logic** (rien ici n'a tourné hors de ce dépôt).
- `tests/sim_dpx_test.c` (nouveau) : banc d'essai hôte (pas de Docker, juste `clang`/`cc` et
  `tools/build_sim.sh --host-only` une première fois pour générer `build/sim/gen/`) qui fait tourner le
  moteur complet du simulateur : tient GLO+SEQ 350 ms -> l'écran s'ouvre, MUTE et TOOLS ne s'ouvrent
  pas, l'image change ; envoie un CC108/CC109 -> le pas et le curseur bougent comme attendu ; relâche
  GLO -> l'écran se referme. **10/10 vérifications passent** (testé ce soir dans cette session, avec
  `clang`, pas `cc` : le `cc` de cette session est en fait `gcc`, qui échoue sur un en-tête système sans
  rapport avec ce dépôt - utiliser `clang` ou le vrai Mac de Nicolas, où `cc` est Clang par Xcode).

## Ce qui n'est PAS fait

- **Aucune compilation en WebAssembly réelle** : seul le binaire hôte (`sim_dpx_test`, plain C) a tourné
  ici ; la version `emcc` dans Docker (celle qui donne la vraie page web) n'a pas été construite dans
  cette session (Docker non disponible ici). Tout l'un ou l'autre suggère que ça devrait compiler pareil
  (le binaire hôte est les mêmes sources), mais ce n'est pas vérifié.
- **Aucun test contre un vrai port MIDI / Logic** : `dpx_midi.js` est écrit par lecture de la Web MIDI
  API, jamais lancé dans un navigateur ni branché à un bus IAC réel.
- **Aucune compilation complète du firmware réel (`.fwsc`)** : demande la toolchain JieLi + le SDK AC79
  (voir `BUILDING.md`), pas montée dans cette session - distincte du simulateur web ci-dessus.
- **Rien sur un vrai FM-1** : par prudence (le firmware de l'auteur prévient lui-même "vous l'installez
  à vos risques"), aucun flash n'a été tenté ni ne doit l'être avant une compilation complète réussie
  et une relecture du code par Nicolas.

## Prochaines étapes proposées

1. Chez Nicolas (Mac) : installer Docker Desktop + lancer `tools/build_sim.sh`, puis
   `cd build/sim && python3 -m http.server 8001` et ouvrir la page dans Chrome ou Edge - première vraie
   vérification visuelle de l'écran DATAPHYSIX, sans matériel.
2. Router le canal 16 de `DATAPHYSIX_ROTO_CONTROL.js` vers un bus IAC (Configuration audio-MIDI), le
   choisir comme port MIDI de la page (actuellement elle prend tous les ports disponibles) et vérifier
   que `dpx_midi.js` reçoit bien les CC et anime l'écran en direct.
3. En parallèle, pour la vraie machine : monter la toolchain JieLi + SDK AC79 et obtenir une
   compilation complète propre du `.fwsc`, pour que l'install soit prête dès réception en janvier 2027.

## 2026-12-25 : premier essai de bout en bout, et état

- **Simulateur compilé sans Docker** (`tools/build_sim.sh --zig`), dans la session de Claude. Les tests de la page
  passent sur ce wasm.
- **Chaîne complète vérifiée dans Chromium** avec un port MIDI simulé : les CC réellement produits par
  `DATAPHYSIX_ROTO_CONTROL.js` 20.239 en lecture (API Scripter simulée) passent par `dpx_midi.js`, le worklet et le
  décodeur, et l'écran montre notes, vélocité, gate, CC A/B/C, tonalité et boucle. Ce n'est toujours ni Logic, ni un
  vrai bus IAC, ni un FM-1.
- **Deux défauts trouvés et corrigés** : CC79 (type du pas édité) filtré par la page du simulateur ; sélecteurs
  CC127 / CC100 arrondis vers le bas (positions 2 à 4 d'un potard à 8 crans décalées d'une place).
- **`.fwsc` pas encore compilé** : les serveurs de JieLi (`pkgman.jieliapp.com`) et `gitee.com` sont refusés par le
  réseau de la session. À faire sur le Mac de l'auteur (`BUILDING.md`).
- **Reste à concevoir** : mode télécommande (touches vers des notes canal 1, potards et boutons vers des CC de
  DATAPHYSIX ; aujourd'hui les touches n'envoient aucun MIDI) et l'écran inspiré de l'ARP 1601.

## 2026-12-25 (suite) : télécommande

`firmware/src/dpx_remote.c`, actif seulement quand l'écran DATAPHYSIX est ouvert. Commandes validées par l'auteur.

| FM-1 | DATAPHYSIX | MIDI |
| --- | --- | --- |
| Touches, OCT- / OCT+ | transposition (C4 = zéro) | notes, canal 1 |
| KNOB 1 | ROOT | canal 12 CC107 |
| KNOB 2, 3, 4 | STYLE, BASSE, DENSITÉ | CC104, 105, 106 (DM) ; CC33, 34, 35 (NW) |
| FX | GEN | CC112 (DM) ; CC28 (NW) |
| SEL | GEN BASSE | CC113 (DM) ; CC29 (NW) |
| ENV (allumé = actif) | HOLD | CC114 |
| LFO, EDIT | RESET, UNDO | CC115, CC116 |
| ARP (allumé = NW) | choix de la machine DM / NW | rien |

- Tests : `tests/dpx_remote_test.c` (dans le firmware complet, sur ordinateur). Essai Chromium : les messages sortis de
  la page, rejoués dans le script 20.239 (API Scripter simulée), donnent les bonnes fonctions. Rien sur un vrai FM-1.
- Simulateur : second menu « OUT » en haut à droite. Il faut un bus IAC différent de celui de l'écran, sinon ce que
  Logic envoie sur le canal 16 lui reviendrait ; la page refuse le même bus.
- Limite : le script ne renvoie que la root. STYLE, BASSE, DENSITÉ et HOLD partent des valeurs par défaut du script et
  peuvent différer du Roto si celui-ci a bougé entre-temps. À régler plus tard en faisant renvoyer ces valeurs.

## 2026-12-26 : page GLIDE redessinée, nouvelle page BEND

- `ui_draw.c` : sur la page GLIDE, les pas GLIDE/TIE affichaient le mot « GLD » / « TIE » dans une case
  pleine identique à une case NOTE ordinaire -- illisible d'un coup d'oeil (retour de l'auteur, les trois
  se confondaient). Remplacé par des glyphes : GLIDE dessine une rampe diagonale montante dans la case
  (`cv_line`, deux traits collés pour l'épaisseur sur ce LCD), TIE une barre horizontale au milieu ; NOTE
  reste une case pleine sans glyphe, comme avant. `dpx_cell_text()` ne génère plus de texte pour la page
  GLIDE (le texte restait prêt mais n'est plus dessiné, voir `draw_dpx_bridge`).
- Nouvelle page **`DPX_PG_BEND`**, ajoutée en dernière position (après CC C) pour ne décaler aucune page
  existante : au lieu de la grille de 32 cases, une courbe qui défile (`draw_dpx_bend`), tracée à partir
  d'un historique glissant de `dpx.bend_val` (`dpx_bridge.c`, `DPX_BEND_HIST` = 60 échantillons, un par
  paquet CC116 reçu -- le script republie CC116 en continu pendant que BEND tourne, `bendTick`). Le plus
  ancien échantillon est à gauche, le plus récent à droite (lecture façon oscilloscope). Ligne zéro au
  milieu = pas de bend. Demande de l'auteur : avoir un retour visuel ludique de ce que fait le BEND,
  jusque-là seulement un « BEND ON/OFF » textuel en pied d'écran (qui reste, inchangé, sur les autres
  pages).
- `tests/dpx_bridge_test.c` mis à jour : deux tests dépendaient du nombre de pages (8 avant, 9
  maintenant) en dur ; généralisés sur `DPX_PG_COUNT` pour ne plus casser à la prochaine page ajoutée.
  `tests/sim_dpx_test.c` (écran complet, framebuffer) n'a pas pu être rejoué dans cet environnement
  (toolchain Linux incompatible avec `tools/build_sim.sh`, voir le reste de ce document) : à relancer par
  l'auteur sur sa machine avant de considérer ces deux écrans vérifiés en conditions réelles.

## 2026-12-26 (suite) : rendu "fader" sur les pages VELO/GATE/CC A/B/C, inspiré de l'ARP 1601 / AP16

L'auteur a partagé une photo du module Cherry Audio AP16 Sequencer (recréation de l'ARP 1601) en demandant si on
pouvait s'en inspirer visuellement. L'écran DATAPHYSIX ne peut pas reproduire la glissière physique, mais le
principe se transpose : les pages à barre (VELO, GATE, CC A/B/C) dessinaient un simple remplissage qui grossit
depuis le bas de la case -- à peine visible pour une valeur basse. Remplacé par un rail pointillé permanent
(`cv_dither`, toute la hauteur de la case) plus un curseur plein centré sur sa position (`cy`), comme une vraie
glissière : la position se lit même près de 0, et ça ressemble davantage à un fader qu'à un simple VU-mètre.

## 2026-12-30 : page BEND, machine PLAYER, écran allégé (script 20.247)

- `firmware/src/ui_dpx.c` (nouveau) : en-tête, page BEND, choix de ce qui est repeint. `dpx_bridge.c` : CC50 à 63.
  `dpx_remote.c` : machine PLAYER (canal 16 CC111, 113, 114 ; canal 12 CC47, 54, 55) et commandes du BEND (canal 7).
- Testé : 4 suites sur ordinateur (contrôle mémoire compris), page du simulateur dans un vrai Chrome alimentée par le flux
  produit par le script. Rien sur un vrai FM-1 ; `.fwsc` toujours pas compilé.
- `build/` est suivi par git : ne pas le committer, le lanceur de l'auteur le reconstruit et `git pull` refuserait.
