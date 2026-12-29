#!/bin/bash
set -e
cd "$(dirname "$0")"
./build.sh
rm -rf dist
mkdir -p dist/assets
cp LexixRuntime dist/
cp -r assets/rooms assets/scripts assets/sprites assets/audio dist/assets/ 2>/dev/null || true
find dist -name "*.bak" -delete
echo "Exportado para dist/ (rode: cd dist && ./LexixRuntime main)"
