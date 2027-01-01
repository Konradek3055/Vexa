// VirtualExchange Engine – a 2D/3D game engine driven by VX scripts.
//
// Layers: Engine (scene, physics, scripts, input, sound – no graphics) → FrameData (what to draw)
// → Renderer (OpenGL ES 3 / OpenGL 3.3). The platform (Android, PC, windowless mode) supplies time, screen and touch.
#pragma once

#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "navigation.h"
#include "../audio/audio.h"
#include "film.h"
#include "../core/json.h"
#include "../core/vmath.h"
#include "../physics/flat.h"
#include "../physics/physics.h"
#include "../vx/vx.h"
#include "animator.h"
#include "assets.h"
#include "effects.h"
#include "liquids.h"
#include "ripples.h"
#include "particles.h"
#include "panorama.h"
#include "terrain.h"

namespace vxe {

enum Mesh : int { MESH_CUBE, MESH_SPHERE, MESH_PLANE, MESH_CYLINDER, MESH_CONE, MESH_PYRAMID, MESH_DISC, MESH_TORUS, MESH_CAPSULE, MESH_WATER, MESH_DECAL, MESH_BUILTIN_COUNT };

struct MeshData {
    Block<float> verts;       // x y z nx ny nz u v; a normal longer than 1 carries the colour of its corner, see cornerColor()
    Block<float> skin;        // skinning: 4 bone indices + 4 weights per vertex (empty = none)
    Block<uint32_t> idx;
    int version = nextVersion();   // another number for every content: what is on the GPU is found by it
    V3 bmin{-0.5f, -0.5f, -0.5f}, bmax{0.5f, 0.5f, 0.5f};
    Color tint{1, 1, 1, 1};        // the average of the colours of the corners
    bool plain = false;            // it needs no simpler versions: a tile of a streamed world
    bool keepBorder = false;       // a part of something larger: its simpler versions keep the edge, so no gaps open
};

/** Colours of corners (COLOR_0 of glTF) need no room of their own: six bits of red, green and blue (as roots of the light) are the length of the normal minus 2. The shaders and the
    makers of simpler meshes take them apart again. White is no colour. */
void cornerColor(float* normal, float r, float g, float b);
MeshData buildMesh(int kind);
/** Names of the textures that the engine makes itself, usable everywhere an image is. */
const std::vector<std::string>& surfaceNames();
bool makeSurface(const std::string& name, bool normals, TextureData& out);
/** Looks (colour grading): the names of the built-in ones, one of them as a table of 32 × 32 × 32 colours in a picture, and one out of a .cube file. */
const std::vector<std::string>& lookNames();
bool makeLook(const std::string& name, TextureData& out);
bool readLook(const std::vector<uint8_t>& file, TextureData& out, std::string& err);
uint32_t packColor(Color c);

/** PBR material: colour, roughness, metalness, textures (colour, normals, metal/roughness, emission, AO),
 *  transparency and procedural patterns (computed in the shader, no textures). */
struct Material {
    Color base{1, 1, 1, 1};
    float rough = 0.6f, metal = 0.0f;
    int pattern = 0;               // 0 none, 1 checker, 2 grid, 3 noise, 4 stripes, 5 bricks, 6 wood, 7 tiles
    Color patColor{0, 0, 0, 0.25f};
    float patScale = 1;
    int texAlbedo = -1, texNormal = -1, texMR = -1, texEmissive = -1, texOcc = -1;
    Color emissive{0, 0, 0, 1};
    float normalScale = 1;
    float uvScale[2] = {1, 1};
    int alpha = 0;                 // 0 opaque, 1 cut out (cutoff), 2 blended
    float cutoff = 0.5f;
    bool doubleSided = true, unlit = false;
    float coat = 0, thin = 0, velvet = 0;     // varnish over it; light goes through it (leaves, skin, wax); fibres that stand up (cloth)
    float glass = 0, bend = 1.5f;  // how much light goes straight through its body, and how strongly it is bent there: 1 a thin pane, 1.33 water, 1.5 glass, 2.4 diamond
    float ground = 0;              // it shows an aerial photograph: metres of one of its pixels; what is smaller is made up
    float flakes = 0;              // tiny mirrors in the paint of a car
    float relief = 0;              // how deep its normal map goes, when that has heights: 1 is a sixteenth of the picture
    int kind = 0;                  // 3 decal: a picture on whatever is in its box; 1 terrain: the five textures are the layers' weights and the layers; 2 water: see extra
    float extra[4] = {};           // terrain: repeats per metre of each layer; water: height, length, direction of the waves, foam
    int texFar = -1;               // terrain: one picture of all of it, for rays
};

struct Item3D {
    int mesh; M4 model; Color color; float emissive = 0; bool lit = true; Material mat{}; bool castShadow = true, rays = true;        // rays: it is seen by rays, in mirrors for example
    float shown = 1, from = 0, to = 0;     // comes and goes softly: how much of it is there, and the distances (m) where it begins and ends
    bool melts() const { return boneOffset < 0 && (shown < 1 || from > 0 || to > 0); }
    int boneOffset = -1, boneCount = 0;    // skinning: bone matrices in FrameData::bones
    uint64_t id = 0;                       // the same object in the next frame (for its motion)
    float depth = 0;                       // distance from the camera (sorting of transparent objects)
    bool flat = false, clean = false;      // a flat mirror: the scene is drawn once more for it; nothing settles on it
    bool selected = false;                 // outline of the selection (editor)
};

/** Point light or spot light (cone). */
struct Light { V3 pos, dir{0, -1, 0}; Color color{1, 1, 1, 1}; float intensity = 1, range = 10, inner = 0, outer = -1; int type = 0; bool shadow = true; float flame = 0; };          // flame: how large the fire is whose light this is

/** Ground with grass on it: textures of its heights and layers (see Terrain), its place, size in metres. */
struct Ground { int heights = -1, paint = -1, points = 0; V3 at; float size = 0, low = 0, range = 0, grass = 0, grassHeight = 0; Color color; };

/** 2D batch: triangles from start to start+count with one texture (-1 = font/shape atlas). */
struct Batch2D { int tex; uint32_t start, count; };

struct V2 { float x, y, u, v; uint32_t rgba; };

/** A picture that the game draws itself, for surfaces of the scene: screens, dials, boards. */
struct Canvas {
    int tex = -1;                           // its place among the textures
    float w = 512, h = 512;
    bool now = false;                       // it was drawn anew in this frame; otherwise it stays as it is
    std::vector<V2> tris;
    std::vector<Batch2D> batches;
};

/** Smooth edges without the pictures before: none, looked for quickly (FXAA), looked for well (SMAA), several points for each pixel (SSAA), several points for the shapes but one light for each thing in a pixel (MSAA). */
enum class Edges : uint8_t { Off, Fast, Good, Many, Shapes };

/** Afterglow, the light that bounces, as somebody wants it: apart from the rest of the quality, with rays and without. */
struct Afterglow {
    int level = -1;                     // -1 by the quality of the picture, 0 off, 1 low, 2 medium, 3 high, 4 ultra
    float strength = 1;                 // how bright light is after it bounced
    float distance = 1;                 // how far around the camera it is remembered: 1 is 64 metres to every side; larger is also coarser
    float speed = 0.5f;                 // 0: calm, follows slowly; 1: at once, but less calm
    bool operator==(const Afterglow& o) const { return level == o.level && strength == o.strength && distance == o.distance && speed == o.speed; }
};

/** Everything the renderer needs to draw a frame. */
struct FrameData {
    int width = 1, height = 1;              // piksele
    float virtW = 360, virtH = 640;         // 2D units of the script
    Color skyTop{0.35f, 0.55f, 0.85f}, skyBottom{0.75f, 0.85f, 0.95f};
    int phoneTier = -1;                     // what a phone is asked for (phone_quality): 0 light, 1 advanced, 2 the same as a PC; -1: nobody has said
    Afterglow afterglow;
    bool has3D = false;
    M4 view, proj;
    V3 camPos;
    V3 sunDir{-0.4f, -1.0f, -0.3f};
    Color sunColor{1, 0.97f, 0.9f};
    Color ambient{0.35f, 0.38f, 0.45f};
    Color fogColor{0.75f, 0.85f, 0.95f};
    float fogNear = 40, fogFar = 160;
    std::vector<Item3D> items;
    std::vector<int> wanted;                // pictures that will be needed soon: they go to the card although nothing shows them yet
    std::vector<Item3D> shadows;            // blob shadows (when there is no shadow map)
    bool shadowMap = true;                  // real shadows from the sun
    V3 shadowCenter;
    float shadowSize = 25;
    bool sunDisc = true;
    float exposure = 1.0f;
    std::vector<float> particles;           // x y z size r g b a (squares facing the camera)
    /** Particles of one description: 20 numbers each in `swarm` (place, size; colour; the way they are drawn out, turn; picture, adds its light, two free; how far they came in this frame, one free: the renderer puts the light of the lamps there). */
    struct Swarm { int tex = -1, columns = 1, rows = 1; uint32_t first = 0, count = 0; bool lit = false, sorted = false; };
    std::vector<Swarm> swarms;
    std::shared_ptr<const std::vector<uint16_t>> ripples;       // small waves around the camera (ripples.h): height and foam, and where the sheet begins. None: the water is calm
    float ripplesAt[2] = {};
    unsigned ripplesNow = 0;
    std::vector<float> swarm;
    /** Undertow: eight numbers for every drop (place, how wide; the way it goes in this frame, kind + foam * 0.99), and what the kinds look like. */
    std::shared_ptr<const std::vector<float>> drops;
    std::vector<LiquidKind> liquids;
    unsigned dropsNow = 0;
    float dropsApart = 0.07f;
    std::vector<Puff> puffs;                // smoke, fire, sparks (effects.h)
    int sheets[4] = {-1, -1, -1, -1};       // their moving pictures, among the textures: smoke a and b, fire a and b
    std::vector<V2> tris2d;                 // 2D triangles (virtual coordinates, y down)
    std::vector<Batch2D> batches2d;         // textures of the consecutive parts of tris2d
    std::vector<Canvas> canvases;
    std::vector<float> bones;               // bone matrices (16 numbers per bone) of all skinned objects
    std::vector<Light> lights;
    std::vector<Ground> grounds;
    float bloom = 0.25f, bloomThreshold = 1.0f;
    float signature = 0;                    // how much of the picture is Vexa's own way with light, see signature() in screen.hlsl
    float vignette = 0.0f;
    float ssao = 0.6f;                      // ambient occlusion (strength 0–1)
    float time = 0;                         // seconds since the start
    float reflections = 1;                  // of what is on the screen (0–1)
    int layer = 0;                                        // what has settled on everything (weathering): 0 nothing, 1 snow, 2 dust, 3 sand, 4 moss, 5 ash, 6 frost
    float layerAmount = 0, layerScale = 1;
    float wet = 0, rain = 0;                              // how wet everything is, how hard it rains
    float life = 0.5f;                                    // unevenness of surfaces without pictures
    float localLight = 0.3f;                              // parts of the picture are lit for themselves
    double origin[2] = {0, 0};                           // where the zero of the scene lies in a bigger world (world_origin)
    int groundTex = -1;                                    // the scan of what the ground of aerial photographs is made of, see ground_look()
    float groundSize = 3;
    bool hazeFar = false;                                // haze also on what is farther away than the part that the sun and the lamps light: whole landscapes
    float haze = 0, hazeFalloff = 0.15f, hazeLevel = 0;   // density of the air per metre, how fast it thins with height, ground level
    float clouds = 0;                       // 0–1
    float skyLight = 1;                     // strength of the light from the surroundings
    int look = -1;                          // a table of colours among the textures, see makeLook()
    float lookPower = 1;
    float halation = 0, flare = 0, streaks = 0, fringe = 0;      // of the film: red light around bright things; of the lens: ghosts of lights, long lines, coloured edges (0 … 1)
    int tone = 1;                           // tone curve: 0 ACES, 1 AgX
    float contrast = 1.3f, saturation = 1.25f, grain = 0, sharpness = 0.6f;
    bool realSky = false;                   // the sky of the earth, worked out from where the sun stands; clouds have a body
    std::shared_ptr<const Panorama> panorama;                    // a photograph of all around is the sky, instead of what was worked out
    float skyTurn = 0, skyPower = 1, skyGround = 0, skyGroundSize = 40;       // turned by radians; how bright; how high the camera stood that took it (0: all of it is far away), how far its ground goes
    float dust = 1;                         // in its air: 0.3 clear mountains, 1 a normal day, 5 hazy
    float eye = 0;                          // how much the picture adapts to the light by itself (0 … 1)
    float focus = 0, focusBlur = 0, motionBlur = 0;      // a lens and a shutter for games: the distance that is sharp, how much the rest blurs (0 … 1); frames that the shutter is open
    signed char rayParts[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};     // ray_option(): RayPart in scene.h
    int rayTracing = -1;                // the same for rays: 0 off … 4 ultra
    int quality = -1;                   // what the game asked for: 0 low … 3 ultra, -1 the program around it decides
    int upscaler = -1;                      // who makes a large picture out of a small one (gpu::Upscaler), -1 the program around the game decides
    float sceneSize = 0;                    // how much of the size of the picture the scene is drawn in, 0 the same
    bool smooth = true;                     // temporal anti-aliasing
    Edges edges = Edges::Off;               // without it: what one picture alone can do for its edges
    bool finer = false;                     // with smooth: what is gathered is kept in more points than the screen has (TSR)
    /** 2, 4, 8 or 16: points for a pixel (MSAA, SSAA), pictures or points that are gathered for it (TAA, TSR), how far an edge is followed (FXAA, SMAA); 0 the usual for each. */
    int smoothLevel = 0;
    int level(int usual) const { return smoothLevel > 0 ? smoothLevel : usual; }
    int between = 0, betweenTimes = 1;      // pictures between the frames (gpu::Between), and how many are shown for each frame
    /** "taa", "tsr", "msaa", "smaa", "fxaa", "ssaa" or "off"; false: no such name. */
    bool smoothBy(const std::string& name);
    const char* smoothedBy() const;
    float shiftX = 0, shiftY = 0;           // without it: moves the picture by a part of itself (−1…1 is all of it); films take many shifted pictures for one
    bool grid = false;                      // floor grid (scene view in the editor)
    std::vector<std::pair<V3, V3>> lines;   // helper lines (editor: colliders, lights)
    std::vector<Color> lineColors;
};

struct Touch { int id; float x, y; bool down; };

struct Input {
    std::vector<Touch> touches;             // piksele
    std::vector<std::string> keysDown;      // keyboard (PC): "left", "space", "w"...
    float stickX = 0, stickY = 0;           // hardware gamepad
    bool a = false, b = false;
    // everything a gamepad or a flight stick has: left stick, right stick, triggers (0 … 1); its buttons are keys, "pad_x"; `raw`: the axes as the driver counts them
    bool padThere = false;
    float axes[6] = {};
    std::vector<float> raw;
    float mouseX = 0, mouseY = 0, wheel = 0;  // pixels
    bool mouse[3] = {};                     // left, right, middle
    bool relative = false;                  // the pointer is held: moveX, moveY say how far the hand has moved it
    float moveX = 0, moveY = 0;
};

struct Entity;

class Engine {
public:
    Engine();
    ~Engine();

    /** Loads a game script (VX language). Returns an empty text or an error. */
    std::string load(const std::string& source);
    /** Sets a global name of the script: the program talks to a script of its own. */
    void tell(const std::string& name, double v);
    void tell(const std::string& name, const std::string& v);
    /**
     * Loads a project (format project.vxp – see docs/engine/project-format.md): world settings, scene objects, scripts.
     * editMode: editor mode – scripts do not run, physics stands still, the camera belongs to the editor.
     */
    std::string loadProject(const Json& project, bool editMode = false, const std::string& scene = "");
    /** Sets the fields of an object from its JSON description (editor: Inspector). */
    void applyEntityJson(int id, const Json& e);
    void addEntityJson(const Json& e);
    void removeEntity(int id) { removeEntities({id}); }
    void removeEntities(const std::vector<int>& ids);
    /** Makes one object the child of another; for the editor, after addEntityJson(). */
    void linkParent(int id, int parent);
    /** The first thing on a ray, bodies and things that are only seen; the objects in `without` do not count. */
    bool surface(V3 from, V3 dir, const std::set<int>& without, V3& at, V3& normal, float reach = 2000);
    /** Ray from a screen pixel → object id (0 = nothing). */
    int pick(float px, float py);
    void setEditorCamera(V3 pos, V3 target, float fovDeg, V3 up = V3(0, 1, 0)) { camPos = pos; camTarget = target; fov = fovDeg; scene3D = true; follow = nullptr; camUp = up; }
    /** For the editor: where one can walk, as lines. `anew`: look at the scene again. */
    void showWalkable(bool anew, V3 around, float reach, std::vector<std::pair<V3, V3>>& border, std::vector<std::pair<V3, V3>>& ground);
    /** Where save_game() puts what a game wants to keep. Without a folder it is kept in memory only. */
    void setSaves(const std::string& folder) { saves = folder; }
    // ---- films (film.h)
    /** Puts everything that the film moves where it is at a time; `camera`: and looks through its camera. */
    void holdFilm(const film::Film& f, double t, bool camera);
    void lookThrough(const film::Shot& s);
    /** The camera of the last holdFilm(). */
    const film::Shot& filmShot() const { return filmed; }
    /** The middle of an object in the world. */
    bool entityMiddle(int id, V3& at);
    /** Curtain and titles are drawn into the picture, also in the editor. */
    void showFilm(bool on) { filmShown = on; }
    /** For what follows from the time alone: clouds, water. */
    void setTime(double t) { time = t; }
    void setSelected(int id, std::set<int> more = {}) { selectedId = id; selectedMore = std::move(more); }
    /** Objects that pick() does not see. */
    void setLocked(std::set<int> ids) { locked = std::move(ids); }
    bool isEditMode() const { return editMode; }
    /** Touch screen: the virtual pad of use_pad() is drawn and handled (PC: keyboard/hardware gamepad). */
    void setTouchUi(bool on) { touchUi = on; }
    /** Brings an address into `out`; "" or an error. Given by the platform, so that the engine itself knows no network. */
    using Fetcher = std::function<std::string(const std::string& url, std::string& out, uint64_t most)>;
    /** A game may download files into this folder from the hosts that its project names, see download.cpp. */
    void setDownloads(const std::string& folder, Fetcher f);
    /** One frame: dt in seconds, screen size in pixels. */
    void frame(float dt, int width, int height, const Input& in);
    const FrameData& frameData() const { return fd; }
    void betweenFrames(int by, int times) { fd.between = by; fd.betweenTimes = times; }
    const std::string& error() const { return err; }
    bool developing = false;                                 // the game was exported for whoever makes it, or runs in the editor: development()
    const std::vector<std::string>& log() const { return logLines; }
    /** Sound events since the last read (e.g. "sfx:jump", "tone:440:0.2:square", "music:123:0.8"). */
    std::vector<std::string> takeAudio();
    bool mouseLocked() const { return holdMouse; }          // a script wants the pointer held and hidden
    void freeMouse() { holdMouse = false; }
    bool escapeQuits() const { return escQuits; }
    bool wantsQuit() const { return quit; }
    /** What preload() still reads: how much is done, how much there is. */
    std::pair<int, int> loadingNow() const;
    /** Does the game want the whole screen? -1: it has not said anything since the last time. The window tells back what it is. */
    int takeFullscreen() { return std::exchange(askFull, -1); }
    /** The program around the game says what the graphics card can: pictures shown for one frame at most with a gpu::Between; and how many a second the window shows. */
    std::function<int(int)> mostBetween;
    float shownFps = 0;                     // told by a platform that counts the pictures on the screen
    float countedFps = 0, countedTime = 0;  // and counted here where none does
    int countedFrames = 0;
    void tellFullscreen(bool on) { isFull = on; }
    std::vector<MeshData>& meshes() { return meshList; }
    std::vector<TextureData>& textures() { return texList; }
    /** Function that reads the project's asset files (PC: project folder, Android: game files). */
    void setAssetReader(AssetReader r) { reader = std::move(r); }
    /** Assets embedded in the project (base64 from project.assets) – read before files. */
    bool readAsset(const std::string& name, std::vector<uint8_t>& out);
    int modelIndex(const std::string& name);
    int lookIndex(const std::string& name);
    std::shared_ptr<const Panorama> panoramaOf(const std::string& name);
    std::map<std::string, std::shared_ptr<const Panorama>> panoramas;
    /** A normal map with heights in its fourth channel; without a normal map it is made from the heights. */
    int reliefIndex(const std::string& normals, const std::string& heights);
    int textureIndex(const std::string& name, bool srgb = true);
    /** The terrain with this name (a file or one made by a script); null: there is none. */
    Terrain* terrain(const std::string& name);
    /** Where a ray meets the ground of a terrain. */
    bool terrainRay(int id, V3 from, V3 dir, V3& at);
    /** A material of the project changed: every object that has it changes its look. */
    void setMaterial(const std::string& name, const Json& m);
    /** After a change of its heights or its paint inside `a`; `settings`: the layers or the grass changed too. */
    void terrainChanged(const std::string& name, const Terrain::Area& a, bool heights, bool paint, bool settings = false);
    /** Height of the waves of a sheet of water at a place in the world, and whether there is water at all. */
    bool waterAt(float x, float z, float& y) const;
    const ModelAsset* model(int i) const { return i >= 0 && i < (int)models.size() ? &models[i] : nullptr; }
    audio::Mixer& mixer() { return mix; }
    /** Scene view in the editor: grid, light icons, collider outlines. */
    void setEditorOverlay(bool on) { overlay = on; }
    /** Live state of an object (Inspector in Play mode): fields as in the project. */
    Json entityJson(int id);
    /** Live list of scene objects: [{id, name, parent, kind}] (hierarchy in Play mode, objects from spawn() included). */
    Json listEntities();
    /** Animation preview in the editor: clip, time (s), speed (0 = stands still). */
    void animPreview(int id, const std::string& clip, float time, float speed);
    float animTime(int id);
    /** The state that the animator of an object is in, "" without one. */
    std::string animatorState(int id);
    /** World matrix of an object (after the last frame) – editor handles for objects with a parent. */
    bool entityWorld(int id, M4& out);
    V3 entityBoundsMin(int id);
    V3 entityBoundsMax(int id);
    /** Material by index (model import). */
    std::vector<Material>& materials() { return matList; }
    /** The editor shows which nodes of visual scripts run: number of the node → time of the last run. */
    void traceVisual(bool on) { traceGraphs = on; }
    const std::unordered_map<int, double>& traces() const { return traced; }
    double now() const { return time; }
    Physics::Stats physicsStats() const { return phys.stats(); }
    size_t entityCount() const { return ents.size(); }
    vx::VM& vm() { return *vmp; }

private:
    friend struct Bind;
    std::unique_ptr<vx::VM> vmp;
    FrameData fd;
    std::string err;
    std::vector<std::string> logLines;
    std::vector<std::string> audio;
    std::vector<MeshData> meshList;
    std::vector<TextureData> texList;
    std::vector<Material> matList;
    std::vector<ModelAsset> models;
    std::unordered_map<std::string, int> modelByName, texByName;
    std::unordered_multimap<uint64_t, int> texByContent;                    // pictures out of models, by their pixels: the same one is there once
    struct Ahead;
    std::unique_ptr<Ahead> ahead;                                           // what a game reads before it needs it: preload()
    std::vector<std::shared_ptr<const struct ReadModel>> held;              // the files that its models came out of
    AssetReader files() const;                                              // what lies in the project, then what lies beside it
    std::unordered_map<std::string, std::string> embedded;   // name → bytes (assets embedded in the project)
    std::unordered_map<std::string, std::shared_ptr<const std::vector<uint8_t>>> soundCache;
    AssetReader reader;
    audio::Mixer mix;
    bool overlay = false;
    Physics phys;
    Flat flat;
    struct Label { std::string text; float x, y, size; uint32_t color; };
    std::map<std::string, Label> labels;
    std::unordered_map<int, double> traced;
    bool traceGraphs = false;
    uint32_t made = 0;                      // objects so far
    std::deque<uint32_t> marks;             // those of mark(), the oldest first
    std::shared_ptr<const std::vector<uint8_t>> soundBytes(const std::string& name);
    struct Positional { int id; Entity* e; float vol, range, pitch = 1; };
    std::vector<Positional> positional;     // sounds attached to objects (volume and panning from the position)
    void updatePositional();
    struct Land { Terrain t; int firstMesh = 0, material = -1, paintTex = -1, heightTex = -1, farTex = -1; float low = 0, range = 0; };
    std::unordered_map<int, std::unique_ptr<Land>> lands;       // by the number of their model
    int addTerrain(const std::string& name, Terrain&& t);
    int modelIndexOf(const Entity& e);
    bool rayLand(const Entity& e, V3 from, V3 dir, float t0, float t1, float& t) const;
    void wear(Entity* e, const Json& material);
    void dressTerrain(Land& l);
    void farPicture(Land& l);
    void water(float step);
    Liquids liquids;                                         // Undertow: what flows, drop by drop
    unsigned liquidsBuilt = 0, dropsShown = ~0u; float liquidsClock = 0, dropsBehind = 0; size_t liquidsNamed = 0;
    Ripples small;                                           // the waves that things make
    unsigned smallShown = 0;
    int musicId = 0;
    Json project;                           // the loaded project (scenes, prefabs) – for load_scene / spawn_prefab
    std::string sceneName, pendingScene;
    vx::Value instantiate(const Json& prefab, V3 at);
    int nextRuntimeId = 1000000;
    void animate(Entity* e, float dt);
    std::map<std::string, std::shared_ptr<const Animator>> animators;      // read from the project when a figure asks for them
    void useAnimator(Entity* e, const std::string& name);
    void emitAudio(const std::string& ev);
    std::vector<std::unique_ptr<Entity>> ents;
    vx::ObjClass* entityClass = nullptr;
    bool started = false;
    bool editMode = false;
    bool touchUi = true;
    int selectedId = 0;
    std::set<int> selectedMore, locked;
    std::vector<vx::ObjStr*> fieldNames;
    void nameFields();
    long long placedIn = -1;                               // the frame in which bodies were put in place for surface()
    std::unordered_map<int, Entity*> byId;                 // a guess that findById() checks
    bool rayAll(V3 o, V3 d, float max, float radius, const Entity* skip, RayHit& best);
    void applyEnvironment(const Json& env);
    vx::Value callNative(const char* name, std::vector<vx::Value> args, std::vector<std::pair<std::string, vx::Value>> kw = {});
    vx::Value jsonToValue(const Json& j);
    double time = 0;
    long frameNo = 0;
    float dt = 0;

    // camera and world
    V3 camPos{0, 4, 10}, camTarget{0, 0, 0};
    V3 camUp{0, 1, 0};
    float mouseMoved[2] = {};
    bool holdMouse = false, escQuits = true, quit = false, isFull = false;
    int askFull = -1;
    float pace = 1;                         // game_speed(): 0 stands still
    bool mouseKnown = false, finger = false;                                 // finger: there is no mouse, a finger plays it
    float fov = 60;
    Entity* follow = nullptr;
    // films
    struct Playing { std::string name; film::Film film; double t = 0; bool loop = false, camera = true; std::map<int, int> sounds; std::set<int> heard; V3 camPos, camTarget; float fov = 60; Entity* follow = nullptr; };
    struct FilmText { std::string text; float x, y, size; int align; Color color; };
    std::unique_ptr<Playing> playing;
    film::Shot filmed;
    std::vector<FilmText> filmTexts;
    float filmFade = 0;
    bool filmShown = false;
    void bindFilm();
    // ---- arms, heads and feet that follow what is there (limbs.cpp)
    void bindLimbs();
    void bendLimbs(Entity* e, const ModelAsset& m, float step);
    M4 whereIs(const Entity& e) const;                           // where it is in the world, without its scale
    // ---- breaking (shatter.cpp)
    struct Piece { std::string name; V3 at; float share = 0; };       // its model, where its middle is in the whole, how much of the whole it is
    void bindShatter();
    void buryPieces();
    const std::vector<Piece>& piecesOf(Entity& e, int n, int variant, const V3* hit);
    std::unordered_map<std::string, std::vector<Piece>> broken;
    std::vector<std::pair<long long, double>> mortal;                  // order of an object, when it goes
    int shards = 0;
    // ---- saved games (saves.cpp)
    void bindSaves();
    std::string saves;                                          // the folder; empty: only as long as the engine lives
    std::map<std::string, std::string> kept;
    // ---- finding the way (walk.cpp)
    void bindWalk();
    Navigation::Ray stillRay();
    bool wholeArea(Navigation::Settings& s, double cells);
    void walk(float step);
    void placeBodies();
    struct Walk { std::vector<V3> way; size_t next = 1; V3 goal, last{1e9f, 0, 0}; Entity* whom = nullptr; float speed = 3, stop = 0.3f, lift = 0, again = 0, still = 0; bool turn = true; };
    std::unordered_map<Entity*, Walk> walks;
    std::unique_ptr<Navigation> navigation;
    void tickFilm(float step);
    void endFilm(bool told);
    void drawFilm();
    float followDist = 8, followHeight = 4, followSmooth = 6;
    bool camFollowRot = true;
    float gravity = 20;
    bool scene3D = false;

    struct Particle { V3 pos, vel; float life, maxLife, size0, size1, grav, drag; Color c0, c1; };
    std::vector<Particle> parts;
    // smoke, fire, sparks: effects_play.cpp
    struct Burst { std::shared_ptr<ParticleCloud> cloud; int kind = 0, seed = 0; double from = 0, length = 0.3; effects::Sample at; bool tinted = false; Color tint; };
    std::vector<Burst> bursts;
    static constexpr int OWN_EFFECTS = 1000;        // from here on the effects of the game
    std::vector<ParticleKind> particleKinds;
    int effectIndex(const std::string& name) const;
    void buildSwarm(ParticleCloud& c, const ParticleKind& k, bool tinted, Color tint);
    void runCloud(ParticleCloud& c, const ParticleKind& k, const M4& world, V3 at, float amount, float size, float speed, bool warm, const Entity* own);
    std::vector<V3> burstGrounds;
    int burstSeed = 0;
    double sceneSince = 0;
    void bindEffects();
    void bindLiquids();
    void flowLiquids(float step);
    void showLiquids(float behind = 0);
    void buildLiquids();
    std::shared_ptr<const std::vector<float>> drops;
    void buildEffects();
    void filmEffects(const film::Film& f, double t);
    float effectGround(Entity* e, V3 at);
    bool shadowsOn = true;
    float shadowSize = 25;

    // 2D
    float virtW = 360;
    int onCanvas = -1;                      // where the 2D functions draw: -1 the screen
    void drawOn(int canvas);
    int canvasOf(const std::string& name);
    bool padOn = false;
    int padButtons = 2;
    struct PadState { bool left, right, up, down, a, b; float sx, sy; } pad{};
    std::vector<std::pair<float, float>> tapsNow;
    struct TouchNow { float x, y; int id; };
    std::vector<TouchNow> touchesNow;
    std::vector<int> prevTouchIds;
    Input input;
    std::vector<std::string> keysBefore;    // of the last frame, for pressed() and released()

    void bind();
    void bindWorld();
    struct Cover;
    std::shared_ptr<Cover> land_;                                           // what stands on the tiles of a wide country, see cover()
    float coverGlow = 0;
    void defineCover();
    struct Stream;
    struct StreamTile {};
    std::shared_ptr<Stream> world_;                                         // a country that is read piece by piece, see stream_world()
    std::vector<int> streamQuads, streamTex, streamMesh, mapWanted;                    // its meshes of the ground; places among pictures and meshes that are free again
    void defineStream();
    struct Downloads;
    std::shared_ptr<Downloads> loads;                                       // files a game brings from the internet, see download()
    void downloadApi(vx::VM* vmp);
    void allowDownloads(const Json& settings);
    int cameIn() const;                                                     // how many files the game brought in so far
    bool readDownloaded(const std::string& name, std::vector<uint8_t>& out) const;
    void buildStream();
    void giveBack(StreamTile& t);
    int streamWood(double x, double z) const;
    float streamHeight() const;
    void buildCover();
    void sync();
    void sync(Entity* e);                   // only this one
    void physics(float dt);
    void build3D();
    void updatePad();
    void drawPad();
    void callHook(const char* name, std::vector<vx::Value> args);
    void scriptError(const std::string& e);
    void destroyMarked();
    void loadSceneNow(const std::string& name);
    void startSounds(const Json& entities);
    Entity* findById(int id);
    void attachScript(Entity* e, const std::string& cls);

public:
    // ---- 2D drawing (used by the bindings)
    void rect(float x, float y, float w, float h, uint32_t c);
    void rounded(int tex, float x, float y, float w, float h, const float r[4], uint32_t c, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1);
    void fillPoly(const std::vector<std::pair<float, float>>& v, uint32_t c);
    void tri(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c);
    void circle(float x, float y, float r, uint32_t c, int seg = 32);
    void line(float x1, float y1, float x2, float y2, float w, uint32_t c);
    float text(const std::string& s, float x, float y, float size, uint32_t c, int align);
    float textWidth(const std::string& s, float size);
    void sprite(int tex, float x, float y, float w, float h, float rot, uint32_t c, float u0, float v0, float u1, float v1);
private:
    void use2DTex(int tex);
};

/** Scene object (engine data; a script sees it as an object of class Entity). */
struct Entity {
    vx::ObjInst* inst = nullptr;
    int mesh = MESH_CUBE;
    // 3D model (glTF/OBJ) and skeletal animation
    int model = -1;
    std::string modelName, texName, normalName, surfaceName;
    int tex = -1, normalTex = -1, surfaceTex = -1;
    float uvScale = 1, uvSize = 0;                         // uvSize: how many metres one picture covers; 0: uvScale says how often it is there
    void uvOf(Material& m) const {
        m.uvScale[0] = m.uvScale[1] = uvScale;
        if (uvSize <= 0) return;
        if (mesh == MESH_CUBE || mesh == MESH_PLANE) { m.uvScale[0] = 1 / uvSize; m.uvScale[1] = 0; return; }        // side by side, in the shader
        const float w = std::max(std::fabs(scale.x), std::fabs(scale.z)), h = std::fabs(scale.y);
        const bool round = mesh == MESH_SPHERE || mesh == MESH_CAPSULE || mesh == MESH_CYLINDER || mesh == MESH_CONE;
        m.uvScale[0] = std::max(1.0f, std::round((round ? 3.14159f * w : w) / uvSize));                              // whole, so that no seam is seen
        m.uvScale[1] = std::max(0.01f, (mesh == MESH_SPHERE ? 1.5708f * h : h) / uvSize);
    }
    struct Track { int clip = -1; float time = 0, speed = 1; bool loop = true; float weight = 1; };
    Track anim, prevAnim;             // current clip and the previous one (cross-fade)
    float fade = 0, fadeLen = 0;
    std::unique_ptr<AnimatorRun> mind;      // chooses the animations by itself
    std::string animatorName;
    std::vector<M4> nodeWorld;        // matrices of the model's nodes (model space)
    bool filmed = false;              // a film holds its animation
    bool limp = false;                // a ragdoll: physics moves the bones
    struct Bone { V3 t; Quat r; V3 s; };
    std::vector<Bone> risen;          // the pose it gets up from
    float rise = 0, riseLen = 0;
    bool animDirty = true;
    struct Limbs {
        struct Goal { std::string bone; bool look = false, away = false, hasPole = false; V3 at, pole; Entity* whom = nullptr; float weight = 1, now = 0, speed = 5, limit = 75; Quat turned; };
        struct Foot { std::string bone; float lift = 0; V3 normal{0, 1, 0}; };
        std::vector<Goal> goals;
        std::vector<Foot> feet;
        bool stand = false;
        float high = 0.5f, sink = 0;          // how high a step may be; how far the hips went down
    };
    std::unique_ptr<Limbs> limbs;
    int boneNode = -1;                // attachment to a bone of the parent (parent_bone)
    std::string boneName;
    // light
    int light = 0;                    // 0 none, 1 point, 2 spot
    Color lightColor;
    float intensity = 1, range = 10, spotAngle = 35;
    // smoke, fire, dust: which one (effects::names()), −1 none; where the object was in the last seconds
    int effect = -1;
    float effectAmount = 1, effectSize = 1, effectSpeed = 1;
    std::shared_ptr<ParticleCloud> cloud;   // of an effect that the game has described itself
    bool effectTinted = false, effectFilmed = false;
    Color effectColor;
    double effectSince = 0;
    std::vector<effects::Sample> been;
    std::vector<V3> grounds;
    // physics
    int collider = 0;                 // 0 box (rotated), 1 sphere, 2 capsule, 3 none, 4 mesh (every triangle), 5 hull
    bool trigger = false;
    float mass = 1;
    std::vector<Entity*> triggerNow, triggerPrev;
    V3 pos, rot, scale{1, 1, 1}, vel;
    Color color;
    float ground = 0;
    float emissive = 0, glow = 1;                        // glow: how strongly what shines in a model shines, windows and lamps in the day and at night
    bool visible = true, shadow = true, lit = true, catcher = false, flatMirror = false, weathered = true;      // catcher: only shadows are seen on it, over the sky behind
    Material mat;
    int body = 0;                // 0 none, 1 dynamic, 2 static, 3 kinematic, 4 character
    int upright = -1;            // does not fall over: 1 yes, 0 no, -1 capsules only
    bool fast = false, hasScripts = false, kicked = false;
    V3 spin;                     // turning speed, degrees per second
    float damping = 0, spinDamping = 0.05f;
    V3 force, impulse, impulsePos, twist;   // pushes since the last step
    bool impulseAt = false;
    uint32_t order = 0;          // when it was made
    float placedAs[9] = {-1e30f};      // place, turn and size that `placed` was made of
    M4 placed = M4::identity();
    uint64_t seen = 0;           // what its fields were when they were read (Engine::sync)
    // water
    float waves = 0.25f, waveLength = 9, waveDir = 0.6f, foam = 0.8f, clearness = 3;
    bool wet = false;
    int liquid = -1; float flow = 0; bool poured = false;      // liquid: the kind that is in it or runs out of it; flow: litres in a second, 0 it is full at the start
    float wake = 1;              // how strongly it stirs the water that it moves through, 0: not at all
    V3 wasAt; double wasWhen = -1;
    float floats = 1;            // how strongly water carries it, 0: it sinks
    float grav = 1, bounce = 0, friction = 0.6f;
    bool onGround = false;
    bool dead = false;
    Entity* parent = nullptr;
    M4 world;
    std::vector<Entity*> contacts, hadContacts;
    bool wheel = false;          // a car moves it
    V3 aabbMin() const;
    V3 aabbMax() const;
    V3 halfExt() const;               // half extents of the box (with a model: model bounds × scale)
    V3 center() const;                // centre of the collider in the world
    V3 lmin{-0.5f, -0.5f, -0.5f}, lmax{0.5f, 0.5f, 0.5f};   // local bounds (mesh or model)
};

uint32_t packColor(Color c);

}  // namespace vxe
