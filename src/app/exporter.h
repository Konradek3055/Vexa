// A finished game out of a project: one file for Windows, for Linux, or an app for Android, made on any of them.
// Nothing is compiled: the engine itself is the player, the game travels in a ZIP at its end (PC) or in its assets (Android).
// A larger game for a PC becomes a folder: the program, "Content" with the packs of the game (models, textures, sounds, its scenes) and "Engine" with
// libraries and licences. What is the same in several files (a texture that ten models carry) lies there once.
#pragma once

#include <map>
#include <memory>
#include <string>

#include "../core/json.h"
#include "../engine/assets.h"

namespace vxe::exporter {

enum class Target { Windows, Linux, Android };
const char* nameOf(Target t);

/** What the user chose; kept in the project under "export". */
struct Options {
    std::string title = "Game", package, version = "1.0", icon, picture;      // icon, picture: images of the project; empty = the picture that the editor took. picture: what the opening shows
    int code = 1;                                                     // Android installs an update only when this number does not fall
    int packages = 0;                                                 // Android: 0 an .apk to install, 1 an .aab for Google Play, 2 both
    int turn = 0;                                                     // phones: 0 turns, 1 lying, 2 standing
    bool fullscreen = false;
    bool intro = true;                                                // the sign of Vexa before the game (Windows, Linux)
    int parts = 0;                                                    // Windows, Linux: 0 by the size (a folder from 100 MB), 1 one file, 2 a folder
    int texture = 0;                                                  // no picture is larger than this many pixels on a side; 0: as they are, on phones 2048
    bool internet = false;                                            // the project names hosts for download(): Android asks for the right to use the internet
    bool raise = true;                                                // after an export the project has the next version and build number
    bool development = false;                                         // for whoever makes the game: numbers, times and the log in the picture, reports in files (devtools.h); false: for players
    std::string certificate;                                          // Windows: the fingerprint of the certificate that signs the program (signing.h), "" = unsigned. A matter of this computer: not kept in the project
    bool upscalers = false;                                           // Windows: FSR, XeSS and DLSS in Engine/Upscalers beside the game
    static Options of(const Json& project);
    Json json() const;
    /** For the next export: its last number one higher, and the build number too. */
    void next();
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

/** Writes the game to `out`; a game with a folder goes into a new one there, `made` says where the program is and how much there is in all. `keyFile`: the user's key for Android, made when it is missing. Returns an error or "". */
/** Beside the game lies NAME.build.json: what was made, by which engine, of which kind, its SHA-256, who signed it. `said`: what the user should know although all went well. */
std::string run(Target t, const Options& o, const Json& project, const std::string& projectPath, const Players& p, const std::string& keyFile, const std::string& out, std::pair<std::string, uint64_t>* made = nullptr, std::string* said = nullptr);

/** The game that this program carries, or null. */
struct Carried { Json project; AssetReader read; std::string missing; };       // missing: a file that has to lie beside the program and does not
std::unique_ptr<Carried> carried();
/** What SAME_FILES says: a name → the name under which its contents lie. */
std::map<std::string, std::string> sameFiles(const std::string& json);

/** What a game shows while it starts: its picture (at most 1280 pixels wide) and its icon, as PNG. "" when the project has none. */
struct LaunchPictures { std::string picture, icon; };
LaunchPictures launchPictures(const Json& project, const std::string& projectPath);
inline constexpr const char* LAUNCH_PICTURE = "launch.pic";
inline constexpr const char* LAUNCH_ICON = "launch_icon.pic";
/** In a game of one file: names of files that are equal to another one, which is there only once. */
inline constexpr const char* SAME_FILES = "same.json";

/** This program's own file. */
std::string selfPath();

}  // namespace vxe::exporter
