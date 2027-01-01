// Runs a VX game or a project without a window with the new renderer and saves pictures (PPM).
// shot game.vx|project.vxp prefix [frames=60] [width=1280] [height=720] [every=60, + 100000 * the first one] [api=auto] [quality=2] [edit]
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>

#include "../src/engine/citymodel.h"
#include "../src/engine/engine.h"
#include "../src/engine/preload.h"
#include "../src/app/convert/convert.h"
#include "../src/app/project.h"
#include "../src/render/scene.h"

#ifdef _WIN32                           // last: it has names of its own for everything
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef _WIN32
/** A window that takes nothing away from whoever works at the computer: for what only shows in one. */
static HWND openWindow(int w, int h) {
    WNDCLASSA c = {};
    c.lpfnWndProc = DefWindowProcA; c.hInstance = GetModuleHandleA(nullptr); c.lpszClassName = "vexa shot";
    RegisterClassA(&c);
    RECT r = {0, 0, w, h};
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION, FALSE);
    HWND win = CreateWindowExA(WS_EX_NOACTIVATE, "vexa shot", "Vexa: test", WS_OVERLAPPED | WS_CAPTION, 40, 40, r.right - r.left, r.bottom - r.top, nullptr, nullptr, c.hInstance, nullptr);
    ShowWindow(win, SW_SHOWNOACTIVATE);
    return win;
}
#endif

/** A player that never sits still: walks about, jumps, touches different places of the screen. */
static vxe::Input player(int i, int w, int h) {
    vxe::Input in;
    static const char* dirs[] = {"right", "right", "left", "up", "down", "right"};
    in.keysDown.push_back(dirs[(i / 90) % 6]);
    if (i % 40 < 6) in.keysDown.push_back("space");
    if (i % 23 == 0) in.touches.push_back({1, (float)w * (0.1f + 0.8f * (float)((i * 37) % 100) / 100), (float)h * (0.15f + 0.8f * (float)((i * 61) % 100) / 100), true});
    return in;
}

/** shot --convert model.fbx model.glb: what the editor does with files of other programs. VXE_BLENDER: which Blender; "no" = without one. */
static int convertFile(const std::string& from, const std::string& to) {
    if (const char* b = getenv("VXE_BLENDER")) vxe::convert::setBlender(b);
    const vxe::convert::Converted r = vxe::convert::toGlb(from);
    for (const std::string& n : r.notes) printf("note: %s\n", n.c_str());
    if (!r.error.empty()) { fprintf(stderr, "%s\n", r.error.c_str()); return 1; }
    std::ofstream f(to, std::ios::binary);
    f.write((const char*)r.glb.data(), (std::streamsize)r.glb.size());
    printf("%zu bytes%s\n", r.glb.size(), r.byBlender ? " by Blender" : "");
    return f ? 0 : 1;
}

static void save(const std::string& name, const std::vector<uint8_t>& px, int w, int h) {
    std::ofstream f(name, std::ios::binary);
    f << "P6\n" << w << " " << h << "\n255\n";
    std::string rgb((size_t)w * (size_t)h * 3, 0);
    for (size_t k = 0; k < (size_t)w * (size_t)h; k++) for (int c = 0; c < 3; c++) rgb[k * 3 + (size_t)c] = (char)px[k * 4 + (size_t)c];
    f << rgb;
}

#ifdef _WIN32
/** Where a program without a debugger has died: places in it, for addr2line. */
static LONG WINAPI died(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION && e->ExceptionRecord->ExceptionCode != EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
    const auto base = (uintptr_t)GetModuleHandleA(nullptr);
    fprintf(stderr, "died: %lx at %llx, access to %llx\n", e->ExceptionRecord->ExceptionCode, (unsigned long long)((uintptr_t)e->ExceptionRecord->ExceptionAddress - base), (unsigned long long)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0));
    HMODULE in = nullptr;
    char name[MAX_PATH] = "";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (const char*)e->ExceptionRecord->ExceptionAddress, &in)) GetModuleFileNameA(in, name, sizeof name);
    fprintf(stderr, " in %s\n", name);
    const auto* end = (const uintptr_t*)((const NT_TIB*)NtCurrentTeb())->StackBase;
    const auto* stack = (const uintptr_t*)e->ContextRecord->Rsp;
    for (int i = 0, n = 0; i < 3000 && n < 60 && stack + i < end; i++) if (stack[i] > base && stack[i] - base < 0x4000000) { fprintf(stderr, " %llx", (unsigned long long)(stack[i] - base)); n++; }
    fprintf(stderr, "\n");
    fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

static int run(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "--convert") return convertFile(argv[2], argv[3]);
    if (argc == 4 && std::string(argv[1]) == "--houses") {       // a ZIP file with CityGML into a folder of tiles
        size_t made = 0;
        const std::string e = vxe::storeBuildings(argv[2], argv[3], {1000, 9000, 100}, made);
        printf("%zu houses %s\n", made, e.c_str());
        return !e.empty();
    }
    if (argc == 4 && std::string(argv[1]) == "--animation") {    // a scene of Blender as a film
        std::vector<std::string> notes;
        if (const char* b = getenv("VXE_BLENDER")) vxe::convert::setBlender(b);
        const std::string e = vxe::project::newAnimation(argv[2], argv[3], notes);
        for (const std::string& n : notes) printf("note: %s\n", n.c_str());
        if (!e.empty()) fprintf(stderr, "%s\n", e.c_str());
        return !e.empty();
    }
    if (argc == 4 && std::string(argv[1]) == "--unity") {        // a package of Unity into a new project
        vxe::Json p = vxe::project::create("Unity");
        const auto b = vxe::project::importUnity(p, argv[3], argv[2]);
        for (const std::string& n : b.notes) printf("note: %s\n", n.c_str());
        for (const std::string& n : b.models) printf("model %s\n", n.c_str());
        for (const std::string& n : b.scenes) printf("scene %s\n", n.c_str());
        std::string e = b.error;
        if (!b.scenes.empty()) p.ref("settings").set("start_scene", b.scenes[0]);
        if (e.empty()) vxe::project::save(argv[3], p, e);
        if (!e.empty()) fprintf(stderr, "%s\n", e.c_str());
        return !e.empty();
    }
    if (argc < 3) { puts("shot game.vx|project.vxp prefix [frames] [width] [height] [every] [vulkan|d3d12|d3d11|auto|none] [quality] [edit|fuzz]"); return 2; }
    auto num = [&](int i, int d) { return argc > i ? atoi(argv[i]) : d; };
    const int frames = num(3, 60), W = num(4, 1280), H = num(5, 720), every = std::max(1, num(6, 60) % 100000), late = num(6, 60) / 100000, q = num(8, 2);
    const std::string api = argc > 7 ? argv[7] : "auto";
    const bool edit = argc > 9 && std::string(argv[9]) == "edit", fuzz = argc > 9 && std::string(argv[9]) == "fuzz";
    std::ifstream f(argv[1], std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string src = ss.str(), path = argv[1], dir = path.substr(0, path.find_last_of("/\\") + 1);
    vxe::Engine eng;
    if (const char* k = getenv("VXE_PIXELS")) vxe::assets::keepPicturesIn(k);                       // as on a phone
    if (const char* k = getenv("VXE_SAVES")) eng.setSaves(k);
    // tests of download(): every address gives this file, "missing" in it gives an error
    if (const char* k = getenv("VXE_DOWNLOADS"))
        eng.setDownloads(k, [](const std::string& url, std::string& out, uint64_t) {
            if (url.find("missing") != std::string::npos) return std::string("The server does not have this file");
            const char* f = getenv("VXE_NET_FILE");
            if (std::ifstream in(f ? f : "", std::ios::binary); in) out.assign(std::istreambuf_iterator<char>(in), {}); else out = url;
            return std::string();
        });
    if (const char* k = getenv("VXE_WORK")) eng.vm().limits.instructionsPerRun = std::atoll(k);        // long simulations in one frame
    if (const char* k = getenv("VXE_TOUCH")) eng.setTouchUi(atoi(k) != 0);
    vxe::AssetReader files = [dir](const std::string& n, std::vector<uint8_t>& out) {
        std::ifstream in(dir + n, std::ios::binary);
        if (const char* more = getenv("VXE_ASSETS"); !in && more) in.open(std::string(more) + "/" + n, std::ios::binary);        // tests use the models of the examples
        if (!in) return false;
        out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return true;
    };
    eng.setAssetReader(files);
    vxe::Progress ahead;
    if (getenv("VXE_AHEAD") && !src.empty() && src[0] == '{') vxe::preload(vxe::Json::parse(src), "main", files, ahead);           // as the editor does it
    std::string err;
    if (!src.empty() && src[0] == '{') {
        try { err = eng.loadProject(vxe::Json::parse(src), edit); } catch (std::exception& e) { err = e.what(); }
        if (edit) { eng.setSelected(2); eng.setEditorOverlay(true); }
    } else err = eng.load(src);
    if (!err.empty()) fprintf(stderr, "Error: %s\n", err.c_str());
    if (api == "none") {                                     // only the game: tests
        const char* rest = getenv("VXE_REST");                   // milliseconds between two frames, for what has to wait for the internet
        const float step = getenv("VXE_FPS") ? 1 / (float)std::max(1.0, atof(getenv("VXE_FPS"))) : 1.0f / 60;
        // VXE_KEYS="enter:20-22,w:60-200": keys held in these frames
        struct Held { std::string key; int from, to; };
        std::vector<Held> held;
        if (const char* k = getenv("VXE_KEYS")) {
            std::stringstream all(k);
            for (std::string one; std::getline(all, one, ',');) { const size_t c = one.find(':'), d = one.find('-', c); if (c != std::string::npos && d != std::string::npos) held.push_back({one.substr(0, c), atoi(one.c_str() + c + 1), atoi(one.c_str() + d + 1)}); }
        }
        for (int i = 0; i < frames && eng.error().empty(); i++) {
            vxe::Input in = fuzz ? player(i + 1, W, H) : vxe::Input();
            for (const Held& h : held) if (i >= h.from && i < h.to) in.keysDown.push_back(h.key);
            eng.frame(step, std::max(1, W), std::max(1, H), in);
            if (rest) std::this_thread::sleep_for(std::chrono::milliseconds(atoi(rest)));
        }
        bool fail = !eng.error().empty();
        for (auto& l : eng.log()) { puts(l.c_str()); fail |= l.rfind("FAIL", 0) == 0; }
        if (!eng.error().empty()) fprintf(stderr, "Script: %s\n", eng.error().c_str());
        return fail;
    }
    vxe::gpu::Options o;
    o.api = api == "vulkan" ? vxe::gpu::Api::Vulkan : api == "d3d12" ? vxe::gpu::Api::D3D12 : api == "d3d11" ? vxe::gpu::Api::D3D11 : vxe::gpu::Api::Auto;
    o.debug = getenv("VXE_GPU_DEBUG") != nullptr;
    o.software = getenv("VXE_GPU_SOFTWARE") != nullptr;
    // VXE_BETWEEN=fsr or dlss:4: the frames go to a window, with pictures of a library between them
    const std::string middle = getenv("VXE_BETWEEN") ? getenv("VXE_BETWEEN") : "";
#ifdef _WIN32
    if (!middle.empty()) o.window = {openWindow(W, H), W, H, {}, {}};
#endif
    auto dev = vxe::gpu::create(o, err);
    if (!dev) { fprintf(stderr, "No graphics: %s\n", err.c_str()); return 1; }
    fprintf(stderr, "%s, %s, %s\n", vxe::gpu::apiName(dev->api()), dev->caps().device.c_str(), dev->caps().rayQuery ? "rays" : "no rays");
    size_t bad = 0;
    {
        vxe::SceneRenderer r(*dev);
        r.quality = vxe::Quality::of(q);
        if (getenv("VXE_HURRY")) r.patient = false;
        if (const char* k = getenv("VXE_ROOM")) r.room = (size_t)atoi(k) << 20;           // megabytes for pictures of surfaces
        if (getenv("VXE_DRAW_ALL")) r.hide = false;                       // also what stands behind walls: the picture has to be the same
        if (const char* k = getenv("VXE_RAYS")) r.rayWish = atoi(k);
        if (const char* k = getenv("VXE_RAY_PART")) { const std::string s = k; const bool off = s[0] == '-'; if (const int p = vxe::rayPart(s.substr(off)); p >= 0) r.rayParts.on[p] = !off; }
        if (const char* k = getenv("VXE_SCALE")) r.quality.scale = (float)atof(k);
        if (const char* k = getenv("VXE_UPSCALER")) { r.upscaler = std::string(k) == "fsr" ? vxe::gpu::Upscaler::FSR : std::string(k) == "gsr" ? vxe::gpu::Upscaler::GSR : std::string(k) == "xess" ? vxe::gpu::Upscaler::XeSS : vxe::gpu::Upscaler::Own; if (!dev->can(r.upscaler)) { for (auto& m : dev->messages) fprintf(stderr, "! %s\n", m.c_str()); fprintf(stderr, "%s does not work here\n", k); return 3; } fprintf(stderr, "%s\n", dev->name(r.upscaler).c_str()); }
        vxe::ViewState view;
        vxe::SceneAssets assets;
        vxe::gpu::Texture* target = dev->texture({W, H, vxe::gpu::Format::RGBA8, 1, 1, vxe::gpu::SAMPLED | vxe::gpu::TARGET, false, "picture"});
        // VXE_MEAN=64: the average of the last 64 pictures, each with samples of its own, as films are made: what all the quick ways are measured against
        const int mean = getenv("VXE_MEAN") ? atoi(getenv("VXE_MEAN")) : 0;
        std::vector<float> sum;
        if (mean) r.exact = true;
        const auto t0 = std::chrono::steady_clock::now();
        auto halfTime = t0;
        long long halfPictures = 0;
        if (getenv("VXE_ROOM")) eng.frame(1.0f / 60, W, H, vxe::Input());
        if (!r.patient) {
            if (!getenv("VXE_ROOM")) eng.frame(1.0f / 60, W, H, vxe::Input());
            int done = 0, all = 0;
            for (bool there = false; !there;) { if (!dev->begin()) continue; there = r.prepare(assets, eng.meshes(), eng.textures(), 0.04, done, all); dev->end(); }
            fprintf(stderr, "loaded %d things in %.2f s, pictures %zu MB\n", all, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), r.used() >> 20);
        }
        std::vector<double> spent[3] = {std::vector<double>(61), std::vector<double>(61), std::vector<double>(61)};
        for (int i = 1; i <= frames; i++) {
            if (!r.patient && i % 60 == 0) fprintf(stderr, "frame %d: pictures %zu MB\n", i, r.used() >> 20);
            const auto c0 = std::chrono::steady_clock::now();
            eng.frame(1.0f / 60, W, H, fuzz ? player(i, W, H) : vxe::Input());
            const auto c1 = std::chrono::steady_clock::now();
            if (!middle.empty()) {
#ifdef _WIN32
                for (MSG m; PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageA(&m);
#endif
                const vxe::gpu::Between by = middle.rfind("dlss", 0) == 0 ? vxe::gpu::Between::DLSS : middle.rfind("fsr", 0) == 0 ? vxe::gpu::Between::FSR : vxe::gpu::Between::Off;
                const int times = middle.find(':') != std::string::npos ? atoi(middle.c_str() + middle.find(':') + 1) : 2;
                if (i == 1) fprintf(stderr, "%s: %d pictures for a frame at most %s\n", by == vxe::gpu::Between::Off ? "no frame generation" : dev->name(by).c_str(), dev->most(by), dev->why(by).c_str());
                dev->between(by, times);
                eng.betweenFrames((int)by, times);
                if (i == frames / 2) { halfPictures = dev->shownPictures(); halfTime = std::chrono::steady_clock::now(); }
            }
            if (!dev->begin()) continue;
            const auto c2 = std::chrono::steady_clock::now();
            r.follow(eng.frameData(), view);             // what the game itself asked for
            r.draw(view, assets, eng.frameData(), eng.meshes(), eng.textures(), middle.empty() ? target : dev->backbuffer());
            const auto c3 = std::chrono::steady_clock::now();
            dev->end(middle.empty());
            const std::chrono::duration<double, std::milli> parts[3] = {c1 - c0, c3 - c2, std::chrono::steady_clock::now() - c0};
            for (int k = 0; k < 3; k++) spent[k][(size_t)i % 61] = parts[k].count();
            if (!middle.empty() && (i == frames || eng.wantsQuit()) && i > frames / 2) { const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - halfTime).count(); fprintf(stderr, "%.1f frames, %.1f pictures in a second\n", (i - frames / 2) / s, (double)(dev->shownPictures() - halfPictures) / s); }
            if (!middle.empty() && ((i % every == 0 && i >= late) || i == frames)) {
                if (vxe::gpu::Texture* t = dev->lastBetween()) {
                    std::vector<uint8_t> px;
                    dev->wait();
                    if (dev->read(t, px)) save(std::string(argv[2]) + "_" + std::to_string(i) + "_between.ppm", px, W, H);
                } else fprintf(stderr, "frame %d: nothing between\n", i);
                if (eng.wantsQuit()) break;
                continue;
            }
            if (mean && i > frames - mean) {
                std::vector<uint8_t> px;
                if (!dev->read(target, px)) return 1;
                sum.resize(px.size());
                for (size_t k = 0; k < px.size(); k++) sum[k] += std::pow((float)px[k] / 255, 2.2f) / (float)mean;
            }
            if ((i % every == 0 && i >= late) || i == frames) {
                std::vector<uint8_t> px;
                if (!dev->read(target, px)) { fprintf(stderr, "read failed\n"); return 1; }
                if (mean && i == frames) for (size_t k = 0; k < px.size(); k++) px[k] = (uint8_t)(std::pow(std::min(sum[k], 1.0f), 1 / 2.2f) * 255 + 0.5f);
                char name[512];
                snprintf(name, sizeof name, "%s_%04d.ppm", argv[2], i);
                FILE* p = fopen(name, "wb");
                if (!p) return 1;
                fprintf(p, "P6\n%d %d\n255\n", W, H);
                std::vector<uint8_t> rgb((size_t)W * (size_t)H * 3);
                for (size_t k = 0; k < (size_t)W * (size_t)H; k++) for (int c = 0; c < 3; c++) rgb[k * 3 + (size_t)c] = px[k * 4 + (size_t)c];
                fwrite(rgb.data(), 1, rgb.size(), p);
                fclose(p);
            }
            if (eng.wantsQuit()) break;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / frames;
        fprintf(stderr, "%d draws, %d instances, %d triangles, %d culled, %d hidden (%.2f ms), %d lamps, %.1f ms/frame\n", r.stats.draws, r.stats.instances, r.stats.triangles, r.stats.culled, r.stats.hidden, r.stats.hideMs, r.stats.lights, ms);
        for (auto& v : spent) std::sort(v.begin(), v.end());
        fprintf(stderr, "  the processor, middle of the last 61 frames: game %.2f ms, drawing %.2f ms, whole frame %.2f ms\n", spent[0][30], spent[1][30], spent[2][30]);
        for (auto& [n, t] : dev->times()) fprintf(stderr, "  %-22s %.2f ms\n", n.c_str(), t);
        if (const char* list = getenv("VXE_PIPES")) if (FILE* f = fopen(list, "ab")) { const std::string all = dev->pipelineList(); fwrite(all.data(), 1, all.size(), f); fclose(f); }
    dev->wait();
        r.drop(view);
        r.drop(assets);
        dev->destroy(target);
    }
    for (auto& m : dev->messages) if (bad++ < 12) fprintf(stderr, "! %s\n", m.c_str());
    for (auto& l : eng.log()) puts(l.c_str());
    if (!eng.error().empty()) { fprintf(stderr, "Script: %s\n", eng.error().c_str()); return 1; }
    return bad ? 1 : 0;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    // Windows gives a program without the focus its slow cores: the times would say nothing
    struct { ULONG version = 1, control = 1, state = 0; } quick;
    SetProcessInformation(GetCurrentProcess(), (PROCESS_INFORMATION_CLASS)4, &quick, sizeof quick);
#endif
#ifdef _WIN32
    AddVectoredExceptionHandler(1, died);
#endif
    try { return run(argc, argv); }
    catch (std::exception& e) { fprintf(stderr, "! %s\n", e.what()); return 1; }
}
