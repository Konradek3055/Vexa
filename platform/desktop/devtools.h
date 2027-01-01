// What a game shows whoever makes it, when it was exported as "Development": times, numbers and the log in the picture, and reports in files. A release has none of it.
// PC: Ctrl+F1 goes through the pages, Ctrl+F2 records every frame for ten seconds into a table, Ctrl+F3 writes a report. Phone: three fingers at once go through the pages, four write a report.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../../src/engine/engine.h"
#include "../../src/render/scene.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#endif

namespace vxe {

class DevTools {
public:
    /** `folder`: for the log and the reports; made when it is missing. */
    DevTools(const std::string& folder, const std::string& title, const std::string& version, gpu::Device& d) : dir(std::filesystem::u8path(folder)), name(title + " " + version), dev(d) {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        log.open(dir / "log.txt", std::ios::binary | std::ios::trunc);
        say(name + ", development build, Vexa " VXE_VERSION);
        say("Graphics: " + d.caps().device + ", " + gpu::apiName(d.api()) + (d.caps().rayQuery ? ", ray tracing" : ", no ray tracing") + ", " + std::to_string(d.caps().memory >> 20) + " MB");
        catchFalls();
    }
    void say(const std::string& s) { if (log) { log << s << "\n"; log.flush(); } }
    void nextPage() { page = (page + 1) % PAGES; }
    void record() { left = 10; rows.clear(); hint("Recording for 10 seconds"); }

    /** After engine.frame(), before the picture is drawn. game, draw: milliseconds of the processor in the last frame. */
    void frame(Engine& e, const SceneRenderer& r, float dt, float game, float draw) {
        const float ms = dt * 1000;
        float card = 0;
        for (const auto& [n, t] : dev.times()) card += t;
        for (; told < e.log().size(); told++) { if (told < 20000) say(e.log()[told]); }
        times[at++ % COUNT] = {ms, game, draw, card};
        if (left > 0) {
            rows.push_back({ms, game, draw, card, (float)r.stats.draws, (float)r.stats.triangles});
            if ((left -= dt) <= 0) writeRows();
        }
        if (said > 0) said -= dt;
        if (page || said > 0) show(e, r);
    }
    /** Everything that helps to find out later what was slow or wrong. */
    void report(const Engine& e, const SceneRenderer& r) {
        const std::string n = "report " + stamp() + ".txt";
        std::ofstream f(dir / std::filesystem::u8path(n), std::ios::binary);
        f << name << ", development build, Vexa " VXE_VERSION "\n" << dev.caps().device << ", " << gpu::apiName(dev.api()) << "\n\n" << numbers(r) << "\n" << passes(40) << "\n--- script error\n" << e.error() << "\n\n--- log\n";
        const size_t all = e.log().size();
        for (size_t i = all > 300 ? all - 300 : 0; i < all; i++) f << e.log()[i] << "\n";
        hint(f ? "Written: " + n : "The report could not be written");
    }

private:
    static constexpr int COUNT = 240, PAGES = 4;              // pages: none, numbers, passes of the card, log
    struct Time { float all = 0, game = 0, draw = 0, card = 0; };
    std::filesystem::path dir;
    std::string name, words;
    gpu::Device& dev;
    std::ofstream log;
    Time times[COUNT];
    size_t at = 0, told = 0;
    int page = 1;
    float left = 0, said = 0;
    std::vector<std::vector<float>> rows;

    static std::string stamp() {
        char t[32];
        const std::time_t now = std::time(nullptr);
        std::strftime(t, sizeof t, "%Y-%m-%d %H-%M-%S", std::localtime(&now));
        return t;
    }
    void hint(const std::string& s) { words = s; said = 4; say(s); }
    void writeRows() {
        const std::string n = "frames " + stamp() + ".csv";
        std::ofstream f(dir / std::filesystem::u8path(n), std::ios::binary);
        f << "frame_ms,game_ms,draw_ms,gpu_ms,draws,triangles\n";
        for (const auto& l : rows) for (size_t i = 0; i < l.size(); i++) { char b[32]; snprintf(b, sizeof b, i < 4 ? "%.3f" : "%.0f", (double)l[i]); f << b << (i + 1 < l.size() ? "," : "\n"); }
        left = 0;
        hint(f ? "Written: " + n : "The table could not be written");
    }
    std::string numbers(const SceneRenderer& r) const {
        const size_t n = std::min(at, (size_t)COUNT);
        std::vector<float> a;
        Time sum;
        for (size_t i = 0; i < n; i++) { const Time& t = times[i]; a.push_back(t.all); sum.all += t.all; sum.game += t.game; sum.draw += t.draw; sum.card += t.card; }
        std::sort(a.begin(), a.end());
        const double k = n ? 1.0 / (double)n : 0, mean = sum.all * k, worst = n ? a[std::min(n - 1, n * 99 / 100)] : 0;
        char b[700];
        snprintf(b, sizeof b, "%.0f FPS   %.1f ms   worst 1%%: %.1f ms\nprocessor: game %.1f ms, drawing %.1f ms   graphics card %.1f ms\n%d draw calls   %.2f M triangles   %d instances\n%d out of view   %d hidden   %d lights\nquality %d   ray tracing %d   %s",
                 mean > 0 ? 1000 / mean : 0, mean, worst, sum.game * k, sum.draw * k, sum.card * k, r.stats.draws, r.stats.triangles / 1e6, r.stats.instances, r.stats.culled, r.stats.hidden, r.stats.lights, r.quality.level, r.quality.rayLevel, gpu::apiName(dev.api()));
        return b;
    }
    std::string passes(size_t most) const {
        std::vector<std::pair<std::string, float>> all;
        for (const auto& [n, t] : dev.times()) { auto it = std::find_if(all.begin(), all.end(), [&, x = &n](const auto& q) { return q.first == *x; }); if (it == all.end()) all.push_back({n, t}); else it->second += t; }
        std::sort(all.begin(), all.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
        std::string s;
        char b[120];
        for (size_t i = 0; i < std::min(most, all.size()); i++) { snprintf(b, sizeof b, "%6.2f ms  %s\n", (double)all[i].second, all[i].first.c_str()); s += b; }
        return s.empty() ? "The graphics card does not say how long it needs\n" : s;
    }
    void show(Engine& e, const SceneRenderer& r) {
        const FrameData& f = e.frameData();
        const float u = f.virtH / 54, w = std::min(f.virtW - 2 * u, 30 * u), x = u, s = u * 1.15f;       // a line: a 47th of the height
        float y = u;
        constexpr uint32_t back = 0xC8120E0C, white = 0xFFF0F0F0, grey = 0xFFA8A8A8, warm = 0xFF5AA8FF;
        const auto block = [&](const std::string& t, uint32_t c) {
            const float h = (float)(std::count(t.begin(), t.end(), '\n') + (t.back() != '\n')) * s * 1.2f + u;
            e.rect(x, y, w, h, back);
            e.text(t, x + u * 0.6f, y + u * 0.45f, s, c, 0);
            y += h + u * 0.3f;
        };
        if (said > 0 && !words.empty()) block(words, warm);
        if (!page) return;
        block(name + "  DEVELOPMENT", grey);
        block(numbers(r), white);
        // the last frames: the line is at 16.7 ms
        {
            const float h = u * 5, top = 33.3f;
            e.rect(x, y, w, h, back);
            for (int i = 0; i < COUNT; i++) {
                const float t = times[(at + (size_t)i) % COUNT].all, k = std::min(t / top, 1.0f) * h;
                e.rect(x + w * (float)i / COUNT, y + h - k, w / COUNT, k, t > 34 ? 0xFF4040F0 : t > 17.5f ? 0xFF30B0F0 : 0xFF70D070);
            }
            e.rect(x, y + h * 0.5f, w, u * 0.06f, 0x80FFFFFF);
            y += h + u * 0.3f;
        }
        if (!e.error().empty()) block(cut(e.error(), 8), 0xFF7070FF);
        if (page == 2) block(passes(22), white);
        if (page == 3) {
            std::string t;
            const auto& l = e.log();
            for (size_t i = l.size() > 18 ? l.size() - 18 : 0; i < l.size(); i++) t += l[i].substr(0, 90) + "\n";
            block(t.empty() ? "Nothing was printed" : t, white);
        }
    }
    static std::string cut(const std::string& s, int lines) { size_t i = 0; while (lines-- && i != std::string::npos) i = s.find('\n', i ? i + 1 : 0); return s.substr(0, std::min(i, (size_t)900)); }

    /** A fall leaves a memory dump that Visual Studio and WinDbg open. */
    void catchFalls() {
#ifdef _WIN32
        static std::wstring to;
        to = (dir / std::filesystem::u8path("crash " + stamp() + ".dmp")).wstring();
        SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* p) -> LONG {
            if (const HMODULE lib = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
                using Write = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
                if (const Write write = (Write)(void*)GetProcAddress(lib, "MiniDumpWriteDump")) {
                    const HANDLE f = CreateFileW(to.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (f != INVALID_HANDLE_VALUE) { MINIDUMP_EXCEPTION_INFORMATION i{GetCurrentThreadId(), p, FALSE}; write(GetCurrentProcess(), GetCurrentProcessId(), f, (MINIDUMP_TYPE)(MiniDumpNormal | MiniDumpWithThreadInfo), &i, nullptr, nullptr); CloseHandle(f); }
                }
            }
            return EXCEPTION_CONTINUE_SEARCH;
        });
#endif
    }
};

}  // namespace vxe
