# LexixEngine

Engine 2D leve estilo GameMaker escrita em **C++20** com **Raylib**, **ImGui (docking)**, **Lua 5.4** e **nlohmann/json**.

## Recursos
- **Editor visual (`./LexixEngine`):** Hierarchy, Inspector, Viewport com `Snap-to-grid`, `Undo/Redo` (`Ctrl+Z`/`Ctrl+Y`), duplicar (`Ctrl+D`), gizmos de colisão/trigger e seletor nativo de arquivos (`zenity`/`kdialog`).
- **Múltiplas camadas e renderização:** `TileLayers` com `depth`, `visible`, pincéis `Pencil`/`Rect`/`FloodFill` e fundo com `Parallax`.
- **UI & HUD:** `Text`, `UI Panel`, `UI Button`, `ProgressBar` e `Slider` com ancoragem (`uiAnchor`).
- **Gameplay & Lua (Hot-Reload):** `on_start`, `on_update`, `on_collide`, `on_trigger`, `on_click`, `on_change`, `is_grounded()`, `cam_follow()`, `cam_shake()`, `global_set`/`global_get`, `after(delay, fn)`, `goto_room()`, `spawn_prefab()`.
- **Áudio:** efeitos em buses (`sfx`/`music`) + streaming de música (`play_music`/`stop_music`).
- **Runtime standalone (`./LexixRuntime`):** roda o jogo sem ImGui.

## Compilar e rodar
```bash
./build.sh
./LexixEngine        # Abre o editor
./LexixRuntime main  # Roda a sala main standalone

