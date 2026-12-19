#!/bin/bash
# Tworzy czyste drzewo źródeł i zip z instalatorem:  tools/pakuj.sh <katalog wyjściowy>
set -euo pipefail; cd "$(dirname "$(readlink -f "$0")")/.."
W=$(readlink -f "${1:?podaj katalog wyjściowy}"); N=rosway-instalator; D="$W/$N"
[ ! -e "$D" ] || { echo "$D już istnieje"; exit 1; }
mkdir -p "$D"; cp -a CMakeLists.txt LICENSE README.md instaluj.sh odinstaluj.sh assets data docs mcp protocols src tools "$D/"
find "$D" -name __pycache__ -prune -exec rm -r {} +
printf 'build/\n__pycache__/\n*.zip\n' > "$D/.gitignore"
(cd "$W" && zip -qry "$N.zip" "$N"); ls -lh "$W/$N.zip"
