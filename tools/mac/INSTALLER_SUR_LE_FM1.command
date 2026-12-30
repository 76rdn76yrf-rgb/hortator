#!/bin/bash
# Ouvre l'installateur (page locale) avec le firmware fabrique par FABRIQUER_FIRMWARE.command. Lis LISEZMOI.txt avant.
cd "$(dirname "$0")" || exit 1
PORT=8003
if [ ! -f DATAPHYSIX_FM1.fwsc ] || [ ! -f source/build/site/webapp/installer/index.html ]; then
    echo "Le firmware n'est pas encore fabrique : lance d'abord FABRIQUER_FIRMWARE.command."; read -r -p "Entree pour fermer." _; exit 1
fi
( cd source/build/site && exec python3 -m http.server $PORT --bind 127.0.0.1 >/dev/null 2>&1 ) &
PID=$!
trap 'kill $PID 2>/dev/null' EXIT
sleep 1
URL="http://localhost:$PORT/webapp/installer/"
open -a "Google Chrome" "$URL" || echo "Ouvre cette adresse dans Chrome : $URL"
echo "Installateur ouvert : $URL"
echo "Garde cette fenetre ouverte et le cable branche jusqu'a ce que la page dise que c'est fini."
wait $PID
