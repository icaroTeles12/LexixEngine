#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <filesystem>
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
    ImageObj,
    TextObj,
    UIContainer,
    UIButton,
    UIProgressBar,
    UISlider
};

enum class UIAnchor {
    TopLeft = 0,
    TopCenter,
    TopRight,
    Center,
    BottomLeft,
    BottomCenter,
    BottomRight
};

enum class TileBrushMode {
    Pencil = 0,
    Rect,
    FloodFill
};

struct SpriteAsset {
    std::string id;
    std::string name;
    std::string path;
    Texture2D texture{};
    bool loaded = false;
    bool failed = false;

    int cols = 1;
    int rows = 1;
    int frameCount = 1;
    int frameWidth = 0;
    int frameHeight = 0;
    float fps = 8.0f;
    bool loop = true;
};

struct SoundAsset {
    std::string id;
    std::string name;
    std::string path;
    Sound sound{};
    bool loaded = false;
    bool failed = false;
    float volume = 1.0f;
    float pitch = 1.0f;
    std::string bus = "sfx";
};

struct MusicAsset {
    std::string id;
    std::string name;
    std::string path;
    Music music{};
    bool loaded = false;
    bool failed = false;
    bool loop = true;
};

struct Particle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float size = 4.0f;
    float life = 0.5f;
    float maxLife = 0.5f;
    float gravity = 280.0f;
    Color color = YELLOW;
};

struct TileLayer {
    std::string name = "Ground";
    int cols = 30;
    int rows = 17;
    int tileSize = 32;
    int depth = -10;
    bool visible = true;
    std::string spriteId = "";
    std::vector<int> tiles;
    std::vector<bool> solidMask;
};

struct TimerTask {
    int ownerId = -1;
    float remaining = 0.0f;
    std::string callback = "";
};

struct GameObject {
    int id = 0;
    std::string name = "Object";
    std::string tag = "generic";
    ObjectKind kind = ObjectKind::Generic;

    float x = 0.0f;
    float y = 0.0f;
    float width = 48.0f;
    float height = 48.0f;
    int depth = 0;
    Color color = { 255, 255, 255, 255 };

    // Texto / UI / Widgets
    std::string text = "";
    int fontSize = 20;
    Color textColor = { 245, 245, 250, 255 };
    Color hoverColor = { 90, 145, 225, 255 };
    Color pressColor = { 55, 105, 180, 255 };
    bool uiFixed = false;
    UIAnchor uiAnchor = UIAnchor::TopLeft;
    bool uiHovered = false;
    bool uiPressed = false;
    std::string onClickCallback = "on_click";
    std::string onChangeCallback = "on_change";

    // ProgressBar & Slider
    float barValue = 75.0f;
    float barMax = 100.0f;
    Color barFillColor = { 80, 205, 120, 255 };
    float sliderMin = 0.0f;
    float sliderMax = 1.0f;
    float sliderValue = 0.5f;

    // Animacao / Estados
    std::string spriteId = "";
    std::string animState = "idle";
    int currentFrame = 0;
    float animTimer = 0.0f;
    float animSpeed = 1.0f;
    bool flipX = false;

    // Estado & Fisica
    std::string scriptPath = "";
    bool active = true;
    bool visible = true;
    bool locked = false;
    bool solid = false;
    bool isTrigger = false;
    float vx = 0.0f;
    float vy = 0.0f;

    lua_State* L = nullptr;
    bool scriptLoaded = false;
    bool hasScriptTime = false;
    std::filesystem::file_time_type lastScriptWrite{};

    void LoadScript(std::vector<std::string>& consoleLogs);
    void UnloadScript();
    void UpdateScript(float dt, std::vector<std::string>& consoleLogs);
    void CallCollision(const GameObject& other, std::vector<std::string>& consoleLogs);
    void CallTrigger(const GameObject& other, std::vector<std::string>& consoleLogs);
    void CallClick(std::vector<std::string>& consoleLogs);
    void CallChange(float value, std::vector<std::string>& consoleLogs);
    void CallNamed(const std::string& fn, std::vector<std::string>& consoleLogs);
};

struct PrefabDef {
    std::string name;
    std::string tag;
    ObjectKind kind = ObjectKind::Generic;
    float width = 48.0f;
    float height = 48.0f;
    int depth = 0;
    bool solid = false;
    bool isTrigger = false;
    bool uiFixed = false;
    std::string text;
    int fontSize = 20;
    std::string spriteId;
    std::string scriptPath;
    Color color = WHITE;
};

struct SceneSnapshot {
    std::vector<GameObject> objects;
    std::vector<TileLayer> tileLayers;
    int nextId = 1;
};

class Engine {
public:
    std::string currentProject = "default";
    std::string projectsRoot = "projects";
    bool showProjectHub = true;

    std::string ProjectDir(const std::string& name) const;
    std::vector<std::string> ListProjects() const;
    bool CreateProject(const std::string& name, int templateIdx = 0);
    bool OpenProject(const std::string& name);
    bool DeleteProject(const std::string& name);
    bool ExportProject(const std::string& name, std::string* outDest = nullptr);
    std::string currentRoom = "main";
    std::vector<GameObject> objects;
    std::vector<SpriteAsset> sprites;
    std::vector<SoundAsset> sounds;
    std::vector<MusicAsset> musics;
    std::vector<TileLayer> tileLayers;
    std::vector<PrefabDef> prefabs;
    std::vector<Particle> particles;

    // Selecao multipla
    std::vector<int> selectedIds;

    // Estado global entre rooms & Timers
    std::unordered_map<std::string, std::string> globalVars;
    std::vector<TimerTask> timers;
    float lastDt = 0.016f;
    float elapsedTime = 0.0f;

    int activeTileLayer = 0;
    int selectedObjectId = -1;
    int nextId = 1;

    bool isPlaying = false;
    bool audioReady = false;
    bool showGizmos = true;
    bool playFromHereArmed = false;
    float sfxVolume = 1.0f;
    float musicVolume = 0.7f;
    std::string activeMusicId = "";

    // Parallax / Background
    std::string bgSpriteId = "";
    float parallaxX = 0.25f;
    float parallaxY = 0.10f;

    // Camera Follow / Shake / Bounds
    Vector2 camOffset = { 0.0f, 0.0f };
    float camZoom = 1.0f;
    std::string camFollowTarget = "";
    float camFollowLerp = 6.0f;
    float camShakePower = 0.0f;
    float camShakeTimer = 0.0f;
    bool useRoomBounds = false;
    Rectangle roomBounds = { 0, 0, 1920, 1080 };

    // Editor TileMap & Grid
    bool tileEditMode = false;
    bool tileEraseMode = false;
    bool tilePaintSolid = true;
    bool snapToGrid = true;
    int gridSize = 16;
    TileBrushMode brushMode = TileBrushMode::Pencil;
    int selectedTileIndex = 0;

    // Undo / Redo
    std::vector<SceneSnapshot> undoStack;
    std::vector<SceneSnapshot> redoStack;
    float autoSaveTimer = 0.0f;
    float autoSaveInterval = 60.0f;

    std::vector<std::string> consoleLogs;
    RenderTexture2D viewportTex{};

    Engine();
    ~Engine();

    void Init(bool headlessAudio = false, bool createRenderTarget = true);
    void Shutdown();
    void Log(const std::string& msg);
    bool ValidateRoomFile(const std::string& roomPathOrName, std::vector<std::string>& issues) const;

    void PushUndoSnapshot();
    void Undo();
    void Redo();

    // Selecao multipla
    void ClearSelection();
    void SelectSingle(int id);
    void ToggleSelection(int id);
    bool IsSelected(int id) const;
    void MoveSelection(float dx, float dy);

    SpriteAsset* FindSprite(const std::string& id);
    SoundAsset* FindSound(const std::string& id);
    MusicAsset* FindMusic(const std::string& id);
    GameObject* FindObjectByName(const std::string& name);
    GameObject* FindObjectById(int id);
    int CountByTag(const std::string& tag) const;
    const GameObject* FindOverlapByTag(const GameObject& actor, const std::string& tag) const;

    std::string NormalizeAssetPath(const std::string& rawPath) const;
    bool ImportSprite(const std::string& srcPath, int cols = 1, int rows = 1, float fps = 8.0f, bool loop = true);
    bool ImportSound(const std::string& srcPath, const std::string& bus = "sfx");
    bool ImportMusic(const std::string& srcPath, bool loop = true);
    void UnloadAllAssets();
    void PlaySoundEx(const std::string& key, float volMul = 1.0f, float pitch = 1.0f);
    void PlayMusicById(const std::string& key, float vol = 1.0f);
    void StopMusic();

    void SpawnBurst(float x, float y, int count, Color color, float speed = 150.0f, float life = 0.45f);

    TileLayer* GetActiveTileLayer();
    int AddTileLayer(const std::string& name, int cols = 30, int rows = 17, int tileSize = 32, int depth = -10);
    void ResizeTileLayer(int layerIdx, int cols, int rows, int tileSize);
    void SetTileAt(int layerIdx, int col, int row, int frameIdx, bool solid);
    void PaintTileRect(int layerIdx, int c0, int r0, int c1, int r1, int frameIdx, bool solid);
    void FloodFillTile(int layerIdx, int col, int row, int frameIdx, bool solid);
    bool IsTileSolidAtWorld(float x, float y, float w, float h) const;
    bool RaycastSolid(float x0, float y0, float x1, float y1, float step = 8.0f) const;
    bool IsObjectGrounded(const GameObject& obj, float probe = 3.0f) const;

    GameObject* AddObject(const std::string& name, ObjectKind kind, float x, float y, float w, float h);
    GameObject* DuplicateSelected();
    void RemoveSelected();
    GameObject* GetSelected();
    void SavePrefabFromSelected(const std::string& prefabName);
    GameObject* InstantiatePrefab(const std::string& prefabName, float x, float y);

    Rectangle GetUIObjectRect(const GameObject& o) const;
    void UpdateUIInteractions(Vector2 screenMouse, bool mousePressed, bool mouseDown, bool mouseReleased);

    static const char* KindToString(ObjectKind kind);
    std::string CreateDefaultScriptForKind(const std::string& name, ObjectKind kind);

    std::string RoomPath(const std::string& roomName) const;
    bool SaveRoom(const std::string& roomName);
    bool LoadRoom(const std::string& roomName);
    void RequestRoomChange(const std::string& roomName);

    void StartPlayMode(bool useOverrideSpawn = false, Vector2 overridePos = { 0, 0 });
    void StopPlayMode();
    void Update(float dt);
    void RenderSceneToViewport();

    bool CheckAABB(const GameObject& a, const GameObject& b) const;
    void ResolveCollisions(GameObject& actor, bool axisX);

private:
    SceneSnapshot backupSnapshot;
    std::string pendingRoomChange = "";
    bool ownsRenderTarget = false;
};
