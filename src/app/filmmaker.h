// Turns a film of a project into a video. Every frame is made of many pictures: each at another moment while the shutter is open, through another point of the lens and
// shifted by another part of a pixel. Together they have smooth edges, real motion blur and real depth of field; nothing is taken over from the frame before, so nothing
// smears (Movie Render Queue of Unreal and Cycles of Blender work the same way). The other way, `live`, draws every frame once, as a game does: smooth edges, light and
// reflections come out of the frames before. Much faster, and the same picture as while playing.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "forecast.h"
#include "../engine/engine.h"
#include "../render/scene.h"
#include "video.h"

namespace vxe {

struct FilmOrder {
    std::string name, out;
    int width = 0, height = 0, samples = 0; // 0: as the film says
    double fps = 0, shutter = -1;
    double from = 0, to = 0;                // seconds; to = 0: to the end
    int level = 2;                          // quality of the scene (Quality::of)
    int rays = -1;                          // ray tracing, a RayLevel up to path tracing; -1: ultra at level 3, otherwise none
    RayParts rayParts;                      // single parts of it on or off, and the extras
    int quality = 85;                       // of the file
    std::string codec;                      // see videoKinds(); empty: by the ending
    /** How sure a frame has to be before the next one begins. All: every picture is made. Best: until not even half a step of a screen would change. Good: until more of them change nothing one could see. Fast: a trace of grain may stay. Draft: to look at the movement. */
    enum Effort { Draft, Fast, Good, Best, All };
    int effort = Good;
    bool live = false;                      // as a game draws it: every frame follows from the one before, `samples` and `effort` mean nothing
    bool fine = true;                       // live, but with more than a game has time for: finer than the screen, two steps for a frame, rays for every pixel
    int encoder = 0;                        // see VideoOptions
    double megabytes = 0;                   // the file is to be about this large; 0: by its quality
    double megabits = 0;                    // Mbit/s for the picture; 0: by its quality or size
    double keys = 0;                        // seconds between key frames, 0: automatic
    int soundKbit = 192;
    bool deep = false;                      // 10 bits, see VideoOptions
    int care = 1;                           // of an encoder on the processor: 0 fast … 2 slow
    bool gentle = false;                    // rests between the pictures: the computer stays cooler and quieter, the film takes longer
    bool resume = false;                    // pictures (.png, .jpg): those that an earlier try has made stay
    bool sound = true;
};

/** Offsets of one of many pictures. */
struct FilmSample { double time = 0; float x = 0, y = 0, lensX = 0, lensY = 0; };      // time −0.5…0.5 of the open shutter, x and y in pixels, the lens is a circle with radius 1
FilmSample filmSample(int i, int n);
/** The picture for one of them: the camera of the engine moved on its lens. */
void throughLens(FrameData& fd, const film::Shot& shot, const FilmSample& s, int w, int h);
/** Better than any game: nothing is left out because it is far away. */
Quality filmQuality(int level, const gpu::Caps& caps);
/** "off", "minimum", "medium", "high", "ultra", "path" or 0-5 as a RayLevel, -1 for anything else. */
int filmRays(const std::string& name);
/** "haze" turns a part on, "-sun" off. False: there is none of that name. */
bool filmRayPart(RayParts& parts, const std::string& name);

/** The sounds of a film from `from` to `to`, mixed: left, right, … */
std::vector<int16_t> filmSound(const film::Film& f, const std::function<std::shared_ptr<const std::vector<uint8_t>>(const std::string&)>& file, double from, double to);

/** Lets physics run from `from` to `to` and writes what it does with these objects as keys into the film: a car that falls from the sky, a wall that breaks.
 *  Everything else moves as the film says. "" or what went wrong. */
std::string recordPhysics(Json& project, const std::string& filmName, AssetReader files, const std::vector<int>& objects, double from, double to);

class FilmMaker {
public:
    FilmMaker(gpu::Device& dev, const Json& project, AssetReader files, FilmOrder order);
    ~FilmMaker();
    /** Works for about that long, between two frames of the window. false: it is finished (see error()). */
    bool work(double seconds);
    /** Stops and removes what is there of the file. */
    void cancel();
    const std::string& error() const { return err; }
    const std::string& log() const { return says; }
    int frame() const { return now; }
    int frames() const { return total; }
    /** Pictures made for a frame, on average. */
    double pictures() const { return now > same + there ? made / (now - same - there) : 0; }
    int repeated() const { return same; }   // frames in which nothing had changed: they were not made again
    bool looking() const { return ahead < scouts; }                // still finding out how long it will take
    int found() const { return there; }     // frames that were there already
    double seconds() const;                 // since the beginning
    double left() const;                    // to the end, as far as one can tell
    /** The last finished frame. */
    gpu::Texture* picture() const { return shown; }
    const FilmOrder& what() const { return order; }

private:
    int same = 0, there = 0;
    uint64_t still = 0;                     // what the last frame showed, when nothing moved in it; 0: something did
    uint64_t stillness(double t);
    uint64_t looksLike(double t);
    void keep();
    void finish();
    std::string job;                        // the note beside unfinished pictures
    int ready = 0, least = 16;              // frames that are there already; with fewer pictures than this nobody asks whether they are enough
    bool warm = false;
    bool moves = false;                     // something changes within this frame
    uint64_t looks = 0;
    gpu::Device& dev;
    FilmOrder order;
    std::unique_ptr<Engine> eng;
    film::Film film;
    SceneRenderer r;
    SceneAssets assets;
    ViewState view;
    gpu::Texture *one = nullptr, *sum = nullptr, *shown = nullptr, *half = nullptr, *doubt = nullptr;
    std::unique_ptr<Video> video;
    std::string err, says;
    int now = 0, total = 0, sample = 0, look = 0, needed = 0;      // look: with how many pictures it is measured again; needed: what the last frame took
    double made = 0, effort = 0, share = 1;                        // pictures: of all frames, of this one; how much of the picture is still worked out
    bool settled();
    void liveFrame(double t, bool& failed);
    double last = -1;                       // the moment of the last frame that was drawn, see liveFrame()
    bool done = false;
    float grain = 0;
    double began = 0;
    Forecast guess;                         // frames from the whole film are made at the beginning, only to see what they cost
    int scouts = 0, ahead = 0;
    double scoutAt = 0, spent = 0;          // when the look began; how long all of them took
    void sampleFrame(double t, bool& whole, bool& failed);
    void scout();
    std::vector<uint8_t> px;
    void draw(double t, const FilmSample& s);
    void drop();
};

}  // namespace vxe
