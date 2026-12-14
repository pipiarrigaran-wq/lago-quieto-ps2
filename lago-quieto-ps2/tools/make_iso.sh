#!/bin/bash
# Arma LagoQuieto.iso (DVD de PS2 con SYSTEM.CNF) a partir del ELF compilado.
# Uso: tools/make_iso.sh [LAGOQUIETO.ELF] [LagoQuieto.iso]
set -e
ELF=${1:-LAGOQUIETO.ELF}
OUT=${2:-LagoQuieto.iso}
TMP=$(mktemp -d)
cp "$ELF" "$TMP/SLUS_201.42"
printf 'BOOT2 = cdrom0:\\SLUS_201.42;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n' > "$TMP/SYSTEM.CNF"
if command -v xorriso >/dev/null; then
  xorriso -as mkisofs -iso-level 1 -V LAGOQUIETO -sysid PLAYSTATION -volset LAGOQUIETO -A "PLAYSTATION" -publisher "LAGO QUIETO" \
          -o "$OUT" "$TMP"
elif command -v mkisofs >/dev/null; then
  mkisofs -iso-level 1 -V LAGOQUIETO -sysid PLAYSTATION -o "$OUT" "$TMP"
elif command -v genisoimage >/dev/null; then
  genisoimage -iso-level 1 -V LAGOQUIETO -sysid PLAYSTATION -o "$OUT" "$TMP"
else
  echo "Hace falta xorriso, mkisofs o genisoimage" >&2; exit 1
fi
rm -rf "$TMP"
echo "ISO lista: $OUT"
