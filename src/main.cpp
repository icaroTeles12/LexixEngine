#include "raylib.h"
#include "imgui.h"
#include "rlImGui.h"
#include "Engine.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

static bool OpenFileDialog(const char* title, const char* zenityFilter, const char* kdialogFilter, std::string& outPath) {
    auto runCmd = [&](const std::string& cmd, std::string& out) -> bool {
        FILE* pipe = popen(cmd.c_str(), "r");
        if (!pipe) return false;
        std::array<char, 512> buf{};
        out.clear();
        while (fgets(buf.data(), (int)buf.size(), pipe) != nullptr) {
            out += buf.data();
        }
        int rc = pclose(pipe);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        return rc == 0 && !out.empty();
    };

    std::string result;
    if (std::system("command -v zenity >/dev/null 2>&1") == 0) {
        std::string cmd = std::string("zenity --file-selection --title=\"") + title + "\" " + zenityFilter + " 2>/dev/null";
        if (runCmd(cmd, result)) {
            outPath = result;
            return true;
        }
        return false;
    }

    if (std::system("command -v kdialog >/dev/null 2>&1") == 0) {
        std::string cmd = std::string("kdialog --getopenfilename ~ \"") + kdialogFilter + "\" 2>/dev/null";
        if (runCmd(cmd, result)) {
            outPath = result;
            return true;
        }
        return false;
    }

    return false;
}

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

static float SnapValue(float v, int grid, bool enabled) {
    if (!enabled || grid <= 1) return v;
    return std::floor(v / (float)grid + 0.5f) * (float)grid;
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1440, 820, "LexixEngine (GameMaker-style 2D + ImGui + Lua)");
    SetTargetFPS(60);

    rlImGuiSetup(true);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ApplyUnityDarkTheme();

    Engine engine;
    engine.Init(false);

    int draggingId = -1;
    Vector2 dragOffset = { 0.0f, 0.0f };
    bool panning = false;
    ImVec2 lastPanMouse = { 0.0f, 0.0f };

    bool rectPainting = false;
    int rectStartCol = 0;
    int rectStartRow = 0;
    bool undoCapturedForDrag = false;

    char roomBuf[128] = "main";
    std::snprintf(roomBuf, sizeof(roomBuf), "%s", engine.currentRoom.c_str());

    char spriteImportPath[256] = "assets/sprites/hero_sheet.png";
    int importCols = 1;
    int importRows = 1;
    float importFps = 8.0f;
    bool importLoop = true;

    char soundImportPath[256] = "assets/audio/jump.wav";
    int soundBusIdx = 0; // 0 = sfx, 1 = music

    char prefabNameBuf[128] = "EnemyPrefab";
    char newLayerBuf[128] = "Foreground";
    int newLayerDepth = 20;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();

        // Atalhos Undo / Redo no Edit Mode
        if (!engine.isPlaying && !io.WantTextInput) {
            bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
            if (ctrl && IsKeyPressed(KEY_Z)) engine.Undo();
            if (ctrl && (IsKeyPressed(KEY_Y) || (IsKeyDown(KEY_LEFT_SHIFT) && IsKeyPressed(KEY_Z)))) engine.Redo();
            if (ctrl && IsKeyPressed(KEY_D)) engine.DuplicateSelected();
            if (ctrl && IsKeyPressed(KEY_S)) engine.SaveRoom(roomBuf);
        }

        engine.Update(dt);
        engine.RenderSceneToViewport();

        BeginDrawing();
        ClearBackground({ 25, 25, 28, 255 });

        rlImGuiBegin();
        ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());

        // --- Barra Superior ---
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Save Room", "Ctrl+S")) engine.SaveRoom(roomBuf);
                if (ImGui::MenuItem("Load Room")) {
                    engine.LoadRoom(roomBuf);
                    std::snprintf(roomBuf, sizeof(roomBuf), "%s", engine.currentRoom.c_str());
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Exit")) break;
                ImGui::EndMenu();
            }
            ImGui::SetNextItemWidth(110.0f);
            ImGui::InputText("##room", roomBuf, sizeof(roomBuf));
            if (ImGui::Button("Save")) engine.SaveRoom(roomBuf);
                ImGui::SameLine();
                if (ImGui::Button("Projects")) engine.showProjectHub = true;
                ImGui::SameLine();
                if (ImGui::Button("Export")) {
                    std::string outPath;
                    if (engine.ExportProject(engine.currentProject, &outPath)) {
                        engine.SaveRoom(roomBuf);
                    }
                }
            if (ImGui::Button("Load")) {
                engine.LoadRoom(roomBuf);
                std::snprintf(roomBuf, sizeof(roomBuf), "%s", engine.currentRoom.c_str());
            }
            if (ImGui::Button("Undo") && !engine.isPlaying) engine.Undo();
            if (ImGui::Button("Redo") && !engine.isPlaying) engine.Redo();
            if (ImGui::Button("VS Code")) OpenInVSCode(".");
            ImGui::Separator();
            if (!engine.isPlaying) {
                if (ImGui::Button("  PLAY  ")) engine.StartPlayMode();
                ImGui::SameLine();
                if (ImGui::Button("From Here")) engine.playFromHereArmed = true;
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.20f, 0.20f, 1.0f));
                if (ImGui::Button("  STOP  ")) engine.StopPlayMode();
                ImGui::PopStyleColor();
            }
            ImGui::EndMainMenuBar();
        }

        // --- Hierarchy & Prefabs ---
        ImGui::Begin("Hierarchy");
        if (ImGui::Button("+ Generic")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Generic", ObjectKind::Generic, 200, 200, 48, 48);
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Player")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Player", ObjectKind::Player, 128, 160, 48, 48);
            o->scriptPath = engine.CreateDefaultScriptForKind("Player", ObjectKind::Player);
            engine.selectedObjectId = o->id;
        }
        if (ImGui::Button("+ Solid")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Solid", ObjectKind::Solid, 256, 352, 128, 32);
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Image")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Image", ObjectKind::ImageObj, 320, 120, 128, 128);
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("Del") && !engine.isPlaying) engine.RemoveSelected();
        if (ImGui::Button("+ Text")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Label", ObjectKind::TextObj, 24, 110, 220, 32);
            o->text = "Novo Texto"; o->uiFixed = true; o->depth = 100;
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Panel")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Panel", ObjectKind::UIContainer, 20, 150, 240, 120);
            o->uiFixed = true; o->depth = 90;
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
                if (ImGui::Button("+ Bar")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("HP_Bar", ObjectKind::UIProgressBar, 24, 220, 180, 18);
            o->uiFixed = true; o->depth = 100;
            engine.selectedObjectId = o->id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Slider")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Vol_Slider", ObjectKind::UISlider, 24, 250, 180, 22);
            o->uiFixed = true; o->depth = 100;
            engine.selectedObjectId = o->id;
        }
        if (ImGui::Button("+ Button")) {
            engine.PushUndoSnapshot();
            auto* o = engine.AddObject("Button", ObjectKind::UIButton, 36, 170, 160, 40);
            o->text = "Clique Aqui"; o->uiFixed = true; o->depth = 101;
            o->scriptPath = engine.CreateDefaultScriptForKind("Button", ObjectKind::UIButton);
            engine.selectedObjectId = o->id;
        }

        ImGui::Separator();
        for (auto& obj : engine.objects) {
            bool selected = (obj.id == engine.selectedObjectId);
            std::string label = "[" + std::string(Engine::KindToString(obj.kind)) + "] " + obj.name +
                                " (z:" + std::to_string(obj.depth) + ")##" + std::to_string(obj.id);
            if (ImGui::Selectable(label.c_str(), selected)) {
                engine.selectedObjectId = obj.id;
            }
        }

        ImGui::Separator();
        ImGui::Text("Prefabs");
        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputText("Prefab Name", prefabNameBuf, sizeof(prefabNameBuf));
        ImGui::SameLine();
        if (ImGui::Button("Save PF")) engine.SavePrefabFromSelected(prefabNameBuf);
        for (const auto& pf : engine.prefabs) {
            ImGui::Text("%s", pf.name.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(("Spawn##" + pf.name).c_str())) {
                auto* inst = engine.InstantiatePrefab(pf.name, 160.0f, 160.0f);
                if (inst) engine.selectedObjectId = inst->id;
            }
        }
        ImGui::End();

        // --- Viewport ---
        ImGui::Begin("Viewport");
        ImGui::Checkbox("Gizmos", &engine.showGizmos);
        ImGui::SameLine();
        ImGui::Checkbox("Snap", &engine.snapToGrid);
        if (engine.snapToGrid) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(70.0f);
            ImGui::InputInt("Grid", &engine.gridSize);
            engine.gridSize = std::clamp(engine.gridSize, 4, 128);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Tile Paint", &engine.tileEditMode);
        if (engine.tileEditMode) {
            ImGui::SameLine();
            const char* brushes[] = { "Pencil", "Rect", "Fill" };
            int bIdx = (int)engine.brushMode;
            ImGui::SetNextItemWidth(85.0f);
            if (ImGui::Combo("Brush", &bIdx, brushes, 3)) engine.brushMode = (TileBrushMode)bIdx;
            ImGui::SameLine();
            ImGui::Checkbox("Erase", &engine.tileEraseMode);
            ImGui::SameLine();
            ImGui::Checkbox("Solid", &engine.tilePaintSolid);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(75.0f);
            ImGui::InputInt("Frame", &engine.selectedTileIndex);
        }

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

        if (engine.isPlaying) {
            Vector2 uiMouse = { (mouse.x - imgMin.x) * scaleX, (mouse.y - imgMin.y) * scaleY };
            engine.UpdateUIInteractions(
                uiMouse,
                ImGui::IsMouseClicked(ImGuiMouseButton_Left),
                ImGui::IsMouseDown(ImGuiMouseButton_Left),
                ImGui::IsMouseReleased(ImGuiMouseButton_Left)
            );
        }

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

        TileLayer* activeLayer = engine.GetActiveTileLayer();
        int ts = activeLayer ? std::max(1, activeLayer->tileSize) : 32;

        if (!engine.isPlaying && hovered && engine.tileEditMode && activeLayer) {
            int col = (int)std::floor(worldMouse.x / ts);
            int row = (int)std::floor(worldMouse.y / ts);
            int frameVal = engine.tileEraseMode ? -1 : std::max(0, engine.selectedTileIndex);
            bool solidVal = engine.tileEraseMode ? false : engine.tilePaintSolid;

            if (engine.brushMode == TileBrushMode::Pencil && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                if (!undoCapturedForDrag) {
                    engine.PushUndoSnapshot();
                    undoCapturedForDrag = true;
                }
                engine.SetTileAt(engine.activeTileLayer, col, row, frameVal, solidVal);
            } else if (engine.brushMode == TileBrushMode::FloodFill && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                engine.PushUndoSnapshot();
                engine.FloodFillTile(engine.activeTileLayer, col, row, frameVal, solidVal);
            } else if (engine.brushMode == TileBrushMode::Rect) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    engine.PushUndoSnapshot();
                    rectPainting = true;
                    rectStartCol = col;
                    rectStartRow = row;
                }
                if (rectPainting && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                    engine.PaintTileRect(engine.activeTileLayer, rectStartCol, rectStartRow, col, row, frameVal, solidVal);
                    rectPainting = false;
                }
            }
        } else if (!engine.isPlaying && !engine.tileEditMode) {
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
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
                undoCapturedForDrag = false;
            }
            if (draggingId != -1) {
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    if (!undoCapturedForDrag) {
                        engine.PushUndoSnapshot();
                        undoCapturedForDrag = true;
                    }
                    for (auto& obj : engine.objects) {
                        if (obj.id == draggingId) {
                            obj.x = SnapValue(worldMouse.x - dragOffset.x, engine.gridSize, engine.snapToGrid);
                            obj.y = SnapValue(worldMouse.y - dragOffset.y, engine.gridSize, engine.snapToGrid);
                            break;
                        }
                    }
                } else {
                    draggingId = -1;
                    undoCapturedForDrag = false;
                }
            }
        }

        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            undoCapturedForDrag = false;
            rectPainting = false;
        }
        ImGui::End();

        // --- Inspector ---
        ImGui::Begin("Inspector");
        GameObject* sel = engine.GetSelected();
        if (sel) {
            char nameBuf[128];
            std::strncpy(nameBuf, sel->name.c_str(), sizeof(nameBuf));
            nameBuf[sizeof(nameBuf) - 1] = '\0';
            if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) sel->name = nameBuf;

            char tagBuf[64];
            std::strncpy(tagBuf, sel->tag.c_str(), sizeof(tagBuf));
            tagBuf[sizeof(tagBuf) - 1] = '\0';
            if (ImGui::InputText("Tag", tagBuf, sizeof(tagBuf))) sel->tag = tagBuf;

            const char* kinds[] = { "Generic", "Player", "Solid", "Image", "Text", "UI Panel", "UI Button", "ProgressBar", "Slider" };
            int kIdx = (int)sel->kind;
            if (ImGui::Combo("Type", &kIdx, kinds, 9)) {
                sel->kind = (ObjectKind)kIdx;
                if (sel->kind == ObjectKind::Solid) sel->solid = true;
            }

            ImGui::Checkbox("Active", &sel->active);
            ImGui::SameLine();
            ImGui::Checkbox("Solid", &sel->solid);
            ImGui::SameLine();
            ImGui::Checkbox("Trigger", &sel->isTrigger);
            ImGui::SameLine();
            ImGui::Checkbox("Visible", &sel->visible);
            ImGui::SameLine();
            ImGui::Checkbox("Locked", &sel->locked);
            ImGui::SameLine();
            ImGui::Checkbox("Flip X", &sel->flipX);
            ImGui::InputInt("Depth (Z)", &sel->depth);

                        if (sel->kind == ObjectKind::TextObj || sel->kind == ObjectKind::UIButton || sel->kind == ObjectKind::UIContainer) {
                if (ImGui::CollapsingHeader("UI / Text", ImGuiTreeNodeFlags_DefaultOpen)) {
                    char txtBuf[256];
                    std::strncpy(txtBuf, sel->text.c_str(), sizeof(txtBuf));
                    txtBuf[sizeof(txtBuf) - 1] = '\0';
                    if (ImGui::InputText("Text", txtBuf, sizeof(txtBuf))) sel->text = txtBuf;
                    ImGui::InputInt("Font Size", &sel->fontSize);
                    ImGui::Checkbox("Fixed HUD", &sel->uiFixed);
                    char cbBuf[128];
                    std::strncpy(cbBuf, sel->onClickCallback.c_str(), sizeof(cbBuf));
                    cbBuf[sizeof(cbBuf) - 1] = '\0';
                    if (ImGui::InputText("OnClick Fn", cbBuf, sizeof(cbBuf))) sel->onClickCallback = cbBuf;
                }
            }
            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::DragFloat("X", &sel->x, 1.0f);
                ImGui::DragFloat("Y", &sel->y, 1.0f);
                ImGui::DragFloat("W", &sel->width, 1.0f, 4.0f, 4096.0f);
                ImGui::DragFloat("H", &sel->height, 1.0f, 4.0f, 4096.0f);
            }

            if (ImGui::CollapsingHeader("Sprite / Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
                float col[4] = { sel->color.r / 255.0f, sel->color.g / 255.0f, sel->color.b / 255.0f, sel->color.a / 255.0f };
                if (ImGui::ColorEdit4("Tint", col)) {
                    sel->color = { (unsigned char)(col[0]*255), (unsigned char)(col[1]*255), (unsigned char)(col[2]*255), (unsigned char)(col[3]*255) };
                }

                char spBuf[128];
                std::strncpy(spBuf, sel->spriteId.c_str(), sizeof(spBuf));
                spBuf[sizeof(spBuf) - 1] = '\0';
                if (ImGui::InputText("Sprite ID", spBuf, sizeof(spBuf))) sel->spriteId = spBuf;

                ImGui::DragFloat("Anim Speed", &sel->animSpeed, 0.05f, 0.0f, 5.0f);
                ImGui::Text("State: %s | Frame: %d", sel->animState.c_str(), sel->currentFrame);
            }

            if (ImGui::CollapsingHeader("Lua Script (Hot-Reload)", ImGuiTreeNodeFlags_DefaultOpen)) {
                char scBuf[256];
                std::strncpy(scBuf, sel->scriptPath.c_str(), sizeof(scBuf));
                scBuf[sizeof(scBuf) - 1] = '\0';
                if (ImGui::InputText("Path", scBuf, sizeof(scBuf))) sel->scriptPath = scBuf;

                if (ImGui::Button("Create & Edit")) {
                    if (sel->scriptPath.empty()) sel->scriptPath = engine.CreateDefaultScriptForKind(sel->name, sel->kind);
                    OpenInVSCode(sel->scriptPath);
                }
                ImGui::SameLine();
                if (!sel->scriptPath.empty() && ImGui::Button("Open VS Code")) OpenInVSCode(sel->scriptPath);
            }
        }
        ImGui::End();

        // --- Asset Manager (Sprites / Layers & Tiles / Parallax / Sounds) ---
        ImGui::Begin("Assets & Tiles");
        if (ImGui::BeginTabBar("AssetTabs")) {
            if (ImGui::BeginTabItem("Sprites / Grid")) {
                ImGui::InputText("Image File", spriteImportPath, sizeof(spriteImportPath));
                ImGui::SameLine();
                if (ImGui::Button("Browse##sprite")) {
                    std::string picked;
                    if (OpenFileDialog("Importar Sprite / Sheet",
                                       "--file-filter='Images | *.png *.jpg *.jpeg *.bmp *.tga' --file-filter='All files | *'",
                                       "*.png *.jpg *.jpeg *.bmp *.tga|Imagens",
                                       picked)) {
                        std::snprintf(spriteImportPath, sizeof(spriteImportPath), "%s", picked.c_str());
                        engine.ImportSprite(spriteImportPath, importCols, importRows, importFps, importLoop);
                    }
                }
                ImGui::InputInt("Cols", &importCols);
                ImGui::InputInt("Rows", &importRows);
                ImGui::InputFloat("FPS", &importFps);
                ImGui::Checkbox("Loop", &importLoop);
                if (ImGui::Button("Import Sprite")) {
                    engine.ImportSprite(spriteImportPath, importCols, importRows, importFps, importLoop);
                }
                ImGui::Separator();
                for (auto& sp : engine.sprites) {
                    ImGui::Text("%s (%dx%d, %d frames)", sp.id.c_str(), sp.cols, sp.rows, sp.frameCount);
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("Use##" + sp.id).c_str())) {
                        if (auto* obj = engine.GetSelected()) obj->spriteId = sp.id;
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("TileSet##" + sp.id).c_str())) {
                        if (auto* tl = engine.GetActiveTileLayer()) tl->spriteId = sp.id;
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("BG##" + sp.id).c_str())) {
                        engine.bgSpriteId = sp.id;
                    }
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Layers & Tiles")) {
                ImGui::InputText("Layer Name", newLayerBuf, sizeof(newLayerBuf));
                ImGui::SameLine();
                ImGui::InputInt("Depth##new", &newLayerDepth);
                if (ImGui::Button("+ Add Layer")) {
                    engine.AddTileLayer(newLayerBuf, 30, 17, 32, newLayerDepth);
                }
                ImGui::Separator();

                for (int i = 0; i < (int)engine.tileLayers.size(); ++i) {
                    auto& tl = engine.tileLayers[i];
                    ImGui::PushID(i);
                    ImGui::Checkbox("##vis", &tl.visible);
                    ImGui::SameLine();
                    bool active = (i == engine.activeTileLayer);
                    if (ImGui::Selectable((tl.name + " (z:" + std::to_string(tl.depth) + ")").c_str(), active)) {
                        engine.activeTileLayer = i;
                    }
                    ImGui::PopID();
                }

                if (TileLayer* tl = engine.GetActiveTileLayer()) {
                    ImGui::Separator();
                    int cols = tl->cols, rows = tl->rows, tsLayer = tl->tileSize;
                    if (ImGui::InputInt("Cols##tl", &cols) || ImGui::InputInt("Rows##tl", &rows) || ImGui::InputInt("Tile Px", &tsLayer)) {
                        engine.ResizeTileLayer(engine.activeTileLayer, cols, rows, tsLayer);
                    }
                    ImGui::InputInt("Layer Depth", &tl->depth);

                    char tmSp[128];
                    std::strncpy(tmSp, tl->spriteId.c_str(), sizeof(tmSp));
                    tmSp[sizeof(tmSp) - 1] = '\0';
                    if (ImGui::InputText("TileSet ID", tmSp, sizeof(tmSp))) tl->spriteId = tmSp;

                    if (SpriteAsset* sp = engine.FindSprite(tl->spriteId); sp && sp->loaded) {
                        int fc = std::max(1, sp->frameCount);
                        int spCols = std::max(1, sp->cols);
                        int spRows = std::max(1, sp->rows);
                        for (int f = 0; f < fc; ++f) {
                            int c = f % spCols;
                            int r = f / spCols;
                            float u0 = (float)c / spCols;
                            float v0 = (float)r / spRows;
                            float u1 = (float)(c + 1) / spCols;
                            float v1 = (float)(r + 1) / spRows;
                            ImGui::PushID(f);
                            if (ImGui::ImageButton("tile", (ImTextureID)(intptr_t)sp->texture.id,
                                                 ImVec2(36, 36), ImVec2(u0, v0), ImVec2(u1, v1))) {
                                engine.selectedTileIndex = f;
                                engine.tileEditMode = true;
                                engine.tileEraseMode = false;
                            }
                            ImGui::PopID();
                            if ((f + 1) % 6 != 0) ImGui::SameLine();
                        }
                    }
                }

                ImGui::Separator();
                ImGui::Text("Parallax Background");
                char bgBuf[128];
                std::strncpy(bgBuf, engine.bgSpriteId.c_str(), sizeof(bgBuf));
                bgBuf[sizeof(bgBuf) - 1] = '\0';
                if (ImGui::InputText("BG Sprite ID", bgBuf, sizeof(bgBuf))) engine.bgSpriteId = bgBuf;
                ImGui::DragFloat("Parallax X", &engine.parallaxX, 0.01f, 0.0f, 1.0f);
                ImGui::DragFloat("Parallax Y", &engine.parallaxY, 0.01f, 0.0f, 1.0f);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Sounds")) {
                ImGui::SliderFloat("SFX Bus", &engine.sfxVolume, 0.0f, 1.0f);
                ImGui::SliderFloat("Music Bus", &engine.musicVolume, 0.0f, 1.0f);
                ImGui::InputText("Audio File", soundImportPath, sizeof(soundImportPath));
                ImGui::SameLine();
                if (ImGui::Button("Browse##sound")) {
                    std::string picked;
                    if (OpenFileDialog("Importar Audio",
                                       "--file-filter='Audio | *.wav *.ogg *.mp3 *.flac' --file-filter='All files | *'",
                                       "*.wav *.ogg *.mp3 *.flac|Audio",
                                       picked)) {
                        std::snprintf(soundImportPath, sizeof(soundImportPath), "%s", picked.c_str());
                        const char* bus = (soundBusIdx == 1) ? "music" : "sfx";
                        engine.ImportSound(soundImportPath, bus);
                    }
                }
                const char* buses[] = { "sfx", "music" };
                ImGui::Combo("Bus", &soundBusIdx, buses, 2);
                if (ImGui::Button("Import Sound")) {
                    engine.ImportSound(soundImportPath, buses[soundBusIdx]);
                }
                ImGui::Separator();
                for (auto& snd : engine.sounds) {
                    ImGui::Text("%s [%s]", snd.id.c_str(), snd.bus.c_str());
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("Play##" + snd.id).c_str())) {
                        engine.PlaySoundEx(snd.id, 1.0f, 1.0f);
                    }
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        // --- Console ---
        ImGui::Begin("Console");
        if (ImGui::Button("Clear")) engine.consoleLogs.clear();
        ImGui::SameLine();
        if (ImGui::Button("Reset View")) { engine.camOffset = { 0, 0 }; engine.camZoom = 1.0f; }
        ImGui::SameLine();
        ImGui::Text("Undo:%zu Redo:%zu", engine.undoStack.size(), engine.redoStack.size());
        ImGui::Separator();
        ImGui::BeginChild("ConsoleScroll");
        for (const auto& msg : engine.consoleLogs) ImGui::TextUnformatted(msg.c_str());
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        ImGui::End();

        
        ImGui::Begin("Project Browser");
        if (ImGui::CollapsingHeader("Rooms", ImGuiTreeNodeFlags_DefaultOpen)) {
            std::error_code ec;
            std::string rdir = engine.ProjectDir(engine.currentProject) + "/assets/rooms";
            if (std::filesystem::exists(rdir, ec)) {
                for (const auto& entry : std::filesystem::directory_iterator(rdir, ec)) {
                    if (entry.path().extension() == ".json") {
                        std::string stem = entry.path().stem().string();
                        if (ImGui::Selectable(("Room: " + stem).c_str(), engine.currentRoom == stem)) {
                            engine.LoadRoom(stem);
                            std::snprintf(roomBuf, sizeof(roomBuf), "%s", engine.currentRoom.c_str());
                        }
                    }
                }
            }
        }
        if (ImGui::CollapsingHeader("Scripts", ImGuiTreeNodeFlags_DefaultOpen)) {
            std::error_code ec;
            std::string sdir = engine.ProjectDir(engine.currentProject) + "/assets/scripts";
            if (std::filesystem::exists(sdir, ec)) {
                for (const auto& entry : std::filesystem::directory_iterator(sdir, ec)) {
                    if (entry.path().extension() == ".lua") {
                        std::string p = entry.path().generic_string();
                        if (ImGui::Selectable(p.c_str(), false)) {
                            if (auto* s = engine.GetSelected()) s->scriptPath = p;
                        }
                    }
                }
            }
        }
        ImGui::End();

        
        if (engine.showProjectHub) {
            static char newProjName[128] = "meu_jogo";
            static int newProjTemplate = 0;
            static std::string pendingDelete = "";

            ImGuiViewport* vp = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(720, 440), ImGuiCond_Always);

            ImGuiWindowFlags hubFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
            if (ImGui::Begin("LexixEngine Hub — Projetos", &engine.showProjectHub, hubFlags)) {
                ImGui::Columns(2, "hub_cols", true);

                // Coluna esquerda: Projetos existentes
                ImGui::TextUnformatted("Projetos salvos");
                ImGui::Separator();
                auto projs = engine.ListProjects();
                if (projs.empty()) {
                    ImGui::TextDisabled("Nenhum projeto criado ainda.");
                }
                for (const auto& p : projs) {
                    ImGui::PushID(p.c_str());
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("%s", p.c_str());
                    ImGui::SameLine(180);
                    if (ImGui::Button("Exportar")) {
                        engine.ExportProject(p);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Abrir")) {
                        engine.OpenProject(p);
                        std::snprintf(roomBuf, sizeof(roomBuf), "%s", engine.currentRoom.c_str());
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Apagar")) {
                        pendingDelete = p;
                    }
                    ImGui::PopID();
                }

                if (!pendingDelete.empty()) {
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "Apagar '%s'?", pendingDelete.c_str());
                    if (ImGui::Button("Confirmar Exclusao")) {
                        engine.DeleteProject(pendingDelete);
                        pendingDelete.clear();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Cancelar")) pendingDelete.clear();
                }

                ImGui::NextColumn();

                // Coluna direita: Criar novo projeto
                ImGui::TextUnformatted("Novo Projeto");
                ImGui::Separator();
                ImGui::InputText("Nome", newProjName, sizeof(newProjName));
                const char* templates[] = { "2D Platformer (Player + Chao + Moeda)", "Blank / UI" };
                ImGui::Combo("Template", &newProjTemplate, templates, 2);
                ImGui::Spacing();
                if (ImGui::Button("Criar e Abrir", ImVec2(-1, 38))) {
                    if (engine.CreateProject(newProjName, newProjTemplate)) {
                        std::snprintf(roomBuf, sizeof(roomBuf), "%s", engine.currentRoom.c_str());
                    }
                }
                ImGui::Spacing();
                if (ImGui::Button("Voltar para Editor", ImVec2(-1, 28))) {
                    engine.showProjectHub = false;
                }

                ImGui::Columns(1);
            }
            ImGui::End();
        }

                // LEXIX_VIEWPORT_PAN_ZOOM
        if (!engine.isPlaying) {
            ImGuiIO& io = ImGui::GetIO();
            bool vpFocusedOrHovered =
                ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) ||
                ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_ChildWindows);

            if (vpFocusedOrHovered) {
                float wheel = io.MouseWheel;
                if (wheel != 0.0f) {
                    float oldZoom = engine.camZoom;
                    engine.camZoom = std::clamp(engine.camZoom * (wheel > 0.0f ? 1.12f : 0.89f), 0.25f, 4.0f);
                    ImVec2 mp = ImGui::GetMousePos();
                    ImVec2 wp = ImGui::GetWindowPos();
                    float vx = mp.x - wp.x;
                    float vy = mp.y - wp.y;
                    float ratio = engine.camZoom / (oldZoom > 0.0001f ? oldZoom : 1.0f);
                    engine.camOffset.x = vx - (vx - engine.camOffset.x) * ratio;
                    engine.camOffset.y = vy - (vy - engine.camOffset.y) * ratio;
                }

                bool panDrag = ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f) ||
                               ((io.KeyShift || io.KeyCtrl) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f));
                if (panDrag) {
                    engine.camOffset.x += io.MouseDelta.x;
                    engine.camOffset.y += io.MouseDelta.y;
                }
            }
        }
        // LEXIX_VIEWPORT_PAN_ZOOM_END


        if (!engine.isPlaying && ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
            float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.0f) {
                engine.camZoom = std::clamp(engine.camZoom * (wheel > 0.0f ? 1.12f : 0.89f), 0.25f, 4.0f);
            }
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
                ImVec2 delta = ImGui::GetIO().MouseDelta;
                engine.camOffset.x += delta.x;
                engine.camOffset.y += delta.y;
            }
        }

        rlImGuiEnd();
        EndDrawing();
    }

    engine.Shutdown();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
