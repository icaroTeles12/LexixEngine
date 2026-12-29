#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

VERSION="${1:-dev}"
OUT_DIR="$ROOT_DIR/release"
STAGE_ROOT="$ROOT_DIR/.export-stage"

rm -rf "$STAGE_ROOT"
mkdir -p "$OUT_DIR" "$STAGE_ROOT/win" "$STAGE_ROOT/linux"

copy_engine_payload() {
  local dest="$1"
  mkdir -p "$dest"

  [ -d "$ROOT_DIR/projects" ] && cp -a "$ROOT_DIR/projects" "$dest/"
  [ -d "$ROOT_DIR/docs" ] && cp -a "$ROOT_DIR/docs" "$dest/"
  [ -d "$ROOT_DIR/assets" ] && cp -a "$ROOT_DIR/assets" "$dest/"
  [ -f "$ROOT_DIR/README.md" ] && cp -f "$ROOT_DIR/README.md" "$dest/"

  # Remove backups temporários do bundle final
  find "$dest" -type f -name "*.bak" -delete 2>/dev/null || true
}

echo "==> [1/2] Build & pacote Windows (.exe)"
if [ -x "$ROOT_DIR/build-win.sh" ]; then
  "$ROOT_DIR/build-win.sh"
fi

WIN_STAGE="$STAGE_ROOT/win/LexixEngine-$VERSION-win64"
copy_engine_payload "$WIN_STAGE"

copied_win=0
for exe in LexixEngine.exe LexixRuntime.exe; do
  if [ -f "$ROOT_DIR/$exe" ]; then
    cp -f "$ROOT_DIR/$exe" "$WIN_STAGE/"
    copied_win=1
  elif [ -f "$ROOT_DIR/build-win/$exe" ]; then
    cp -f "$ROOT_DIR/build-win/$exe" "$WIN_STAGE/"
    copied_win=1
  fi
done

# Copia DLLs do MinGW se existirem no sistema
if command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
  MINGW_SYSROOT="$(x86_64-w64-mingw32-g++ -print-sysroot 2>/dev/null || true)"
  for dll in libwinpthread-1.dll libstdc++-6.dll libgcc_s_seh-1.dll; do
    found="$(find "$MINGW_SYSROOT" "$ROOT_DIR/build-win" -name "$dll" 2>/dev/null | head -n 1 || true)"
    [ -n "$found" ] && cp -f "$found" "$WIN_STAGE/"
  done
fi

if [ "$copied_win" -eq 1 ]; then
  if command -v zip >/dev/null 2>&1; then
    (cd "$STAGE_ROOT/win" && zip -qr "$OUT_DIR/LexixEngine-$VERSION-win64.zip" "LexixEngine-$VERSION-win64")
    echo "    OK: $OUT_DIR/LexixEngine-$VERSION-win64.zip"
  else
    tar -czf "$OUT_DIR/LexixEngine-$VERSION-win64.tar.gz" -C "$STAGE_ROOT/win" "LexixEngine-$VERSION-win64"
    echo "    OK: $OUT_DIR/LexixEngine-$VERSION-win64.tar.gz (zip nao encontrado)"
  fi
else
  echo "    AVISO: nenhum .exe encontrado (verifique build-win.sh)."
fi

echo "==> [2/2] Build & pacote Linux (.AppImage)"
[ -x "$ROOT_DIR/build.sh" ] && "$ROOT_DIR/build.sh"

APPDIR="$STAGE_ROOT/linux/LexixEngine.AppDir"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/lexixengine"

for bin in LexixEngine LexixRuntime; do
  if [ -f "$ROOT_DIR/$bin" ]; then
    cp -f "$ROOT_DIR/$bin" "$APPDIR/usr/bin/"
    chmod +x "$APPDIR/usr/bin/$bin"
  fi
done

copy_engine_payload "$APPDIR/usr/share/lexixengine"

cat << 'APPRUN' > "$APPDIR/AppRun"
#!/usr/bin/env bash
set -e
HERE="$(dirname "$(readlink -f "$0")")"
DATA_DIR="$HERE/usr/share/lexixengine"
export PATH="$HERE/usr/bin:$PATH"

# Se o usuário passar --validate ou runtime, encaminha para LexixRuntime
if [ "${1:-}" = "--validate" ] || [ "${1:-}" = "runtime" ]; then
  [ "${1:-}" = "runtime" ] && shift
  exec "$HERE/usr/bin/LexixRuntime" "$@"
fi

mkdir -p "$DATA_DIR"
cd "$DATA_DIR"
exec "$HERE/usr/bin/LexixEngine" "$@"
APPRUN
chmod +x "$APPDIR/AppRun"

cat << 'DESKTOP' > "$APPDIR/lexixengine.desktop"
[Desktop Entry]
Type=Application
Name=LexixEngine
Exec=AppRun
Icon=lexixengine
Categories=Development;Game;
Terminal=false
DESKTOP

# Ícone mínimo PNG 1x1 de fallback se não houver ícone real no projeto
if [ -f "$ROOT_DIR/assets/icon.png" ]; then
  cp -f "$ROOT_DIR/assets/icon.png" "$APPDIR/lexixengine.png"
else
  printf '\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\x00\x00\x00\x01\x00\x00\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89\x00\x00\x00\x0bIDATx\x9cc\x00\x01\x00\x00\x05\x00\x01\r\n-\xb4\x00\x00\x00\x00IEND\xaeB`\x82' > "$APPDIR/lexixengine.png"
fi
cp -f "$APPDIR/lexixengine.png" "$APPDIR/.DirIcon"

APPIMAGE_OUT="$OUT_DIR/LexixEngine-$VERSION-x86_64.AppImage"
if command -v appimagetool >/dev/null 2>&1; then
  ARCH=x86_64 appimagetool "$APPDIR" "$APPIMAGE_OUT"
  chmod +x "$APPIMAGE_OUT"
  echo "    OK: $APPIMAGE_OUT"
else
  TAR_OUT="$OUT_DIR/LexixEngine-$VERSION-linux-x86_64.tar.gz"
  tar -czf "$TAR_OUT" -C "$APPDIR" .
  echo "    AVISO: appimagetool nao instalado; gerado fallback $TAR_OUT"
fi

rm -rf "$STAGE_ROOT"
echo "==> Finalizado em: $OUT_DIR"
