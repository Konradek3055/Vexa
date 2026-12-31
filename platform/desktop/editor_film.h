// What the section "Film" of the editor remembers. editor_film.cpp works with it.
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <imgui.h>

#include "../../src/app/filmmaker.h"
#include "../../src/audio/audio.h"
#include "../../src/engine/film.h"

namespace vxe {

struct FilmRoom {
    FilmRoom();
    ~FilmRoom();
    bool on = false;                    // this section is shown, not the game
    std::string name;                   // the film that is open
    film::Film film;                    // out of the project; `stale`: the project is newer
    bool stale = true;
    int version = 0;
    double t = 0, clock = 0;            // the line; the time since playing began
    bool playing = false, loop = true, record = true;
    ImVec2 insetA, insetB;              // where it is
    int preview = 1;                    // what the camera sees, in the corner of the scene: hidden, small, large
    // ---- the line of time
    double from = -0.25;                // time at the left edge
    float zoom = 90, side = 236, scroll = 0, width = 0;       // pixels for a second, width of the names
    bool curves = false;
    bool pinching = false;              // phones: two fingers lie on the line of time, not on the scene
    std::set<std::string> folded;
    struct Pick { int track; std::string prop; double t; bool operator<(const Pick& o) const { return track != o.track ? track < o.track : prop != o.prop ? prop < o.prop : t < o.t - 1e-5; } };
    std::set<Pick> keys;                // that are selected
    int barTrack = -1, bar = -1;        // or a clip, cut, sound, title
    std::string camera;                 // or a camera
    int lastSelected = 0;
    int curveTrack = -1;
    std::string curveProp;
    double low = 0, high = 1;           // of the curves
    enum Drag { None, Scrub, Pan, Box, Keys, Bar, Left, Right, Point, In, Out } drag = None;
    double grab = 0, dragKey = 0;
    size_t dragPart = 0;
    Json dragFrom;
    std::set<Pick> dragKeys;
    ImVec2 boxAt;
    bool moved = false, unsaved = false, lost = false;
    struct Copied { int track; std::string prop; Json key; };
    std::vector<Copied> copied;
    // ---- the scene as it is at the line
    struct Base { int id; std::string prop; Json base, shown; bool had; };
    std::vector<Base> base;
    bool posed = false;
    Json before;
    int beforeId = 0;
    // ---- the picture
    film::Shot shot;
    gpu::Texture* sum = nullptr;
    int gathered = 0;
    float live = 1;                     // pictures for a frame while it plays
    std::vector<double> key;            // what the gathered pictures show
    // ---- sound
    audio::Mixer mix;
    audio::Device out;
    std::map<int, int> voices;
    std::set<int> heard;
    std::map<std::string, double> lengths;
    double begin = 0;
    // ---- physics and the video
    bool askPhysics = false, showRender = false, part = false, start = false, stopped = false;
    int recordAll = 0, kind = 0, level = 2, rays = -1, quality = 85, effort = 2, encoder = 0;
    bool gentle = false;
    int asGame = 0;                     // 0 classic, 1 as a game draws it but finer, 2 exactly as a game, see FilmOrder
    double megabits = 40, keyEvery = 0;                     // Mbit/s when it is `rated`; seconds between key frames
    bool rated = false, deep = false;
    int soundKbit = 192, care = 1;
    double megabytes = 0;
    RayParts rayParts;
    std::string videoOf;                // the film whose choices for the video these are
    double recordFrom = 0, recordTo = 0;
    double fps = 0;                     // of the file; 0: as the film
    int size = 0;                       // one of the sizes in the window for the video; 0: as the film
    bool sound = true, resume = true;
    bool limit = false;                 // the file is to be at most `megabytes` large
    bool powerOff = false;              // when all is ready; never kept: it is meant for one evening
    double offAt = 0;
    double touched = 0;                 // when somebody last did something in the window
    std::unique_ptr<FilmMaker> maker;
    FilmOrder order;
    std::vector<FilmOrder> next;        // videos that wait
    std::string report;                 // what became of those that were made, one line for each
    std::string says, made;
};

}  // namespace vxe
