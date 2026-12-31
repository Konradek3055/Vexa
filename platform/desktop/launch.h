// The opening of an exported game, for a window of a computer and for the screen of a phone.
#pragma once
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>
#include "../../src/app/exporter.h"
#include "../../src/core/png.h"
#include "../../src/engine/assets.h"
#include "../../src/engine/engine.h"
#include "../../src/engine/preload.h"
#include "../../src/render/scene.h"
#include "splash.h"

namespace vxe {
namespace fs = std::filesystem;

/** What an opening asks of the system: its events and the size of the picture (false: it was closed), and whether something is pressed. */
struct LaunchHost {
    std::function<bool(int& w, int& h)> poll;
    std::function<bool()> pressed;
};

/** The opening of a game, one piece from the first moment to its first frame: see splash.h. */
class Launch {
public:
    Launch(LaunchHost window, gpu::Device& d, SceneRenderer& renderer, const std::string& title, const std::string& picture, const std::string& icon, bool ownIcon) : host(std::move(window)), dev(d), r(renderer) {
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
        int w = 0, h = 0;
        if (!host.poll(w, h)) return false;
        wide = w; high = h;
        const auto now = std::chrono::steady_clock::now();
        // a slow phone leaves pictures out, it does not make the opening longer
        const float passed = std::min(0.5f, std::chrono::duration<float>(now - last).count()), dt = std::min(0.05f, passed);
        last = now;
        if (w < 1 || h < 1) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); return true; }
        since += passed;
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
            const bool pressed = host.pressed();
            if (skip && pressed && since > 0.2f) break;
        }
    }
    float time() const { return since; }

    /** Reads the project into the engine and makes its first picture, all behind the bar. false: the window was closed. */
    bool load(Engine& eng, const Json& proj, const AssetReader& read, ViewState& view, SceneAssets& own, std::string& error) {
        // the files of the first scene are read beside the window, which goes on answering
        Progress p;
        std::atomic<bool> over{false};
        bool open = true;
        std::thread t([&] { try { preload(proj, proj["settings"]["start_scene"].str("main"), read, p); } catch (const std::exception&) {} over = true; });
        while (!over) if (!frame(p.total ? 0.30f * (float)p.done / (float)std::max(1, (int)p.total) : 0.02f)) { p.stop = true; open = false; std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
        t.join();
        if (!open) return false;
        // what comes now holds the window for a moment, so the picture and the name of the game have to be there first, even when everything was read at once
        while (time() < 0.5f) if (!frame(0.30f)) return false;
        error = eng.loadProject(proj, false);
        if (!error.empty()) return true;
        // the first picture of the game is made behind the bar: that is when the card gets its shaders and textures, and nobody has to look at a black window for it.
        // The sound begins only when the opening is over. A game may read more when it begins (preload): that belongs to this bar, too, and not to a second one of its own
        for (int still = 0; still < 4;) {
            const auto [done, all] = eng.loadingNow();
            still = done < all ? 0 : still + 1;
            if (!frame(0.30f + 0.66f * (all ? (float)done / (float)all : 1.0f))) return false;
            if (wide > 0 && high > 0) eng.frame(1.0f / 60, wide, high, Input());
        }
        if (wide > 0 && high > 0) {
            eng.frame(1.0f / 60, wide, high, Input());
            r.follow(eng.frameData(), view);
            gpu::Texture* first = dev.texture({wide, high, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "the first picture"});
            for (int k = 0; k < 2; k++) if (dev.begin(false)) { r.draw(view, own, eng.frameData(), eng.meshes(), eng.textures(), first); dev.end(false); }
            dev.wait();
            dev.destroy(first);
        }
        return true;
    }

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
    LaunchHost host;
    gpu::Device& dev;
    SceneRenderer& r;
    Engine e;
    ViewState v;
    SceneAssets a;
    std::map<std::string, std::string> images;
    double aspect = 16.0 / 9;
    int wide = 0, high = 0;                                  // the size of the window in the last frame
    std::string now = "load";
    float since = 0;
    std::chrono::steady_clock::time_point last;
};

}  // namespace vxe
