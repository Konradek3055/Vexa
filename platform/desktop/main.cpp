// VX Engine on PC – one application, several modes:
//   vxengine [project.vxp]                 editor (hierarchy, Inspector, scripts, 2D/3D preview, Play/Stop)
//   vxengine --play project.vxp|game.vx    the game alone in a window (F11 full screen, Esc quits)
//   vxengine --test project.vxp [--frames 300] [--shot test.png] [--keys right,space]
//                                          runs without showing a window, prints JSON (errors, log, screenshot)
//   vxengine --export windows|linux|android project.vxp [file]   a finished game in one file
//   vxengine --api [project.vxp]           JSON commands on the input (one per line) – for AI and tools
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <fstream>
#include <thread>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <exception>
#include <map>
#include <memory>
#include <new>
#include <vector>

#include "../../src/app/exporter.h"
#include "net.h"
#include "../../src/app/filmmaker.h"
#include "../../src/app/project.h"
#include "../../src/core/png.h"
#include "../../src/engine/preload.h"
#include "hub.h"
#include "mcp.h"
#include "editor_settings.h"
#include "plugin_shop.h"
#include "update.h"
#include "settings.h"
#include "screen.h"
#include "logo.h"
#include "splash.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "lang.h"

namespace fs = std::filesystem;
using namespace vxe;

static std::string keyName(int k) {
    switch (k) {
        case GLFW_KEY_LEFT: return "left"; case GLFW_KEY_RIGHT: return "right"; case GLFW_KEY_UP: return "up"; case GLFW_KEY_DOWN: return "down";
        case GLFW_KEY_ESCAPE: return "escape"; case GLFW_KEY_SPACE: return "space"; case GLFW_KEY_ENTER: return "enter"; case GLFW_KEY_LEFT_SHIFT: return "shift";
        case GLFW_KEY_LEFT_CONTROL: return "ctrl"; case GLFW_KEY_LEFT_ALT: return "alt"; case GLFW_KEY_TAB: return "tab"; case GLFW_KEY_BACKSPACE: return "backspace";
        case GLFW_KEY_PAGE_UP: return "pageup"; case GLFW_KEY_PAGE_DOWN: return "pagedown"; case GLFW_KEY_HOME: return "home"; case GLFW_KEY_END: return "end"; case GLFW_KEY_INSERT: return "insert"; case GLFW_KEY_DELETE: return "delete";
        case GLFW_KEY_COMMA: return "comma"; case GLFW_KEY_PERIOD: return "period"; case GLFW_KEY_SLASH: return "slash"; case GLFW_KEY_SEMICOLON: return "semicolon"; case GLFW_KEY_MINUS: return "minus"; case GLFW_KEY_EQUAL: return "equal";
        case GLFW_KEY_LEFT_BRACKET: return "["; case GLFW_KEY_RIGHT_BRACKET: return "]";
        default:
            if (k >= GLFW_KEY_A && k <= GLFW_KEY_Z) return std::string(1, (char)('a' + (k - GLFW_KEY_A)));
            if (k >= GLFW_KEY_0 && k <= GLFW_KEY_9) return std::string(1, (char)('0' + (k - GLFW_KEY_0)));
            if (k >= GLFW_KEY_F1 && k <= GLFW_KEY_F12) return "f" + std::to_string(k - GLFW_KEY_F1 + 1);
            return "";
    }
}

static std::vector<int> g_pressed;
static float g_wheel = 0;

/** The first gamepad or flight stick that is plugged in. */
static void readSticks(Input& in) {
    for (int id = GLFW_JOYSTICK_1; id <= GLFW_JOYSTICK_LAST; id++) {
        if (!glfwJoystickPresent(id)) continue;
        int n = 0;
        const float* raw = glfwGetJoystickAxes(id, &n);
        if (!raw || n < 2) continue;
        in.padThere = true;
        in.raw.assign(raw, raw + n);
        const auto calm = [](float v) { return std::fabs(v) < 0.06f ? 0.0f : (v - (v > 0 ? 0.06f : -0.06f)) / 0.94f; };
        if (GLFWgamepadstate gp; glfwGetGamepadState(id, &gp)) {
            for (int a = 0; a < 4; a++) in.axes[a] = calm(gp.axes[a]);
            in.axes[4] = (gp.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] + 1) / 2; in.axes[5] = (gp.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] + 1) / 2;
            in.stickX = std::fabs(gp.axes[0]) > 0.15f ? gp.axes[0] : 0;
            in.stickY = std::fabs(gp.axes[1]) > 0.15f ? gp.axes[1] : 0;
            in.a = gp.buttons[GLFW_GAMEPAD_BUTTON_A]; in.b = gp.buttons[GLFW_GAMEPAD_BUTTON_B];
            const char* const names[] = {"pad_a", "pad_b", "pad_x", "pad_y", "pad_lb", "pad_rb", "pad_back", "pad_start", "pad_guide", "pad_ls", "pad_rs", "pad_up", "pad_right", "pad_down", "pad_left"};
            for (int b = 0; b < 15; b++) if (gp.buttons[b]) in.keysDown.push_back(names[b]);
        } else {
            in.axes[0] = calm(raw[0]); in.axes[1] = calm(raw[1]);
            int count = 0;
            const unsigned char* buttons = glfwGetJoystickButtons(id, &count);
            for (int b = 0; b < count && b < 32; b++) if (buttons[b]) in.keysDown.push_back("stick_" + std::to_string(b + 1));
        }
        return;
    }
}

/** What an exported game cannot do without: there is no console to read. */
static int sorry(const std::string& text) {
    fprintf(stderr, "%s\n", text.c_str());
#ifdef _WIN32
    MessageBoxW(nullptr, fs::u8path(text).wstring().c_str(), L"The game cannot start", MB_OK | MB_ICONERROR);
#endif
    return 1;
}

/** Why the program cannot go on, in words. The last thing that runs: with a window it says so in one, otherwise in the console. */
static bool windowed = false;
static std::unique_ptr<char[]> spare;                        // given back first, so that there is memory for the words
[[noreturn]] static void farewell() {
    spare.reset();
    std::string why;
    bool memory = false, card = false;
    try { if (const auto e = std::current_exception()) std::rethrow_exception(e); }
    catch (const std::bad_alloc&) { memory = true; }
    catch (const std::exception& e) {
        why = e.what();
        std::string low = why;
        for (char& c : low) c = (char)std::tolower((unsigned char)c);
        const auto has = [&](const char* t) { return low.find(t) != std::string::npos; };
        // E_OUTOFMEMORY, VK_ERROR_OUT_OF_DEVICE_MEMORY; then a card that was taken away: DXGI_ERROR_DEVICE_*, VK_ERROR_DEVICE_LOST
        memory = has("0x8007000e") || has("failed (-2)") || has("failed (-1)");
        card = has("0x887a0005") || has("0x887a0006") || has("0x887a0007") || has("0x887a0020") || has("failed (-4)");
    } catch (...) {}
    std::string text = memory ? (why.empty() ? "The system has run out of memory (RAM)." : "The graphics card has run out of memory (VRAM).")
                     : card   ? "The graphics card stopped responding. Possible causes: excessive load, insufficient memory or a driver update in progress."
                              : "An unrecoverable error occurred in VX Engine.";
    if (memory) text += "\n\nRecommended actions: close other programs (browsers, games, other engines), use smaller textures, reduce the number of different models, or lower the quality in the settings.";
    text += "\n\nSaved data is not affected. The latest automatic backup is located next to the project in the .vx folder.";
    if (!why.empty()) text += "\n\n(" + why + ")";
    fprintf(stderr, "%s\n", text.c_str());
#ifdef _WIN32
    if (windowed) MessageBoxW(nullptr, fs::u8path(text).wstring().c_str(), L"VX Engine has to close", MB_OK | MB_ICONERROR | MB_TASKMODAL);
#endif
    std::_Exit(1);
}

/** The opening of a game, one piece from the first moment to its first frame: see splash.h. */
class Launch {
public:
    Launch(GLFWwindow* window, gpu::Device& d, SceneRenderer& renderer, const std::string& title, const std::string& picture, const std::string& icon, bool ownIcon) : win(window), dev(d), r(renderer) {
        cook(picture, icon);
        // the logo of NVIDIA, as they gave it to whoever built this: beside their library
        {
            const fs::path here = fs::u8path(exporter::selfPath()).parent_path();
            for (const fs::path& sub : {fs::path("upscalers"), fs::path("Engine") / "Upscalers"}) {
                std::ifstream in(here / sub / "nvidia_logo.png", std::ios::binary);
                TextureData t;
                std::string err, b{std::istreambuf_iterator<char>(in), {}};
                if (b.empty() || b.size() > (16u << 20) || !assets::decodeImage(std::vector<uint8_t>(b.begin(), b.end()), t, err)) continue;
                images["nvidia"] = b;
                break;
            }
        }
        e.setAssetReader([this](const std::string& n, std::vector<uint8_t>& out) { const auto i = images.find(n); if (i == images.end()) return false; out.assign(i->second.begin(), i->second.end()); return true; });
        e.load(LAUNCH);
        e.tell("title", title);
        e.tell("aspect", aspect);
        e.tell("pictures", images.count("sharp") ? 1 : 0);
        e.tell("logo", images.count("nvidia") ? 1 : 0);
        e.tell("own_icon", ownIcon ? 1 : 0);
        last = std::chrono::steady_clock::now();
    }
    ~Launch() { dev.wait(); r.drop(v); r.drop(a); }

    /** One frame; false: the window was closed. */
    bool frame(float progress) {
        glfwPollEvents();
        if (glfwWindowShouldClose(win)) return false;
        int w, h;
        glfwGetFramebufferSize(win, &w, &h);
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(0.05f, std::chrono::duration<float>(now - last).count());
        last = now;
        if (w < 1 || h < 1) { glfwWaitEventsTimeout(0.05); return true; }
        since += dt;
        e.tell("progress", (double)progress);
        e.tell("since", (double)since);
        e.frame(dt, w, h, Input());
        if (!e.error().empty()) { fprintf(stderr, "Opening: %s\n", e.error().c_str()); return true; }
        dev.resize(w, h);
        if (dev.begin()) { r.draw(v, a, e.frameData(), e.meshes(), e.textures(), dev.backbuffer()); dev.end(true); }
        return true;
    }
    /** Goes over to a part and shows it for so long; a key or a click ends one that may be skipped. */
    void play(const char* step, float seconds, bool skip) {
        if (step != now) { e.tell("last", now); now = step; since = 0; e.tell("step", now); }
        while (since < seconds) {
            if (!frame(1)) return;
            const bool pressed = !g_pressed.empty() || glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
            if (skip && pressed && since > 0.2f) break;
        }
    }
    float time() const { return since; }

private:
    void cook(const std::string& picture, const std::string& icon) {
        TextureData p, i;
        std::string err;
        if (picture.empty() || icon.empty() || !assets::decodeImage(std::vector<uint8_t>(picture.begin(), picture.end()), p, err) || !assets::decodeImage(std::vector<uint8_t>(icon.begin(), icon.end()), i, err) || p.w < 8 || p.h < 8 || i.w != 256 || i.h != 256) return;
        aspect = (double)p.w / p.h;
        const auto means = [&](int w, int h) {
            std::vector<float> o((size_t)(w * h) * 3);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                const int x0 = x * p.w / w, x1 = std::max(x0 + 1, (x + 1) * p.w / w), y0 = y * p.h / h, y1 = std::max(y0 + 1, (y + 1) * p.h / h);
                for (int c = 0; c < 3; c++) {
                    float sum = 0;
                    for (int q = y0; q < y1; q++) for (int u = x0; u < x1; u++) sum += p.rgba[(size_t)(q * p.w + u) * 4 + (size_t)c];
                    o[(size_t)(y * w + x) * 3 + (size_t)c] = sum / (float)((x1 - x0) * (y1 - y0));
                }
            }
            return o;
        };
        images["sharp"] = picture;
        // coarse: 44 squares in a row, every one of whole pixels
        {
            const int w = 44, h = std::max(1, (int)std::lround(w / aspect)), f = 24;
            const std::vector<float> s = means(w, h);
            std::vector<uint8_t> o((size_t)(w * f) * (size_t)(h * f) * 4, 255);
            for (int y = 0; y < h * f; y++) for (int x = 0; x < w * f; x++) for (int c = 0; c < 3; c++) o[((size_t)y * (size_t)(w * f) + (size_t)x) * 4 + (size_t)c] = (uint8_t)(s[(size_t)((y / f) * w + x / f) * 3 + (size_t)c] * (x % f == 0 || y % f == 0 ? 0.86f : 1.0f));
            images["coarse"] = pngBytes(w * f, h * f, o.data());
        }
        // soft: blurred and darker, for the glass of the ribbon
        {
            const int w = 160, h = std::max(1, (int)std::lround(w / aspect));
            std::vector<float> s = means(w, h), t = s;
            const int R = 5;
            for (int pass = 0; pass < 6; pass++) {
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
                    float sum = 0;
                    for (int k = -R; k <= R; k++) sum += pass & 1 ? s[(size_t)(std::clamp(y + k, 0, h - 1) * w + x) * 3 + (size_t)c] : s[(size_t)(y * w + std::clamp(x + k, 0, w - 1)) * 3 + (size_t)c];
                    t[(size_t)(y * w + x) * 3 + (size_t)c] = sum / (float)(2 * R + 1);
                }
                std::swap(s, t);
            }
            std::vector<uint8_t> o((size_t)(w * h) * 4, 255);
            for (int k = 0; k < w * h; k++) for (int c = 0; c < 3; c++) o[(size_t)k * 4 + (size_t)c] = (uint8_t)(s[(size_t)k * 3 + (size_t)c] * 0.52f);
            images["soft"] = pngBytes(w, h, o.data());
        }
        images["icon"] = icon;
    }
    GLFWwindow* win;
    gpu::Device& dev;
    SceneRenderer& r;
    Engine e;
    ViewState v;
    SceneAssets a;
    std::map<std::string, std::string> images;
    double aspect = 16.0 / 9;
    std::string now = "load";
    float since = 0;
    std::chrono::steady_clock::time_point last;
};

/** The licence of DLSS asks for it: a program that carries it says so when it starts. No project and no setting can turn it off. */
static bool saysDlss(gpu::Device& dev) {
    std::error_code ec;
    if (getenv("VXE_MARKS")) return true;                    // tests
    const fs::path here = fs::u8path(exporter::selfPath()).parent_path();
    return (fs::exists(here / "upscalers" / "nvngx_dlss.dll", ec) || fs::exists(here / "Engine" / "Upscalers" / "nvngx_dlss.dll", ec)) && dev.can(gpu::Upscaler::DLSS);
}

static int runPlay(const std::string& path, gpu::Api want, const exporter::Carried* game = nullptr) {
    Json proj;
    std::string err;
    if (game) proj = Json::parse(game->project.dump());
    else if (!project::load(path, proj, err)) return sorry(err);
    const exporter::Options look = exporter::Options::of(proj);
    GLFWwindow* win = makeWindow(1280, 720, look.title.c_str());
    if (!win) return sorry("No window can be opened.");
    auto dev = makeDevice(win, want, err);
    if (!dev) return sorry("The graphics card cannot run this game: " + err);
    SceneRenderer r(*dev);
    ViewState view;
    SceneAssets own;
    Engine eng;
    eng.setTouchUi(false);
    eng.setAssetReader(game ? game->read : project::folderReader(path));
    eng.setSaves(savesFolder(look.package));
    eng.setDownloads(savesFolder(look.package) + "/downloads", [](const std::string& u, std::string& o, uint64_t m) { return fetch(u, o, m); });
    audio::Device snd;
    std::string loadError;
    r.patient = false;
    glfwSetScrollCallback(win, [](GLFWwindow*, double, double y) { g_wheel += (float)y; });
    glfwSetKeyCallback(win, [](GLFWwindow*, int key, int, int action, int) {
        if (action == GLFW_PRESS) g_pressed.push_back(key);
        if (action == GLFW_RELEASE) g_pressed.erase(std::remove(g_pressed.begin(), g_pressed.end(), key), g_pressed.end());
    });
    {
        // who makes the picture large: as the project says, as far as this PC has it
        const std::string by = proj["settings"]["upscaler"].str("vexa");
        using gpu::Upscaler;
        const std::pair<const char*, Upscaler> all[] = {{"dlss", Upscaler::DLSS}, {"xess", Upscaler::XeSS}, {"fsr", Upscaler::FSR}, {"gsr", Upscaler::GSR}};
        for (auto& [n, u] : all) if ((by == n || (by == "auto" && u != Upscaler::GSR)) && r.upscaler == Upscaler::Own && dev->can(u)) r.upscaler = u;
        r.size = std::clamp((float)proj["settings"]["scene_size"].num(0), 0.0f, 1.0f);
        if (r.size > 0) r.size = std::max(r.size, 0.33f);
    }
    const bool intro = (game && look.intro) || getenv("VXE_INTRO");
    exporter::LaunchPictures pictures;
    if (!game) pictures = exporter::launchPictures(proj, path);
    else for (auto [n, to] : {std::pair<const char*, std::string*>{exporter::LAUNCH_PICTURE, &pictures.picture}, {exporter::LAUNCH_ICON, &pictures.icon}}) if (std::vector<uint8_t> b; game->read(n, b)) to->assign(b.begin(), b.end());
    auto opening = std::make_unique<Launch>(win, *dev, r, look.title, pictures.picture, pictures.icon, !look.icon.empty());
    {
        // the files of the first scene are read beside the window, which goes on answering
        Progress p;
        std::atomic<bool> over{false};
        const AssetReader read = game ? game->read : project::folderReader(path);
        std::thread t([&] { try { preload(proj, proj["settings"]["start_scene"].str("main"), read, p); } catch (const std::exception&) {} over = true; });
        while (!over) {
            if (!opening->frame(p.total ? 0.30f * (float)p.done / (float)std::max(1, (int)p.total) : 0.02f)) p.stop = true;
        }
        t.join();
        if (glfwWindowShouldClose(win)) return 0;
        // what comes now holds the window for a moment, so the picture and the name of the game have to be there first, even when everything was read at once
        while (opening->time() < 0.5f && opening->frame(0.30f)) {}
        eng.loadProject(proj, false).swap(loadError);
        // the first picture of the game is made behind the bar: that is when the card gets its shaders and textures, and nobody has to look at a black window for it.
        // The sound begins only when the opening is over
        if (loadError.empty()) {
            int w, h;
            glfwGetFramebufferSize(win, &w, &h);
            // a game may read more when it begins (preload): that belongs to this bar, too, and not to a second one of its own
            for (int still = 0; w > 0 && h > 0 && still < 4 && !glfwWindowShouldClose(win);) {
                const auto [done, all] = eng.loadingNow();
                still = done < all ? 0 : still + 1;
                if (!opening->frame(0.30f + 0.66f * (all ? (float)done / (float)all : 1.0f))) return 0;
                eng.frame(1.0f / 60, w, h, Input());
            }
            if (w > 0 && h > 0) {
                eng.frame(1.0f / 60, w, h, Input());
                r.follow(eng.frameData(), view);
                gpu::Texture* first = dev->texture({w, h, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "the first picture"});
                for (int k = 0; k < 2; k++) if (dev->begin(false)) { r.draw(view, own, eng.frameData(), eng.meshes(), eng.textures(), first); dev->end(false); }
                dev->wait();
                dev->destroy(first);
            }
        }
    }
    opening->play("load", intro ? LAUNCH_LEAST : 0.8f, true);
    const std::string& e = loadError;
    if (!e.empty()) fprintf(stderr, "%s\n", e.c_str());
    {
        const bool names = saysDlss(*dev);
        if (intro) opening->play("made", MADE_SECONDS, true);
        if (names) opening->play("dlss", DLSS_SECONDS, false);
        if (intro || names) opening->play("leave", LEAVE_SECONDS, false);
        opening.reset();
        if (glfwWindowShouldClose(win)) return 0;
        snd.open(&eng.mixer());
    }
    auto last = std::chrono::steady_clock::now();
    bool full = false, wantFull = look.fullscreen;
    int wx = 100, wy = 100, ww = 1280, wh = 720;
    std::vector<int> prev;
    size_t shown = 0;
    bool held = false;
    float heldAt[2] = {};
    const float keep = proj["settings"]["keep_fps"].num() > 0 ? 1 / (float)proj["settings"]["keep_fps"].num() : 0;
    while (!glfwWindowShouldClose(win)) {
        dev->ready();
        glfwPollEvents();
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        auto just = [&](int k) { return std::count(g_pressed.begin(), g_pressed.end(), k) && !std::count(prev.begin(), prev.end(), k); };
        if ((eng.escapeQuits() && just(GLFW_KEY_ESCAPE)) || eng.wantsQuit()) break;
        if (const int how = eng.mouseLocked() && glfwGetWindowAttrib(win, GLFW_FOCUSED) ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL; glfwGetInputMode(win, GLFW_CURSOR) != how) { glfwSetInputMode(win, GLFW_CURSOR, how); held = false; }
        if (const int ask = eng.takeFullscreen(); ask >= 0 && (ask == 1) != full) wantFull = true;
        if (just(GLFW_KEY_F11) || wantFull) {
            wantFull = false;
            full = !full;
            if (full) {
                glfwGetWindowPos(win, &wx, &wy); glfwGetWindowSize(win, &ww, &wh);
                GLFWmonitor* m = glfwGetPrimaryMonitor();
                const GLFWvidmode* md = glfwGetVideoMode(m);
                glfwSetWindowMonitor(win, m, 0, 0, md->width, md->height, md->refreshRate);
            } else glfwSetWindowMonitor(win, nullptr, wx, wy, ww, wh, 0);
            eng.tellFullscreen(full);
        }
        Input in;
        for (int k : g_pressed) { std::string n = keyName(k); if (!n.empty()) in.keysDown.push_back(n); }
        int fbw, fbh, winw, winh;
        glfwGetFramebufferSize(win, &fbw, &fbh);
        glfwGetWindowSize(win, &winw, &winh);
        if (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
            double mx, my;
            glfwGetCursorPos(win, &mx, &my);
            in.touches.push_back({0, (float)(mx * fbw / std::max(1, winw)), (float)(my * fbh / std::max(1, winh)), true});
        }
        {
            double mx, my;
            glfwGetCursorPos(win, &mx, &my);
            in.mouseX = (float)(mx * fbw / std::max(1, winw)); in.mouseY = (float)(my * fbh / std::max(1, winh));
            for (int b = 0; b < 3; b++) in.mouse[b] = glfwGetMouseButton(win, b) == GLFW_PRESS;
            in.wheel = std::exchange(g_wheel, 0.0f);
            if (glfwGetInputMode(win, GLFW_CURSOR) == GLFW_CURSOR_DISABLED) {
                in.relative = true;
                if (held) { in.moveX = in.mouseX - heldAt[0]; in.moveY = in.mouseY - heldAt[1]; }
                heldAt[0] = in.mouseX; heldAt[1] = in.mouseY;
                held = true;
                in.mouseX = (float)fbw / 2; in.mouseY = (float)fbh / 2;
            }
        }
        readSticks(in);
        if (fbw > 0 && fbh > 0) {
            eng.frame(dt, fbw, fbh, in);
            dev->resize(fbw, fbh);
            r.follow(eng.frameData(), view);
            r.pace(dt, keep);
            if (dev->begin()) { r.draw(view, own, eng.frameData(), eng.meshes(), eng.textures(), dev->backbuffer()); dev->end(true); }
        } else glfwWaitEventsTimeout(0.1);
        for (auto& m : dev->messages) fprintf(stderr, "Graphics: %s\n", m.c_str());
        dev->messages.clear();
        for (; shown < eng.log().size(); shown++) printf("%s\n", eng.log()[shown].c_str());
        eng.takeAudio();
        prev = g_pressed;
    }
    dev->wait();
    r.drop(view);
    r.drop(own);
    return 0;
}

static int runApi(const std::string& path, const std::vector<std::string>& args, gpu::Api want) {
    std::unique_ptr<Shots> shots;
    Api api([&](Engine& eng, int w, int h) { if (!shots) shots = std::make_unique<Shots>(want); return shots->take(eng, w, h); });
    if (!path.empty()) {
        Json c = Json::object();
        c.set("cmd", "open");
        c.set("path", path);
        Json res = api.handle(c);
        if (!res["ok"].boolean()) std::cout << res.dump() << std::endl;
    }
    if (!args.empty()) {
        // --test: one command "run" made of the arguments
        Json c = Json::object();
        c.set("cmd", "run");
        for (size_t i = 0; i + 1 < args.size(); i += 2) {
            if (args[i] == "--frames") c.set("frames", std::stod(args[i + 1]));
            else if (args[i] == "--shot") c.set("screenshot", args[i + 1]);
            else if (args[i] == "--keys") {
                Json k = Json::array();
                std::string cur;
                for (char ch : args[i + 1] + ",") { if (ch == ',') { if (!cur.empty()) k.push(cur); cur.clear(); } else cur += ch; }
                c.set("keys", k);
            }
        }
        Json res = api.handle(c);
        std::cout << res.dump(2) << std::endl;
        return res["ok"].boolean() ? 0 : 1;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        Json res;
        try { res = api.handle(Json::parse(line)); }
        catch (std::exception& e) { res = Json::object(); res.set("ok", false); res.set("error", e.what()); }
        std::cout << res.dump() << std::endl;
    }
    return 0;
}


/** --film project.vxp name out.mp4 [--size 1920x1080] [--samples 16] [--careful] [--fps 30] [--shutter 180] [--quality 85] [--level 2] [--rays path] [--from 0] [--to 5] [--d3d12 …]: a film of a project as a video, without a window. */
static int makeFilm(const std::vector<std::string>& args) {
    if (args.size() < 3) { fprintf(stderr, "Usage: vxengine --film project.vxp name file.mp4|.mov|.webm|.mkv|.gif|.avi|.png|.jpg|.wav [--size 1920x1080] [--samples 16] [--effort draft|fast|good|best|all] [--gentle] [--fps 30] [--shutter 180] [--quality 85] [--megabytes 0] [--encoder auto|card|processor] [--codec h264|h265|av1|vp9|prores|ffv1|gif|avi|png|jpg|wav] [--resume] [--level 0-3] [--rays off|minimum|medium|high|ultra|path] [--ray-options haze,mirrors,glass,corners,soft_lamps,rooms,sun,lamps,reflections,light (-name: off)] [--from 0] [--to 5]\n"); return 2; }
    FilmOrder o;
    o.name = args[1];
    o.out = args[2];
    std::string api = "auto";
    for (size_t i = 3; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "--vulkan" || a == "--d3d12" || a == "--d3d11") { api = a.substr(2); continue; }
        if (a == "--gentle") { o.gentle = true; continue; }
        if (a == "--careful") { o.effort = FilmOrder::All; continue; }
        if (a == "--resume") { o.resume = true; continue; }
        if (i + 1 >= args.size()) break;
        const std::string& v = args[++i];
        if (a == "--size") sscanf(v.c_str(), "%dx%d", &o.width, &o.height);
        else if (a == "--samples") o.samples = atoi(v.c_str());
        else if (a == "--fps") o.fps = atof(v.c_str());
        else if (a == "--shutter") o.shutter = atof(v.c_str());
        else if (a == "--quality") o.quality = atoi(v.c_str());
        else if (a == "--codec") o.codec = v;
        else if (a == "--effort") o.effort = v == "draft" ? FilmOrder::Draft : v == "fast" ? FilmOrder::Fast : v == "best" ? FilmOrder::Best : v == "all" ? FilmOrder::All : FilmOrder::Good;
        else if (a == "--encoder") o.encoder = v == "card" ? 1 : v == "processor" ? 2 : 0;
        else if (a == "--megabytes") o.megabytes = atof(v.c_str());
        else if (a == "--level") o.level = atoi(v.c_str());
        else if (a == "--rays") { if ((o.rays = filmRays(v)) < 0) { fprintf(stderr, "--rays: off, minimum, medium, high, ultra or path\n"); return 2; } }
        else if (a == "--ray-options") {
            std::stringstream list(v);
            for (std::string n; std::getline(list, n, ',');) if (!filmRayPart(o.rayParts, n)) { fprintf(stderr, "--ray-options: there is no %s\n", n.c_str()); return 2; }
        }
        else if (a == "--from") o.from = atof(v.c_str());
        else if (a == "--to") o.to = atof(v.c_str());
    }
    Json proj;
    std::string err;
    if (!project::load(args[0], proj, err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    gpu::Options g;
    g.api = apiFrom(api);
    g.debug = getenv("VXE_GPU_DEBUG") != nullptr;
    g.software = getenv("VXE_GPU_SOFTWARE") != nullptr;
    auto dev = gpu::create(g, err);
    if (!dev) { fprintf(stderr, "No graphics: %s\n", err.c_str()); return 1; }
    int rc = 0;
    {
        FilmMaker m(*dev, proj, project::folderReader(args[0]), o);
        int told = -1;
        while (m.work(1)) if (!m.looking() && m.frame() * 100 / std::max(1, m.frames()) != told) { told = m.frame() * 100 / std::max(1, m.frames()); fprintf(stderr, "\r%d of %d frames, %.0f s left   ", m.frame(), m.frames(), m.left()); }
        fprintf(stderr, "\n");
        if (!m.error().empty()) { fprintf(stderr, "%s\n", m.error().c_str()); rc = 1; }
        else printf("%s: %d frames, %d x %d, %.1f pictures for a frame, %d frames as the one before, %d were there, %s, %.1f s\n", o.out.c_str(), m.frames(), m.what().width, m.what().height, m.pictures(), m.repeated(), m.found(), m.log().c_str(), m.seconds());
    }
    for (auto& t : dev->messages) fprintf(stderr, "Graphics: %s\n", t.c_str());
    if (!dev->messages.empty()) rc = 1;
    return rc;
}

/** The editor; when another graphics API is chosen in it, the window is opened again. */
static int runEditor(std::string path, std::string api, bool phone) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
        if (!getenv("VXE_GPU_DEBUG")) ImGui::GetIO().ConfigErrorRecoveryEnableTooltip = false;      // mistakes of ours are for the log
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    static const std::string layoutFile = utf8(userFolder() / "vxengine_layout5.ini");        // other windows than in older versions: their files are left alone
    if (std::error_code none; !fs::exists(fs::u8path(layoutFile), none) && fs::exists("vxengine_layout5.ini", none)) fs::copy_file("vxengine_layout5.ini", fs::u8path(layoutFile), none);
    io.IniFilename = layoutFile.c_str();
    bool firstRun = !fs::exists(fs::u8path(layoutFile));
    applyLanguage();
    if (path.empty() && !phone && settings()["open_last"].boolean(false)) if (const std::string last = settings()["projects"][(size_t)0]["path"].str(); fs::exists(fs::u8path(last))) path = last;
    // System font with accented letters (since ImGui 1.92 glyphs are loaded on demand)
    for (const char* f : {"C:\\Windows\\Fonts\\segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"})
        if (fs::exists(f)) { io.Fonts->AddFontFromFileTTF(f, 16.0f); break; }
    // fixed-width font for the code editor (the second one in the atlas)
    for (const char* f : {"C:\\Windows\\Fonts\\consola.ttf", "C:\\Windows\\Fonts\\cour.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"})
        if (fs::exists(f)) { io.Fonts->AddFontFromFileTTF(f, 15.0f); break; }
    ImGui::StyleColorsDark();
    int rc = 0;
    for (bool again = true; again;) {
        again = false;
        int ww = phone ? 1380 : 1600, wh = phone ? 636 : 900;
        if (const char* s = getenv("VXE_WINDOW"); s && strchr(s, 'x')) sscanf(s, "%dx%d", &ww, &wh);           // tests
        GLFWwindow* win = makeWindow(ww, wh, "VX Engine");
        if (!win) { fprintf(stderr, "No window\n"); rc = 1; break; }
        {
            std::vector<std::vector<uint8_t>> px;
            std::vector<GLFWimage> icons;
            for (const int n : {16, 24, 32, 48, 64, 128}) { px.push_back(logoPixels(n)); icons.push_back({n, n, px.back().data()}); }
            if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) glfwSetWindowIcon(win, (int)icons.size(), icons.data());
        }
        std::string err;
        auto dev = makeDevice(win, apiFrom(api), err);
        if (!dev && apiFrom(api) != gpu::Api::Auto) { fprintf(stderr, "%s: %s\n", api.c_str(), err.c_str()); const std::string first = api + ": " + err; api = "auto"; dev = makeDevice(win, gpu::Api::Auto, err); if (dev) dev->instead = first; }
        if (!dev) { fprintf(stderr, "No graphics: %s\n", err.c_str()); glfwDestroyWindow(win); rc = 1; break; }
        if (!getenv("VXE_WINDOW") && !phone) glfwMaximizeWindow(win);
        // the interface works in units of its own: on a dense screen a unit has more pixels
        static Shell shell;
        shell = Shell();
        shell.phone = phone;
        if (const char* e = phone ? getenv("VXE_EDGES") : nullptr) sscanf(e, "%f,%f,%f,%f", &shell.edge[0], &shell.edge[1], &shell.edge[2], &shell.edge[3]);       // tests: a phone with a hole in its glass
        shell.controls = readSticks;
        shell.hold = [win](bool on, float& dx, float& dy) {
            static double at[2];
            static bool was = false;
            const bool now = on && glfwGetWindowAttrib(win, GLFW_FOCUSED);
            if (now != was) { glfwSetInputMode(win, GLFW_CURSOR, now ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL); glfwGetCursorPos(win, &at[0], &at[1]); }
            was = now;
            dx = dy = 0;
            if (!now) return false;
            double x, y;
            glfwGetCursorPos(win, &x, &y);
            dx = (float)((x - at[0]) / (double)shell.scale); dy = (float)((y - at[1]) / (double)shell.scale);
            at[0] = x; at[1] = y;
            return true;
        };
        shell.title = [win](const std::string& t) { glfwSetWindowTitle(win, t.c_str()); };
        float cs = 1, csy = 1;
        glfwGetWindowContentScale(win, &cs, &csy);
        shell.scale = (phone ? 1.5f : std::clamp(std::round(cs * 4) / 4, 1.0f, 4.0f)) * std::clamp((float)settings()["zoom"].num(1), 0.5f, 2.0f);
        if (const char* k = getenv("VXE_SCALE")) shell.scale = std::clamp((float)atof(k), 1.0f, 4.0f);        // tests
        if (phone) shell.projects = utf8(fs::current_path() / "projects");
        ImGui_ImplGlfw_InitForOther(win, true);
        glfwSetCursorPosCallback(win, [](GLFWwindow* w, double x, double y) { if (glfwGetInputMode(w, GLFW_CURSOR) != GLFW_CURSOR_DISABLED) ImGui_ImplGlfw_CursorPosCallback(w, x / (double)shell.scale, y / (double)shell.scale); });        // a pointer that is held has no place
        {
            UiRenderer ui(*dev);
            Studio ed(shell, *dev, path);
            if (firstRun) ed.resetLayout();
            firstRun = false;
            // files dragged from the Explorer → import into the project
            static Studio* edp;
            edp = &ed;
            glfwSetDropCallback(win, [](GLFWwindow*, int n, const char** files) {
                std::vector<std::string> v(files, files + n);
                edp->dropFiles(v);
            });
            auto last = std::chrono::steady_clock::now();
            const char* shot = getenv("VXE_SHOT");          // tests: a picture of the window after some frames
            int frames = 0;
            while (!ed.wantsQuit() && ed.wantsApi().empty()) {
                const bool resting = !shot && !shell.phone && !getenv("VXE_WINDOW") && !shell.busy && !glfwGetWindowAttrib(win, GLFW_FOCUSED) && !glfwGetWindowAttrib(win, GLFW_HOVERED) && settings()["rest"].boolean(true);
                if (resting) glfwWaitEventsTimeout(0.1); else if (const float r = shot ? 0 : ed.rest(); r > 0) { dev->ready(); glfwWaitEventsTimeout((double)r); } else { dev->ready(); glfwPollEvents(); }
                if (glfwWindowShouldClose(win)) { glfwSetWindowShouldClose(win, GLFW_FALSE); ed.close(); }
                int w, h;
                glfwGetFramebufferSize(win, &w, &h);
                if (w < 1 || h < 1) { glfwWaitEventsTimeout(0.1); continue; }
                auto now = std::chrono::steady_clock::now();
                float dt = std::chrono::duration<float>(now - last).count();
                last = now;
                dev->resize(w, h);
                if (!dev->begin()) continue;
                const ImVec2 stood = io.MousePos;
                ImGui_ImplGlfw_NewFrame();
                // where the pointer is now: ImGui's own way counts in pixels and not in our units while the pointer is outside of the window, and it would jump
                if (glfwGetInputMode(win, GLFW_CURSOR) == GLFW_CURSOR_DISABLED) io.AddMousePosEvent(stood.x, stood.y);
                else if (glfwGetWindowAttrib(win, GLFW_FOCUSED) || glfwGetWindowAttrib(win, GLFW_HOVERED)) { double x, y; glfwGetCursorPos(win, &x, &y); io.AddMousePosEvent((float)(x / shell.scale), (float)(y / shell.scale)); }
                io.DisplaySize = ImVec2((float)w / shell.scale, (float)h / shell.scale);
                io.DisplayFramebufferScale = ImVec2(shell.scale, shell.scale);
                shell.touches.clear();
                if (phone && io.MouseDown[0]) shell.touches.push_back({0, io.MousePos.x, io.MousePos.y, true});
                ImGui::NewFrame();
                ed.frame(dt);
                ImGui::Render();
                ui.draw(ImGui::GetDrawData(), dev->backbuffer());
                const double limit = settings()["frame_limit"].num(0);
                dev->end(limit == 0);
                if (limit > 0) {
                    // sleep most of the time that is left, then wait exactly
                    const auto until = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(1 / limit));
                    std::this_thread::sleep_until(until - std::chrono::milliseconds(2));
                    while (std::chrono::steady_clock::now() < until) std::this_thread::yield();
                }
                ed.between();
                if (shot && !ed.loads() && ++frames == 30) { ed.shootWindow(shot, w, h, ui); break; }
            }
            if (!ed.wantsApi().empty()) { again = true; api = ed.wantsApi(); path = ed.file(); }
            dev->wait();
        }
        ImGui_ImplGlfw_Shutdown();
        dev.reset();
        glfwDestroyWindow(win);
    }
    ImGui::DestroyContext();
    Updater::get().afterQuit();
    return rc;
}

/** The program has no console of its own. Started with arguments from one it writes there; pipes and files that it was given stay. */
static void console(bool asked) {
#ifdef _WIN32
    if (!asked) return;
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    FILE* f;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    freopen_s(&f, "CONIN$", "r", stdin);
#else
    (void)asked;
#endif
}

int main(int argc, char** argv) {
    console(argc > 1);
    spare = std::make_unique<char[]>(4 << 20);
    windowed = argc < 2 || argv[1][0] != '-';                // --film, --api and the like have no one in front of them
    std::set_terminate(farewell);
    if (argc > 2 && !std::strcmp(argv[1], "--fail")) { if (argv[2][0] == 'm') throw std::bad_alloc(); throw std::runtime_error(argv[2]); }       // for the tests of these words
    std::error_code ec;
    const fs::path exeDir = fs::u8path(exporter::selfPath()).parent_path();
    std::vector<std::string> args(argv + 1, argv + argc);
    // a finished game: the project lies in this very file
    if (const auto game = exporter::carried()) {
        windowed = true;
        if (!game->missing.empty()) return sorry("A file of the game is missing or damaged: " + game->missing + ". Copy the whole folder of the game again.");
        if (!glfwInit()) return sorry("There is no screen.");
        const int rc = runPlay("", args.empty() ? gpu::Api::Auto : apiFrom(args[0].size() > 2 ? args[0].substr(2) : ""), game.get());
        glfwTerminate();
        return rc;
    }
    if (!args.empty() && args[0] == "--export") {
        // --export windows|linux|android project.vxp [file]
        const std::string to = args.size() > 1 ? args[1] : "";
        const exporter::Target t = to == "windows" ? exporter::Target::Windows : to == "linux" ? exporter::Target::Linux : exporter::Target::Android;
        Json proj;
        std::string err;
        if (args.size() < 3 || (to != "windows" && to != "linux" && to != "android")) err = "Usage: vxengine --export windows|linux|android project.vxp [file]";
        else if (project::load(args[2], proj, err)) {
            const exporter::Options o = exporter::Options::of(proj);
            const std::string out = args.size() > 3 ? args[3] : utf8(fs::absolute(fs::u8path(args[2]), ec).parent_path() / "build" / fs::u8path(exporter::fileName(t, o)));
            std::pair<std::string, uint64_t> made;
            err = exporter::run(t, o, proj, args[2], exporter::players(utf8(fs::u8path(exporter::selfPath()).parent_path())), signingKeyFile(), out, &made);
            if (err.empty()) { printf("%s\n", made.first.c_str()); return 0; }
        }
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    if (!args.empty() && args[0] == "--plugin") {
        // --plugin list [--online] | check folder | pack folder file.vxplugin | add project.vxp id|folder|file [--online] | remove project.vxp id
        if (!exeDir.empty() && !fs::exists("examples/plugins", ec)) for (std::string& a : args) if (a[0] != '-' && fs::exists(fs::u8path(a), ec)) a = utf8(fs::absolute(fs::u8path(a), ec));
        if (args.size() > 3 && args[1] == "pack") args[3] = utf8(fs::absolute(fs::u8path(args[3]), ec));
        if (!exeDir.empty()) fs::current_path(exeDir, ec);
        const std::string what = args.size() > 1 ? args[1] : "";
        std::string err;
        std::vector<shop::Offer> all = shop::here();
        plugins::Package p;
        if (what == "list") {
            if (args.size() > 2 && args[2] == "--online") err = shop::ask(all);
            for (const shop::Offer& o : all) printf("%-18s %-6s %-12s %s%s\n", o.info["id"].str().c_str(), o.info["version"].str().c_str(), o.info["category"].str().c_str(), o.info["name"].str().c_str(), o.folder.empty() ? "  (online)" : "");
        } else if (what == "check" && args.size() > 2) { if ((err = plugins::read(args[2], p)).empty()) printf("%s %s: %d files, %.1f KB\n", p.info["id"].str().c_str(), p.info["version"].str().c_str(), (int)p.files.size(), (double)p.size() / 1024); }
        else if (what == "pack" && args.size() > 3) { if ((err = plugins::read(args[2], p)).empty()) err = plugins::pack(p, args[3]); }
        else if ((what == "add" || what == "remove") && args.size() > 3) {
            Json proj;
            if (args.back() == "--online" && what == "add") err = shop::ask(all);
            if (err.empty() && project::load(args[2], proj, err)) {
                std::vector<const shop::Offer*> need;
                std::vector<plugins::Result> done;
                if (what == "remove") done.push_back(plugins::remove(proj, args[2], args[3]));
                else if (fs::exists(fs::u8path(args[3]), ec)) { if ((err = plugins::read(args[3], p)).empty()) done.push_back(plugins::add(proj, args[2], p)); }
                else if ((err = shop::withNeeds(all, proj, args[3], need)).empty()) for (const shop::Offer* o : need) {
                    if (err.empty() && o->folder.empty()) err = shop::download(*o);
                    if (err.empty() && (err = plugins::read(o->folder.empty() ? shop::userPlugins() + "/" + o->info["id"].str() : o->folder, p)).empty()) done.push_back(plugins::add(proj, args[2], p));
                }
                for (const auto& r : done) { for (const std::string& n : r.notes) printf("%s\n", n.c_str()); if (err.empty()) err = r.error; }
                if (err.empty()) project::save(args[2], proj, err);
            }
        } else err = "Usage: vxengine --plugin list [--online] | check folder | pack folder file.vxplugin | add project.vxp id|folder|file [--online] | remove project.vxp id";
        if (!err.empty()) fprintf(stderr, "%s\n", err.c_str());
        return err.empty() ? 0 : 1;
    }
    if (!args.empty() && args[0] == "--film") return makeFilm({args.begin() + 1, args.end()});
    if (!args.empty() && args[0] == "--mcp") {
        // --mcp [folder or project] [--vulkan …]: a server for AI programs on the standard input and output
        std::string folder, by = "auto";
        for (size_t i = 1; i < args.size(); i++) if (args[i] == "--vulkan" || args[i] == "--d3d12" || args[i] == "--d3d11") by = args[i].substr(2); else folder = utf8(fs::absolute(fs::u8path(args[i]), ec));
        if (!exeDir.empty()) fs::current_path(exeDir, ec);
        if (folder.empty()) { folder = projectsFolder(); fs::create_directories(fs::u8path(folder), ec); }
        return runMcp(folder, apiFrom(by));
    }
    std::string mode = "edit", path, api = "auto";
    bool phone = false;
    std::vector<std::string> extra;
    for (size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "--play" || a == "--api" || a == "--test") mode = a.substr(2);
        else if (a == "--phone") phone = true;
        else if (a == "--vulkan" || a == "--d3d12" || a == "--d3d11") api = a.substr(2);
        else if (a == "--frames" || a == "--shot" || a == "--keys") { if (i + 1 < args.size()) { extra.push_back(a); extra.push_back(args[++i]); } }
        else if (path.empty()) path = utf8(fs::absolute(fs::u8path(a), ec));
    }
    // A finished game: the program under another name with its project in data/
    if (path.empty() && mode == "edit") if (const fs::path g = exeDir / "data" / "game.vxp"; fs::exists(g, ec)) { path = utf8(g); mode = "play"; }
    // Started from the Explorer: working directory = folder of the program (examples/, window layout)
    if (mode == "edit" || mode == "play") if (!exeDir.empty()) fs::current_path(exeDir, ec);
    if (!glfwInit() && mode != "api" && mode != "test") { fprintf(stderr, "There is no screen\n"); return 1; }
    int rc;
    if (mode == "play") rc = path.empty() ? 1 : runPlay(path, apiFrom(api));
    else if (mode == "api") rc = runApi(path, {}, apiFrom(api));
    else if (mode == "test") { if (extra.empty()) extra = {"--frames", "120"}; rc = runApi(path, extra, apiFrom(api)); }
    else {
        if (api == "auto" && !settings()["api"].str().empty()) api = settings()["api"].str();
        rc = runEditor(path, api, phone);
    }
    glfwTerminate();
    return rc;
}
