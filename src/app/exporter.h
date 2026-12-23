// A finished game out of a project: one file for Windows, for Linux, or an app for Android, made on any of them.
// Nothing is compiled: the engine itself is the player, the game travels in a ZIP at its end (PC) or in its assets (Android).
#pragma once

#include <memory>
#include <string>

#include "../core/json.h"
#include "../engine/assets.h"

namespace vxe::exporter {

enum class Target { Windows, Linux, Android };
const char* nameOf(Target t);

/** What the user chose; kept in the project under "export". */
struct Options {
    std::string title = "Game", package, version = "1.0", icon;       // icon: an image of the project, empty = the picture of the project
    int code = 1;                                                     // Android installs an update only when this number does not fall
    int turn = 0;                                                     // phones: 0 turns, 1 lying, 2 standing
    bool fullscreen = false;
    bool intro = true;                                                // the sign of Vexa before the game (Windows, Linux)
    bool upscalers = false;                                           // Windows: FSR, XeSS and DLSS in a folder beside the game
    static Options of(const Json& project);
    Json json() const;
};
/** "" = fine, else what is wrong with the package name. */
std::string checkPackage(const std::string& package);
std::string packageFor(const std::string& title);

/** Where the players are. `self`: this program. `apk`: the engine as an app, which carries the players for the PCs. */
struct Players { std::string self, apk; };
Players players(const std::string& programFolder);
bool possible(Target t, const Players& p);
/** The file name of the finished game. */
std::string fileName(Target t, const Options& o);

/** Writes the game to `out`. `keyFile`: the user's key for Android, made when it is missing. Returns an error or "". */
std::string run(Target t, const Options& o, const Json& project, const std::string& projectPath, const Players& p, const std::string& keyFile, const std::string& out);

/** The game that this program carries, or null. */
struct Carried { Json project; AssetReader read; };
std::unique_ptr<Carried> carried();

/** This program's own file. */
std::string selfPath();

}  // namespace vxe::exporter
