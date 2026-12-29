#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

CXX="x86_64-w64-mingw32-g++"
CC="x86_64-w64-mingw32-gcc"
AR="x86_64-w64-mingw32-ar"

for tool in "$CXX" "$CC" "$AR"; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "Erro: $tool nao encontrado. Instale mingw-w64 no Lubuntu."
    exit 1
  fi
done

WIN_DEPS="${WIN_DEPS:-$ROOT_DIR/external/win64}"
LUA_INC="$WIN_DEPS/include"
LUA_LIB="$WIN_DEPS/lib/liblua54.a"

if [ ! -f "$LUA_INC/lua.h" ] || [ ! -f "$LUA_LIB" ]; then
  echo "Erro: Lua 5.4 para Windows nao encontrada em $WIN_DEPS."
  echo "Esperado: $LUA_INC/lua.h (e lauxlib.h, lualib.h) e $LUA_LIB"
  exit 1
fi

RAYLIB_SRC="$ROOT_DIR/external/raylib/src"
RAYLIB_WIN_BUILD="$ROOT_DIR/.build-win-raylib"
RAYLIB_WIN_LIB="$RAYLIB_WIN_BUILD/libraylib.a"

if [ ! -f "$RAYLIB_WIN_LIB" ]; then
  echo "Compilando raylib (win64 / Windows_NT)..."
  mkdir -p "$RAYLIB_WIN_BUILD"
  make -C "$RAYLIB_SRC" clean >/dev/null 2>&1 || true
  make -C "$RAYLIB_SRC" \
    OS=Windows_NT \
    PLATFORM=PLATFORM_DESKTOP \
    RAYLIB_LIBTYPE=STATIC \
    CC="$CC" \
    AR="$AR" \
    -j"$(nproc)"
  cp -f "$RAYLIB_SRC/libraylib.a" "$RAYLIB_WIN_LIB"
  make -C "$RAYLIB_SRC" clean >/dev/null 2>&1 || true
fi

OUT_DIR="$ROOT_DIR/build-win"
mkdir -p "$OUT_DIR"

COMMON_SRCS=(
  src/Engine.cpp
  external/imgui/imgui.cpp
  external/imgui/imgui_draw.cpp
  external/imgui/imgui_tables.cpp
  external/imgui/imgui_widgets.cpp
  external/rlImGui/rlImGui.cpp
)

COMMON_INC=(
  -Isrc
  -Iexternal/imgui
  -Iexternal/rlImGui
  -I"$RAYLIB_SRC"
  -Iexternal
  -Iexternal/nlohmann
  -I"$LUA_INC"
)

COMMON_LIBS=(
  "$RAYLIB_WIN_LIB"
  "$LUA_LIB"
  -lopengl32 -lgdi32 -lwinmm -lshlwapi -luser32 -lshell32 -limm32 -lcomdlg32 -lole32
  -static-libgcc -static-libstdc++
)

echo "Compilando LexixEngine.exe..."
"$CXX" -std=c++20 -O2 -Wall \
  src/main.cpp "${COMMON_SRCS[@]}" \
  "${COMMON_INC[@]}" "${COMMON_LIBS[@]}" \
  -mwindows -o "$OUT_DIR/LexixEngine.exe"

echo "Compilando LexixRuntime.exe..."
"$CXX" -std=c++20 -O2 -Wall \
  src/runtime_main.cpp src/Engine.cpp \
  -Isrc -I"$RAYLIB_SRC" -Iexternal -Iexternal/nlohmann -I"$LUA_INC" \
  "${COMMON_LIBS[@]}" \
  -mconsole -o "$OUT_DIR/LexixRuntime.exe"

echo "Pronto! Windows: $OUT_DIR/LexixEngine.exe | $OUT_DIR/LexixRuntime.exe"
