#pragma once
#include <string>
#include <vector>
#include "raylib.h"

extern "C" {
    #include <lua.h>
    #include <lauxlib.h>
    #include <lualib.h>
}

struct Entity {
    int id;
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    float width = 50.0f;
    float height = 50.0f;
    Color color = { 80, 180, 255, 255 };
    std::string scriptPath = "";
    bool active = true;

    lua_State* L = nullptr;
    bool scriptLoaded = false;

    void LoadScript(std::vector<std::string>& consoleLogs);
    void UnloadScript();
    void UpdateScript(float dt, std::vector<std::string>& consoleLogs);
};

class Engine {
public:
    std::vector<Entity> entities;
    int selectedEntityId = -1;
    int nextId = 1;

    bool isPlaying = false;
    std::vector<std::string> consoleLogs;
    RenderTexture2D viewportTex{};

    Engine();
    ~Engine();

    void Init();
    void Shutdown();
    void Log(const std::string& msg);
    void AddEntity(const std::string& name, float x, float y, Color col, const std::string& script = "");
    Entity* GetSelected();

    void StartPlayMode();
    void StopPlayMode();
    void Update(float dt);
    void RenderSceneToViewport();

private:
    std::vector<Entity> backupEntities;
};
