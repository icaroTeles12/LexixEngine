#include "raylib.h"
#include "imgui.h"
#include "rlImGui.h"
#include "Engine.hpp"
#include <cstdint>
#include <cstdlib>
#include <cstring>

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
    InitWindow(1280, 720, "LexixEngine (Raylib + ImGui + Lua)");
    SetTargetFPS(60);

    rlImGuiSetup(true);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ApplyUnityDarkTheme();

    Engine engine;
    engine.Init();

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        engine.Update(dt);
        engine.RenderSceneToViewport();

        BeginDrawing();
        ClearBackground({ 25, 25, 28, 255 });

        rlImGuiBegin();

        // DockSpace em tela cheia
        ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());

        // --- Barra Superior (Play / Stop / VS Code) ---
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Exit")) break;
                ImGui::EndMenu();
            }
            if (ImGui::Button(" Abrir Projeto no VS Code ")) {
                int rc = std::system("code . &");
                (void)rc;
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

        // --- 1. HIERARCHY ---
        ImGui::Begin("Hierarchy");
        if (ImGui::Button("+ Nova Entidade")) {
            engine.AddEntity("Entity_" + std::to_string(engine.nextId), 150, 150, ORANGE);
        }
        ImGui::Separator();
        for (auto& e : engine.entities) {
            bool selected = (e.id == engine.selectedEntityId);
            if (ImGui::Selectable((e.name + "##" + std::to_string(e.id)).c_str(), selected)) {
                engine.selectedEntityId = e.id;
            }
        }
        ImGui::End();

        // --- 2. VIEWPORT ---
        ImGui::Begin("Viewport");
        ImVec2 avail = ImGui::GetContentRegionAvail();
        float aspect = (float)engine.viewportTex.texture.width / (float)engine.viewportTex.texture.height;
        float drawW = avail.x;
        float drawH = drawW / aspect;
        if (drawH > avail.y) {
            drawH = avail.y;
            drawW = drawH * aspect;
        }
        ImGui::Image(
            (ImTextureID)(intptr_t)engine.viewportTex.texture.id,
            ImVec2(drawW, drawH),
            ImVec2(0, 1), ImVec2(1, 0)
        );
        ImGui::End();

        // --- 3. INSPECTOR ---
        ImGui::Begin("Inspector");
        Entity* sel = engine.GetSelected();
        if (sel) {
            char nameBuf[128];
            std::strncpy(nameBuf, sel->name.c_str(), sizeof(nameBuf));
            nameBuf[sizeof(nameBuf) - 1] = '\0';
            if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                sel->name = nameBuf;
            }
            ImGui::Checkbox("Active", &sel->active);
            ImGui::Separator();

            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::DragFloat("Pos X", &sel->x, 1.0f);
                ImGui::DragFloat("Pos Y", &sel->y, 1.0f);
                ImGui::DragFloat("Width", &sel->width, 1.0f);
                ImGui::DragFloat("Height", &sel->height, 1.0f);
            }

            if (ImGui::CollapsingHeader("Sprite Color", ImGuiTreeNodeFlags_DefaultOpen)) {
                float col[4] = { sel->color.r / 255.0f, sel->color.g / 255.0f, sel->color.b / 255.0f, sel->color.a / 255.0f };
                if (ImGui::ColorEdit4("Color", col)) {
                    sel->color = {
                        (unsigned char)(col[0] * 255),
                        (unsigned char)(col[1] * 255),
                        (unsigned char)(col[2] * 255),
                        (unsigned char)(col[3] * 255)
                    };
                }
            }

            if (ImGui::CollapsingHeader("Lua Script", ImGuiTreeNodeFlags_DefaultOpen)) {
                char scriptBuf[256];
                std::strncpy(scriptBuf, sel->scriptPath.c_str(), sizeof(scriptBuf));
                scriptBuf[sizeof(scriptBuf) - 1] = '\0';
                if (ImGui::InputText("Path", scriptBuf, sizeof(scriptBuf))) {
                    sel->scriptPath = scriptBuf;
                }
                if (!sel->scriptPath.empty()) {
                    if (ImGui::Button("Editar no VS Code")) {
                        std::string cmd = "code \"" + sel->scriptPath + "\" &";
                        int rc = std::system(cmd.c_str());
                        (void)rc;
                    }
                }
            }
        } else {
            ImGui::TextDisabled("Nenhuma entidade selecionada.");
        }
        ImGui::End();

        // --- 4. CONSOLE ---
        ImGui::Begin("Console");
        if (ImGui::Button("Clear")) engine.consoleLogs.clear();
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
