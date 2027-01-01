#!/bin/bash
# Fabrique le firmware DATAPHYSIX du FM1 (un fichier .fwsc) sur un Mac. Il faut Docker Desktop et internet.
# Tout se passe dans une boite Linux jetable : rien n'est installe sur le Mac, tout reste dans ce dossier.
cd "$(dirname "$0")" || exit 1
ICI="$PWD"; LOG="$ICI/fabrication.log"; : > "$LOG"
fin() { echo; echo "$1"; echo; read -r -p "Appuie sur Entree pour fermer." _; exit "${2:-1}"; }

echo "Firmware DATAPHYSIX pour le FM1"; echo
# "source" normalement un dossier a cote de ce fichier (le zip distribue). Lance directement depuis le depot git
# (ce fichier est alors dans tools/mac/ du depot), "source" est le depot lui-meme, deux crans plus haut : on le
# monte a la place sans rien copier ni deplacer.
if [ -f source/tools/build.py ]; then
    SRC="$ICI/source"
elif [ -f "$ICI/../../tools/build.py" ]; then
    SRC=$(cd "$ICI/../.." && pwd)
else
    fin "Le dossier « source » manque a cote de ce fichier : decompresse le zip en entier, ou lance ce fichier depuis tools/mac/ dans le depot git."
fi
export PATH="$PATH:/usr/local/bin:/opt/homebrew/bin:/Applications/Docker.app/Contents/Resources/bin"
command -v docker >/dev/null 2>&1 || fin "Docker Desktop n'est pas installe (https://www.docker.com/products/docker-desktop)."
if ! docker info >/dev/null 2>&1; then
    echo "J'ouvre Docker..."; open -a Docker 2>/dev/null
    n=0; until docker info >/dev/null 2>&1; do n=$((n + 1)); [ $n -gt 90 ] && fin "Docker ne repond pas. Ouvre-le a la main, attends que la baleine soit immobile, puis relance."; sleep 2; done
fi
mkdir -p outils_jieli
echo "Le premier lancement telecharge les outils du fabricant de la puce : ca peut etre long."; echo
# Identite du paquet (tools/build.py --release X.Y => FM-1_9XY) : sans --release c'est toujours FM-1_900, comme le
# firmware OFFICIEL, et M-UPGRADE refuse de charger un fichier dont l'identite est deja celle installee sur le FM1.
# On la fait donc changer a chaque fabrication (nombre de commits du depot, modulo 100) pour que ce ne soit jamais
# ni 900 (l'officiel) ni la derniere identite qu'on vient d'installer.
N=$(cd "$SRC" && git rev-list --count HEAD 2>/dev/null); [ -n "$N" ] || N=1
N=$((N % 100)); [ "$N" -eq 0 ] && N=1
DPX_RELEASE=$(printf '%d.%d' $((N / 10)) $((N % 10)))
docker run --rm --platform linux/amd64 -e DPX_RELEASE="$DPX_RELEASE" -v "$ICI":/fm1 -v "$SRC":/fm1/source -w /fm1 python:3.12-slim-bookworm \
    bash /fm1/source/tools/mac/dans_docker.sh 2>&1 | tee -a "$LOG"
rc=${PIPESTATUS[0]}
[ "$rc" = 0 ] && [ -f DATAPHYSIX_FM1.fwsc ] || fin "ECHEC. Rien n'a ete envoye au FM1. Donne-moi le fichier fabrication.log (dans ce dossier)."
open -R DATAPHYSIX_FM1.fwsc 2>/dev/null
fin "C'EST FAIT : DATAPHYSIX_FM1.fwsc est dans ce dossier. Pour l'installer, le jour venu : lis LISEZMOI.txt, puis INSTALLER_SUR_LE_FM1.command." 0
