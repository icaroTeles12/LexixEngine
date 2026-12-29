#include "Engine.hpp"

static Entity* g_currentEntity = nullptr;
static std::vector<std::string>* g_currentLogs = nullptr;

static int l_log(lua_State* L) {
    const char* msg = luaL_checkstring(L, 1);
    if (g_currentLogs) g_currentLogs->push_back(std::string("[LUA] ") + msg);
    return 0;
}

static int l_is_key_down(lua_State* L) {
    int key = (int)luaL_checkinteger(L, 1);
    lua_pushboolean(L, IsKeyDown(key));
    return 1;
}

static int l_move_entity(lua_State* L) {
    float dx = (float)luaL_checknumber(L, 1);
    float dy = (float)luaL_checknumber(L, 2);
    if (g_currentEntity) {
        g_currentEntity->x += dx;
        g_currentEntity->y += dy;
    }
    return 0;
}

static void RegisterLuaBindings(lua_State* L) {
    lua_register(L, "log", l_log);
    lua_register(L, "is_key_down", l_is_key_down);
    lua_register(L, "move_entity", l_move_entity);

    lua_pushinteger(L, KEY_RIGHT); lua_setglobal(L, "KEY_RIGHT");
    lua_pushinteger(L, KEY_LEFT);  lua_setglobal(L, "KEY_LEFT");
    lua_pushinteger(L, KEY_UP);    lua_setglobal(L, "KEY_UP");
    lua_pushinteger(L, KEY_DOWN);  lua_setglobal(L, "KEY_DOWN");
    lua_pushinteger(L, KEY_W);     lua_setglobal(L, "KEY_W");
    lua_pushinteger(L, KEY_A);     lua_setglobal(L, "KEY_A");
    lua_pushinteger(L, KEY_S);     lua_setglobal(L, "KEY_S");
    lua_pushinteger(L, KEY_D);     lua_setglobal(L, "KEY_D");
    lua_pushinteger(L, KEY_SPACE); lua_setglobal(L, "KEY_SPACE");
}

void Entity::LoadScript(std::vector<std::string>& consoleLogs) {
    UnloadScript();
    if (scriptPath.empty()) return;

    L = luaL_newstate();
    luaL_openlibs(L);
    RegisterLuaBindings(L);

    g_currentEntity = this;
    g_currentLogs = &consoleLogs;

    if (luaL_dofile(L, scriptPath.c_str()) != LUA_OK) {
        consoleLogs.push_back(std::string("[LUA ERROR] ") + lua_tostring(L, -1));
        UnloadScript();
        return;
    }

    lua_getglobal(L, "on_start");
    if (lua_isfunction(L, -1)) {
        if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
            consoleLogs.push_back(std::string("[LUA ERROR] ") + lua_tostring(L, -1));
        }
    } else {
        lua_pop(L, 1);
    }
    scriptLoaded = true;
}

void Entity::UnloadScript() {
    if (L) { lua_close(L); L = nullptr; }
    scriptLoaded = false;
}

void Entity::UpdateScript(float dt, std::vector<std::string>& consoleLogs) {
    if (!scriptLoaded || !L || !active) return;
    g_currentEntity = this;
    g_currentLogs = &consoleLogs;

    lua_getglobal(L, "on_update");
    if (lua_isfunction(L, -1)) {
        lua_pushnumber(L, dt);
        if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
            consoleLogs.push_back(std::string("[LUA ERROR] ") + lua_tostring(L, -1));
        }
    } else {
        lua_pop(L, 1);
    }
}

Engine::Engine() {}
Engine::~Engine() { Shutdown(); }

void Engine::Init() {
    viewportTex = LoadRenderTexture(800, 450);
    Log("LexixEngine inicializada.");
    AddEntity("Player", 100.0f, 100.0f, { 70, 175, 255, 255 }, "assets/scripts/player.lua");
    AddEntity("Ground", 0.0f, 340.0f, { 60, 200, 110, 255 }, "");
    entities[1].width = 800.0f;
    entities[1].height = 40.0f;
    selectedEntityId = 1;
}

void Engine::Shutdown() {
    StopPlayMode();
    if (viewportTex.id != 0) {
        UnloadRenderTexture(viewportTex);
        viewportTex.id = 0;
    }
}

void Engine::Log(const std::string& msg) { consoleLogs.push_back(msg); }

void Engine::AddEntity(const std::string& name, float x, float y, Color col, const std::string& script) {
    Entity e;
    e.id = nextId++;
    e.name = name;
    e.x = x;
    e.y = y;
    e.color = col;
    e.scriptPath = script;
    entities.push_back(e);
}

Entity* Engine::GetSelected() {
    for (auto& e : entities) if (e.id == selectedEntityId) return &e;
    return nullptr;
}

void Engine::StartPlayMode() {
    if (isPlaying) return;
    backupEntities = entities;
    for (auto& b : backupEntities) b.L = nullptr;
    isPlaying = true;
    Log("--- PLAY MODE ---");
    for (auto& e : entities) e.LoadScript(consoleLogs);
}

void Engine::StopPlayMode() {
    if (!isPlaying) return;
    for (auto& e : entities) e.UnloadScript();
    entities = backupEntities;
    isPlaying = false;
    Log("--- EDIT MODE ---");
}

void Engine::Update(float dt) {
    if (isPlaying) {
        for (auto& e : entities) e.UpdateScript(dt, consoleLogs);
    }
}

void Engine::RenderSceneToViewport() {
    BeginTextureMode(viewportTex);
    ClearBackground({ 34, 36, 42, 255 });
    for (int x = 0; x < 800; x += 40) DrawLine(x, 0, x, 450, { 45, 48, 56, 255 });
    for (int y = 0; y < 450; y += 40) DrawLine(0, y, 800, y, { 45, 48, 56, 255 });

    for (auto& e : entities) {
        if (!e.active) continue;
        DrawRectangle((int)e.x, (int)e.y, (int)e.width, (int)e.height, e.color);
        if (!isPlaying && e.id == selectedEntityId) {
            DrawRectangleLinesEx({ e.x - 2, e.y - 2, e.width + 4, e.height + 4 }, 2.0f, YELLOW);
        }
    }
    EndTextureMode();
}
