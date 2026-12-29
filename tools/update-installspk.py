#!/usr/bin/env python3
"""Patch the local NUC 'installspk' helper to poll daemon and HTTP readiness."""
from pathlib import Path
import os
import shutil
import sys

if len(sys.argv) != 2:
    raise SystemExit("Aufruf: python3 tools/update-installspk.py /pfad/zu/installspk")

path = Path(sys.argv[1]).resolve()
source = path.read_text(encoding="utf-8")
start_marker = "echo 'Warte 15 Sekunden auf den SMI-Server-Start ...'"
end_marker = "echo 'Fertig.'"
if source.count(start_marker) != 1 or source.count(end_marker) != 1:
    raise SystemExit("Erwarteter Installationsskript-Abschnitt nicht gefunden; nichts geändert.")
start = source.index(start_marker)
end = source.index(end_marker, start) + len(end_marker)
replacement = r"""echo 'Warte auf SMI-Server und HTTP-Status (max. 50 Sekunden; ein Punkt je 2 Sekunden) ...'
wait_start=$SECONDS
deadline=$((wait_start + 50))
daemon_ready=0
http_ready=0
printf 'Fortschritt: '
while :; do
    # Verhindert eine falsche Erfolgsmeldung, wenn ein anderer HTTP-Dienst antwortet.
    if run_ssh 'pidof smi-server >/dev/null 2>&1'; then
        daemon_ready=1
        if curl -fsS --connect-timeout 2 --max-time 3 \
              'http://192.168.1.211:8088/SmiStatus' 2>/dev/null \
              | grep -q '"positions":\\['; then
            http_ready=1
            break
        fi
    else
        daemon_ready=0
    fi

    (( SECONDS >= deadline )) && break
    sleep 2
    printf '.'
done
elapsed=$((SECONDS - wait_start))
printf '\nWartezeit: %d Sekunden.\n' "$elapsed"

echo 'Installierte Version und Paketstatus:'
run_ssh "if [ -f /var/packages/smi-server/INFO ]; then grep '^version=' /var/packages/smi-server/INFO || true; fi"

if (( daemon_ready && http_ready )); then
    echo 'SMI-Server läuft; Webserver auf Port 8088 bereit.'
elif (( daemon_ready )); then
    echo 'WARNUNG: SMI-Server läuft, aber HTTP-Status auf Port 8088 nicht erreichbar.'
    echo 'SWB-/SMI-Steuerung kann dennoch funktionieren; Webserver-Start separat prüfen.'
else
    echo 'FEHLER: SMI-Server-Prozess nach Wartezeit nicht nachweisbar.' >&2
    exit 1
fi

echo 'Fertig.'"""
# Fix the grep pattern so it matches a literal JSON '[' in the output.
replacement = replacement.replace('grep -q \'"positions":\\[\'', 'grep -Fq \'"positions":[\'')
updated = source[:start] + replacement + source[end:]
backup = path.with_name(path.name + ".bak-before-status-wait")
if backup.exists():
    raise SystemExit(f"Sicherung existiert schon: {backup}; nichts geändert.")
shutil.copy2(path, backup)
temp = path.with_name(path.name + ".new")
try:
    temp.write_text(updated, encoding="utf-8")
    shutil.copymode(path, temp)
    os.replace(temp, path)
except Exception:
    if temp.exists():
        temp.unlink()
    raise
print(f"Aktualisiert: {path}")
print(f"Sicherung:   {backup}")
print("Prüfung: bash -n " + str(path))
