// The graphics layer of VX Engine: one small interface over Vulkan, Direct3D 12 and Direct3D 11.
//
// Conventions are those of Direct3D on every API: clip space y up, depth 0…1, texture origin in the upper left corner.
// The engine uses reversed depth (1 = near, 0 = far).
//
// What a shader sees:
//   b0 the frame, b1 the pass, b2 the draw            constants(slot, data, size)
//   t0…t15 textures and structured buffers of the pass (t10…t15 are buffers), t16…t23 textures of the material
//   s0…s5 fixed samplers (see SAMPLERS in shaders/common.hlsl)
//
// Work is recorded in one list, on one thread, in this order: begin() … pass() draws endPass() … end().
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace vxe::gpu {

enum class Api : uint8_t { Auto, Vulkan, D3D12, D3D11 };
const char* apiName(Api a);

enum class Format : uint8_t { None, R8, RG8, RGBA8, SRGBA8, BGRA8, RGB10A2, RG11B10F, R16F, RG16F, RGBA16F, R32F, RGBA32F, D32F, BC1, SBC1, BC3, SBC3, BC5, BC7, SBC7, ASTC4, SASTC4, Count };
struct FormatInfo { uint8_t bytes; uint8_t block; };      // bytes of a pixel or of a block of block × block pixels
FormatInfo formatInfo(Format f);

enum TexUse : uint8_t { SAMPLED = 1, TARGET = 2, DEPTH = 4, WRITTEN = 8 };       // WRITTEN: by compute shaders of an upscaler
struct TexDesc { int w = 1, h = 1; Format format = Format::RGBA8; int mips = 1, layers = 1; uint8_t use = SAMPLED; bool cube = false; const char* name = ""; int samples = 1; };       // samples: 2, 4 or 8 for a target with several points in each pixel, which only a shader made for it can read

struct Texture { TexDesc d; uint32_t id = 0; virtual ~Texture() = default; };

enum class BufUse : uint8_t { Vertex, Index, Storage };
struct Buffer { size_t size = 0; uint32_t stride = 0; BufUse use = BufUse::Vertex; bool dynamic = false; uint32_t id = 0; uint32_t version = 0; virtual ~Buffer() = default; };

/** What a shader reads: a texture (all of it, one mip or one layer) or a structured buffer. */
struct View {
    Texture* tex = nullptr;
    Buffer* buf = nullptr;
    int8_t mip = -1, layer = -1;
    View() = default;
    View(Texture* t, int m = -1, int l = -1) : tex(t), mip((int8_t)m), layer((int8_t)l) {}
    View(Buffer* b) : buf(b) {}
    bool operator==(const View& o) const { return tex == o.tex && buf == o.buf && mip == o.mip && layer == o.layer; }
};

enum class Load : uint8_t { Keep, Clear, Discard };
struct Target { Texture* tex = nullptr; int mip = 0, layer = 0; Load load = Load::Discard; float clear[4] = {0, 0, 0, 0}; bool store = true; };
struct PassDesc {
    std::vector<Target> color;
    Target depth;
    bool depthReadOnly = false;             // the depth is only tested, and may be read by shaders at the same time
    std::vector<Texture*> reads;            // render targets of earlier passes that shaders read in this one
    const char* name = "";
};

enum class Cull : uint8_t { None, Back, Front };
enum class Cmp : uint8_t { Always, Greater, GreaterEqual, Equal, Less, LessEqual };
/** Keep…: the same, but alpha of the target stays (in the picture of the scene it says how much of a pixel is see-through). */
enum class Blend : uint8_t { Off, Alpha, Premultiplied, Add, KeepAlpha, KeepPremultiplied };
enum class Topology : uint8_t { Triangles, Lines };
/** Vertex layouts. Mesh: position 3, normal 3, uv 2 (floats). Skin: + bones 4, weights 4 in a second stream. Flat: position 2, uv 2, colour RGBA8. Line: position 3, colour 4. */
enum class Layout : uint8_t { None, Mesh, MeshSkin, Flat, Line };

struct PipeDesc {
    const char* vs = "";
    const char* ps = "";                    // "" = depth only
    Layout layout = Layout::None;
    std::vector<Format> color;
    Format depth = Format::None;
    Cull cull = Cull::None;
    Cmp cmp = Cmp::Always;
    bool depthWrite = false;
    Blend blend = Blend::Off;
    Topology topology = Topology::Triangles;
    float bias = 0, slopeBias = 0;
    bool clampDepth = false;
    int samples = 1;                        // of the targets it draws to: 1, 2, 4 or 8
};
struct Pipeline { virtual ~Pipeline() = default; };

/** The textures and buffers of a pass (set 0) or of a material (set 1). */
struct Set { int slot = 0; std::vector<View> views; uint64_t frame = 0; virtual ~Set() = default; };
constexpr int PASS_TEX = 10, PASS_BUF = 6, PASS_VIEWS = PASS_TEX + PASS_BUF, MAT_VIEWS = 8;

/** What makes a large picture out of a small one and of the frames before: the engine itself, or a library of AMD, Intel, NVIDIA. */
enum class Upscaler : uint8_t { Own, FSR, XeSS, DLSS, GSR };           // Own and GSR (Snapdragon) are shaders of the engine: every device has them
struct Upscale {
    Texture *color = nullptr, *depth = nullptr, *motion = nullptr, *mask = nullptr;     // the scene; mask (R8): how much of a pixel is see-through
    Texture* out = nullptr;                 // the picture, made with WRITTEN
    int w = 0, h = 0;                       // size of the scene
    float jitterX = 0, jitterY = 0;         // how far it was moved in this frame, in its pixels
    float seconds = 0, nearPlane = 0.1f, fov = 1;
    bool reset = false;                     // nothing of the frames before fits
};

/** Who works out pictures between two frames of the game. */
enum class Between : uint8_t { Off, FSR, DLSS };
/** What it has to know about a frame. The matrices are those of the engine (columns, points stand on their right), without the shift inside a pixel. */
struct Betweens {
    Texture *depth = nullptr, *motion = nullptr;                    // of the scene, as it was drawn
    int w = 0, h = 0;                       // size of the scene
    float jitterX = 0, jitterY = 0, seconds = 0, nearPlane = 0.1f, fov = 1, aspect = 1;
    float viewToClip[16] = {}, clipToView[16] = {}, clipToLast[16] = {}, lastToClip[16] = {};
    float at[3] = {}, up[3] = {}, right[3] = {}, ahead[3] = {};
    bool reset = false;                     // nothing of the frame before fits
};

struct Caps { std::string device; bool rayQuery = false, bc = false, astc = false, software = false, depthClamp = true; int maxTexture = 8192; size_t memory = 0; float maxAnisotropy = 1; int maxSamples = 4; };      // maxSamples: points in a pixel that the card can keep, 2, 4 or 8

/** The shape of a mesh, as rays see it (Caps::rayQuery). */
struct RayShape { virtual ~RayShape() = default; };
/** A mesh somewhere in the scene of the rays. row: model → world, three rows of four. id: InstanceID() in the shader. mask: which rays see it. */
struct RayThing { RayShape* shape = nullptr; float row[12] = {}; uint32_t id = 0; uint8_t mask = 0xFF; bool opaque = true; };

/** The window to draw in; native = HWND, ANativeWindow*, or for Vulkan elsewhere a function that makes the VkSurfaceKHR from the VkInstance. */
struct Window {
    void* native = nullptr;
    int w = 0, h = 0;
    std::function<uint64_t(void* vkInstance)> surface;
    std::vector<const char*> extensions;    // instance extensions that `surface` needs
};

class Device {
public:
    virtual ~Device() = default;
    virtual Api api() const = 0;
    const Caps& caps() const { return cap; }

    /** data: every mip of layer 0, then of layer 1 …, without padding. */
    virtual Texture* texture(const TexDesc& d, const void* data = nullptr) = 0;
    virtual Buffer* buffer(BufUse use, size_t size, uint32_t stride, const void* data = nullptr, bool dynamic = false) = 0;
    /** New contents of a dynamic buffer. Draws of this frame recorded earlier keep what they had. */
    virtual void update(Buffer* b, const void* data, size_t size) = 0;
    /** Fills a part of a buffer that is not dynamic. Nothing that is drawn yet may look at this part. */
    virtual void fill(Buffer* b, size_t at, const void* data, size_t size) { (void)b; (void)at; (void)data; (void)size; }
    /** Replaces a part of a mip of a texture. */
    virtual void update(Texture* t, int mip, int layer, int x, int y, int w, int h, const void* data) = 0;
    /** Lives as long as the device. The first time the driver translates the shaders, which can take a while; may be asked from any thread. */
    Pipeline* pipeline(const PipeDesc& d);
    /** All that were made, one in a line, for warm() the next time. */
    std::string pipelineList();
    /** What the driver made of them, for Options::cache the next time (Vulkan; Direct3D keeps its own). */
    virtual std::vector<uint8_t> compiled() { return {}; }
    virtual void destroy(Texture* t) = 0;                   // after the GPU is done with it
    virtual void destroy(Buffer* b) = 0;

    /** A set with these views; made once, found again by its contents. */
    Set* set(int slot, const std::vector<View>& views);

    /** Positions are the first three floats of a vertex; the indices are 32 bit. */
    virtual RayShape* rayShape(Buffer* verts, int count, Buffer* index, int indices) { (void)verts; (void)count; (void)index; (void)indices; return nullptr; }
    virtual void destroy(RayShape* s) { (void)s; }
    /** The scene of the rays for the passes that follow, made anew in every frame, outside of a pass. Shaders see it in space3: t0 the scene, t1 and t2 the two buffers. */
    virtual void rayScene(const std::vector<RayThing>& things, Buffer* t1, Buffer* t2) { (void)things; (void)t1; (void)t2; }

    /** Is there such a library, and does it work on this card? The first question loads it. */
    virtual bool can(Upscaler u) { return u == Upscaler::Own || u == Upscaler::GSR; }
    virtual std::string name(Upscaler) { return ""; }
    virtual std::string why(Upscaler) { return ""; }              // what is missing, when it cannot
    std::string instead;                                          // why it is not the API that would have come first
    /** Outside of a pass; false: it did not work, `out` holds nothing. */
    virtual bool upscale(Upscaler, const Upscale&) { return false; }

    /** Pictures shown for one frame of the game, at most: 0 this one does not work here, 2 one between two frames, 4 three … */
    virtual int most(Between) { return 0; }
    virtual std::string name(Between) { return ""; }
    virtual std::string why(Between) { return ""; }
    /** From the next frame on the window shows `times` as many pictures as the game draws. Off or 1: every frame once, as always. */
    virtual void between(Between b, int times) { (void)b; (void)times; }
    /** Outside of a pass: the picture of the window is finished but for letters and signs, which are not moved along with what is behind them. */
    virtual void between(const Betweens&) {}
    /** Is the picture of this frame one that needs the call above? */
    virtual bool betweens() { return false; }
    /** Pictures that the window has shown so far, with those between; 0: the device does not count them. */
    virtual long long shownPictures() { return 0; }
    /** The first picture that was put before the last frame, for tests; nullptr: none was. */
    virtual Texture* lastBetween() { return nullptr; }

    /** Waits until the window takes another picture. Ask the mouse and the keys after it and not before: what they said while a frame was waiting would be shown late. */
    virtual void ready() {}
    /** How many finished pictures may wait for the screen: 1 when card and processor together are fast enough for it, 2 when they have to work side by side. */
    int queueLength(double frameMs) {
        double gpu = 0;
        for (const auto& [n, t] : passTimes) gpu += t;
        const double part = frameMs > 0 ? (gpu + workMs) / frameMs : 1;
        busy += (part - busy) * 0.1;
        return queued = busy > 0.92 ? 2 : busy < 0.75 ? 1 : queued;
    }
    double workMs = 0, busy = 1;            // what the processor needed for the last frame, without waiting
    int queued = 2;
    /** false: the window has no size or was lost, skip the frame. */
    /** `window` = false: pictures that are not for the window; it goes on showing what it shows, and nothing waits for the screen. */
    virtual bool begin(bool window = true) = 0;
    virtual void pass(const PassDesc& d) = 0;
    virtual void viewport(int x, int y, int w, int h) = 0;
    virtual void scissor(int x, int y, int w, int h) = 0;
    virtual void bind(Pipeline* p) = 0;
    virtual void bind(Set* s) = 0;
    virtual void constants(int slot, const void* data, size_t size) = 0;
    virtual void vertices(Buffer* b, int stream = 0, size_t offset = 0) = 0;
    virtual void indices(Buffer* b, bool wide = true, size_t offset = 0) = 0;
    virtual void draw(int count, int first = 0, int instances = 1) = 0;
    virtual void drawIndexed(int count, int first = 0, int base = 0, int instances = 1) = 0;
    virtual void endPass() = 0;
    virtual void end(bool vsync = true) = 0;

    /** The picture of the window in this frame (Format of the window), or nullptr without a window. */
    virtual Texture* backbuffer() = 0;
    virtual void resize(int w, int h) = 0;
    /** Android takes the window away and gives another one; nullptr: none for now. Everything on the GPU stays. */
    virtual void attach(void* native, int w, int h) { (void)native; (void)w; (void)h; }
    /** Pixels of mip 0, layer 0 of a texture, as they are in memory, without padding. Waits for the GPU. Call it between frames. */
    virtual bool read(Texture* t, std::vector<uint8_t>& out) = 0;
    virtual void wait() = 0;
    /** Milliseconds the GPU needed for the passes of a finished frame, by name. */
    const std::vector<std::pair<std::string, float>>& times() const { return passTimes; }
    /** Messages of the driver's own checks (debug = true). */
    std::vector<std::string> messages;

    Texture* white() const { return dummy; }

protected:
    Caps cap;
    Texture* dummy = nullptr;
    std::vector<std::pair<std::string, float>> passTimes;
    uint64_t frameNo = 1;
    uint32_t nextId = 1;
    std::unordered_map<std::string, std::unique_ptr<Pipeline>> pipes;       // an empty one is being made
    std::mutex pipeLock;
    std::condition_variable pipeMade;
    virtual std::unique_ptr<Pipeline> build(const PipeDesc& d) = 0;
    struct Key { int slot; std::vector<uint64_t> v; bool operator==(const Key& o) const { return slot == o.slot && v == o.v; } };
    struct KeyHash { size_t operator()(const Key& k) const { uint64_t h = (uint64_t)k.slot + 0x9E37; for (uint64_t x : k.v) { h ^= x; h *= 0x100000001B3ull; h ^= h >> 29; } return (size_t)h; } };
    std::unordered_map<Key, Set*, KeyHash> sets;
    virtual Set* makeSet(int slot, const std::vector<View>& views) = 0;
    virtual void dropSet(Set* s) = 0;
    /** Removes the sets that use a resource which goes away, and those not used for a while. */
    void forget(const Texture* t, const Buffer* b);
    void trimSets();
};

struct Options { Api api = Api::Auto; Window window; bool debug = false; bool software = false; std::vector<uint8_t> cache; };
/** nullptr: this API does not work here; the reason is in `error`. Auto: Direct3D 12, Vulkan, Direct3D 11 on Windows, Vulkan elsewhere. */
std::unique_ptr<Device> create(const Options& o, std::string& error);

// one per API; empty where the system does not have it
std::unique_ptr<Device> createVulkan(const Options& o, std::string& error);
std::unique_ptr<Device> createD3D12(const Options& o, std::string& error);
std::unique_ptr<Device> createD3D11(const Options& o, std::string& error);

/** Those that nearly every scene needs, for the very first start (first_pipelines.cpp). */
extern const char* const FIRST_PIPELINES;

/** Makes pipelines on threads of their own, so that nothing has to wait for them later. */
class Warmer {
public:
    /** lines: what pipelineList() gave; those that this device cannot make are left out. rays: also those of ray tracing. */
    Warmer(Device& d, const std::string& lines, bool rays);
    ~Warmer();
    int done() const { return ready; }
    int total() const { return (int)list.size(); }
    bool over() const { return ready >= (int)list.size(); }
private:
    std::vector<PipeDesc> list;
    std::vector<std::thread> threads;
    std::atomic<size_t> next{0};
    std::atomic<int> ready{0};
    std::atomic<bool> stop{false};
};

/** Compiled shaders, made by tools/build_shaders.py. */
struct ShaderCode { const char* name; const unsigned char *spirv, *dxil, *dxbc; unsigned spirvSize, dxilSize, dxbcSize; };
const ShaderCode* findShader(const char* name);

}  // namespace vxe::gpu
