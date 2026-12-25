// Plugins: what not every game needs. A plugin is a folder (or a ZIP of it, .vxplugin) with plugin.json, scripts, models, textures, sounds, materials and
// prefabs. What a project uses is copied into the project, so that it can be changed there, travels with it and works without the editor. Nothing of a
// plugin runs in the editor, and its scripts run in the sandbox of every game.
//
//   plugin.json   {"id": "inventory", "name": "Inventory", "version": "1.0", "author": "…", "license": "MIT", "category": "gameplay", "about": "…",
//                  "requires": ["health"], "scripts": ["inventory.vx"],
//                  "components": [{"name": "Item", "class": "Item", "about": "…", "set": {"trigger": true}, "props": {"count": 1}}]}
//   scripts/…, models/…, textures/…, sounds/…, library.json (materials, prefabs, animators)
#pragma once

#include <map>
#include <string>
#include <vector>

#include "../core/json.h"

namespace vxe::plugins {

struct Package {
    Json info;                                  // plugin.json
    std::map<std::string, std::string> files;   // everything else: path in the plugin → bytes
    uint64_t size() const { uint64_t n = 0; for (auto& [k, v] : files) n += v.size(); return n; }
};

/** "" or what is wrong with a plugin.json. */
std::string check(const Json& info);
/** Reads a folder or a .vxplugin; "" or an error. */
std::string read(const std::string& path, Package& out);
/** Only plugin.json of a folder: for lists. */
bool look(const std::string& folder, Json& info);
/** Writes a package as one file. */
std::string pack(const Package& p, const std::string& file);
/** Puts it into a folder of plugins: `folder`/id. */
std::string keep(const Package& p, const std::string& folder);

/** What a change did, in sentences for the user. */
struct Result { std::string error; std::vector<std::string> notes; };
/** Into the project, or a newer version in place of the old one. Scripts that the user has changed are kept beside the new ones as "name.vx.txt" in plugins/id/changed. */
Result add(Json& proj, const std::string& projectPath, const Package& p);
/** Out of the project; what the user has changed stays. */
Result remove(Json& proj, const std::string& projectPath, const std::string& id);
/** Names of objects that use a behaviour of the plugin, and of plugins that need it. */
std::vector<std::string> usedBy(const Json& proj, const std::string& id);
/** -1, 0, 1: versions as numbers with dots. */
int compare(const std::string& a, const std::string& b);

}  // namespace vxe::plugins
