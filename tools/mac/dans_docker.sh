#!/bin/bash
# Appele par FABRIQUER_FIRMWARE.command, dans un conteneur linux/amd64 (python:3.12-slim-bookworm) ; /fm1 = le dossier du Mac.
set -euo pipefail
FM1=${FM1:-/fm1}; O=$FM1/outils_jieli; SRC=$FM1/source
dire() { echo; echo "== $*"; }
stop() { echo; echo "ARRET : $*"; exit 1; }
rm -f "$FM1/DATAPHYSIX_FM1.fwsc"
mkdir -p "$O"

dire "1/5 Preparation"
if ! command -v curl >/dev/null || ! command -v xz >/dev/null || ! command -v git >/dev/null; then
    { apt-get update -qq && apt-get install -y -qq curl xz-utils git ca-certificates; } >/dev/null 2>&1 || stop "les outils Debian ne s'installent pas (internet ?)"
fi
python3 -c 'import PIL' 2>/dev/null || pip install -q --root-user-action=ignore Pillow || stop "Pillow ne s'installe pas (internet ?)"

dire "2/5 Compilateur JieLi (telecharge une seule fois)"
if [ ! -x "$O/toolchain/pi32v2/bin/clang" ]; then
    curl -fL --retry 5 --retry-delay 3 -C - -o "$O/toolchain.tar.xz" https://pkgman.jieliapp.com/s/linux-toolchain ||
        stop "le serveur de JieLi ne repond pas : relance, le telechargement reprend ou il en etait"
    xz -t "$O/toolchain.tar.xz" 2>/dev/null || { rm -f "$O/toolchain.tar.xz"; stop "archive du compilateur incomplete, effacee : relance"; }
    tar -xJf "$O/toolchain.tar.xz" -C "$O"
    d=$(cd "$O" && ls -d jieli-linux-toolchains-* 2>/dev/null | sort | tail -1)
    [ -n "$d" ] || stop "l'archive du compilateur n'a pas la forme attendue : $(ls "$O" | tr '\n' ' ')"
    ln -sfn "$d" "$O/toolchain"; rm -f "$O/toolchain.tar.xz"
fi
"$O/toolchain/pi32v2/bin/clang" --version | head -1 || stop "le compilateur ne demarre pas"

dire "3/5 Trois fichiers du SDK JieLi"
TAG=AC79NN_SDK_V1.2.1_2023-12-13; T=$O/sdk/cpu/wl82/tools; mkdir -p "$T/cfg"
bon() { [ -f "$T/$1" ] && [ "$(sha256sum "$T/$1" | cut -d' ' -f1)" = "$2" ]; }
tout_bon() {
    bon uboot.boot 4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4 &&
        bon cfg_tool.bin 276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b &&
        bon cfg/eq_cfg_hw.bin 41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d
}
if ! tout_bon; then
    for f in uboot.boot cfg_tool.bin cfg/eq_cfg_hw.bin; do
        curl -fsL --retry 3 -m 120 -o "$T/$f" "https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK/raw/$TAG/cpu/wl82/tools/$f" || true
    done
fi
if ! tout_bon; then
    echo "(pas en direct : je prends le SDK entier, c'est plus long)"
    rm -rf "$O/sdk_git"
    GIT_TERMINAL_PROMPT=0 git -c advice.detachedHead=false clone -q --depth 1 --branch "$TAG" https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git "$O/sdk_git" ||
        stop "gitee.com ne repond pas : relance plus tard"
    cp "$O/sdk_git/cpu/wl82/tools/uboot.boot" "$O/sdk_git/cpu/wl82/tools/cfg_tool.bin" "$T/"
    cp "$O/sdk_git/cpu/wl82/tools/cfg/eq_cfg_hw.bin" "$T/cfg/"
    rm -rf "$O/sdk_git"
fi
tout_bon || stop "les fichiers du SDK ne sont pas ceux attendus (somme de controle differente)"
echo "sommes de controle justes"

dire "4/5 Fabrication"
cd "$SRC"
export JIELI_TOOLCHAIN=$O/toolchain AC79_SDK=$O/sdk JIELI_DOCKER=0 DRUM_PACKAGE=1 PYTHONDONTWRITEBYTECODE=1
# --release X.Y (identite FM-1_9XY, pour que M-UPGRADE accepte : voir FABRIQUER_FIRMWARE.command) change aussi le nom
# du paquet, felucca-X.Y-UNTESTED.fwsc au lieu de felucca-UNTESTED.fwsc
PKG="build/felucca-UNTESTED.fwsc"; [ -n "${DPX_RELEASE:-}" ] && PKG="build/felucca-$DPX_RELEASE-UNTESTED.fwsc"
rm -f "$PKG"
python3 tools/build.py ${DPX_RELEASE:+--release "$DPX_RELEASE"} ||
    stop "la fabrication s'est arretee sur une verification (ci-dessus). Aucun fichier n'est sorti."

dire "5/5 Resultat"
[ -s "$PKG" ] || stop "pas de fichier .fwsc ($PKG)"
cp "$PKG" "$FM1/DATAPHYSIX_FM1.fwsc"
( cd "$FM1" && ls -l DATAPHYSIX_FM1.fwsc | awk '{print $5 " octets"}' && sha256sum DATAPHYSIX_FM1.fwsc )
