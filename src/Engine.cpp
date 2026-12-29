#include "Engine.hpp"
#include "nlohmann/json.hpp"
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>

namespace fs = std::filesystem;
using json = nlohmann::json;

static Engine* g_engine = nullptr;
static GameObject* g_currentObj = nullptr;
static std::vector<std::string>* g_currentLogs = nullptr;

static std::string SanitizeId(const std::string& s) {
    std::string out;
    for (char c : s) {
        unsigned char uc = (unsigned char)c;
        if (std::isalnum(uc) || c == '_') out.push_back((char)std::tolower(uc));
        else if (c == ' ' || c == '-') out.push_back('_');
    }
    return out.empty() ? "asset" : out;
}

static bool JsonBoolOrInt(const json& j, const char* key, bool defVal) {
    if (!j.contains(key) || j[key].is_null()) return defVal;
    const auto& v = j[key];
    if (v.is_boolean()) return v.get<bool>();
    if (v.is_number_integer() || v.is_number_unsigned()) return v.get<long long>() != 0;
    return defVal;
}

static float RandRange(float lo, float hi) {
    float t = (float)(std::rand() % 10001) / 10000.0f;
    return lo + (hi - lo) * t;
}

// --- Lua Bindings (expandidos) ---
static int l_log(lua_State* L) { if (g_currentLogs) g_currentLogs->push_back(std::string("[LUA] ") + luaL_checkstring(L, 1)); return 0; }
static int l_delta_time(lua_State* L) { lua_pushnumber(L, g_engine ? g_engine->lastDt : 0.016f); return 1; }
static int l_time(lua_State* L) { lua_pushnumber(L, g_engine ? g_engine->elapsedTime : 0.0f); return 1; }
static int l_is_key_down(lua_State* L) { lua_pushboolean(L, IsKeyDown((int)luaL_checkinteger(L, 1))); return 1; }
static int l_is_key_pressed(lua_State* L) { lua_pushboolean(L, IsKeyPressed((int)luaL_checkinteger(L, 1))); return 1; }
static int l_is_key_released(lua_State* L) { lua_pushboolean(L, IsKeyReleased((int)luaL_checkinteger(L, 1))); return 1; }
static int l_is_grounded(lua_State* L) { lua_pushboolean(L, (g_engine && g_currentObj) ? g_engine->IsObjectGrounded(*g_currentObj) : false); return 1; }

static int l_dist(lua_State* L) {
    float x1 = (float)luaL_checknumber(L, 1), y1 = (float)luaL_checknumber(L, 2);
    float x2 = (float)luaL_checknumber(L, 3), y2 = (float)luaL_checknumber(L, 4);
    lua_pushnumber(L, std::hypot(x2 - x1, y2 - y1)); return 1;
}
static int l_lerp(lua_State* L) {
    float a = (float)luaL_checknumber(L, 1), b = (float)luaL_checknumber(L, 2), t = (float)luaL_checknumber(L, 3);
    lua_pushnumber(L, a + (b - a) * t); return 1;
}
static int l_clamp(lua_State* L) {
    float v = (float)luaL_checknumber(L, 1), lo = (float)luaL_checknumber(L, 2), hi = (float)luaL_checknumber(L, 3);
    lua_pushnumber(L, std::clamp(v, lo, hi)); return 1;
}
static int l_rand_range(lua_State* L) {
    lua_pushnumber(L, RandRange((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2))); return 1;
}

static int l_move(lua_State* L) {
    if (!g_currentObj) return 0;
    float dx = (float)luaL_checknumber(L, 1), dy = (float)luaL_checknumber(L, 2);
    if (dx != 0.0f) { g_currentObj->x += dx; if (g_engine) g_engine->ResolveCollisions(*g_currentObj, true); }
    if (dy != 0.0f) { g_currentObj->y += dy; if (g_engine) g_engine->ResolveCollisions(*g_currentObj, false); }
    return 0;
}
static int l_set_pos(lua_State* L) {
    if (!g_currentObj) return 0;
    g_currentObj->x = (float)luaL_checknumber(L, 1); g_currentObj->y = (float)luaL_checknumber(L, 2); return 0;
}
static int l_get_pos(lua_State* L) {
    if (!g_currentObj) { lua_pushnumber(L, 0); lua_pushnumber(L, 0); return 2; }
    lua_pushnumber(L, g_currentObj->x); lua_pushnumber(L, g_currentObj->y); return 2;
}
static int l_set_vel(lua_State* L) {
    if (!g_currentObj) return 0;
    g_currentObj->vx = (float)luaL_checknumber(L, 1); g_currentObj->vy = (float)luaL_checknumber(L, 2); return 0;
}
static int l_get_vel(lua_State* L) {
    if (!g_currentObj) { lua_pushnumber(L, 0); lua_pushnumber(L, 0); return 2; }
    lua_pushnumber(L, g_currentObj->vx); lua_pushnumber(L, g_currentObj->vy); return 2;
}
static int l_set_size(lua_State* L) {
    if (!g_currentObj) return 0;
    g_currentObj->width = std::max(1.0f, (float)luaL_checknumber(L, 1));
    g_currentObj->height = std::max(1.0f, (float)luaL_checknumber(L, 2)); return 0;
}
static int l_get_name(lua_State* L) { lua_pushstring(L, g_currentObj ? g_currentObj->name.c_str() : ""); return 1; }
static int l_get_tag(lua_State* L) { lua_pushstring(L, g_currentObj ? g_currentObj->tag.c_str() : ""); return 1; }
static int l_set_tag(lua_State* L) { if (g_currentObj) g_currentObj->tag = luaL_checkstring(L, 1); return 0; }

static int l_global_set(lua_State* L) {
    if (!g_engine) return 0;
    const char* k = luaL_checkstring(L, 1);
    if (lua_isnumber(L, 2)) g_engine->globalVars[k] = std::to_string(lua_tonumber(L, 2));
    else if (lua_isboolean(L, 2)) g_engine->globalVars[k] = lua_toboolean(L, 2) ? "true" : "false";
    else g_engine->globalVars[k] = luaL_optstring(L, 2, "");
    return 0;
}
static int l_global_get(lua_State* L) {
    if (!g_engine) { lua_pushstring(L, ""); return 1; }
    auto it = g_engine->globalVars.find(luaL_checkstring(L, 1));
    lua_pushstring(L, it == g_engine->globalVars.end() ? luaL_optstring(L, 2, "") : it->second.c_str()); return 1;
}
static int l_global_num(lua_State* L) {
    float defV = (float)luaL_optnumber(L, 2, 0.0);
    if (!g_engine) { lua_pushnumber(L, defV); return 1; }
    auto it = g_engine->globalVars.find(luaL_checkstring(L, 1));
    if (it == g_engine->globalVars.end()) { lua_pushnumber(L, defV); return 1; }
    try { lua_pushnumber(L, std::stof(it->second)); } catch (...) { lua_pushnumber(L, defV); }
    return 1;
}
static int l_after(lua_State* L) {
    if (g_engine && g_currentObj) g_engine->timers.push_back({ g_currentObj->id, std::max(0.0f, (float)luaL_checknumber(L, 1)), luaL_checkstring(L, 2) });
    return 0;
}
static int l_cam_follow(lua_State* L) {
    if (g_engine) { g_engine->camFollowTarget = luaL_optstring(L, 1, ""); g_engine->camFollowLerp = (float)luaL_optnumber(L, 2, 6.0); }
    return 0;
}
static int l_cam_set(lua_State* L) {
    if (g_engine) { g_engine->camFollowTarget.clear(); g_engine->camOffset = { (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2) }; }
    return 0;
}
static int l_cam_zoom(lua_State* L) {
    if (g_engine) g_engine->camZoom = std::clamp((float)luaL_checknumber(L, 1), 0.25f, 4.0f);
    return 0;
}
static int l_cam_shake(lua_State* L) {
    if (g_engine) { g_engine->camShakePower = (float)luaL_checknumber(L, 1); g_engine->camShakeTimer = (float)luaL_optnumber(L, 2, 0.25); }
    return 0;
}
static int l_set_text(lua_State* L) {
    if (!g_engine) return 0;
    if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) o->text = luaL_checkstring(L, 2);
    else if (g_currentObj) g_currentObj->text = luaL_checkstring(L, 2);
    return 0;
}
static int l_get_text(lua_State* L) {
    const char* t = luaL_optstring(L, 1, "");
    if (g_engine && *t) if (auto* o = g_engine->FindObjectByName(t)) { lua_pushstring(L, o->text.c_str()); return 1; }
    lua_pushstring(L, g_currentObj ? g_currentObj->text.c_str() : ""); return 1;
}
static int l_set_bar(lua_State* L) {
    if (!g_engine) return 0;
    if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) {
        o->barValue = (float)luaL_checknumber(L, 2);
        if (lua_isnumber(L, 3)) o->barMax = std::max(0.001f, (float)lua_tonumber(L, 3));
    }
    return 0;
}
static int l_set_active(lua_State* L) {
    if (g_engine) if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) o->active = lua_toboolean(L, 2) != 0;
    return 0;
}
static int l_is_active(lua_State* L) {
    bool v = false; if (g_engine) if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) v = o->active;
    lua_pushboolean(L, v); return 1;
}
static int l_set_visible(lua_State* L) {
    if (g_engine) if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) o->visible = lua_toboolean(L, 2) != 0;
    return 0;
}
static int l_set_color(lua_State* L) {
    if (g_engine) if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) {
        o->color = { (unsigned char)std::clamp((int)luaL_checkinteger(L,2),0,255), (unsigned char)std::clamp((int)luaL_checkinteger(L,3),0,255),
                     (unsigned char)std::clamp((int)luaL_checkinteger(L,4),0,255), (unsigned char)std::clamp((int)luaL_optinteger(L,5,255),0,255) };
    }
    return 0;
}
static int l_set_depth(lua_State* L) {
    if (g_engine) if (auto* o = g_engine->FindObjectByName(luaL_checkstring(L, 1))) o->depth = (int)luaL_checkinteger(L, 2);
    return 0;
}
static int l_destroy(lua_State* L) {
    const char* t = luaL_optstring(L, 1, "");
    if (!g_engine) return 0;
    if (!*t && g_currentObj) { g_currentObj->active = false; return 0; }
    if (auto* o = g_engine->FindObjectByName(t)) o->active = false;
    return 0;
}
static int l_count_tag(lua_State* L) { lua_pushinteger(L, g_engine ? g_engine->CountByTag(luaL_checkstring(L, 1)) : 0); return 1; }
static int l_overlap_tag(lua_State* L) {
    if (!g_engine || !g_currentObj) { lua_pushnil(L); return 1; }
    const GameObject* hit = g_engine->FindOverlapByTag(*g_currentObj, luaL_checkstring(L, 1));
    if (!hit) { lua_pushnil(L); return 1; }
    lua_newtable(L);
    lua_pushstring(L, hit->name.c_str()); lua_setfield(L, -2, "name");
    lua_pushstring(L, hit->tag.c_str());  lua_setfield(L, -2, "tag");
    lua_pushnumber(L, hit->x); lua_setfield(L, -2, "x");
    lua_pushnumber(L, hit->y); lua_setfield(L, -2, "y");
    return 1;
}
static int l_has_tag_collision(lua_State* L) {
    bool hit = (g_engine && g_currentObj) ? (g_engine->FindOverlapByTag(*g_currentObj, luaL_checkstring(L, 1)) != nullptr) : false;
    lua_pushboolean(L, hit); return 1;
}
static int l_spawn_object(lua_State* L) {
    if (!g_engine) { lua_pushstring(L, ""); return 1; }
    const char* name = luaL_checkstring(L, 1);
    const char* tag = luaL_optstring(L, 2, "generic");
    float x = (float)luaL_optnumber(L, 3, 0.0), y = (float)luaL_optnumber(L, 4, 0.0);
    float w = (float)luaL_optnumber(L, 5, 32.0), h = (float)luaL_optnumber(L, 6, 32.0);
    auto* o = g_engine->AddObject(name, ObjectKind::Generic, x, y, w, h);
    o->tag = tag;
    lua_pushstring(L, o->name.c_str()); return 1;
}
static int l_spawn_burst(lua_State* L) {
    if (!g_engine) return 0;
    float x = (float)luaL_checknumber(L, 1), y = (float)luaL_checknumber(L, 2);
    int cnt = std::clamp((int)luaL_optinteger(L, 3, 12), 1, 200);
    Color c = { (unsigned char)std::clamp((int)luaL_optinteger(L,4,255),0,255), (unsigned char)std::clamp((int)luaL_optinteger(L,5,215),0,255),
                (unsigned char)std::clamp((int)luaL_optinteger(L,6,60),0,255), 255 };
    g_engine->SpawnBurst(x, y, cnt, c, (float)luaL_optnumber(L,7,160.0), (float)luaL_optnumber(L,8,0.45));
    return 0;
}
static int l_set_sprite(lua_State* L) {
    if (g_currentObj) { g_currentObj->spriteId = luaL_checkstring(L, 1); g_currentObj->currentFrame = 0; g_currentObj->animTimer = 0.0f; }
    return 0;
}
static int l_set_anim_state(lua_State* L) { if (g_currentObj) g_currentObj->animState = luaL_checkstring(L, 1); return 0; }
static int l_set_flip_x(lua_State* L) { if (g_currentObj) g_currentObj->flipX = lua_toboolean(L, 1) != 0; return 0; }
static int l_set_anim_speed(lua_State* L) { if (g_currentObj) g_currentObj->animSpeed = (float)luaL_checknumber(L, 1); return 0; }
static int l_play_sound(lua_State* L) {
    if (g_engine) g_engine->PlaySoundEx(luaL_checkstring(L, 1), (float)luaL_optnumber(L, 2, 1.0), (float)luaL_optnumber(L, 3, 1.0));
    return 0;
}
static int l_play_music(lua_State* L) { if (g_engine) g_engine->PlayMusicById(luaL_checkstring(L, 1), (float)luaL_optnumber(L, 2, 1.0)); return 0; }
static int l_stop_music(lua_State*) { if (g_engine) g_engine->StopMusic(); return 0; }
static int l_set_bus_volume(lua_State* L) {
    if (!g_engine) return 0;
    std::string bus = luaL_checkstring(L, 1); float v = std::clamp((float)luaL_checknumber(L, 2), 0.0f, 1.0f);
    if (bus == "music") g_engine->musicVolume = v; else g_engine->sfxVolume = v;
    return 0;
}
static int l_goto_room(lua_State* L) { if (g_engine) g_engine->RequestRoomChange(luaL_checkstring(L, 1)); return 0; }
static int l_raycast_solid(lua_State* L) {
    lua_pushboolean(L, g_engine ? g_engine->RaycastSolid((float)luaL_checknumber(L,1),(float)luaL_checknumber(L,2),(float)luaL_checknumber(L,3),(float)luaL_checknumber(L,4)) : false);
    return 1;
}
static int l_spawn_prefab(lua_State* L) {
    if (g_engine) g_engine->InstantiatePrefab(luaL_checkstring(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3));
    return 0;
}

static void RegisterLuaBindings(lua_State* L) {
    lua_register(L, "log", l_log); lua_register(L, "delta_time", l_delta_time); lua_register(L, "time", l_time);
    lua_register(L, "is_key_down", l_is_key_down); lua_register(L, "is_key_pressed", l_is_key_pressed); lua_register(L, "is_key_released", l_is_key_released);
    lua_register(L, "is_grounded", l_is_grounded);
    lua_register(L, "dist", l_dist); lua_register(L, "lerp", l_lerp); lua_register(L, "clamp", l_clamp); lua_register(L, "rand_range", l_rand_range);
    lua_register(L, "move", l_move); lua_register(L, "set_pos", l_set_pos); lua_register(L, "get_pos", l_get_pos);
    lua_register(L, "set_vel", l_set_vel); lua_register(L, "get_vel", l_get_vel); lua_register(L, "set_size", l_set_size);
    lua_register(L, "get_name", l_get_name); lua_register(L, "get_tag", l_get_tag); lua_register(L, "set_tag", l_set_tag);
    lua_register(L, "global_set", l_global_set); lua_register(L, "global_get", l_global_get); lua_register(L, "global_num", l_global_num);
    lua_register(L, "after", l_after);
    lua_register(L, "cam_follow", l_cam_follow); lua_register(L, "cam_set", l_cam_set); lua_register(L, "cam_zoom", l_cam_zoom); lua_register(L, "cam_shake", l_cam_shake);
    lua_register(L, "set_text", l_set_text); lua_register(L, "get_text", l_get_text); lua_register(L, "set_bar", l_set_bar);
    lua_register(L, "set_active", l_set_active); lua_register(L, "is_active", l_is_active); lua_register(L, "set_visible", l_set_visible);
    lua_register(L, "set_color", l_set_color); lua_register(L, "set_depth", l_set_depth); lua_register(L, "destroy", l_destroy);
    lua_register(L, "count_tag", l_count_tag); lua_register(L, "overlap_tag", l_overlap_tag); lua_register(L, "has_tag_collision", l_has_tag_collision);
    lua_register(L, "spawn_object", l_spawn_object); lua_register(L, "spawn_burst", l_spawn_burst);
    lua_register(L, "set_sprite", l_set_sprite); lua_register(L, "set_anim_state", l_set_anim_state);
    lua_register(L, "set_flip_x", l_set_flip_x); lua_register(L, "set_anim_speed", l_set_anim_speed);
    lua_register(L, "play_sound", l_play_sound); lua_register(L, "play_music", l_play_music); lua_register(L, "stop_music", l_stop_music);
    lua_register(L, "set_bus_volume", l_set_bus_volume);
    lua_register(L, "goto_room", l_goto_room); lua_register(L, "raycast_solid", l_raycast_solid); lua_register(L, "spawn_prefab", l_spawn_prefab);

    lua_pushinteger(L, KEY_RIGHT); lua_setglobal(L, "KEY_RIGHT"); lua_pushinteger(L, KEY_LEFT); lua_setglobal(L, "KEY_LEFT");
    lua_pushinteger(L, KEY_UP);    lua_setglobal(L, "KEY_UP");    lua_pushinteger(L, KEY_DOWN); lua_setglobal(L, "KEY_DOWN");
    lua_pushinteger(L, KEY_W);     lua_setglobal(L, "KEY_W");     lua_pushinteger(L, KEY_A);    lua_setglobal(L, "KEY_A");
    lua_pushinteger(L, KEY_S);     lua_setglobal(L, "KEY_S");     lua_pushinteger(L, KEY_D);    lua_setglobal(L, "KEY_D");
    lua_pushinteger(L, KEY_SPACE); lua_setglobal(L, "KEY_SPACE"); lua_pushinteger(L, KEY_E);    lua_setglobal(L, "KEY_E");
}

// --- GameObject ---
void GameObject::LoadScript(std::vector<std::string>& consoleLogs) {
    UnloadScript();
    if (scriptPath.empty() || !fs::exists(scriptPath)) return;
    L = luaL_newstate(); luaL_openlibs(L); RegisterLuaBindings(L);
    g_currentObj = this; g_currentLogs = &consoleLogs;
    if (luaL_dofile(L, scriptPath.c_str()) != LUA_OK) { consoleLogs.push_back(std::string("[LUA ERR] ") + lua_tostring(L, -1)); UnloadScript(); return; }
    std::error_code ec; lastScriptWrite = fs::last_write_time(scriptPath, ec); hasScriptTime = !ec;
    CallNamed("on_start", consoleLogs); scriptLoaded = true;
}
void GameObject::UnloadScript() { if (L) { lua_close(L); L = nullptr; } scriptLoaded = false; hasScriptTime = false; }
void GameObject::CallNamed(const std::string& fn, std::vector<std::string>& consoleLogs) {
    if (!L || fn.empty()) return;
    g_currentObj = this; g_currentLogs = &consoleLogs;
    lua_getglobal(L, fn.c_str());
    if (lua_isfunction(L, -1)) { if (lua_pcall(L, 0, 0, 0) != LUA_OK) consoleLogs.push_back(std::string("[LUA ERR] ") + lua_tostring(L, -1)); }
    else lua_pop(L, 1);
}
void GameObject::UpdateScript(float dt, std::vector<std::string>& consoleLogs) {
    if (!active) return;
        if (!scriptPath.empty() && fs::exists(scriptPath)) {
        std::error_code ec; auto wt = fs::last_write_time(scriptPath, ec);
        if (!ec && (!hasScriptTime || wt != lastScriptWrite)) { LoadScript(consoleLogs); consoleLogs.push_back("[HOT-RELOAD] " + scriptPath); }
    }
    if (!scriptLoaded || !L) return;
        g_currentObj = this; g_currentLogs = &consoleLogs;
    lua_getglobal(L, "on_update");
    if (lua_isfunction(L, -1)) { lua_pushnumber(L, dt); if (lua_pcall(L, 1, 0, 0) != LUA_OK) consoleLogs.push_back(std::string("[LUA ERR] ") + lua_tostring(L, -1)); }
    else lua_pop(L, 1);
}
void GameObject::CallCollision(const GameObject& other, std::vector<std::string>& consoleLogs) {
    if (!scriptLoaded || !L || !active) return;
        g_currentObj = this; g_currentLogs = &consoleLogs;
    lua_getglobal(L, "on_collide");
    if (lua_isfunction(L, -1)) {
        lua_newtable(L); lua_pushstring(L, other.name.c_str()); lua_setfield(L, -2, "name");
        lua_pushstring(L, other.tag.c_str()); lua_setfield(L, -2, "tag"); lua_pushinteger(L, other.id); lua_setfield(L, -2, "id");
        if (lua_pcall(L, 1, 0, 0) != LUA_OK) consoleLogs.push_back(std::string("[LUA ERR] ") + lua_tostring(L, -1));
    } else lua_pop(L, 1);
}
void GameObject::CallTrigger(const GameObject& other, std::vector<std::string>& consoleLogs) {
    if (!scriptLoaded || !L || !active) return;
        g_currentObj = this; g_currentLogs = &consoleLogs;
    lua_getglobal(L, "on_trigger");
    if (lua_isfunction(L, -1)) {
        lua_newtable(L); lua_pushstring(L, other.name.c_str()); lua_setfield(L, -2, "name");
        lua_pushstring(L, other.tag.c_str()); lua_setfield(L, -2, "tag"); lua_pushinteger(L, other.id); lua_setfield(L, -2, "id");
        if (lua_pcall(L, 1, 0, 0) != LUA_OK) consoleLogs.push_back(std::string("[LUA ERR] ") + lua_tostring(L, -1));
    } else lua_pop(L, 1);
}
void GameObject::CallClick(std::vector<std::string>& consoleLogs) { if (scriptLoaded && L && active) CallNamed(onClickCallback.empty() ? "on_click" : onClickCallback, consoleLogs); }
void GameObject::CallChange(float value, std::vector<std::string>& consoleLogs) {
    if (!scriptLoaded || !L || !active) return;
        g_currentObj = this; g_currentLogs = &consoleLogs;
    lua_getglobal(L, onChangeCallback.empty() ? "on_change" : onChangeCallback.c_str());
    if (lua_isfunction(L, -1)) { lua_pushnumber(L, value); if (lua_pcall(L, 1, 0, 0) != LUA_OK) consoleLogs.push_back(std::string("[LUA ERR] ") + lua_tostring(L, -1)); }
    else lua_pop(L, 1);
}

// --- Engine ---
Engine::Engine() { g_engine = this; }
Engine::~Engine() { Shutdown(); }

const char* Engine::KindToString(ObjectKind kind) {
    switch (kind) {
        case ObjectKind::Player: return "Player"; case ObjectKind::Solid: return "Solid";
        case ObjectKind::ImageObj: return "Image"; case ObjectKind::TextObj: return "Text";
        case ObjectKind::UIContainer: return "UI Panel"; case ObjectKind::UIButton: return "UI Button";
        case ObjectKind::UIProgressBar: return "ProgressBar"; case ObjectKind::UISlider: return "Slider";
        default: return "Generic";
    }
}

void Engine::Init(bool headlessAudio, bool createRenderTarget) {
    if (createRenderTarget) { viewportTex = LoadRenderTexture(960, 540); ownsRenderTarget = true; }
    if (!headlessAudio) { InitAudioDevice(); audioReady = IsAudioDeviceReady(); }
    AddTileLayer("Ground", 30, 17, 32, -10);
    AddTileLayer("Decor",  30, 17, 32,  5);

    if (!LoadRoom(currentRoom)) {
        auto* p = AddObject("Player", ObjectKind::Player, 128, 160, 48, 48);
        p->tag = "player"; p->depth = 10; p->scriptPath = CreateDefaultScriptForKind("Player", ObjectKind::Player);
        auto* g = AddObject("Ground", ObjectKind::Solid, 0, 448, 960, 48); g->tag = "solid"; g->depth = 0;
        auto* coin = AddObject("Moeda_1", ObjectKind::Generic, 360, 390, 28, 28); coin->tag = "pickup"; coin->isTrigger = true; coin->color = {250,215,65,255}; coin->depth = 8;
        auto* hud = AddObject("HUD_Title", ObjectKind::TextObj, 24, 18, 260, 32); hud->text = "LexixEngine HUD"; hud->uiFixed = true; hud->depth = 100;
        auto* hp = AddObject("HP_Bar", ObjectKind::UIProgressBar, 24, 52, 180, 18); hp->uiFixed = true; hp->depth = 100;
        auto* btn = AddObject("Btn_Action", ObjectKind::UIButton, 24, 82, 150, 36); btn->text = "Testar UI"; btn->uiFixed = true; btn->depth = 101;
        btn->scriptPath = CreateDefaultScriptForKind("Btn_Action", ObjectKind::UIButton);
        SelectSingle(p->id);
        SaveRoom(currentRoom);
    }
}

void Engine::Shutdown() {
    StopPlayMode(); UnloadAllAssets(); particles.clear();
    if (ownsRenderTarget && viewportTex.id != 0) { UnloadRenderTexture(viewportTex); viewportTex.id = 0; ownsRenderTarget = false; }
    if (audioReady) { CloseAudioDevice(); audioReady = false; }
}

void Engine::Log(const std::string& msg) { consoleLogs.push_back(msg); }

bool Engine::ValidateRoomFile(const std::string& roomPathOrName, std::vector<std::string>& issues) const {
    fs::path p(roomPathOrName);
    if (!fs::exists(p)) p = RoomPath(roomPathOrName);
    if (!fs::exists(p)) { issues.push_back("Room nao encontrada: " + roomPathOrName); return false; }
    std::ifstream in(p); json j;
    try { in >> j; } catch (const std::exception& e) { issues.push_back(std::string("JSON invalido: ") + e.what()); return false; }

    auto checkList = [&](const char* field) {
        if (!j.contains(field) || !j[field].is_array()) return;
        for (const auto& item : j[field]) {
            std::string ap = item.value("path", "");
            if (!ap.empty() && !fs::exists(ap)) issues.push_back(std::string(field) + " ausente: " + ap);
        }
    };
    checkList("sprites"); checkList("sounds"); checkList("musics");
    if (j.contains("objects") && j["objects"].is_array()) {
        for (const auto& o : j["objects"]) {
            std::string sp = o.value("script", "");
            if (!sp.empty() && !fs::exists(sp)) issues.push_back("script ausente: " + sp);
        }
    }
    return issues.empty();
}

void Engine::PushUndoSnapshot() {
    SceneSnapshot snap{ objects, tileLayers, nextId };
    for (auto& o : snap.objects) { o.L = nullptr; o.scriptLoaded = false; }
    undoStack.push_back(snap); if (undoStack.size() > 32) undoStack.erase(undoStack.begin()); redoStack.clear();
}
void Engine::Undo() {
    if (isPlaying || undoStack.empty()) return;
    SceneSnapshot cur{ objects, tileLayers, nextId }; for (auto& o : cur.objects) { o.L = nullptr; o.scriptLoaded = false; }
    redoStack.push_back(cur); auto prev = undoStack.back(); undoStack.pop_back();
    objects = prev.objects; tileLayers = prev.tileLayers; nextId = prev.nextId;
}
void Engine::Redo() {
    if (isPlaying || redoStack.empty()) return;
    SceneSnapshot cur{ objects, tileLayers, nextId }; for (auto& o : cur.objects) { o.L = nullptr; o.scriptLoaded = false; }
    undoStack.push_back(cur); auto nxt = redoStack.back(); redoStack.pop_back();
    objects = nxt.objects; tileLayers = nxt.tileLayers; nextId = nxt.nextId;
}

void Engine::ClearSelection() { selectedIds.clear(); selectedObjectId = -1; }
void Engine::SelectSingle(int id) { selectedIds.clear(); selectedObjectId = id; if (id != -1) selectedIds.push_back(id); }
void Engine::ToggleSelection(int id) {
    if (id == -1) return;
        auto it = std::find(selectedIds.begin(), selectedIds.end(), id);
    if (it != selectedIds.end()) { selectedIds.erase(it); selectedObjectId = selectedIds.empty() ? -1 : selectedIds.back(); }
    else { selectedIds.push_back(id); selectedObjectId = id; }
}
bool Engine::IsSelected(int id) const { return id == selectedObjectId || std::find(selectedIds.begin(), selectedIds.end(), id) != selectedIds.end(); }
void Engine::MoveSelection(float dx, float dy) {
    for (auto& o : objects) {
        if (!o.locked && IsSelected(o.id)) { o.x += dx; o.y += dy; }
    }
}

SpriteAsset* Engine::FindSprite(const std::string& id) { for (auto& s : sprites) if (s.id==id||s.name==id) return &s; return nullptr; }
SoundAsset* Engine::FindSound(const std::string& id) { for (auto& s : sounds) if (s.id==id||s.name==id) return &s; return nullptr; }
MusicAsset* Engine::FindMusic(const std::string& id) { for (auto& m : musics) if (m.id==id||m.name==id) return &m; return nullptr; }
GameObject* Engine::FindObjectByName(const std::string& name) { for (auto& o : objects) if (o.active && o.name==name) return &o; return nullptr; }
GameObject* Engine::FindObjectById(int id) { for (auto& o : objects) if (o.id==id) return &o; return nullptr; }

int Engine::CountByTag(const std::string& tag) const {
    int c = 0; for (const auto& o : objects) if (o.active && o.tag == tag) ++c; return c;
}
const GameObject* Engine::FindOverlapByTag(const GameObject& actor, const std::string& tag) const {
    for (const auto& o : objects) if (&o != &actor && o.active && o.tag == tag && CheckAABB(actor, o)) return &o;
    return nullptr;
}

std::string Engine::NormalizeAssetPath(const std::string& rawPath) const {
    if (rawPath.empty()) return "";
    fs::path p(rawPath), cwd = fs::current_path();
    std::error_code ec;
    fs::path rel = fs::relative(p, cwd, ec);
    if (!ec && !rel.empty() && rel.string().rfind("..", 0) != 0) return rel.generic_string();
    return p.generic_string();
}

bool Engine::ImportSprite(const std::string& srcPath, int cols, int rows, float fps, bool loop) {
    fs::path p(srcPath);
    if (!fs::exists(p) || !fs::is_regular_file(p)) { Log("[SPRITE ERR] Nao existe: " + srcPath); return false; }
    fs::create_directories("assets/sprites");
    fs::path dst = fs::path("assets/sprites") / p.filename();
    std::error_code ec;
    if (fs::weakly_canonical(p, ec) != fs::weakly_canonical(dst, ec)) fs::copy_file(p, dst, fs::copy_options::overwrite_existing, ec);
    cols = std::max(1, cols); rows = std::max(1, rows);
    std::string id = SanitizeId(p.stem().string());
    SpriteAsset* a = FindSprite(id);
    if (!a) { sprites.push_back({}); a = &sprites.back(); a->id = id; a->name = p.stem().string(); }
    else if (a->loaded) { UnloadTexture(a->texture); a->loaded = false; }
    a->path = NormalizeAssetPath(dst.string()); a->cols = cols; a->rows = rows; a->frameCount = cols*rows;
    a->fps = std::max(0.1f, fps); a->loop = loop; a->failed = false;
    if (ownsRenderTarget) {
        a->texture = LoadTexture(a->path.c_str()); a->loaded = (a->texture.id != 0); a->failed = !a->loaded;
        if (a->loaded) { a->frameWidth = a->texture.width/cols; a->frameHeight = a->texture.height/rows; }
    }
    return !a->failed;
}

bool Engine::ImportSound(const std::string& srcPath, const std::string& bus) {
    fs::path p(srcPath);
    if (!fs::exists(p) || !fs::is_regular_file(p)) return false;
    fs::create_directories("assets/audio");
    fs::path dst = fs::path("assets/audio") / p.filename();
    std::error_code ec;
    if (fs::weakly_canonical(p, ec) != fs::weakly_canonical(dst, ec)) fs::copy_file(p, dst, fs::copy_options::overwrite_existing, ec);
    std::string id = SanitizeId(p.stem().string());
    SoundAsset* a = FindSound(id);
    if (!a) { sounds.push_back({}); a = &sounds.back(); a->id = id; a->name = p.stem().string(); }
    else if (a->loaded && audioReady) { UnloadSound(a->sound); a->loaded = false; }
    a->path = NormalizeAssetPath(dst.string()); a->bus = (bus == "music") ? "music" : "sfx"; a->failed = false;
    if (audioReady) { a->sound = LoadSound(a->path.c_str()); a->loaded = (a->sound.frameCount > 0); a->failed = !a->loaded; }
    return true;
}

bool Engine::ImportMusic(const std::string& srcPath, bool loop) {
    fs::path p(srcPath);
    if (!fs::exists(p) || !fs::is_regular_file(p)) return false;
    fs::create_directories("assets/audio");
    fs::path dst = fs::path("assets/audio") / p.filename();
    std::error_code ec;
    if (fs::weakly_canonical(p, ec) != fs::weakly_canonical(dst, ec)) fs::copy_file(p, dst, fs::copy_options::overwrite_existing, ec);
    std::string id = SanitizeId(p.stem().string());
    MusicAsset* a = FindMusic(id);
    if (!a) { musics.push_back({}); a = &musics.back(); a->id = id; a->name = p.stem().string(); }
    else if (a->loaded && audioReady) { UnloadMusicStream(a->music); a->loaded = false; }
    a->path = NormalizeAssetPath(dst.string()); a->loop = loop; a->failed = false;
    if (audioReady) { a->music = LoadMusicStream(a->path.c_str()); a->music.looping = loop; a->loaded = (a->music.ctxData != nullptr); a->failed = !a->loaded; }
    return true;
}

void Engine::UnloadAllAssets() {
    for (auto& s : sprites) if (s.loaded) { UnloadTexture(s.texture); s.loaded = false; }
    sprites.clear();
    for (auto& s : sounds) if (s.loaded && audioReady) { UnloadSound(s.sound); s.loaded = false; }
    sounds.clear();
    for (auto& m : musics) if (m.loaded && audioReady) { UnloadMusicStream(m.music); m.loaded = false; }
    musics.clear();
    activeMusicId.clear();
}

void Engine::PlaySoundEx(const std::string& key, float volMul, float pitch) {
    if (!audioReady) return;
        if (auto* s = FindSound(key); s && s->loaded && !s->failed) {
        SetSoundVolume(s->sound, std::clamp(s->volume * volMul * ((s->bus=="music")?musicVolume:sfxVolume), 0.0f, 1.0f));
        SetSoundPitch(s->sound, std::clamp(pitch, 0.25f, 3.0f)); PlaySound(s->sound);
    }
}
void Engine::PlayMusicById(const std::string& key, float vol) {
    if (!audioReady) return;
        StopMusic();
    if (auto* m = FindMusic(key); m && m->loaded && !m->failed) { SetMusicVolume(m->music, std::clamp(vol*musicVolume,0.0f,1.0f)); PlayMusicStream(m->music); activeMusicId = m->id; }
}
void Engine::StopMusic() {
    if (!audioReady || activeMusicId.empty()) return;
    if (auto* m = FindMusic(activeMusicId); m && m->loaded) StopMusicStream(m->music);
    activeMusicId.clear();
}

void Engine::SpawnBurst(float x, float y, int count, Color color, float speed, float life) {
    for (int i = 0; i < count; ++i) {
        float ang = RandRange(0.0f, 6.283185f), spd = RandRange(speed * 0.25f, speed);
        float lf = RandRange(life * 0.6f, life * 1.2f);
        particles.push_back({ x, y, std::cos(ang)*spd, std::sin(ang)*spd - 40.0f, RandRange(2.5f,6.5f), lf, lf, 260.0f, color });
    }
}

TileLayer* Engine::GetActiveTileLayer() { if (tileLayers.empty()) return nullptr; activeTileLayer = std::clamp(activeTileLayer,0,(int)tileLayers.size()-1); return &tileLayers[activeTileLayer]; }
int Engine::AddTileLayer(const std::string& name, int cols, int rows, int tileSize, int depth) {
    TileLayer l{ name, std::max(4,cols), std::max(4,rows), std::max(8,tileSize), depth, true, "", {}, {} };
    l.tiles.assign((size_t)l.cols*l.rows,-1); l.solidMask.assign((size_t)l.cols*l.rows,false); tileLayers.push_back(l); activeTileLayer=(int)tileLayers.size()-1; return activeTileLayer;
}
void Engine::ResizeTileLayer(int layerIdx, int cols, int rows, int tileSize) {
    if (layerIdx<0||layerIdx>=(int)tileLayers.size()) return; TileLayer& l=tileLayers[layerIdx];
    cols=std::max(4,cols); rows=std::max(4,rows); tileSize=std::max(8,tileSize);
    std::vector<int> nt((size_t)cols*rows,-1); std::vector<bool> ns((size_t)cols*rows,false);
    if (l.tiles.size()==(size_t)l.cols*l.rows && l.solidMask.size()==l.tiles.size()) {
        int mc=std::min(cols,l.cols), mr=std::min(rows,l.rows);
        for (int r=0;r<mr;++r) for (int c=0;c<mc;++c) { nt[(size_t)r*cols+c]=l.tiles[(size_t)r*l.cols+c]; ns[(size_t)r*cols+c]=l.solidMask[(size_t)r*l.cols+c]; }
    }
    l.cols=cols; l.rows=rows; l.tileSize=tileSize; l.tiles=std::move(nt); l.solidMask=std::move(ns);
}
void Engine::SetTileAt(int layerIdx, int col, int row, int frameIdx, bool solid) {
    if (layerIdx<0||layerIdx>=(int)tileLayers.size()) return; TileLayer& l=tileLayers[layerIdx];
    if (col<0||row<0||col>=l.cols||row>=l.rows) return;
        size_t idx=(size_t)row*l.cols+col; l.tiles[idx]=frameIdx; l.solidMask[idx]=(frameIdx>=0)?solid:false;
}
void Engine::PaintTileRect(int layerIdx, int c0, int r0, int c1, int r1, int frameIdx, bool solid) {
    if (c0>c1) std::swap(c0,c1);
    if (r0>r1) std::swap(r0,r1);
    for (int r=r0;r<=r1;++r) for (int c=c0;c<=c1;++c) SetTileAt(layerIdx,c,r,frameIdx,solid);
}
void Engine::FloodFillTile(int layerIdx, int col, int row, int frameIdx, bool solid) {
    if (layerIdx<0||layerIdx>=(int)tileLayers.size()) return; TileLayer& l=tileLayers[layerIdx];
    if (col<0||row<0||col>=l.cols||row>=l.rows) return;
        int target=l.tiles[(size_t)row*l.cols+col]; if (target==frameIdx) return;
        std::vector<std::pair<int,int>> st={{col,row}};
    while (!st.empty()) { auto [c,r]=st.back(); st.pop_back(); if (c<0||r<0||c>=l.cols||r>=l.rows) continue;
        size_t idx=(size_t)r*l.cols+c; if (l.tiles[idx]!=target) continue;
        l.tiles[idx]=frameIdx; l.solidMask[idx]=(frameIdx>=0)?solid:false;
        st.push_back({c+1,r}); st.push_back({c-1,r}); st.push_back({c,r+1}); st.push_back({c,r-1}); }
}
bool Engine::IsTileSolidAtWorld(float x, float y, float w, float h) const {
    for (const auto& l : tileLayers) { if (!l.visible) continue;
        int ts=l.tileSize;
        int c0=(int)std::floor(x/ts), c1=(int)std::floor((x+w-0.001f)/ts), r0=(int)std::floor(y/ts), r1=(int)std::floor((y+h-0.001f)/ts);
        for (int r=r0;r<=r1;++r) for (int c=c0;c<=c1;++c) if (c>=0&&r>=0&&c<l.cols&&r<l.rows&&l.solidMask[(size_t)r*l.cols+c]) return true; }
    return false;
}
bool Engine::RaycastSolid(float x0, float y0, float x1, float y1, float step) const {
    float dx=x1-x0, dy=y1-y0, dist=std::hypot(dx,dy); int steps=std::max(1,(int)(dist/std::max(1.0f,step)));
    for (int i=0;i<=steps;++i) { float t=(float)i/steps, px=x0+dx*t, py=y0+dy*t; if (IsTileSolidAtWorld(px,py,2,2)) return true;
        for (const auto& o : objects) if (o.active && o.solid && !o.isTrigger && px>=o.x && px<=o.x+o.width && py>=o.y && py<=o.y+o.height) return true; }
    return false;
}
bool Engine::IsObjectGrounded(const GameObject& obj, float probe) const {
    if (IsTileSolidAtWorld(obj.x+2, obj.y+obj.height+1, std::max(2.0f,obj.width-4), probe)) return true;
    GameObject foot=obj; foot.y+=probe; foot.height=probe;
    for (const auto& o : objects) if (&o!=&obj && o.active && o.solid && !o.isTrigger && CheckAABB(foot,o)) return true;
    return false;
}

GameObject* Engine::AddObject(const std::string& name, ObjectKind kind, float x, float y, float w, float h) {
    GameObject o; o.id=nextId++; o.name=name; o.kind=kind;
    o.tag=(kind==ObjectKind::Player)?"player":(kind==ObjectKind::Solid?"solid":"generic");
    o.x=x; o.y=y; o.width=w; o.height=h; o.solid=(kind==ObjectKind::Solid);
    o.uiFixed=(kind==ObjectKind::TextObj||kind==ObjectKind::UIContainer||kind==ObjectKind::UIButton||kind==ObjectKind::UIProgressBar||kind==ObjectKind::UISlider);
    if (kind==ObjectKind::TextObj) { o.text="Texto"; o.color={0,0,0,0}; }
    else if (kind==ObjectKind::UIContainer) o.color={35,38,48,215};
    else if (kind==ObjectKind::UIButton) { o.text="Botao"; o.color={60,115,190,255}; }
    else if (kind==ObjectKind::UIProgressBar) { o.color={32,36,44,230}; o.barFillColor={80,205,120,255}; }
    else if (kind==ObjectKind::UISlider) { o.color={45,50,62,240}; o.barFillColor={95,165,245,255}; }
    else if (kind==ObjectKind::Player) o.color={90,190,255,255};
    else if (kind==ObjectKind::Solid) o.color={125,140,165,255};
    objects.push_back(o); return &objects.back();
}
GameObject* Engine::DuplicateSelected() {
    if (isPlaying) return nullptr;
    GameObject* sel=GetSelected(); if (!sel) return nullptr;
    PushUndoSnapshot(); GameObject copy=*sel; copy.id=nextId++; copy.name=sel->name+"_copy"; copy.x+=16; copy.y+=16; copy.L=nullptr; copy.scriptLoaded=false;
    objects.push_back(copy); SelectSingle(copy.id); return &objects.back();
}
void Engine::RemoveSelected() {
    if (isPlaying || selectedIds.empty()) return; PushUndoSnapshot();
    objects.erase(std::remove_if(objects.begin(), objects.end(), [&](const GameObject& o){ return IsSelected(o.id); }), objects.end());
    ClearSelection(); if (!objects.empty()) SelectSingle(objects.front().id);
}
GameObject* Engine::GetSelected() { return FindObjectById(selectedObjectId); }
void Engine::SavePrefabFromSelected(const std::string& prefabName) {
    GameObject* s=GetSelected(); if (!s) return;
        prefabs.push_back({prefabName.empty()?s->name:prefabName,s->tag,s->kind,s->width,s->height,s->depth,s->solid,s->isTrigger,s->uiFixed,s->text,s->fontSize,s->spriteId,s->scriptPath,s->color});
}
GameObject* Engine::InstantiatePrefab(const std::string& prefabName, float x, float y) {
    for (const auto& pf : prefabs) if (pf.name==prefabName) {
        PushUndoSnapshot(); auto* o=AddObject(pf.name,pf.kind,x,y,pf.width,pf.height);
        o->tag=pf.tag; o->depth=pf.depth; o->solid=pf.solid; o->isTrigger=pf.isTrigger; o->uiFixed=pf.uiFixed; o->text=pf.text; o->fontSize=pf.fontSize; o->spriteId=pf.spriteId; o->scriptPath=pf.scriptPath; o->color=pf.color;
        if (isPlaying) o->LoadScript(consoleLogs);
        return o;
    }
    return nullptr;
}

Rectangle Engine::GetUIObjectRect(const GameObject& o) const {
    float vw=(float)viewportTex.texture.width, vh=(float)viewportTex.texture.height, x=o.x, y=o.y;
    if (o.uiFixed) {
        switch (o.uiAnchor) {
            case UIAnchor::TopCenter: x+=(vw-o.width)*0.5f; break;
            case UIAnchor::TopRight: x=vw-o.width-o.x; break;
            case UIAnchor::Center: x+=(vw-o.width)*0.5f; y+=(vh-o.height)*0.5f; break;
            case UIAnchor::BottomLeft: y=vh-o.height-o.y; break;
            case UIAnchor::BottomCenter: x+=(vw-o.width)*0.5f; y=vh-o.height-o.y; break;
            case UIAnchor::BottomRight: x=vw-o.width-o.x; y=vh-o.height-o.y; break;
            default: break;
        }
    }
    return {x,y,o.width,o.height};
}
void Engine::UpdateUIInteractions(Vector2 screenMouse, bool mousePressed, bool mouseDown, bool mouseReleased) {
    for (auto& o : objects) {
        if (!o.active || !o.visible || (o.kind!=ObjectKind::UIButton && o.kind!=ObjectKind::UISlider)) continue;
        Rectangle r=GetUIObjectRect(o); bool inside=(screenMouse.x>=r.x&&screenMouse.x<=r.x+r.width&&screenMouse.y>=r.y&&screenMouse.y<=r.y+r.height);
        o.uiHovered=inside;
        if (o.kind==ObjectKind::UIButton) {
            if (inside && mousePressed) o.uiPressed=true;
            if (o.uiPressed && mouseReleased) { if (inside) o.CallClick(consoleLogs); o.uiPressed=false; }
            if (!mouseDown) o.uiPressed=false;
        } else {
            if (inside && mousePressed) o.uiPressed=true;
            if (o.uiPressed && mouseDown) { float t=std::clamp((screenMouse.x-r.x)/std::max(1.0f,r.width),0.0f,1.0f), nv=o.sliderMin+t*(o.sliderMax-o.sliderMin);
                if (std::fabs(nv-o.sliderValue)>0.0001f) { o.sliderValue=nv; o.CallChange(nv,consoleLogs); } }
            if (mouseReleased || !mouseDown) o.uiPressed=false;
        }
    }
}

std::string Engine::CreateDefaultScriptForKind(const std::string& name, ObjectKind kind) {
    fs::create_directories("assets/scripts"); std::string path="assets/scripts/"+SanitizeId(name)+"_"+std::to_string(nextId)+".lua";
    std::ofstream out(path);
    if (kind==ObjectKind::Player) {
        out << "speed=240.0; gravity=760.0; vy=0.0; coyote=0.0; jump_buf=0.0\n"
            << "function on_start() cam_follow(\"Player\", 6.0) end\n"
            << "function on_update(dt)\n"
            << "  local dx=0; if is_key_down(KEY_RIGHT) or is_key_down(KEY_D) then dx=dx+1 end; if is_key_down(KEY_LEFT) or is_key_down(KEY_A) then dx=dx-1 end\n"
            << "  if dx~=0 then set_flip_x(dx<0); set_anim_state(\"run\") else set_anim_state(\"idle\") end\n"
            << "  coyote = is_grounded() and 0.12 or math.max(0, coyote-dt)\n"
            << "  jump_buf = is_key_pressed(KEY_SPACE) and 0.12 or math.max(0, jump_buf-dt)\n"
            << "  if jump_buf>0 and coyote>0 then vy=-360.0; jump_buf=0; coyote=0 end\n"
            << "  vy=vy+gravity*dt; move(dx*speed*dt, vy*dt)\n"
            << "end\n"
            << "function on_trigger(other) if other.tag==\"pickup\" then destroy(other.name); spawn_burst(other.x, other.y, 16, 250, 215, 60); cam_shake(5.0,0.15) end end\n";
    } else if (kind==ObjectKind::UIButton) out << "function on_click() log(\"Botao OK\"); set_text(\"HUD_Title\", \"Clicado!\") end\n";
    else out << "function on_start() end\nfunction on_update(dt) end\n";
    return path;
}

bool Engine::CheckAABB(const GameObject& a, const GameObject& b) const { return (a.x<b.x+b.width)&&(a.x+a.width>b.x)&&(a.y<b.y+b.height)&&(a.y+a.height>b.y); }
void Engine::ResolveCollisions(GameObject& actor, bool axisX) {
    for (auto& other : objects) {
        if (&other==&actor || !other.active || !CheckAABB(actor,other)) continue;
        if (other.isTrigger) { actor.CallTrigger(other,consoleLogs); other.CallTrigger(actor,consoleLogs); continue; }
        actor.CallCollision(other,consoleLogs); if (!other.solid) continue;
        if (axisX) actor.x=(actor.x+actor.width*0.5f<other.x+other.width*0.5f)?(other.x-actor.width):(other.x+other.width);
        else actor.y=(actor.y+actor.height*0.5f<other.y+other.height*0.5f)?(other.y-actor.height):(other.y+other.height);
    }
    if (IsTileSolidAtWorld(actor.x,actor.y,actor.width,actor.height)) {
        int guard=0; float step=axisX?(actor.x>0?-1.0f:1.0f):(actor.y>0?-1.0f:1.0f);
        while (IsTileSolidAtWorld(actor.x,actor.y,actor.width,actor.height)&&guard++<96) { if (axisX) actor.x+=step; else actor.y+=step; }
    }
}

void Engine::StartPlayMode(bool useOverrideSpawn, Vector2 overridePos) {
    if (isPlaying) return;
        backupSnapshot={objects,tileLayers,nextId};
    for (auto& b : backupSnapshot.objects) { b.L=nullptr; b.scriptLoaded=false; }
    timers.clear(); particles.clear(); isPlaying=true; playFromHereArmed=false;
    if (useOverrideSpawn) for (auto& o : objects) if (o.kind==ObjectKind::Player) { o.x=overridePos.x; o.y=overridePos.y; break; }
    for (auto& o : objects) { o.currentFrame=0; o.animTimer=0.0f; o.LoadScript(consoleLogs); }
}
void Engine::StopPlayMode() {
    if (!isPlaying) return;
        StopMusic(); timers.clear(); particles.clear();
    for (auto& o : objects) o.UnloadScript();
    objects=backupSnapshot.objects; tileLayers=backupSnapshot.tileLayers; nextId=backupSnapshot.nextId;
    camFollowTarget.clear(); camShakeTimer=0.0f; camShakePower=0.0f; isPlaying=false;
}
void Engine::RequestRoomChange(const std::string& roomName) { pendingRoomChange=roomName; }

void Engine::Update(float dt) {
    lastDt=dt; elapsedTime+=dt;
    if (audioReady && !activeMusicId.empty()) if (auto* m=FindMusic(activeMusicId); m&&m->loaded) UpdateMusicStream(m->music);
    if (!pendingRoomChange.empty()) { std::string t=pendingRoomChange; pendingRoomChange.clear(); SaveRoom(currentRoom); currentRoom=t; LoadRoom(currentRoom); timers.clear(); particles.clear(); if (isPlaying) for (auto& o : objects) o.LoadScript(consoleLogs); return; }

    for (int i=(int)particles.size()-1; i>=0; --i) {
        auto& p=particles[i]; p.life-=dt; if (p.life<=0.0f) { particles.erase(particles.begin()+i); continue; }
        p.vy+=p.gravity*dt; p.x+=p.vx*dt; p.y+=p.vy*dt;
    }

    if (!isPlaying) { autoSaveTimer+=dt; if (autoSaveTimer>=autoSaveInterval) { autoSaveTimer=0.0f; SaveRoom(currentRoom); } return; }
    for (int i=(int)timers.size()-1; i>=0; --i) { timers[i].remaining-=dt; if (timers[i].remaining<=0.0f) { TimerTask t=timers[i]; timers.erase(timers.begin()+i); if (auto* o=FindObjectById(t.ownerId)) o->CallNamed(t.callback,consoleLogs); } }
    for (auto& o : objects) {
        if (!o.active) continue;
        o.UpdateScript(dt,consoleLogs);
        if (!o.spriteId.empty()) if (auto* sp=FindSprite(o.spriteId); sp&&sp->loaded&&sp->frameCount>1&&o.animSpeed>0.0f) {
            o.animTimer+=dt*sp->fps*o.animSpeed; while (o.animTimer>=1.0f) { o.animTimer-=1.0f; o.currentFrame++; if (o.currentFrame>=sp->frameCount) o.currentFrame=sp->loop?0:(sp->frameCount-1); } }
    }
    if (!camFollowTarget.empty()) if (auto* tgt=FindObjectByName(camFollowTarget)) {
        float vw=(float)viewportTex.texture.width, vh=(float)viewportTex.texture.height;
        float tx=vw*0.5f-(tgt->x+tgt->width*0.5f)*camZoom, ty=vh*0.5f-(tgt->y+tgt->height*0.5f)*camZoom, a=std::clamp(camFollowLerp*dt,0.0f,1.0f);
        camOffset.x+=(tx-camOffset.x)*a; camOffset.y+=(ty-camOffset.y)*a;
        if (useRoomBounds) { float minX=vw-(roomBounds.x+roomBounds.width)*camZoom, minY=vh-(roomBounds.y+roomBounds.height)*camZoom;
            camOffset.x=std::clamp(camOffset.x,std::min(minX,0.0f),0.0f); camOffset.y=std::clamp(camOffset.y,std::min(minY,0.0f),0.0f); }
    }
    if (camShakeTimer>0.0f) camShakeTimer=std::max(0.0f,camShakeTimer-dt);
}

void Engine::RenderSceneToViewport() {
    float sx=0.0f, sy=0.0f;
    if (isPlaying && camShakeTimer>0.0f && camShakePower>0.0f) { sx=RandRange(-1,1)*camShakePower; sy=RandRange(-1,1)*camShakePower; }
    BeginTextureMode(viewportTex); ClearBackground({24,26,32,255});
    if (!bgSpriteId.empty()) if (auto* bg=FindSprite(bgSpriteId); bg&&bg->loaded&&!bg->failed)
        DrawTexturePro(bg->texture,{0,0,(float)bg->texture.width,(float)bg->texture.height},{camOffset.x*parallaxX,camOffset.y*parallaxY,(float)viewportTex.texture.width,(float)viewportTex.texture.height},{0,0},0,WHITE);
    if (!isPlaying && snapToGrid) { int step=std::max(8,(int)(gridSize*camZoom));
        for (int x=(int)camOffset.x%step;x<viewportTex.texture.width;x+=step) DrawLine(x,0,x,viewportTex.texture.height,{38,41,50,255});
        for (int y=(int)camOffset.y%step;y<viewportTex.texture.height;y+=step) DrawLine(0,y,viewportTex.texture.width,y,{38,41,50,255}); }

    struct DrawItem { int depth; bool isTile; int index; };
    std::vector<DrawItem> queue;
    for (int i=0;i<(int)tileLayers.size();++i) queue.push_back({tileLayers[i].depth,true,i});
    for (int i=0;i<(int)objects.size();++i) queue.push_back({objects[i].depth,false,i});
    std::sort(queue.begin(), queue.end(), [](const DrawItem& a, const DrawItem& b){ return a.depth<b.depth; });

    for (const auto& item : queue) {
        if (item.isTile) {
            const auto& l=tileLayers[item.index]; if (!l.visible) continue;
        SpriteAsset* sp=l.spriteId.empty()?nullptr:FindSprite(l.spriteId);
            for (int r=0;r<l.rows;++r) for (int c=0;c<l.cols;++c) {
                size_t idx=(size_t)r*l.cols+c; int frame=l.tiles[idx]; if (frame<0) continue;
        float rx=(c*l.tileSize)*camZoom+camOffset.x+sx, ry=(r*l.tileSize)*camZoom+camOffset.y+sy, rw=l.tileSize*camZoom, rh=l.tileSize*camZoom;
                if (sp&&sp->loaded&&!sp->failed) { int f=frame%std::max(1,sp->frameCount);
                    DrawTexturePro(sp->texture,{(float)((f%std::max(1,sp->cols))*sp->frameWidth),(float)((f/std::max(1,sp->cols))*sp->frameHeight),(float)sp->frameWidth,(float)sp->frameHeight},{rx,ry,rw,rh},{0,0},0,WHITE);
                } else DrawRectangleRec({rx,ry,rw,rh},{95,120,150,220});
                if (!isPlaying && showGizmos && l.solidMask[idx]) DrawRectangleLinesEx({rx,ry,rw,rh},1.0f,{255,110,110,200});
            }
        } else {
            const auto& o=objects[item.index]; if (!o.active||!o.visible) continue;
        Rectangle uiR=GetUIObjectRect(o);
            float rx=o.uiFixed?uiR.x:(o.x*camZoom+camOffset.x+sx), ry=o.uiFixed?uiR.y:(o.y*camZoom+camOffset.y+sy);
            float rw=o.uiFixed?uiR.width:(o.width*camZoom), rh=o.uiFixed?uiR.height:(o.height*camZoom);
            if (o.kind==ObjectKind::TextObj) DrawText(o.text.c_str(),(int)rx,(int)ry,std::max(8,(int)(o.fontSize*(o.uiFixed?1.0f:camZoom))),o.textColor);
            else if (o.kind==ObjectKind::UIContainer) { DrawRectangleRec({rx,ry,rw,rh},o.color); DrawRectangleLinesEx({rx,ry,rw,rh},1.0f,{120,130,150,180}); }
            else if (o.kind==ObjectKind::UIButton) { Color bg=o.uiPressed?o.pressColor:(o.uiHovered?o.hoverColor:o.color); DrawRectangleRec({rx,ry,rw,rh},bg); DrawRectangleLinesEx({rx,ry,rw,rh},1.5f,RAYWHITE);
                int fs=std::max(8,o.fontSize), tw=MeasureText(o.text.c_str(),fs); DrawText(o.text.c_str(),(int)(rx+(rw-tw)*0.5f),(int)(ry+(rh-fs)*0.5f),fs,o.textColor); }
            else if (o.kind==ObjectKind::UIProgressBar) { float pct=std::clamp(o.barValue/std::max(0.001f,o.barMax),0.0f,1.0f); DrawRectangleRec({rx,ry,rw,rh},o.color); DrawRectangleRec({rx+2,ry+2,(rw-4)*pct,rh-4},o.barFillColor); DrawRectangleLinesEx({rx,ry,rw,rh},1.0f,RAYWHITE); }
            else if (o.kind==ObjectKind::UISlider) { float pct=std::clamp((o.sliderValue-o.sliderMin)/std::max(0.001f,o.sliderMax-o.sliderMin),0.0f,1.0f); DrawRectangleRec({rx,ry+rh*0.35f,rw,rh*0.3f},o.color); DrawRectangleRec({rx,ry+rh*0.35f,rw*pct,rh*0.3f},o.barFillColor); DrawCircle((int)(rx+rw*pct),(int)(ry+rh*0.5f),std::max(6.0f,rh*0.42f),o.uiHovered?YELLOW:RAYWHITE); }
            else { SpriteAsset* sp=o.spriteId.empty()?nullptr:FindSprite(o.spriteId);
                if (sp&&sp->loaded&&!sp->failed) { int f=o.currentFrame%std::max(1,sp->frameCount); float fw=o.flipX?-(float)sp->frameWidth:(float)sp->frameWidth;
                    DrawTexturePro(sp->texture,{(float)((f%std::max(1,sp->cols))*sp->frameWidth),(float)((f/std::max(1,sp->cols))*sp->frameHeight),fw,(float)sp->frameHeight},{rx,ry,rw,rh},{0,0},0,o.color);
                } else DrawRectangleRec({rx,ry,rw,rh},o.color); }
            if (!isPlaying && showGizmos) {
                if (o.isTrigger) DrawRectangleLinesEx({rx,ry,rw,rh},1.5f,{255,220,60,220});
                else if (o.solid) DrawRectangleLinesEx({rx,ry,rw,rh},1.0f,{255,95,95,190});
            }
            if (!isPlaying && IsSelected(o.id)) DrawRectangleLinesEx({rx-2,ry-2,rw+4,rh+4},2.0f,(o.id==selectedObjectId)?YELLOW:SKYBLUE);
        }
    }
    for (const auto& p : particles) {
        Color c=p.color; c.a=(unsigned char)(std::clamp(p.life/std::max(0.001f,p.maxLife),0.0f,1.0f)*255.0f);
        DrawRectangleRec({p.x*camZoom+camOffset.x+sx,p.y*camZoom+camOffset.y+sy,p.size*camZoom,p.size*camZoom},c);
    }
    EndTextureMode();
}

std::string Engine::RoomPath(const std::string& roomName) const {
    return ProjectDir(currentProject) + "/assets/rooms/" + SanitizeId(roomName) + ".json";
}

std::string Engine::ProjectDir(const std::string& name) const {
    return projectsRoot + "/" + SanitizeId(name);
}

std::vector<std::string> Engine::ListProjects() const {
    std::vector<std::string> out;
    std::error_code ec;
    fs::create_directories(projectsRoot, ec);
    if (!fs::exists(projectsRoot, ec)) return out;
    for (const auto& entry : fs::directory_iterator(projectsRoot, ec)) {
        if (entry.is_directory()) out.push_back(entry.path().filename().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool Engine::CreateProject(const std::string& name, int templateIdx) {
    std::string id = SanitizeId(name);
    std::string dir = ProjectDir(id);
    std::error_code ec;
    if (fs::exists(dir, ec)) {
        Log("[PROJECT] Ja existe: " + id);
        return false;
    }
    fs::create_directories(dir + "/assets/rooms", ec);
    fs::create_directories(dir + "/assets/scripts", ec);
    fs::create_directories(dir + "/assets/sprites", ec);
    fs::create_directories(dir + "/assets/audio", ec);

    currentProject = id;
    currentRoom = "main";
    UnloadAllAssets();
    objects.clear();
    tileLayers.clear();
    ClearSelection();
    nextId = 1;
    camOffset = { 0.0f, 0.0f };
    camFollowTarget.clear();
    AddTileLayer("Ground", 30, 17, 32, -10);

    if (templateIdx == 0) {
        // Template: 2D Platformer
        auto* p = AddObject("Player", ObjectKind::Player, 128, 160, 48, 48);
        p->tag = "player"; p->depth = 10;
        p->scriptPath = CreateDefaultScriptForKind("Player", ObjectKind::Player);

        auto* g = AddObject("Ground", ObjectKind::Solid, 0, 448, 960, 48);
        g->tag = "solid"; g->depth = 0;

        auto* coin = AddObject("Moeda_1", ObjectKind::Generic, 360, 390, 28, 28);
        coin->tag = "pickup"; coin->isTrigger = true; coin->color = {250, 215, 65, 255}; coin->depth = 8;

        auto* hud = AddObject("HUD_Title", ObjectKind::TextObj, 24, 18, 260, 32);
        hud->text = "Projeto: " + id; hud->uiFixed = true; hud->depth = 100;

        SelectSingle(p->id);
    } else {
        // Template: Blank / UI
        auto* hud = AddObject("HUD_Title", ObjectKind::TextObj, 380, 200, 260, 32);
        hud->text = "Novo Projeto: " + id; hud->uiFixed = true; hud->depth = 100;
        SelectSingle(hud->id);
    }

    SaveRoom("main");
    showProjectHub = false;
    Log("[PROJECT] Criado: " + id);
    return true;
}

bool Engine::OpenProject(const std::string& name) {
    std::string id = SanitizeId(name);
    std::string dir = ProjectDir(id);
    if (!fs::exists(dir)) {
        Log("[PROJECT ERR] Nao encontrado: " + id);
        return false;
    }
    StopPlayMode();
    currentProject = id;
    currentRoom = "main";
    camOffset = { 0.0f, 0.0f };
    camFollowTarget.clear();
    if (!LoadRoom("main")) {
        objects.clear();
        tileLayers.clear();
        AddTileLayer("Ground", 30, 17, 32, -10);
        SaveRoom("main");
    }
    showProjectHub = false;
    Log("[PROJECT] Aberto: " + id);
    return true;
}

bool Engine::ExportProject(const std::string& name, std::string* outDest) {
    std::string id = SanitizeId(name);
    std::string srcDir = ProjectDir(id);
    std::error_code ec;
    if (!fs::exists(srcDir, ec)) {
        Log("[EXPORT ERR] Projeto nao encontrado: " + id);
        return false;
    }

    if (currentProject == id && !isPlaying) {
        SaveRoom(currentRoom);
    }

    std::string dstDir = "dist/" + id;
    fs::remove_all(dstDir, ec);
    fs::create_directories(dstDir + "/assets", ec);

    if (fs::exists("LexixRuntime", ec)) {
        fs::copy_file("LexixRuntime", dstDir + "/LexixRuntime", fs::copy_options::overwrite_existing, ec);
        fs::permissions(dstDir + "/LexixRuntime",
                        fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                        fs::perm_options::add, ec);
    }

    if (fs::exists(srcDir + "/assets", ec)) {
        fs::copy(srcDir + "/assets", dstDir + "/assets", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    }

    for (const auto& entry : fs::recursive_directory_iterator(dstDir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".bak") {
            fs::remove(entry.path(), ec);
        }
    }

    if (outDest) *outDest = dstDir;
    Log("[EXPORT] Projeto exportado para: " + dstDir);
    return true;
}

bool Engine::DeleteProject(const std::string& name) {
    std::string id = SanitizeId(name);
    std::string dir = ProjectDir(id);
    std::error_code ec;
    if (!fs::exists(dir, ec)) return false;
    fs::remove_all(dir, ec);
    if (ec) {
        Log("[PROJECT ERR] Falha ao apagar: " + ec.message());
        return false;
    }
    Log("[PROJECT] Apagado: " + id);
    if (currentProject == id) showProjectHub = true;
    return true;
}
bool Engine::SaveRoom(const std::string& roomName) {
    fs::create_directories("assets/rooms"); std::string path=RoomPath(roomName);
    if (fs::exists(path)) { std::error_code ec; fs::copy_file(path,path+".bak",fs::copy_options::overwrite_existing,ec); }
    json j; j["room"]=roomName; j["nextId"]=nextId; j["bgSpriteId"]=bgSpriteId; j["parallaxX"]=parallaxX; j["parallaxY"]=parallaxY;
    j["useRoomBounds"]=useRoomBounds; j["roomBounds"]={roomBounds.x,roomBounds.y,roomBounds.width,roomBounds.height};
    j["sprites"]=json::array(); for (const auto& s : sprites) j["sprites"].push_back({{"id",s.id},{"name",s.name},{"path",NormalizeAssetPath(s.path)},{"cols",s.cols},{"rows",s.rows},{"fps",s.fps},{"loop",s.loop}});
    j["sounds"]=json::array();  for (const auto& s : sounds)  j["sounds"].push_back({{"id",s.id},{"name",s.name},{"path",NormalizeAssetPath(s.path)},{"bus",s.bus}});
    j["musics"]=json::array();  for (const auto& m : musics)  j["musics"].push_back({{"id",m.id},{"name",m.name},{"path",NormalizeAssetPath(m.path)},{"loop",m.loop}});
    j["layers"]=json::array();  for (const auto& l : tileLayers) j["layers"].push_back({{"name",l.name},{"cols",l.cols},{"rows",l.rows},{"tileSize",l.tileSize},{"depth",l.depth},{"visible",l.visible},{"spriteId",l.spriteId},{"tiles",l.tiles},{"solid",l.solidMask}});
    j["objects"]=json::array(); for (const auto& o : objects) j["objects"].push_back({
        {"id",o.id},{"name",o.name},{"tag",o.tag},{"kind",(int)o.kind},{"x",o.x},{"y",o.y},{"w",o.width},{"h",o.height},{"depth",o.depth},
        {"active",o.active},{"visible",o.visible},{"locked",o.locked},{"solid",o.solid},{"isTrigger",o.isTrigger},
        {"uiFixed",o.uiFixed},{"uiAnchor",(int)o.uiAnchor},{"text",o.text},{"fontSize",o.fontSize},
        {"barValue",o.barValue},{"barMax",o.barMax},{"sliderMin",o.sliderMin},{"sliderMax",o.sliderMax},{"sliderValue",o.sliderValue},
        {"spriteId",o.spriteId},{"animSpeed",o.animSpeed},{"script",NormalizeAssetPath(o.scriptPath)},{"color",{o.color.r,o.color.g,o.color.b,o.color.a}}
    });
    std::ofstream out(path); if (!out.is_open()) return false; out << j.dump(2); return true;
}
bool Engine::LoadRoom(const std::string& roomName) {
    std::string path=RoomPath(roomName); if (!fs::exists(path)) return false;
    std::ifstream in(path); if (!in.is_open()) return false; json j;
    try { in >> j; } catch (const std::exception& e) { Log(std::string("[JSON ERR] ")+e.what()); return false; }
    UnloadAllAssets(); objects.clear(); tileLayers.clear(); ClearSelection();
    currentRoom=j.value("room",roomName); nextId=j.value("nextId",1); bgSpriteId=j.value("bgSpriteId","");
    parallaxX=j.value("parallaxX",0.25f); parallaxY=j.value("parallaxY",0.10f); useRoomBounds=JsonBoolOrInt(j,"useRoomBounds",false);
    if (j.contains("roomBounds")&&j["roomBounds"].size()==4) roomBounds={j["roomBounds"][0],j["roomBounds"][1],j["roomBounds"][2],j["roomBounds"][3]};
    if (j.contains("sprites")) for (const auto& s : j["sprites"]) ImportSprite(s.value("path",""),s.value("cols",1),s.value("rows",1),s.value("fps",8.0f),JsonBoolOrInt(s,"loop",true));
    if (j.contains("sounds"))  for (const auto& s : j["sounds"])  ImportSound(s.value("path",""),s.value("bus","sfx"));
    if (j.contains("musics"))  for (const auto& m : j["musics"])  ImportMusic(m.value("path",""),JsonBoolOrInt(m,"loop",true));
    if (j.contains("layers")) for (const auto& jl : j["layers"]) {
        TileLayer l{jl.value("name","Layer"),std::max(4,jl.value("cols",30)),std::max(4,jl.value("rows",17)),std::max(8,jl.value("tileSize",32)),jl.value("depth",-10),JsonBoolOrInt(jl,"visible",true),jl.value("spriteId",""),{},{}};
        l.tiles=jl.value("tiles",std::vector<int>((size_t)l.cols*l.rows,-1)); l.tiles.resize((size_t)l.cols*l.rows,-1);
        l.solidMask.assign((size_t)l.cols*l.rows,false);
        if (jl.contains("solid")&&jl["solid"].is_array()) { size_t n=std::min(l.solidMask.size(),jl["solid"].size());
            for (size_t k=0;k<n;++k) l.solidMask[k]=jl["solid"][k].is_boolean()?jl["solid"][k].get<bool>():(jl["solid"][k].get<double>()!=0.0); }
        tileLayers.push_back(l);
    }
    if (tileLayers.empty()) AddTileLayer("Ground",30,17,32,-10);
    if (j.contains("objects")) for (const auto& jo : j["objects"]) {
        GameObject o; o.id=jo.value("id",nextId++); o.name=jo.value("name","Object"); o.tag=jo.value("tag","generic"); o.kind=(ObjectKind)jo.value("kind",0);
        o.x=jo.value("x",0.0f); o.y=jo.value("y",0.0f); o.width=jo.value("w",48.0f); o.height=jo.value("h",48.0f); o.depth=jo.value("depth",0);
        o.active=JsonBoolOrInt(jo,"active",true); o.visible=JsonBoolOrInt(jo,"visible",true); o.locked=JsonBoolOrInt(jo,"locked",false);
        o.solid=JsonBoolOrInt(jo,"solid",false); o.isTrigger=JsonBoolOrInt(jo,"isTrigger",false);
        o.uiFixed=JsonBoolOrInt(jo,"uiFixed",false); o.uiAnchor=(UIAnchor)jo.value("uiAnchor",0);
        o.text=jo.value("text",""); o.fontSize=jo.value("fontSize",20);
        o.barValue=jo.value("barValue",75.0f); o.barMax=jo.value("barMax",100.0f);
        o.sliderMin=jo.value("sliderMin",0.0f); o.sliderMax=jo.value("sliderMax",1.0f); o.sliderValue=jo.value("sliderValue",0.5f);
        o.spriteId=jo.value("spriteId",""); o.animSpeed=jo.value("animSpeed",1.0f); o.scriptPath=jo.value("script","");
        if (jo.contains("color")&&jo["color"].size()==4) o.color={jo["color"][0],jo["color"][1],jo["color"][2],jo["color"][3]};
        objects.push_back(o);
    }
    if (!objects.empty()) SelectSingle(objects.front().id);
    return true;
}
