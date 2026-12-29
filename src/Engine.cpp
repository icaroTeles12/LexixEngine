#include "Engine.hpp"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cmath>

namespace fs = std::filesystem;

static Engine* g_engine = nullptr;
static GameObject* g_currentObj = nullptr;
static std::vector<std::string>* g_currentLogs = nullptr;

static std::string SanitizeFilename(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
            out.push_back((char)std::tolower((unsigned char)c));
        } else if (c == ' ' || c == '-') {
            out.push_back('_');
        }
    }
    if (out.empty()) out = "object";
    return out;
}

// --- Bindings Lua ---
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

static int l_is_key_pressed(lua_State* L) {
    int key = (int)luaL_checkinteger(L, 1);
    lua_pushboolean(L, IsKeyPressed(key));
    return 1;
}

static int l_move(lua_State* L) {
    float dx = (float)luaL_checknumber(L, 1);
    float dy = (float)luaL_checknumber(L, 2);
    if (!g_currentObj) return 0;

    if (dx != 0.0f) {
        g_currentObj->x += dx;
        if (g_engine) g_engine->ResolveCollisions(*g_currentObj, true);
    }
    if (dy != 0.0f) {
        g_currentObj->y += dy;
        if (g_engine) g_engine->ResolveCollisions(*g_currentObj, false);
    }
    return 0;
}

static int l_set_pos(lua_State* L) {
    float x = (float)luaL_checknumber(L, 1);
    float y = (float)luaL_checknumber(L, 2);
    if (g_currentObj) {
        g_currentObj->x = x;
        g_currentObj->y = y;
    }
    return 0;
}

static int l_get_pos(lua_State* L) {
    if (!g_currentObj) {
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        return 2;
    }
    lua_pushnumber(L, g_currentObj->x);
    lua_pushnumber(L, g_currentObj->y);
    return 2;
}

static int l_set_vel(lua_State* L) {
    float vx = (float)luaL_checknumber(L, 1);
    float vy = (float)luaL_checknumber(L, 2);
    if (g_currentObj) {
        g_currentObj->vx = vx;
        g_currentObj->vy = vy;
    }
    return 0;
}

static void RegisterLuaBindings(lua_State* L) {
    lua_register(L, "log", l_log);
    lua_register(L, "is_key_down", l_is_key_down);
    lua_register(L, "is_key_pressed", l_is_key_pressed);
    lua_register(L, "move", l_move);
    lua_register(L, "set_pos", l_set_pos);
    lua_register(L, "get_pos", l_get_pos);
    lua_register(L, "set_vel", l_set_vel);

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

// --- GameObject ---
void GameObject::LoadTextureIfNeeded(std::vector<std::string>& consoleLogs) {
    if (texturePath.empty()) {
        textureLoaded = false;
        return;
    }
    if (!fs::exists(texturePath)) {
        if (textureLoaded) {
            UnloadTexture(texture);
            textureLoaded = false;
        }
        consoleLogs.push_back("[TEX WARN] Arquivo nao encontrado: " + texturePath);
        return;
    }
    if (textureLoaded) {
        UnloadTexture(texture);
        textureLoaded = false;
    }
    texture = LoadTexture(texturePath.c_str());
    textureLoaded = (texture.id != 0);
    if (!textureLoaded) {
        consoleLogs.push_back("[TEX ERROR] Falha ao carregar: " + texturePath);
    }
}

void GameObject::UnloadTextureIfNeeded() {
    if (textureLoaded && texture.id != 0) {
        UnloadTexture(texture);
        texture = {};
        textureLoaded = false;
    }
}

void GameObject::LoadScript(std::vector<std::string>& consoleLogs) {
    UnloadScript();
    if (scriptPath.empty()) return;

    L = luaL_newstate();
    luaL_openlibs(L);
    RegisterLuaBindings(L);

    g_currentObj = this;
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

void GameObject::UnloadScript() {
    if (L) {
        lua_close(L);
        L = nullptr;
    }
    scriptLoaded = false;
}

void GameObject::UpdateScript(float dt, std::vector<std::string>& consoleLogs) {
    if (!scriptLoaded || !L || !active) return;

    g_currentObj = this;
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

// --- Engine ---
Engine::Engine() { g_engine = this; }
Engine::~Engine() { Shutdown(); }

const char* Engine::KindToString(ObjectKind kind) {
    switch (kind) {
        case ObjectKind::Player:   return "Player";
        case ObjectKind::Solid:    return "Solid";
        case ObjectKind::ImageObj: return "Image";
        case ObjectKind::Generic:
        default:                   return "Generic";
    }
}

std::string Engine::CreateDefaultScriptForKind(const std::string& name, ObjectKind kind) {
    fs::create_directories("assets/scripts");
    std::string filename = "assets/scripts/" + SanitizeFilename(name) + "_" + std::to_string(nextId) + ".lua";

    std::ofstream out(filename);
    if (kind == ObjectKind::Player) {
        out << "-- Script do Player (edite no VS Code)\n"
            << "speed = 260.0\n"
            << "gravity = 700.0\n"
            << "vy = 0.0\n\n"
            << "function on_start()\n"
            << "    log(\"Player ativo!\")\n"
            << "end\n\n"
            << "function on_update(dt)\n"
            << "    local dx = 0\n"
            << "    if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx = dx + 1 end\n"
            << "    if is_key_down(KEY_LEFT)  or is_key_down(KEY_A) then dx = dx - 1 end\n\n"
            << "    vy = vy + gravity * dt\n"
            << "    if is_key_pressed(KEY_SPACE) or is_key_pressed(KEY_W) or is_key_pressed(KEY_UP) then\n"
            << "        vy = -340.0\n"
            << "    end\n\n"
            << "    local old_y = select(2, get_pos())\n"
            << "    move(dx * speed * dt, vy * dt)\n"
            << "    local new_y = select(2, get_pos())\n"
            << "    if math.abs(new_y - (old_y + vy * dt)) > 0.5 then\n"
            << "        vy = 0.0\n"
            << "    end\n"
            << "end\n";
    } else if (kind == ObjectKind::Solid) {
        out << "-- Script do Solid (opcional)\n"
            << "function on_start()\n"
            << "    log(\"Solid pronto.\")\n"
            << "end\n\n"
            << "function on_update(dt)\n"
            << "end\n";
    } else if (kind == ObjectKind::ImageObj) {
        out << "-- Script de Image (animacao / parallax / UI)\n"
            << "t = 0.0\n"
            << "function on_update(dt)\n"
            << "    t = t + dt\n"
            << "end\n";
    } else {
        out << "-- Script Generic\n"
            << "function on_start()\n"
            << "    log(\"Generic iniciado.\")\n"
            << "end\n\n"
            << "function on_update(dt)\n"
            << "end\n";
    }
    out.close();
    return filename;
}

void Engine::Init() {
    viewportTex = LoadRenderTexture(960, 540);
    Log("LexixEngine pronto: objetos tipados (Player, Solid, Image, Generic).");

    auto* player = AddObject("Player", ObjectKind::Player, 120.0f, 120.0f, 48.0f, 48.0f);
    player->scriptPath = CreateDefaultScriptForKind("Player", ObjectKind::Player);

    auto* ground = AddObject("Ground", ObjectKind::Solid, 0.0f, 390.0f, 960.0f, 48.0f);
    ground->color = { 65, 185, 115, 255 };

    auto* wall = AddObject("Block", ObjectKind::Solid, 420.0f, 310.0f, 64.0f, 80.0f);
    wall->color = { 130, 140, 165, 255 };

    auto* banner = AddObject("Banner", ObjectKind::ImageObj, 620.0f, 90.0f, 180.0f, 90.0f);
    banner->color = { 210, 140, 60, 255 };

    selectedObjectId = player->id;
}

void Engine::Shutdown() {
    StopPlayMode();
    for (auto& obj : objects) {
        obj.UnloadTextureIfNeeded();
    }
    if (viewportTex.id != 0) {
        UnloadRenderTexture(viewportTex);
        viewportTex.id = 0;
    }
}

void Engine::Log(const std::string& msg) {
    consoleLogs.push_back(msg);
}

GameObject* Engine::AddObject(const std::string& name, ObjectKind kind, float x, float y, float w, float h) {
    GameObject obj;
    obj.id = nextId++;
    obj.name = name;
    obj.kind = kind;
    obj.x = x;
    obj.y = y;
    obj.width = w;
    obj.height = h;

    switch (kind) {
        case ObjectKind::Player:
            obj.color = { 70, 175, 255, 255 };
            obj.solid = false;
            break;
        case ObjectKind::Solid:
            obj.color = { 120, 135, 155, 255 };
            obj.solid = true;
            break;
        case ObjectKind::ImageObj:
            obj.color = { 235, 195, 90, 255 };
            obj.solid = false;
            break;
        case ObjectKind::Generic:
        default:
            obj.color = { 195, 115, 245, 255 };
            obj.solid = false;
            break;
    }

    objects.push_back(obj);
    return &objects.back();
}

void Engine::RemoveSelected() {
    if (isPlaying || selectedObjectId == -1) return;
    auto it = std::remove_if(objects.begin(), objects.end(), [&](const GameObject& o) {
        return o.id == selectedObjectId;
    });
    if (it != objects.end()) {
        it->UnloadTextureIfNeeded();
        objects.erase(it, objects.end());
        selectedObjectId = objects.empty() ? -1 : objects.front().id;
    }
}

GameObject* Engine::GetSelected() {
    for (auto& o : objects) {
        if (o.id == selectedObjectId) return &o;
    }
    return nullptr;
}

bool Engine::CheckAABB(const GameObject& a, const GameObject& b) const {
    return (a.x < b.x + b.width) && (a.x + a.width > b.x) &&
           (a.y < b.y + b.height) && (a.y + a.height > b.y);
}

void Engine::ResolveCollisions(GameObject& actor, bool axisX) {
    for (const auto& other : objects) {
        if (&other == &actor || !other.active || !other.solid) continue;
        if (!CheckAABB(actor, other)) continue;

        if (axisX) {
            if (actor.x + actor.width * 0.5f < other.x + other.width * 0.5f) {
                actor.x = other.x - actor.width;
            } else {
                actor.x = other.x + other.width;
            }
        } else {
            if (actor.y + actor.height * 0.5f < other.y + other.height * 0.5f) {
                actor.y = other.y - actor.height;
            } else {
                actor.y = other.y + other.height;
            }
        }
    }
}

void Engine::StartPlayMode() {
    if (isPlaying) return;
    backupObjects = objects;
    for (auto& b : backupObjects) {
        b.L = nullptr;
        b.scriptLoaded = false;
        b.textureLoaded = false;
    }
    isPlaying = true;
    Log("--- PLAY MODE ---");
    for (auto& obj : objects) {
        obj.LoadTextureIfNeeded(consoleLogs);
        obj.LoadScript(consoleLogs);
    }
}

void Engine::StopPlayMode() {
    if (!isPlaying) return;
    for (auto& obj : objects) {
        obj.UnloadScript();
        obj.UnloadTextureIfNeeded();
    }
    objects = backupObjects;
    for (auto& obj : objects) {
        obj.LoadTextureIfNeeded(consoleLogs);
    }
    isPlaying = false;
    Log("--- EDIT MODE ---");
}

void Engine::Update(float dt) {
    if (!isPlaying) return;
    for (auto& obj : objects) {
        obj.UpdateScript(dt, consoleLogs);
    }
}

void Engine::RenderSceneToViewport() {
    BeginTextureMode(viewportTex);
    ClearBackground({ 28, 30, 36, 255 });

    // Grid com pan/zoom
    int step = (int)(40 * camZoom);
    if (step < 12) step = 12;
    int ox = (int)camOffset.x % step;
    int oy = (int)camOffset.y % step;
    for (int x = ox; x < viewportTex.texture.width; x += step) {
        DrawLine(x, 0, x, viewportTex.texture.height, { 42, 45, 54, 255 });
    }
    for (int y = oy; y < viewportTex.texture.height; y += step) {
        DrawLine(0, y, viewportTex.texture.width, y, { 42, 45, 54, 255 });
    }

    for (auto& obj : objects) {
        if (!obj.active) continue;

        float rx = obj.x * camZoom + camOffset.x;
        float ry = obj.y * camZoom + camOffset.y;
        float rw = obj.width * camZoom;
        float rh = obj.height * camZoom;

        if (obj.kind == ObjectKind::ImageObj && obj.textureLoaded) {
            Rectangle src = { 0, 0, (float)obj.texture.width, (float)obj.texture.height };
            Rectangle dst = { rx, ry, rw, rh };
            DrawTexturePro(obj.texture, src, dst, { 0, 0 }, 0.0f, obj.color);
        } else {
            DrawRectangleRec({ rx, ry, rw, rh }, obj.color);
            if (obj.kind == ObjectKind::ImageObj) {
                DrawRectangleLinesEx({ rx, ry, rw, rh }, 1.5f, RAYWHITE);
                DrawText("IMG", (int)(rx + 6), (int)(ry + 6), 14, RAYWHITE);
            }
        }

        if (!isPlaying && obj.id == selectedObjectId) {
            DrawRectangleLinesEx({ rx - 2, ry - 2, rw + 4, rh + 4 }, 2.0f, YELLOW);
        }
    }

    EndTextureMode();
}
