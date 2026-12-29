#include "raylib.h"
#include "imgui.h"
#include "rlImGui.h"
#include "Engine.hpp"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

static void OpenInVSCode(const std::string& target) {
    std::string cmd = "code \"" + target + "\" &";
    int rc = std::system(cmd.c_str());
    (void)rc;
}

static void ApplyUnityDarkTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 2.0f;
    style.WindowBorderSize = 1.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]        = ImVec4(0.15f, 0.15f, 0.16f, 1.00f);
    colors[ImGuiCol_Header]          = ImVec4(0.24f, 0.25f, 0.27f, 1.00f);
    colors[ImGuiCol_HeaderHovered]   = ImVec4(0.32f, 0.34f, 0.38f, 1.00f);
    colors[ImGuiCol_HeaderActive]    = ImVec4(0.20f, 0.45f, 0.72f, 1.00f);
    colors[ImGuiCol_Button]          = ImVec4(0.25f, 0.26f, 0.28f, 1.00f);
    colors[ImGuiCol_ButtonHovered]   = ImVec4(0.34f, 0.36f, 0.39f, 1.00f);
    colors[ImGuiCol_ButtonActive]    = ImVec4(0.20f, 0.45f, 0.72f, 1.00f);
    colors[ImGuiCol_FrameBg]         = ImVec4(0.11f, 0.11f, 0.12f, 1.00f);
    colors[ImGuiCol_TitleBg]         = ImVec4(0.11f, 0.11f, 0.12f, 1.00f);
    colors[ImGuiCol_TitleBgActive]   = ImVec4(0.14f, 0.14f, 0.15f, 1.00f);
    colors[ImGuiCol_Tab]             = ImVec4(0.13f, 0.13f, 0.14f, 1.00f);
    colors[ImGuiCol_TabSelected]     = ImVec4(0.22f, 0.22f, 0.24f, 1.00f);
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1366, 768, "LexixEngine (Raylib + ImGui + Lua)");
    SetTargetFPS(60);

    rlImGuiSetup(true);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ApplyUnityDarkTheme();

    Engine engine;
    engine.Init();

    int draggingId = -1;
    Vector2 dragOffset = { 0.0f, 0.0f };
    bool panning = false;
    ImVec2 lastPanMouse = { 0.0f, 0.0f };

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        engine.Update(dt);
        engine.RenderSceneToViewport();

        BeginDrawing();
        ClearBackground({ 25, 25, 28, 255 });

        rlImGuiBegin();
        ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());

        // --- Barra Superior ---
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Exit")) break;
                ImGui::EndMenu();
            }
            if (ImGui::Button(" VS Code ")) {
                OpenInVSCode(".");
            }
            ImGui::Separator();
            if (!engine.isPlaying) {
                if (ImGui::Button("  PLAY  ")) engine.StartPlayMode();
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.20f, 0.20f, 1.0f));
                if (ImGui::Button("  STOP  ")) engine.StopPlayMode();
                ImGui::PopStyleColor();
            }
            ImGui::EndMainMenuBar();
        }

        // --- Hierarchy (Criar objetos tipados) ---
        ImGui::Begin("Hierarchy");
        if (ImGui::Button("+ Generic")) {
            auto* o = engine.AddObject("Generic", ObjectKind::Generic, 200, 200, 50, 50);
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Player")) {
            auto* o = engine.AddObject("Player", ObjectKind::Player, 120, 120, 48, 48);
            o->scriptPath = engine.CreateDefaultScriptForKind("Player", ObjectKind::Player);
            engine.selectedObjectId = o->id;
        }
        if (ImGui::Button("+ Solid")) {
            auto* o = engine.AddObject("Solid", ObjectKind::Solid, 260, 360, 140, 40);
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Image")) {
            auto* o = engine.AddObject("Image", ObjectKind::ImageObj, 300, 140, 128, 128);
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete") && !engine.isPlaying) {
            engine.RemoveSelected();
        }

        ImGui::Separator();
        for (auto& obj : engine.objects) {
            bool selected = (obj.id == engine.selectedObjectId);
            std::string label = "[" + std::string(Engine::KindToString(obj.kind)) + "] " + obj.name + "##" + std::to_string(obj.id);
            if (ImGui::Selectable(label.c_str(), selected)) {
                engine.selectedObjectId = obj.id;
            }
        }
        ImGui::End();

        // --- Viewport (Selecao, Drag e Pan) ---
        ImGui::Begin("Viewport");
        ImVec2 avail = ImGui::GetContentRegionAvail();
        float aspect = (float)engine.viewportTex.texture.width / (float)engine.viewportTex.texture.height;
        float drawW = avail.x;
        float drawH = drawW / aspect;
        if (drawH > avail.y) {
            drawH = avail.y;
            drawW = drawH * aspect;
        }

        ImVec2 imgMin = ImGui::GetCursorScreenPos();
        ImGui::Image(
            (ImTextureID)(intptr_t)engine.viewportTex.texture.id,
            ImVec2(drawW, drawH),
            ImVec2(0, 1), ImVec2(1, 0)
        );

        bool hovered = ImGui::IsItemHovered();
        ImVec2 mouse = ImGui::GetMousePos();
        float scaleX = (drawW > 0.0f) ? (engine.viewportTex.texture.width / drawW) : 1.0f;
        float scaleY = (drawH > 0.0f) ? (engine.viewportTex.texture.height / drawH) : 1.0f;

        Vector2 worldMouse = {
            ((mouse.x - imgMin.x) * scaleX - engine.camOffset.x) / engine.camZoom,
            ((mouse.y - imgMin.y) * scaleY - engine.camOffset.y) / engine.camZoom
        };

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
            panning = true;
            lastPanMouse = mouse;
        }
        if (panning) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                engine.camOffset.x += (mouse.x - lastPanMouse.x) * scaleX;
                engine.camOffset.y += (mouse.y - lastPanMouse.y) * scaleY;
                lastPanMouse = mouse;
            } else {
                panning = false;
            }
        }

        if (hovered && io.MouseWheel != 0.0f) {
            engine.camZoom = std::clamp(engine.camZoom + io.MouseWheel * 0.1f, 0.35f, 3.0f);
        }

        if (!engine.isPlaying && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            int hitId = -1;
            for (auto it = engine.objects.rbegin(); it != engine.objects.rend(); ++it) {
                if (!it->active) continue;
                if (worldMouse.x >= it->x && worldMouse.x <= it->x + it->width &&
                    worldMouse.y >= it->y && worldMouse.y <= it->y + it->height) {
                    hitId = it->id;
                    dragOffset = { worldMouse.x - it->x, worldMouse.y - it->y };
                    break;
                }
            }
            engine.selectedObjectId = hitId;
            draggingId = hitId;
        }

        if (!engine.isPlaying && draggingId != -1) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                for (auto& obj : engine.objects) {
                    if (obj.id == draggingId) {
                        obj.x = worldMouse.x - dragOffset.x;
                        obj.y = worldMouse.y - dragOffset.y;
                        break;
                    }
                }
            } else {
                draggingId = -1;
            }
        }

        ImGui::End();

        // --- Inspector ---
        ImGui::Begin("Inspector");
        GameObject* sel = engine.GetSelected();
        if (sel) {
            char nameBuf[128];
            std::strncpy(nameBuf, sel->name.c_str(), sizeof(nameBuf));
            nameBuf[sizeof(nameBuf) - 1] = '\0';
            if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                sel->name = nameBuf;
            }

            const char* kinds[] = { "Generic", "Player", "Solid", "Image" };
            int kindIdx = (int)sel->kind;
            if (ImGui::Combo("Type", &kindIdx, kinds, 4)) {
                sel->kind = (ObjectKind)kindIdx;
                if (sel->kind == ObjectKind::Solid) sel->solid = true;
            }

            ImGui::Checkbox("Active", &sel->active);
            ImGui::SameLine();
            ImGui::Checkbox("Solid (AABB)", &sel->solid);

            ImGui::Separator();
            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::DragFloat("X", &sel->x, 1.0f);
                ImGui::DragFloat("Y", &sel->y, 1.0f);
                ImGui::DragFloat("Width", &sel->width, 1.0f, 4.0f, 4096.0f);
                ImGui::DragFloat("Height", &sel->height, 1.0f, 4.0f, 4096.0f);
            }

            if (ImGui::CollapsingHeader("Appearance / Image", ImGuiTreeNodeFlags_DefaultOpen)) {
                float col[4] = { sel->color.r / 255.0f, sel->color.g / 255.0f, sel->color.b / 255.0f, sel->color.a / 255.0f };
                if (ImGui::ColorEdit4("Tint / Color", col)) {
                    sel->color = {
                        (unsigned char)(col[0] * 255),
                        (unsigned char)(col[1] * 255),
                        (unsigned char)(col[2] * 255),
                        (unsigned char)(col[3] * 255)
                    };
                }

                char texBuf[256];
                std::strncpy(texBuf, sel->texturePath.c_str(), sizeof(texBuf));
                texBuf[sizeof(texBuf) - 1] = '\0';
                if (ImGui::InputText("Image Path", texBuf, sizeof(texBuf))) {
                    sel->texturePath = texBuf;
                }
                if (ImGui::Button("Reload Image")) {
                    sel->LoadTextureIfNeeded(engine.consoleLogs);
                }
            }

            if (ImGui::CollapsingHeader("Lua Behavior (VS Code)", ImGuiTreeNodeFlags_DefaultOpen)) {
                char scriptBuf[256];
                std::strncpy(scriptBuf, sel->scriptPath.c_str(), sizeof(scriptBuf));
                scriptBuf[sizeof(scriptBuf) - 1] = '\0';
                if (ImGui::InputText("Script Path", scriptBuf, sizeof(scriptBuf))) {
                    sel->scriptPath = scriptBuf;
                }

                if (ImGui::Button("Create & Edit Script")) {
                    if (sel->scriptPath.empty()) {
                        sel->scriptPath = engine.CreateDefaultScriptForKind(sel->name, sel->kind);
                    }
                    OpenInVSCode(sel->scriptPath);
                }
                ImGui::SameLine();
                if (!sel->scriptPath.empty() && ImGui::Button("Open in VS Code")) {
                    OpenInVSCode(sel->scriptPath);
                }
            }
        } else {
            ImGui::TextDisabled("Nenhum objeto selecionado.");
        }
        ImGui::End();

        // --- Console ---
        ImGui::Begin("Console");
        if (ImGui::Button("Clear")) engine.consoleLogs.clear();
        ImGui::SameLine();
        if (ImGui::Button("Reset View")) {
            engine.camOffset = { 0.0f, 0.0f };
            engine.camZoom = 1.0f;
        }
        ImGui::Separator();
        ImGui::BeginChild("ConsoleScroll");
        for (const auto& msg : engine.consoleLogs) {
            ImGui::TextUnformatted(msg.c_str());
        }
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();
        ImGui::End();

        rlImGuiEnd();
        EndDrawing();
    }

    engine.Shutdown();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
