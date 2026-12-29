#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include "raylib.h"

extern "C" {
    #include <lua.h>
    #include <lauxlib.h>
    #include <lualib.h>
}

enum class ObjectKind {
    Generic = 0,
    Player,
    Solid,
    ImageObj
};

struct GameObject {
    int id;
    std::string name;
    ObjectKind kind = ObjectKind::Generic;

    float x = 0.0f;
    float y = 0.0f;
    float width = 50.0f;
    float height = 50.0f;
    Color color = { 80, 180, 255, 255 };

    // Para ObjectKind::ImageObj (ou sprite opcional)
    std::string texturePath = "";
    Texture2D texture{};
    bool textureLoaded = false;

    // Comportamento / Script Lua
    std::string scriptPath = "";
    bool active = true;
    bool solid = false; // Solid bloqueia por padrao; outros podem ativar

    // Fisica basica opcional (usada em Player / Generic)
    float vx = 0.0f;
    float vy = 0.0f;

    lua_State* L = nullptr;
    bool scriptLoaded = false;

    void LoadTextureIfNeeded(std::vector<std::string>& consoleLogs);
    void UnloadTextureIfNeeded();

    void LoadScript(std::vector<std::string>& consoleLogs);
    void UnloadScript();
    void UpdateScript(float dt, std::vector<std::string>& consoleLogs);
};

class Engine {
public:
    std::vector<GameObject> objects;
    int selectedObjectId = -1;
    int nextId = 1;

    bool isPlaying = false;
    std::vector<std::string> consoleLogs;
    RenderTexture2D viewportTex{};

    // Camera/Pan do Viewport
    Vector2 camOffset = { 0.0f, 0.0f };
    float camZoom = 1.0f;

    Engine();
    ~Engine();

    void Init();
    void Shutdown();
    void Log(const std::string& msg);

    GameObject* AddObject(const std::string& name, ObjectKind kind, float x, float y, float w, float h);
    void RemoveSelected();
    GameObject* GetSelected();

    static const char* KindToString(ObjectKind kind);
    std::string CreateDefaultScriptForKind(const std::string& name, ObjectKind kind);

    void StartPlayMode();
    void StopPlayMode();
    void Update(float dt);
    void RenderSceneToViewport();

    // Helpers de colisao AABB
    bool CheckAABB(const GameObject& a, const GameObject& b) const;
    void ResolveCollisions(GameObject& actor, bool axisX);

private:
    std::vector<GameObject> backupObjects;
    std::unordered_map<std::string, Texture2D> textureCache;
};
