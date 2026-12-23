// Films: objects, cameras, light and sound that move along a line of time. The section "Film" of the editor makes them, the engine plays them in a game
// (play_film) and the film maker turns them into a video (src/app/filmmaker.h).
//
// In the project: films.<name> = { "scene": "main", "fps": 30, "length": 8, "size": [1920, 1080], "samples": 16, "shutter": 180, "tracks": [ … ] }
//   { "object": 5, "curves": { "pos": [ {"t": 0, "v": [0, 1, 0]}, {"t": 2, "v": [4, 1, 0], "ease": "bounce"} ] }, "clips": [ {"t": 0, "len": 3, "clip": "Run"} ] }
//   { "camera": "Camera 1", "curves": { "pos": …, "rot": …, "fov": …, "focus": …, "blur": … }, "look_at": 5 }
//   { "cuts": [ {"t": 0, "camera": "Camera 1"}, {"t": 3, "camera": "Camera 2", "blend": 0.5} ] }
//   { "world": true, "curves": { "exposure": …, "fade": … } }        fields of the environment of the scene, and the curtain
//   { "sounds": [ {"t": 0, "file": "music.ogg", "volume": 1} ] }     { "texts": [ {"t": 1, "len": 2, "text": "Hello"} ] }
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../core/json.h"
#include "../core/vmath.h"

namespace vxe {
namespace film {

/** How the way from a key to the next one is gone. Smooth: a curve through the keys that never swings past them. */
enum class Ease { Smooth, Linear, Hold, In, Out, InOut, Back, Bounce, Elastic };
extern const char* const EASES[9];
Ease easeOf(const std::string& name);
/** 0…1 → 0…1; not for Smooth, which needs the keys around. */
double ease(Ease e, double x);

struct Key {
    double t = 0;
    std::vector<double> v;
    Ease ease = Ease::Smooth;
    std::vector<double> in, out;            // slopes per second that somebody set by hand (Smooth); empty: found by itself
};

/** One property over time: numbers, a colour, yes or no, or a text that only jumps. */
struct Curve {
    enum Kind { Number, Vector, Color, Bool, Text } kind = Number;
    std::vector<Key> keys;                  // in the order of time
    std::vector<std::string> texts;         // of Text, one for a key
    static Curve parse(const Json& keys);
    void at(double t, std::vector<double>& out) const;
    /** The value as the project writes it. */
    Json json(double t) const;
    /** Slope of a component on both sides of a key. */
    double slope(size_t key, size_t part, bool after) const;
    size_t parts() const { return keys.empty() ? 0 : keys[0].v.size(); }
};

struct Bar { double t = 0, len = 1; std::string what; Json json; double end() const { return t + len; } };

struct Track {
    enum Kind { Object, Camera, Cuts, World, Sounds, Texts } kind = Object;
    int index = 0;                          // in the list of the project
    int object = 0;
    std::string name;                       // of a camera
    int lookAt = 0;
    bool mute = false;
    std::map<std::string, Curve> curves;
    std::vector<Bar> bars;                  // clips, cuts, sounds, texts, in the order of time
};

/** What the lens sees. */
struct Shot { bool any = false; V3 pos, rot; float fov = 50, focus = 0, blur = 0; };

struct Film {
    std::string scene;
    double fps = 30, length = 8;
    int width = 1920, height = 1080, samples = 16;
    double shutter = 180;                   // degrees: 360 = the light of the whole frame
    std::vector<Track> tracks;
    static Film parse(const Json& j);
    const Track* camera(const std::string& name) const;
    /** The camera that is on at this time ("" when there is none). */
    std::string cameraAt(double t) const;
    /** `where`: position of an object of the scene at this time, for cameras that look at one. */
    Shot shot(double t, const std::function<bool(int, V3&)>& where) const;
    Shot shot(const std::string& camera, double t, const std::function<bool(int, V3&)>& where) const;
    int frames() const;
    /** `to`, but on the same side of every cut as `from`: the shutter is never open over one. */
    double sameShot(double from, double to) const;
};

// ---- changes, for the editor, the API and scripts; `film` and `track` are parts of the project
Json make(const std::string& scene);
/** The track of an object, a camera or a kind of bar; made when it is missing. */
Json& objectTrack(Json& film, int object);
Json& cameraTrack(Json& film, const std::string& name);
Json& barTrack(Json& film, const char* bars);                                    // "cuts", "sounds", "texts"
Json& worldTrack(Json& film);
Json* findObjectTrack(Json& film, int object);
/** A key at a time: a new one, or another value for the one that is there. Rotations take the short way from the key before. */
void setKey(Json& track, const std::string& prop, double t, const Json& value, const std::string& ease = "");
void removeKey(Json& track, const std::string& prop, double t);
/** Fewer keys with the same movement, at most `error` away from it (after a recording). */
void thin(Json& keys, double error);
/** Rotation (degrees, as the engine turns: Y · X · Z) that looks along a direction. */
V3 lookRotation(V3 dir);
/** The same turn as `r` with angles as near as possible to `before`. */
V3 nearTurn(V3 r, V3 before);

}  // namespace film
}  // namespace vxe
