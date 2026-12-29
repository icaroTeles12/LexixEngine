#!/bin/bash
set -e

LUA_FLAGS=$(pkg-config --cflags --libs lua5.4 2>/dev/null || pkg-config --cflags --libs lua)
COMMON_SRCS="src/Engine.cpp external/imgui/imgui.cpp external/imgui/imgui_draw.cpp external/imgui/imgui_tables.cpp external/imgui/imgui_widgets.cpp external/rlImGui/rlImGui.cpp"
COMMON_INC="-Isrc -Iexternal/imgui -Iexternal/rlImGui -Iexternal/raylib/src -Iexternal -Iexternal/nlohmann"
COMMON_LIBS="-Lexternal/raylib/src -lraylib -lGL -lm -lpthread -ldl -lrt -lX11 $LUA_FLAGS"

echo "Compilando LexixEngine..."
g++ -std=c++20 -O2 -Wall src/main.cpp $COMMON_SRCS $COMMON_INC $COMMON_LIBS -o LexixEngine

echo "Compilando LexixRuntime..."
g++ -std=c++20 -O2 -Wall src/runtime_main.cpp src/Engine.cpp -Isrc -Iexternal/raylib/src -Iexternal -Iexternal/nlohmann $COMMON_LIBS -o LexixRuntime

echo "Pronto! Editor: ./LexixEngine | Runtime: ./LexixRuntime main"
