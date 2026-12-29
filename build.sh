#!/bin/bash
set -e

LUA_FLAGS=$(pkg-config --cflags --libs lua5.4 2>/dev/null || pkg-config --cflags --libs lua)

echo "Compilando LexixEngine..."
g++ -std=c++20 -O2 -Wall \
    src/main.cpp \
    src/Engine.cpp \
    external/imgui/imgui.cpp \
    external/imgui/imgui_draw.cpp \
    external/imgui/imgui_tables.cpp \
    external/imgui/imgui_widgets.cpp \
    external/rlImGui/rlImGui.cpp \
    -Isrc -Iexternal/imgui -Iexternal/rlImGui -Iexternal/raylib/src \
    -Lexternal/raylib/src -lraylib \
    -lGL -lm -lpthread -ldl -lrt -lX11 \
    $LUA_FLAGS \
    -o LexixEngine

echo "Pronto! Rode com: ./LexixEngine"
