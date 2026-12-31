# VX Engine for AI programs (MCP)

`vxengine --mcp [folder]` is a server of the [Model Context Protocol](https://modelcontextprotocol.io) on the standard input and output. Claude Code, Codex, Cursor, VS Code,
Gemini CLI, Claude Desktop and every other program that speaks it get tools for scenes, scripts, blueprints, films, pictures and exports.

The editor shows the lines below with the right path, ready to copy: *Settings → AI programs*.

```
claude mcp add --scope user vexa -- "C:\…\VXEngine\vxengine.exe" --mcp
codex mcp add vexa -- "C:\…\VXEngine\vxengine.exe" --mcp
gemini mcp add --scope user vexa "C:\…\VXEngine\vxengine.exe" --mcp
```

Programs with a settings file: `{"mcpServers": {"vexa": {"command": "C:\\…\\vxengine.exe", "args": ["--mcp"]}}}` (VS Code: `servers` instead of `mcpServers`, and `"type": "stdio"`).

- Without `folder` it works in the folder of your projects. Projects are opened and written **only inside of it**; `asset_import` is the one tool that reads elsewhere, and only models, pictures and sounds.
- Every change is saved at once. An open editor notices it within a second and shows it as a step that can be undone; when it has changes of its own that are not saved, it asks which side stays.
- `--vulkan`, `--d3d12`, `--d3d11` choose the graphics interface for pictures.

| Tools | |
|---|---|
| `project_new` `project_open` `project_list` `project_info` | Projects |
| `objects_get` `objects_add` `objects_change` `objects_remove` `world_set` `scene_add` | Scenes; fields that nothing reads are named in the answer |
| `objects_arrange` | Rows, grids, circles, copies scattered on the ground, objects put down on what is below them |
| `undo` `remove` | Takes back what was done here (never what the user did); removes scenes, scripts, blueprints, films, prefabs |
| `script_read` `script_write` `script_edit` `language_help` `blueprint_nodes` `blueprint_write` | Behaviour; a mistake is told at once |
| `game_run` | Plays the game without a window, with keys held or on a timeline: log, errors, where everything is, where objects were four times a second (`watch`), a picture |
| `picture` | A scene from any side, or some objects from up to four sides (`ids`, `sides`). `save` also writes a .png into the project (`game_run` and `film_picture` too) |
| `film_get` `film_edit` `film_physics` `film_picture` `film_video` `film_video_status` | Films |
| `asset_import` `game_export` | Files in, finished games out |
| `plugins` | Lists, adds and removes plugins; `online` also asks the catalogue on GitHub |

Protocol versions 2024-11-05 to 2025-11-25 (with `initialize`) and 2026-07-28 (without a session, `server/discover`). Code: `platform/desktop/mcp.cpp`; test: `tests/mcp.py`.

## The simple form: `--api`

`vxengine --api [project.vxp]` reads one JSON command per line and answers each with one line of JSON, with `ok` and, when something went wrong, `error`. It is meant for scripts of your own; AI programs are better served by MCP.

```
{"cmd": "add", "entity": {"shape": "cube", "pos": [0, 3, 0], "body": "dynamic"}}
{"cmd": "run", "frames": 120, "keys": ["right"], "screenshot": "test.png"}
```

| Command | Fields |
|---|---|
| `help` | list of the commands |
| `new` / `open` / `save` | `name` / `path` / `path` |
| `get_project` / `set_project` | – / `project` |
| `list` | objects of the scene |
| `add` / `set` / `remove` | `entity` / `id`, `entity` / `id` |
| `env` | `environment` (partial change) |
| `set_script` / `get_script` / `delete_script` | `file`, `code` |
| `check` | syntax errors of all scripts |
| `run` | `frames`, `keys` or `timeline`, `screenshot`, `width`, `height` |
| `screenshot` | `path`, `edit` |
| `graph_nodes`, `set_graph`, `get_graph` | – / `name`, `graph` (returns the generated code) / `name` |
| `assets`, `import_asset`, `add_asset` | – / `file`, `embed` / `name`, `data_base64` |
| `scenes`, `add_scene`, `set_start_scene` | – / `name` / `name` |
| `prefabs`, `make_prefab`, `delete_prefab` | – / `id`, `name` / `name` |
