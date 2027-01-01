// Draws a frame of the game or of the editor through the graphics layer (Vulkan, Direct3D 12, Direct3D 11).
//
// Passes: shadow maps (sun: cascades; lamps) → depth, normals and motion → ambient occlusion → reflections → light (PBR, lamps
// found through clusters) and sky → haze with shafts of light → transparent things and particles → temporal anti-aliasing → glow
// → tone curve, outline → lines of the editor → 2D.
#pragma once

#include <unordered_set>
#include <thread>
#include <mutex>
#include <memory>
#include <deque>
#include <condition_variable>
#include <cstring>
#include <future>
#include <string>
#include <unordered_map>
#include <vector>

#include "hidden.h"
#include "wetskin.h"
#include "../engine/engine.h"
#include "../gpu/gpu.h"

namespace vxe {

/** The parts of ray tracing. The first four belong to the levels: each -1 as the level has it, 0 off, 1 on, also without a level. The others are extras that no
 *  level and not even path tracing has: they are on only where somebody turned them on. */
enum RayPart { PartSun, PartLamps, PartReflections, PartLight, PartHaze, PartMirrors, PartGlass, PartCorners, PartSoftLamps, PartRooms, RAY_PARTS };
struct RayParts { signed char on[RAY_PARTS] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}; };
/** "sun", "lamps", "reflections", "light", "haze", "mirrors", "glass", "corners", "soft_lamps", "rooms" → RayPart, or -1. */
int rayPart(const std::string& name);
enum RayLevel { RaysOff, RaysMinimum, RaysMedium, RaysHigh, RaysUltra, RaysPath };       // Path: the light finds its way over four surfaces in every pixel

/** How much work the renderer puts into the picture. */
struct Quality {
    int level = 2;                      // 0 phones, 1 medium, 2 high, 3 ultra
    int shadowSize = 2048, cascades = 4, lampSize = 1024, lampMaps = 12;
    bool occlusion = true, reflections = true, haze = true, glows = true, bounce = true;       // glows: Afterglow works unless somebody turned it off; bounce: light that surfaces throw at each other, without rays from what is on the screen
    float shadowDistance = 0;           // 0: from the scene
    float scale = 1;                    // the scene is drawn that much smaller than the picture, frames together make up for it
    // Ray tracing, on cards that can. rayLevel: 0 off, 1 minimum: shadows of the sun; 2 medium: and reflections, some lamps; 3 high: and bounced light, all lamps; 4 ultra: more rays of each; 5 path tracing. RayParts turns single ones on and off
    int rayLevel = 0;
    bool rays = false, raySun = false, rayMirror = false, rayBounce = false;
    bool rayHaze = false, rayMirrors = false, rayGlass = false, rayWater = false, rayCorners = false, raySoftLamps = false;      // the extras, see RayPart
    int probeRays = 0;                  // light of rooms: rays of a point in the air, 0 none; every level from medium on has it unless it is turned off
    int sunRays = 1, bounces = 1;
    int around = 256;                   // size of the cube that mirrors what stands around the camera, 0 none: for mirrors without rays
    float roughMirror = 0;              // how much rougher surfaces may be that still mirror by rays
    int raysPart = 2, rayLamps = 0, calm = 3;        // one bounced ray for a square of that many pixels, lamps without a shadow map that get rays, smoothing passes
    int afterglow = 3, cellRays = 2;    // its level and the rays of a cell in which light is remembered
    float cell = 0.5f;                  // how wide the small cells are
    bool smallMirror = false;           // reflections in half size
    float grassNear = 38, grassFar = 120, grassGap = 0.17f;       // metres that blades of grass reach, every one and in tufts; distance between them
    float lodPixels = 1;                // a simpler mesh may be that many pixels away from the real one
    /** For a phone. Light: the same effects, with less of everything. Advanced: for strong ones, with light that bounces. Full: what a PC gets, nothing is taken away. */
    enum PhoneTier { PhoneLight, PhoneAdvanced, PhoneFull };
    Quality forPhone(int tier = PhoneLight) const;
    static Quality low();
    static Quality medium();
    static Quality high() { return {}; }
    static Quality ultra() { Quality q; q.level = 3; q.around = 512; q.shadowSize = 4096; q.lampMaps = 18; q.grassNear = 46; q.grassFar = 150; q.lodPixels = 0.7f; return q; }
    /** The same with another amount of ray tracing. */
    /** The same with another amount of light that bounces. */
    Quality withAfterglow(const Afterglow& a, bool weak = false) const;
    Quality withRays(int level, bool phone = false, const RayParts& parts = {}) const;
    static Quality of(int level) { return level <= 0 ? low() : level == 1 ? medium() : level == 2 ? high() : ultra(); }
};

/** Where things were in the last frame, found by their numbers. One piece of memory: a frame asks for thousands of them. */
struct ModelTable {
    std::vector<std::pair<uint64_t, M4>> at;
    std::vector<uint32_t> slot;
    void reserve(size_t n) { at.reserve(n); size_t k = 64; while (k < n * 2) k *= 2; slot.assign(k, 0); }
    size_t place(uint64_t id) const { size_t i = (size_t)((id * 0x9E3779B97F4A7C15ull) >> 32) & (slot.size() - 1); while (slot[i] && at[slot[i] - 1].first != id) i = (i + 1) & (slot.size() - 1); return i; }
    const M4* find(uint64_t id) const { if (slot.empty()) return nullptr; const uint32_t k = slot[place(id)]; return k ? &at[k - 1].second : nullptr; }
    void add(uint64_t id, const M4& m) { uint32_t& k = slot[place(id)]; if (!k) { at.emplace_back(id, m); k = (uint32_t)at.size(); } }
};

/** What has to be kept between the frames of one picture: a game view and a scene view have one each. */
class ViewState {
public:
    int grownLast = -1;                     // which upscaler made the last picture
    int w = 0, h = 0, now = 0, lampAt = -2;              // size of the scene
    int outW = 0, outH = 0;                 // size of the picture
    int keptW = 0, keptH = 0;               // size of what the frames gather, larger with TSR
    gpu::Texture *depth = nullptr, *partDepth = nullptr, *manyDepth = nullptr, *manyColor = nullptr, *normal = nullptr, *motion = nullptr, *color = nullptr, *history[2] = {}, *far[2] = {}, *grown = nullptr, *glass = nullptr, *smallColor = nullptr, *smallDepth = nullptr, *smallMotion = nullptr, *moved = nullptr, *aoRaw = nullptr, *ao = nullptr, *reflect = nullptr, *haze = nullptr, *mask = nullptr, *under = nullptr, *underDepth = nullptr, *dropsAt[2] = {}, *dropsMove = nullptr, *dropsDepth = nullptr, *dropsThick = nullptr, *dropsWay = nullptr;
    gpu::Texture *bounce[2] = {}, *bounceMeta[2] = {}, *bounceNew = nullptr, *bounceCalm = nullptr, *bounceFull = nullptr;      // light by rays, in half size
    gpu::Texture *memory[2] = {}, *memoryLooks[2] = {}, *memoryFalls[2] = {};      // what has been seen around the camera: memory.hlsl
    bool memoryKnown = false;
    float memoryCell = 0;
    int madePart = 0;                       // what the pictures of the bounced light were made for
    gpu::Texture *shade[2] = {}, *shadeNew = nullptr, *lamp[2] = {}, *lampNew = nullptr, *lampCalm = nullptr, *lampMix = nullptr, *shadeCalm = nullptr, *contact = nullptr, *mirrorCalm = nullptr, *mirrorLast = nullptr, *eye[2] = {}, *local[2] = {}, *post[2] = {}, *lens[4] = {}, *around[2] = {}, *aroundBlur[2] = {}, *aroundMips = nullptr, *flat = nullptr, *flatDepth = nullptr, *plain = nullptr, *edges = nullptr, *edgeWeights = nullptr;          // how much of the sun arrives, by rays; and how far away the thing is that takes it
    std::vector<gpu::Texture*> glow;
    M4 lastViewProj{};
    gpu::Texture* last = nullptr;           // the smooth picture of the last frame: one of history, or grown (made by a foreign upscaler, see `upscaler`)
    V3 lastAt, lastAhead;
    float lastTime = 0;
    V3 aroundFrom[2];                       // where the surroundings were seen from: the cube that is shown, the one that is being drawn
    int aroundShown = -1, aroundFace = 0;
    float aroundTime = -1e9f;
    gpu::Texture *probeRays = nullptr, *probeLight[2] = {}, *probeFar[2] = {}, *probeAt[2] = {};         // light of rooms, see probes.hlsl
    int probeNow = 0, probeTurn = 0, probeLow[2][3] = {};
    bool probeKnown[2] = {};
    std::vector<float> lastBones;           // rows of the bones of the last frame, and where those of an object begin
    std::unordered_map<uint64_t, int> lastBoneAt;
    double rainFrom[3] = {}, rainWhen = -1, rainFell = 0; V3 rainGo;        // how the camera goes through the rain
    bool hasLast = false, fresh = false;    // fresh: the targets of the scene are new, the last picture is not
    ModelTable lastModel;
};

/** The meshes and textures of one Engine on the GPU; two engines (the editor's scene and the running game) know nothing of each other, but a picture that both show is there only once. */
class SceneAssets {
public:
    /** Fewer triangles for a mesh that is far away: a part of its index buffer and how far (in its own units) it is from the real shape. */
    struct Lod { int first = 0, count = 0; float error = 0; };
    struct Mesh { gpu::Buffer *verts = nullptr, *index = nullptr, *skin = nullptr; int count = 0, version = 0; V3 center; float radius = 0; gpu::RayShape* shape = nullptr; uint32_t rayTri = 0; bool hasTris = false; Lod lods[4]; int lodCount = 1; bool simple = false; signed char closed = -1; bool measured = false; V3 size, mid; float surface = 0; float perUv = -1; };       // closed: a body without holes, and how large it is; looked at when it is of glass
    struct Simpler { int mesh = -1, version = 0; std::future<std::pair<std::vector<uint32_t>, std::vector<Lod>>> work; }; std::vector<Simpler> simpler;       // a few meshes at a time, beside the game
    struct Tex { gpu::Texture* t = nullptr; int version = 0, less = 0, turn = 0; };       // less: so many of its largest versions are not on the card
    std::vector<Mesh> meshes;
    std::vector<Tex> textures;
    std::unordered_map<int, Mesh> spare;                     // of the scene before this one, by their version: most of them come again
    long long spareSince = 0;
    struct Small { int version = -1, mips = 1, less = 0; std::vector<uint8_t> data; };
    std::unordered_map<int, Small> prepared;                // pictures with their smaller versions, on the way to the card
    // what rays need: every triangle in one buffer, a small copy of every picture in one texture
    std::vector<uint32_t> rayTris;
    uint32_t wetTri = ~0u;                          // the part of it that the skins of the liquids take in turns
    gpu::Buffer* rayTriBuf = nullptr;
    /** A figure as its bones bend it. The shape for the rays is costly to make: it is kept until a bone moves. */
    struct Bent { gpu::Buffer* verts = nullptr; gpu::RayShape* shape = nullptr; std::vector<float> bones; int version = 0; bool used = false; };
    std::unordered_map<uint64_t, Bent> bent;
    size_t rayTrisOnCard = 0;
    gpu::Texture* rayColors = nullptr;
    struct Glow { int version = -1; float rgb[3] = {}; float share = 0; };
    std::unordered_map<int, Glow> glowOf;                   // pictures of light: how much of it, how much of the picture
    std::vector<uint8_t> glowed;                             // for every item of the frame: it is a lamp
    std::vector<std::pair<int, int>> rayLayers;             // texture, its version
};

class SceneRenderer {
public:
    explicit SceneRenderer(gpu::Device& d) : dev(d) {}
    ~SceneRenderer();
    Quality quality;
    /** Records the picture into `target`; between begin() and end() of the device. */
    void draw(ViewState& v, SceneAssets& a, const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures, gpu::Texture* target);
    bool prepare(SceneAssets& a, std::vector<MeshData>& meshes, std::vector<TextureData>& textures, double seconds, int& done, int& total);
    /** One of many pictures that become one frame of a film: adds `from` to `sum` (RGBA32F), as light and not as numbers of a screen. `first`: clears it before. */
    void gather(gpu::Texture* sum, gpu::Texture* from, float weight, bool first);
    /** The frame that was gathered, for a screen or a file. */
    /** How far `sum` is from `half` (every second picture of it), for squares of 16 pixels: red, 32 = one step of a screen. */
    void compare(gpu::Texture* sum, gpu::Texture* half, gpu::Texture* to);
    /** From now on only these squares of 16 pixels are worked out (0: leave it as it is), row by row; empty: the whole picture. Every step before is kept where nothing is drawn. */
    void onlyParts(const std::vector<uint8_t>& wanted, int across);
    void develop(gpu::Texture* sum, gpu::Texture* to, float grain = 0, int frame = 0);
    void drop(ViewState& v);
    void drop(SceneAssets& a);
    /** The scene is made anew and most of it is as it was: what comes again is taken over and not brought to the card once more. */
    void renew(SceneAssets& a);
    /** false: nobody waits for a picture that is not on the card yet; it is made ready beside the program, and what wears it is seen a moment later. For windows; films and tests are patient. */
    bool patient = true;
    /** Views made before have to be dropped first. */
    void setQuality(const Quality& q);
    /** The quality a game asked for, if it is another one than now. */
    void follow(const FrameData& fd, ViewState& v) {
        if (fd.upscaler != askedFor) { askedFor = fd.upscaler; if (askedFor >= 0) upscaler = (gpu::Upscaler)askedFor; if (upscaler == gpu::Upscaler::GSR && !phone) upscaler = gpu::Upscaler::Own; }
        if (fd.sceneSize > 0) size = fd.sceneSize;
        if (std::memcmp(fd.rayParts, askedParts, sizeof askedParts)) { for (int i = 0; i < RAY_PARTS; i++) if (fd.rayParts[i] != askedParts[i]) rayParts.on[i] = fd.rayParts[i]; std::memcpy(askedParts, fd.rayParts, sizeof askedParts); drop(v); setQuality(quality); }
        if (fd.rayTracing != askedRays) { askedRays = fd.rayTracing; if (askedRays >= 0) { rayWish = askedRays; drop(v); setQuality(quality); } }
        const int tier = std::min(fd.phoneTier, phoneMost);
        const bool other = phone && tier >= 0 && tier != phoneTier;
        if (other) phoneTier = tier;
        if (const int want = fd.quality >= 0 ? fd.quality : quality.level; want != quality.level || other) { drop(v); setQuality(phone ? Quality::of(want).forPhone(phoneTier) : Quality::of(want)); }
    }
    /** Ray tracing as somebody chose it: 0 off … 4 ultra, see RayLevel; -1: by the quality ("Ultra" has high). Takes effect with setQuality(). */
    int rayWish = -1;
    RayParts rayParts;
    std::vector<M4> lampDrawn;               // from where the shadows of the lamps were drawn
    bool exact = false;                      // films: nothing is spread over several frames
    bool holdShadows = false;                // films: the maps of the shadows keep their place for all pictures of a frame, although the camera moves a little
    bool hide = true;                        // what stands behind walls is not drawn; the picture is the same without
    bool phone = false;                      // follow() takes the settings for phones
    Afterglow afterglow;                     // of the picture that is drawn: what its scene says
    int glowWish = -1;                       // the level as the user of the editor wants it, over what the scene says; -1: nobody has chosen
    int phoneTier = Quality::PhoneLight, phoneMost = Quality::PhoneFull;       // phoneMost: after a start that failed no script gets more
    bool weak() const { return phone && phoneTier < Quality::PhoneFull; }

    /** Who makes the picture smooth and large. One that is missing here, or stops working, is the engine's own again. */
    gpu::Upscaler upscaler = gpu::Upscaler::Own;
    float size = 0;                         // of the scene inside the picture as somebody chose it, 0: that of the quality; over 1: more points than the picture has (up to 2 along a side), the sharpest there is

    /** Keeps the time of a frame: makes the scene smaller or larger inside the picture, by steps. Call it after every frame; want = 0 turns it off. */
    void pace(float seconds, float want);
    /** How much of the size of the picture the scene has now. */
    float scale() const { return pacing ? paced : size > 0 ? size : quality.scale; }

    /** Memory for pictures that come in steps, in bytes; 0: by the size of the card. */
    size_t room = 0;
    /** How much of it is used. */
    size_t used() const { return steppedBytes; }

    struct Stats { int draws = 0, shadows = 0, instances = 0, triangles = 0, culled = 0, lights = 0, hidden = 0; float hideMs = 0; } stats;

private:
    using Mesh = SceneAssets::Mesh;
    using Tex = SceneAssets::Tex;
    struct Batch { int mesh; int tex[5]; int first, count; bool skinned, cut, back, casts, blended, glass; };
    struct Sphere { V3 c; float r; bool casts, selected, always; uint8_t lod = 0, shadowLod = 0; bool glows = false, hidden = false, moving = false; float error = 0; };     // error: size of the model in the world, for the choice of a simpler shape
    gpu::Texture *tintMap = nullptr, *tintDepth = nullptr, *tintRaw[3] = {}, *tintNow = nullptr;      // what glass and liquids do to the light of the sun
    float tintAt[12] = {};
    size_t kindsOf = 0;
    std::function<void()> tintSet;
    /** Liquids for rays: a mesh of their drops, made beside the game and a picture or two late. */
    struct Wet { gpu::Buffer *verts = nullptr, *index = nullptr; gpu::RayShape* shape = nullptr; uint32_t tri = 0; int kind = 0; };
    std::vector<Wet> wet;
    std::future<std::vector<WetSkin>> wetWork;
    std::vector<std::pair<uint32_t, uint32_t>> wetFresh;
    const SceneAssets* wetIn = nullptr;
    unsigned wetOf = ~0u, wetTurn = 0;
    void wetForRays(const FrameData& fd);
    void dryRays();
    void readyDrops(const FrameData& fd);
    void sunThroughThings(const FrameData& fd, std::vector<TextureData>& textures, bool sunny);
    gpu::Texture *behindGlass = nullptr, *depthBehind = nullptr;
    struct Grow { gpu::Buffer* b = nullptr; size_t cap = 0; };

    gpu::Device& dev;
    int askedFor = -1, askedRays = -1;
    signed char askedParts[RAY_PARTS] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    struct Held { int cascades = 0; M4 cascade[4]; float end[4] = {}, texel[4] = {}; std::vector<std::pair<V3, V3>> lampAt; std::vector<M4> lamp; } held;
    // films: what stands still in the shadow of the sun is drawn once for all pictures of a frame, what moves is added to it
    struct Still { gpu::Texture* map[4] = {}; uint64_t shows[4] = {}; std::vector<uint64_t> look; std::vector<uint8_t> lod, moves, found; const void* of = nullptr; } still;
    // what is far from the camera keeps the place of its shadow map until the view leaves it: while the camera moves most of these maps need no drawing
    struct Kept { const void *of = nullptr, *view = nullptr; V3 sun; double origin[2] = {0, 0}; float reach = 0, corner = 0; int cascades = 0; V3 center[4]; M4 m[4]; bool on[4] = {}, again[4] = {}; unsigned turn = 0; } kept;
    std::vector<uint64_t> drawnShadows;     // what each layer of the shadow maps shows: one where nothing moved is not drawn again
    bool ready = false, pacing = false;
    int many = 1;                           // points in a pixel of what is drawn to just now
    bool bare = false;                      // nothing in this picture needs the normals: the first pass writes only depth and motion
    float paced = 1, paceSum = 0, paceBefore = 0;
    int paceFrames = 0, paceQuiet = 0, paceUseless = 0;
    SceneAssets* own = nullptr;             // of the picture that is being drawn
    gpu::Texture *atlas = nullptr, *flatNormal = nullptr, *black = nullptr, *sunMap = nullptr, *lampMap = nullptr, *sky = nullptr, *skyBlur = nullptr, *skyDiffuse = nullptr, *cloudNoise = nullptr, *noClouds = nullptr;
    Grow instances, lights, clusters, lightList, bones, lampMatrix, particles, particles2, swarm, drops, liquidKinds, flat, lines, rayThings;
    gpu::Texture *puffSheets = nullptr, *puffSun = nullptr, *puffNone = nullptr;           // smoke and fire: their moving pictures; how much sunlight they take
    int puffCount = 0;
    struct Shared { gpu::Texture* t = nullptr; int users = 0; long long since = 0; int less = 0, wish = 99, wished = 99; size_t full = 0; };       // less: see Tex; the least that was enough lately, now and in the time before; full: bytes of the whole picture
    std::unordered_map<int, Shared> onCard;          // pictures by their version
    long long drawn = 0;
    // Large pictures of surfaces come in steps: a small version at once, a larger one when somebody is near enough to see it. On a card that is full those far away give back what they do not need
    static constexpr int NONE = 99;
    std::vector<uint8_t> enough;            // for the pictures of the scene that is drawn: how many of the largest versions nobody would see
    int cardTurn = 0, squeeze = 0;          // cardTurn: another number whenever a picture on the card was replaced
    bool whole = false;                     // pictures of the interface: nobody measures how large they are seen
    size_t steppedBytes = 0;
    void measure(const FrameData& fd, std::vector<MeshData>& meshes, const std::vector<TextureData>& textures, float pixels, float bias);
    int lessFor(int i, const TextureData& t) const;
    void refine(int i, const TextureData& td);
    void keepRoom();
    void step(int i, const TextureData& td);
    void put(Shared& c, const TextureData& td, const SceneAssets::Small& s, int less);
    bool crowded = false;
    void letGo(SceneAssets::Tex& t);
    void letGo(SceneAssets::Mesh& m);
    // pictures on their way: smaller versions and blocks are made on threads of their own
    struct Press {
        std::mutex m;
        std::condition_variable wake, room;
        std::deque<std::pair<TextureData, int>> wanted;
        std::unordered_set<long long> asked;
        std::unordered_map<long long, SceneAssets::Small> made;
        std::unordered_map<long long, uint64_t> asks;          // when somebody asked for it last
        uint64_t turn = 0;
        size_t bytes = 0;
        bool stop = false;
        int pack = 0;                                         // how pictures go into blocks (Packing)
        std::thread t;
        ~Press() { { std::lock_guard l(m); stop = true; } wake.notify_all(); room.notify_all(); if (t.joinable()) t.join(); }
    };
    std::unique_ptr<Press> press;
    void ask(const TextureData& t, int less = 0);
    void forget();
    bool take(int version, SceneAssets::Small& out, int less = 0);
    double spent = 0;                       // seconds of this frame that pictures took on their way to the card
    struct Simple { std::vector<uint32_t> idx; std::vector<SceneAssets::Lod> lods; };
    std::unordered_map<int, std::shared_ptr<const Simple>> simple;             // simpler versions of meshes, once they are known
    size_t simpleSize = 0;
    void clearCard(int older);
    void ready_(const std::vector<int>& fresh, const std::vector<TextureData>& textures);
    gpu::Texture* photo = nullptr;           // the sky, when it is a photograph
    int photoIs = 0;
    void readyPhoto(const FrameData& fd);
    float puffBox[16] = {};
    bool readyPuffs(const FrameData& fd, const std::vector<TextureData>& textures, V3 ahead);
    bool shadeOfPuffs(const FrameData& fd);
    std::vector<float> skyKey;
    int skyAge = 0;
    bool lampShadow = false;
    int castPart = 0;                       // shadows of: 0 everything, 1 what stands still, 2 what moves
    float shadowTexel = 0;                  // how fine the map is that is drawn, in the world; 0: not known

    std::vector<Batch> batches;
    std::vector<Sphere> spheres;
    Hidden behind;
    int hideRest = 0, hideFailed = 0;       // pictures without looking for hidden things, because there were none
    void hideThings(const FrameData& fd, const M4& viewProj, std::vector<MeshData>& meshes, const std::vector<int>& items);

    void init();
    gpu::Texture* texture(int i, std::vector<TextureData>& t);
    void makeTargets(ViewState& v, int w, int h, int outW, int outH, int keptW, int keptH);
    void fill(Grow& g, gpu::BufUse use, const void* data, size_t size, uint32_t stride);
    Mesh& mesh(size_t i, MeshData& md);
    void simplify(std::vector<MeshData>& meshes);
    void drawBatches(const FrameData& fd, std::vector<TextureData>& textures, const std::vector<float>& planes, int kind, gpu::Format color, gpu::Format depth);
    void full(const char* ps, const std::vector<gpu::View>& in, const void* constants, size_t size, gpu::Target out, gpu::Format f, gpu::Blend blend = gpu::Blend::Off, const char* name = "", std::vector<gpu::Texture*> reads = {});
    void rayLight(ViewState& v, const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures);
    std::vector<float> parts;               // two triangles for every run of squares, as Layout::Line
    Grow partsBuf;
    bool inParts = false;                   // passes over the whole screen draw those only
    void cover(gpu::PipeDesc d, bool whole = false);
    int rayLayer(int tex, std::vector<TextureData>& textures);
    std::vector<Light> glowLamps(const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures);
    static void boundsOf(SceneAssets::Mesh& g, const MeshData& md);
    static bool solid(SceneAssets::Mesh& g, const MeshData& md);
    bool seeThrough = false;                // something in the scene of the rays takes a part of the light
    void updateSky(const FrameData& fd);
    gpu::Texture* aroundDepth = nullptr;
    gpu::Texture* ripples = nullptr;         // small waves on water, and which of them it shows
    unsigned ripplesNow = 0, dropsNow = ~0u;
    V3 aroundAt;
    void drawGrass(const FrameData& fd, std::vector<TextureData>& textures, const std::vector<float>& planes, bool lit);
    void draw2d(const FrameData& fd, std::vector<TextureData>& textures, const std::vector<V2>& v, const std::vector<Batch2D>& b, gpu::Format f, const Canvas* on = nullptr);
    gpu::Texture* canvas(int i, std::vector<TextureData>& textures);
};

}  // namespace vxe
