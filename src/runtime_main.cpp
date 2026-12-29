#include "raylib.h"
#include "Engine.hpp"
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc >= 3 && std::string(argv[1]) == "--validate") {
        Engine validator;
        std::vector<std::string> issues;
        bool ok = validator.ValidateRoomFile(argv[2], issues);
        for (const auto& issue : issues) std::cerr << "[VALIDATE] " << issue << "\n";
        std::cout << (ok ? "ROOM OK\n" : "ROOM WITH ISSUES\n");
        return ok ? 0 : 1;
    }

    std::string room = (argc > 1) ? argv[1] : "main";
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(960, 540, "LexixRuntime");
    SetTargetFPS(60);

    Engine engine;
    engine.Init(false, true);
    engine.currentRoom = room;
    engine.LoadRoom(room);
    engine.StartPlayMode();

    while (!WindowShouldClose()) {
        float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
        Vector2 mp = GetMousePosition();
        Vector2 vmp = { mp.x * (engine.viewportTex.texture.width / (sw > 0 ? sw : 1.0f)),
                       mp.y * (engine.viewportTex.texture.height / (sh > 0 ? sh : 1.0f)) };
        engine.UpdateUIInteractions(vmp, IsMouseButtonPressed(MOUSE_LEFT_BUTTON),
                                      IsMouseButtonDown(MOUSE_LEFT_BUTTON), IsMouseButtonReleased(MOUSE_LEFT_BUTTON));
        engine.Update(GetFrameTime());
        engine.RenderSceneToViewport();

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(engine.viewportTex.texture,
                       {0, 0, (float)engine.viewportTex.texture.width, -(float)engine.viewportTex.texture.height},
                       {0, 0, sw, sh}, {0, 0}, 0.0f, WHITE);
        EndDrawing();
    }

    engine.Shutdown();
    CloseWindow();
    return 0;
}
