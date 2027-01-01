#include "hub.h"
#include "update.h"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>

#include "../../src/app/project_list.h"
#include "../../src/core/png.h"
#include "logo.h"
#include "settings.h"
#include "vx_lang.h"

#include "lang.h"

namespace fs = std::filesystem;

namespace vxe {

namespace {

#define ACCENT accent32()
constexpr ImU32 CARD = IM_COL32(40, 43, 50, 255), CARD_HOT = IM_COL32(50, 54, 63, 255), DARK = IM_COL32(23, 25, 29, 255), WHITE = IM_COL32(236, 238, 242, 255), GREY = IM_COL32(140, 146, 156, 255);

std::string read(const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }
long long modified(const fs::path& p) {
    std::error_code ec;
    const auto t = fs::last_write_time(p, ec);
    if (ec) return 0;
    return std::chrono::duration_cast<std::chrono::seconds>(t - fs::file_time_type::clock::now() + std::chrono::system_clock::now().time_since_epoch()).count();
}
std::string ago(long long t) {
    const long long s = std::max<long long>(0, (long long)std::time(nullptr) - t);
    auto n = [](long long v, const char* w) { char b[96]; snprintf(b, sizeof b, T(w), v); return std::string(b); };
    return s < 90 ? T("just now") : s < 5400 ? n((s + 30) / 60, "%lld min ago") : s < 129600 ? n((s + 1800) / 3600, "%lld h ago") : s < 172800 ? T("yesterday") : s < 3888000 ? n((s + 43200) / 86400, "%lld days ago") : n(s / 2592000, "%lld months ago");
}
fs::path pictureOf(const fs::path& project) { return project.parent_path() / ".vx" / (utf8(project.stem()) + ".png"); }
/** Text that ends with … when it does not fit. */
void textIn(ImDrawList* d, ImVec2 at, float w, ImU32 c, const std::string& s, float size = 0) {
    ImFont* f = ImGui::GetFont();
    if (size <= 0) size = ImGui::GetFontSize();
    std::string t = s;
    if (f->CalcTextSizeA(size, FLT_MAX, 0, t.c_str()).x > w) {
        while (!t.empty() && f->CalcTextSizeA(size, FLT_MAX, 0, (t + "…").c_str()).x > w) { do t.pop_back(); while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80); if (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0xC0) t.pop_back(); }
        t += "…";
    }
    d->AddText(f, size, at, c, t.c_str());
}
bool orange(const char* t, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec(1, 0.15f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.9f, 0.46f, 0.18f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1));
    const bool b = ImGui::Button(L(t), size);
    ImGui::PopStyleColor(4);
    return b;
}
void grey(const char* t) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", T(t)); ImGui::PopTextWrapPos(); }
void title(const char* t) { ImGui::PushFont(nullptr, 25); ImGui::TextUnformatted(T(t)); ImGui::PopFont(); }
bool contains(const std::string& a, const std::string& b) {
    auto low = [](std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; };
    return low(a).find(low(b)) != std::string::npos;
}

}  // namespace

std::string projectsFolder() {
    std::string p = settings()["projects_folder"].str();
    if (p.empty() && portable()) p = utf8(fs::current_path() / "Projects");
    if (p.empty()) {
        const char* home = getenv("USERPROFILE");
        if (!home) home = getenv("HOME");
        const fs::path base = home ? fs::u8path(home) : fs::current_path();
        std::error_code ec;
        p = utf8((fs::exists(base / "Documents", ec) ? base / "Documents" : base) / "VX Projects");
    }
    return p;
}

Hub::Hub(Shell& s, gpu::Device& d) : shell(s), dev(d) {
    applyTheme(shell.phone);
    if (shell.projects.empty()) shell.projects = projectsFolder();
    loadTemplates();
    shell.title("VX Engine");
}

Hub::~Hub() {
    if (bringing) bringing->now.stop = true;
    dev.wait();
    for (auto& [k, p] : pictures) { if (p.tex) dev.destroy(p.tex); if (p.soft) dev.destroy(p.soft); }
    for (gpu::Texture* t : old) dev.destroy(t);
}

void Hub::between() { for (gpu::Texture* t : old) dev.destroy(t); old.clear(); loads = 0; }

void Hub::remember(const std::string& path) {
    Json list = Json::array();
    Json me = Json::object();
    me.set("path", path);
    me.set("opened", (long long)std::time(nullptr));
    list.push(me);
    for (const Json& j : settings()["projects"].items()) if (j["path"].str() != path && list.size() < 60) list.push(j);
    vxe::remember("projects", list);
}

void Hub::loadTemplates() {
    templates.push_back({"empty3d", "Empty 3D project", "Floor, sun and camera", "Start", "", "", {}, {}, Json()});
    try {
        const Json t = Json::parse(read("examples/templates.json"));
        for (const Json& j : t.items()) {
            Template x{j["id"].str(), j["name"].str(), j["about"].str(), j["kind"].str(), j["file"].str(), j["picture"].str(), {}, {}, j["config"], j["film"].boolean(false)};
            for (const Json& w : j["with"].items()) x.with.push_back(w.str());
            for (const Json& w : j["parts"].items()) x.parts.push_back(w.str());
            if (x.id == "empty3d") templates[0].picture = x.picture; else templates.push_back(x);
        }
    } catch (std::exception&) {}
    if (!shell.phone) templates.push_back({"from_blender", "Blender animation", "Opens a .blend file as a film: models, movement, cameras and lights", "Films", "", "", {}, {}, Json(), true, true});
}

void Hub::fromBlend(const std::string& file) {
    if (templates.empty()) loadTemplates();
    for (size_t i = 0; i < templates.size(); i++) if (templates[i].blend) { page = 1; group = templates[i].kind; pick = (int)i; newOpened = true; blendFile = file; newName = utf8(fs::u8path(file).stem()); }
}

void Hub::scan() {
    scanned = ImGui::GetTime();
    projects.clear();
    std::set<std::string> seen;
    std::vector<project::Listed> found;
    std::error_code ec;
    auto add = [&](const fs::path& p, long long opened) {
        std::string f = utf8(fs::weakly_canonical(p, ec));
        if (f.empty() || seen.count(f) || !fs::is_regular_file(p, ec)) return;
        seen.insert(f);
        Project x;
        x.path = f;
        x.time = std::max(opened, modified(p));
        x.name = utf8(p.stem());
        // the name stands near the beginning of the file: a large project is not read as a whole for it
        std::ifstream in(p, std::ios::binary);
        std::string head(4096, 0);
        in.read(head.data(), (std::streamsize)head.size());
        head.resize((size_t)in.gcount());
        const auto field = [&head](const char* key) {
            const size_t a = head.find(key), b = a == std::string::npos ? a : head.find('"', head.find(':', a)), c = b == std::string::npos ? b : head.find('"', b + 1);
            return c != std::string::npos ? head.substr(b + 1, c - b - 1) : std::string();
        };
        if (const size_t a = head.find("\"name\""); a != std::string::npos) if (const size_t b = head.find('"', head.find(':', a)); b != std::string::npos) if (const size_t c = head.find('"', b + 1); c != std::string::npos && c > b + 1) { try { x.name = Json::parse(head.substr(b, c - b + 1)).str(); } catch (std::exception&) {} }
        x.when = ago(x.time);
        const std::string base = utf8(fs::weakly_canonical(fs::u8path(shell.projects), ec));
        x.ours = !base.empty() && f.rfind(base, 0) == 0;
        projects.push_back(x);
        std::string folder = utf8(fs::u8path(f).parent_path());
        found.push_back({f, folder, x.name, field("\"uid\""), (uint64_t)fs::file_size(p, ec), x.time});
    };
    for (const Json& j : settings()["projects"].items()) add(fs::u8path(j["path"].str()), (long long)j["opened"].num());
    for (fs::recursive_directory_iterator it(fs::u8path(shell.projects), fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = utf8(it->path().filename());
        if (it->is_directory(ec) && (it.depth() > 1 || project::aside(n))) { it.disable_recursion_pending(); continue; }
        if (assets::ext(n) == "vxp") add(it->path(), 0);
    }
    // copies of a project are one card: the newest; the others stand in its menu
    const auto groups = project::projectsOf(found, [this](const project::Listed& a, const project::Listed& b) {
        const std::string key = a.path + "|" + std::to_string(a.time) + "|" + b.path + "|" + std::to_string(b.time);
        const auto known = equal.find(key);
        return known != equal.end() ? known->second : equal[key] = read(fs::u8path(a.path)) == read(fs::u8path(b.path));
    });
    std::vector<Project> list;
    std::map<std::string, int> names;
    for (const std::vector<size_t>& g : groups) {
        list.push_back(projects[g[0]]);
        for (size_t i = 1; i < g.size(); i++) list.back().copies.push_back(projects[g[i]].path);
        names[list.back().name]++;
    }
    // two that share a name are told apart by their folders
    for (Project& p : list) if (names[p.name] > 1) p.when = utf8(fs::u8path(p.path).parent_path().filename()) + " · " + p.when;
    projects.swap(list);
}

gpu::Texture* Hub::picture(const std::string& file) {
    if (file.empty()) return nullptr;
    Picture& p = pictures[file];
    if (p.tried || loads >= 3) return p.tex;
    p.tried = true;
    loads++;
    const std::string s = read(fs::u8path(file));
    if (s.empty()) return nullptr;
    TextureData t;
    std::string err;
    if (!assets::decodeImage(std::vector<uint8_t>(s.begin(), s.end()), t, err)) return nullptr;
    // its smaller versions too: a card is a fourth of it
    std::vector<uint8_t> all = t.rgba, now = t.rgba;
    int w = t.w, h = t.h, mips = 1;
    const auto half = [&] {
        const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
        std::vector<uint8_t> out((size_t)(nw * nh) * 4);
        for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (int c = 0; c < 4; c++) {
            const int x1 = std::min(x * 2 + 1, w - 1), y1 = std::min(y * 2 + 1, h - 1);
            const auto at = [&](int u, int v) { return (int)now[(size_t)(v * w + u) * 4 + (size_t)c]; };
            out[(size_t)(y * nw + x) * 4 + (size_t)c] = (uint8_t)((at(x * 2, y * 2) + at(x1, y * 2) + at(x * 2, y1) + at(x1, y1) + 2) / 4);
        }
        now.swap(out); w = nw; h = nh;
    };
    std::vector<uint8_t> small;
    int sw = 0, sh = 0;
    while (w > 1 || h > 1) {
        half();
        all.insert(all.end(), now.begin(), now.end());
        mips++;
        if (!sw && w <= 130) { small = now; sw = w; sh = h; }
    }
    if (sw > 1 && sh > 1) {
        // and one that is out of focus, for the ground behind the large one
        std::vector<uint8_t> to(small.size());
        for (int turn = 0; turn < 6; turn++) {
            for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) for (int c = 0; c < 4; c++) {
                int sum = 0, n = 0;
                for (int k = -5; k <= 5; k++, n++) { const int u = turn % 2 ? x : std::clamp(x + k, 0, sw - 1), v = turn % 2 ? std::clamp(y + k, 0, sh - 1) : y; sum += small[(size_t)(v * sw + u) * 4 + (size_t)c]; }
                to[(size_t)(y * sw + x) * 4 + (size_t)c] = (uint8_t)(sum / n);
            }
            small.swap(to);
        }
        p.soft = dev.texture({sw, sh, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED, false, "picture of a project, soft"}, small.data());
    }
    return p.tex = dev.texture({t.w, t.h, gpu::Format::RGBA8, mips, 1, gpu::SAMPLED, false, "picture of a project"}, all.data());
}

bool Hub::card(const char* id, const std::string& pic, const std::string& name, const std::string& sub, ImVec2 size, bool menu, bool& wantsMenu, bool& wantsPlay) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::SetNextItemAllowOverlap();
    const bool hit = ImGui::InvisibleButton("card", size);
    const bool hot = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem);
    if (menu && ImGui::IsItemClicked(ImGuiMouseButton_Right)) wantsMenu = true;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float ph = size.x * 9 / 16, r = 9;
    d->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), hot ? CARD_HOT : CARD, r);
    if (gpu::Texture* t = picture(pic)) {
        // the middle of the picture, in the shape of the card
        const float a = (float)t->d.w / (float)t->d.h, u = a > 16.0f / 9 ? 0.5f - 8.0f / 9 / a : 0, v = a < 16.0f / 9 ? 0.5f - a * 9 / 32 : 0;
        d->AddImageRounded((ImTextureID)(intptr_t)t, p, ImVec2(p.x + size.x, p.y + ph), ImVec2(u, v), ImVec2(1 - u, 1 - v), IM_COL32_WHITE, r, ImDrawFlags_RoundCornersTop);
    } else {
        d->AddRectFilled(p, ImVec2(p.x + size.x, p.y + r), IM_COL32(58, 74, 98, 255), r, ImDrawFlags_RoundCornersTop);
        d->AddRectFilledMultiColor(ImVec2(p.x, p.y + r), ImVec2(p.x + size.x, p.y + ph), IM_COL32(58, 74, 98, 255), IM_COL32(46, 58, 80, 255), IM_COL32(33, 36, 43, 255), IM_COL32(33, 36, 43, 255));
        icons::draw("cube", p.x + size.x * 0.5f - 24, p.y + ph * 0.5f - 24, 48, IM_COL32(255, 255, 255, 60));
    }
    if (hot) d->AddRect(p, ImVec2(p.x + size.x, p.y + size.y), ACCENT, r, 0, 1.6f);
    const float side = menu ? 34.0f : 0;
    textIn(d, ImVec2(p.x + 12, p.y + ph + 9), size.x - 24 - side, WHITE, name, 16.5f);
    textIn(d, ImVec2(p.x + 12, p.y + ph + 31), size.x - 24 - side, GREY, sub, 13.5f);
    if (menu) {
        // ⋯ and ▶
        ImGui::SetCursorScreenPos(ImVec2(p.x + size.x - 40, p.y + ph + 8));
        if (ImGui::InvisibleButton("more", ImVec2(36, 38))) wantsMenu = true;
        const ImU32 c = ImGui::IsItemHovered() ? WHITE : GREY;
        for (int i = 0; i < 3; i++) d->AddCircleFilled(ImVec2(p.x + size.x - 22, p.y + ph + 20 + (float)i * 7), 1.9f, c);
        if (hot || shell.phone) {
            const ImVec2 m(p.x + size.x - 27, p.y + ph - 27);
            ImGui::SetCursorScreenPos(ImVec2(m.x - 19, m.y - 19));
            if (ImGui::InvisibleButton("play", ImVec2(38, 38))) wantsPlay = true;
            if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("Play");
            d->AddCircleFilled(m, 17, ImGui::IsItemHovered() || ImGui::IsItemActive() ? ACCENT : IM_COL32(20, 22, 26, 205), 32);
            icons::draw("play", m.x - 9, m.y - 9, 18, WHITE);
        }
        // the card is the last thing again: what comes beside it stands beside the card, not beside its small buttons
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(size);
    }
    ImGui::PopID();
    return hit && !wantsMenu && !wantsPlay;
}

static ImVec2 grid(float w, bool phone, int& columns) {
    const float want = phone ? (w > 700 ? 210.0f : w > 430 ? 200.0f : 158.0f) : 250.0f, gap = 14;
    columns = std::max(1, (int)((w + gap) / (want + gap)));
    const float cw = std::floor((w - gap * (float)(columns - 1)) / (float)columns);
    return ImVec2(std::min(cw, 420.0f), std::floor(std::min(cw, 420.0f) * 9 / 16 + 60));
}

void Hub::projectsPage(float w) {
    if (ImGui::GetTime() - scanned > (shell.phone ? 30 : 4)) scan();             // nobody else puts projects into the folder of a phone app
    title("Projects");
    const float bw = std::max(128.0f, ImGui::CalcTextSize(T("+  New project")).x + 24), y = ImGui::GetItemRectMin().y;
    const float right = ImGui::GetCursorScreenPos().x + w;
    ImGui::SetCursorScreenPos(ImVec2(right - bw, y - 2));
    if (orange("+  New project", ImVec2(bw, 34))) page = 1;
    if (w > 520) {
        ImGui::SetCursorScreenPos(ImVec2(right - bw - 130, y - 2));
        if (ImGui::Button(shell.phone ? L("Import…") : L("Open…"), ImVec2(122, 34))) {
            if (shell.pick) shell.pick();
            else if (const std::string f = openFileDialog("VX project|*.vxp|VX script|*.vx", false, ""); !f.empty()) chosen = f;
        }
    }
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SetNextItemWidth(w > 520 ? 300 : w - (shell.phone ? 92 : 0));
    ImGui::InputTextWithHint("##search", "Search…", &search);
    if (w <= 520 && shell.pick) { ImGui::SameLine(); if (ImGui::Button("Import", ImVec2(-1, 0))) shell.pick(); }
    ImGui::Dummy(ImVec2(0, 4));
    if (projects.empty()) {
        ImGui::Dummy(ImVec2(0, 30));
        ImGui::TextUnformatted("No projects");
        grey("Start with a template: a complete sample game that can be modified.");
        ImGui::Dummy(ImVec2(0, 6));
        if (orange("Browse templates", ImVec2(180, 36))) page = 1;
        return;
    }
    int columns, n = 0;
    const ImVec2 size = grid(w, shell.phone, columns);
    if (!shell.phone && search.empty() && w > 640) {
        // the last one, large: to go on where it ended
        const Project& p = projects.front();
        ImDrawList* d = ImGui::GetWindowDrawList();
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + 250);
        d->AddRectFilled(a, b, CARD, 12);
        const std::string shot = utf8(pictureOf(fs::u8path(p.path)));
        gpu::Texture* sharp = picture(shot);
        if (gpu::Texture* t = pictures[shot].soft) {
            const float have = (float)t->d.w / (float)t->d.h, want = w / 250, v = have < want ? (1 - have / want) * 0.5f : 0;
            d->AddImageRounded((ImTextureID)(intptr_t)t, a, b, ImVec2(0, v), ImVec2(1, 1 - v), IM_COL32(150, 150, 150, 255), 12);
        }
        const ImU32 dark = IM_COL32(14, 15, 18, 215), none = IM_COL32(14, 15, 18, 40);
        d->AddRectFilled(a, ImVec2(a.x + 12, b.y), dark, 12, ImDrawFlags_RoundCornersLeft);
        d->AddRectFilledMultiColor(ImVec2(a.x + 12, a.y), ImVec2(b.x - 12, b.y), dark, none, none, dark);
        d->AddRectFilled(ImVec2(b.x - 12, a.y), b, none, 12, ImDrawFlags_RoundCornersRight);
        if (sharp && w > 760) {
            // the picture itself, whole and sharp
            const float ph = 206, pw = ph * (float)sharp->d.w / (float)sharp->d.h;
            const ImVec2 q(b.x - 22 - pw, a.y + 22), r(b.x - 22, a.y + 22 + ph);
            for (int i = 1; i < 7; i++) d->AddRectFilled(ImVec2(q.x - (float)i * 2, q.y - (float)i * 2 + 4), ImVec2(r.x + (float)i * 2, r.y + (float)i * 2 + 4), IM_COL32(0, 0, 0, 16), 10 + (float)i * 2);
            d->AddImageRounded((ImTextureID)(intptr_t)sharp, q, r, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 9);
            d->AddRect(q, r, IM_COL32(255, 255, 255, 46), 9);
        }
        d->AddRect(a, b, IM_COL32(255, 255, 255, 22), 12);
        const float x = a.x + 30;
        textIn(d, ImVec2(x, a.y + 34), w * 0.5f, ACCENT, T("Recent projects"), 15);
        textIn(d, ImVec2(x, a.y + 58), w * 0.55f, WHITE, p.name, 36);
        textIn(d, ImVec2(x, a.y + 106), w * 0.5f, IM_COL32(186, 192, 202, 255), p.when, 15);
        textIn(d, ImVec2(x, a.y + 128), w * 0.45f, GREY, p.path, 13);
        ImGui::SetCursorScreenPos(ImVec2(x, b.y - 72));
        if (orange("Open", ImVec2(150, 42))) chosen = p.path;
        ImGui::SameLine(0, 10);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 0.12f)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.22f));
        if (ImGui::Button("Play", ImVec2(110, 42))) { chosen = p.path; playIt = true; }
        ImGui::PopStyleColor(2);
        ImGui::SetCursorScreenPos(a);
        ImGui::Dummy(ImVec2(w, 250));
        ImGui::Dummy(ImVec2(0, 8));
        if (projects.size() < 4) {
            // room for something new
            const auto head = [](const char* t) { ImGui::PushFont(nullptr, 18); ImGui::TextUnformatted(t); ImGui::PopFont(); ImGui::Dummy(ImVec2(0, 2)); };
            head(T("Create a project"));
            int k = 0;
            for (const char* id : {"empty3d", "island", "first_film", "racing", "courtyard"}) for (size_t i = 0; i < templates.size(); i++) if (templates[i].id == id && k < columns) {
                const Template& t = templates[i];
                if (k++) ImGui::SameLine(0, 14);
                bool x1 = false, x2 = false;
                ImGui::PushID("new");
                if (card(t.id.c_str(), "examples/" + t.picture, T(t.name.c_str()), T(t.about.c_str()), size, false, x1, x2)) { page = 1; group = t.kind; pick = (int)i; newName = T(t.id == "empty3d" ? "My game" : t.name.c_str()); newOpened = true; }
                ImGui::PopID();
            }
            ImGui::Dummy(ImVec2(0, 8));
            head(T("All projects"));
        }
    }
    for (const Project& p : projects) {
        if (!search.empty() && !contains(p.name, search) && !contains(p.path, search)) continue;
        if (n++ % columns) ImGui::SameLine(0, 14);
        bool menu = false, start = false;
        const std::string sub = p.when;
        if (card(p.path.c_str(), utf8(pictureOf(fs::u8path(p.path))), p.name, sub, size, true, menu, start)) chosen = p.path;
        if (start) { chosen = p.path; playIt = true; }
        if (menu) { menuFor = p.path; ImGui::OpenPopup("project"); }
        if (n % columns == 0) ImGui::Dummy(ImVec2(0, 4));
    }
    if (ImGui::BeginPopup("project")) {
        const auto it = std::find_if(projects.begin(), projects.end(), [&](const Project& p) { return p.path == menuFor; });
        if (it == projects.end()) ImGui::CloseCurrentPopup();
        else {
            const Project p = *it;
            ImGui::TextDisabled("%s", p.name.c_str());
            ImGui::Separator();
            if (ImGui::MenuItem("Open")) chosen = p.path;
            if (ImGui::MenuItem("Play")) { chosen = p.path; playIt = true; }
            if (ImGui::MenuItem("Rename…")) { renamed = p.name; askRename = true; }
            if (ImGui::MenuItem("Duplicate project")) {
                std::error_code ec;
                const fs::path from = fs::u8path(p.path).parent_path();
                fs::path to;
                for (int i = 2; i < 100; i++) { to = from.parent_path() / fs::u8path(utf8(from.filename()) + " " + std::to_string(i)); if (!fs::exists(to, ec)) break; }
                if (p.ours && from != fs::u8path(shell.projects)) fs::copy(from, to, fs::copy_options::recursive, ec);
                else { to = fs::u8path(shell.projects) / fs::u8path(p.name + " copy"); fs::create_directories(to, ec); fs::copy_file(fs::u8path(p.path), to / fs::u8path(p.path).filename(), ec); }
                const fs::path f = to / fs::u8path(p.path).filename();
                Json j; std::string err;
                if (project::load(utf8(f), j, err)) { j.set("name", p.name + " (copy)"); j = project::withId(j); project::save(utf8(f), j, err); tell(T("Project duplicated")); } else tell(ec ? ec.message() : err);
                scanned = -100;
            }
            if (!p.copies.empty() && ImGui::BeginMenu("Other copies")) {
                for (const std::string& c : p.copies) if (ImGui::MenuItem(c.c_str())) chosen = c;
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Remove from the list", nullptr, false, !p.ours)) {
                Json list = Json::array();
                for (const Json& j : settings()["projects"].items()) if (j["path"].str() != p.path) list.push(j);
                vxe::remember("projects", list);
                scanned = -100;
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.45f, 0.4f, 1));
            if (ImGui::MenuItem("Delete…", nullptr, false, p.ours)) askDelete = true;
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::PushTextWrapPos(320);
            ImGui::TextDisabled("%s", shell.phone ? (T("Modified ") + p.when).c_str() : p.path.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::EndPopup();
    }
}

/** What can be made: tiles on the left, what to begin with in the middle, everything about it on the right. On a phone one list. */
void Hub::newPage(float w) {
    title("New project");
    const auto nameOf = [](const Template& t) { return std::string(T(t.id == "empty_film" ? "My film" : t.id == "empty3d" || t.id == "empty2d" ? "My game" : t.name.c_str())); };
    const auto pictureOf = [](const Template& t) { return t.picture.empty() ? std::string() : "examples/" + t.picture; };
    int columns, n = 0;
    if (shell.phone) {
        grey("Select a template. Each template is a complete game with editable scripts.");
        ImGui::Dummy(ImVec2(0, 4));
        const ImVec2 size = grid(w, true, columns);
        std::string last;
        for (size_t i = 0; i < templates.size(); i++) {
            const Template& t = templates[i];
            if (t.film) continue;
            if (t.kind != last) { last = t.kind; n = 0; ImGui::Dummy(ImVec2(0, 4)); ImGui::PushFont(nullptr, 18); ImGui::TextUnformatted(T(t.kind.c_str())); ImGui::PopFont(); }
            if (n++ % columns) ImGui::SameLine(0, 14);
            bool a = false, b = false;
            if (card(t.id.c_str(), pictureOf(t), T(t.name.c_str()), T(t.about.c_str()), size, false, a, b)) { pick = (int)i; newName = nameOf(t); askNew = true; }
        }
        return;
    }
    struct Group { const char *kind, *name, *about, *show; };
    const Group groups[] = {
        {"Start", T("Blank project"), T("Start without a template"), "empty3d"},
        {"Games", T("3D games"), T("Vehicles, characters, shooters"), "racing"},
        {"2D games", T("2D games"), T("Platforms, puzzles, rhythm"), "platformer"},
        {"Worlds", T("Worlds"), T("Islands, water, light"), "courtyard"},
        {"Films", T("Film or animation"), T("Cameras, timeline, video export"), "first_film"},
    };
    const auto choose = [&](int i) { pick = i; newName = nameOf(templates[(size_t)i]); };
    const auto firstOf = [&](const std::string& kind) { for (size_t i = 0; i < templates.size(); i++) if (templates[i].kind == kind) return (int)i; return 0; };
    if (newName.empty() && !newOpened) choose(firstOf(group));
    newOpened = true;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 top = ImGui::GetCursorScreenPos();
    const float left = 236, right = w > 900 ? 320.0f : 270.0f, gap = 18, mid = std::max(180.0f, w - left - right - gap * 2);

    // ---- what it will be
    float y = top.y;
    for (const Group& g : groups) {
        const ImVec2 a(top.x, y), b(top.x + left, y + 84);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton(g.kind, ImVec2(left, 84)) && group != g.kind) { group = g.kind; choose(firstOf(group)); }
        const bool on = group == g.kind, hot = ImGui::IsItemHovered();
        d->AddRectFilled(a, b, CARD, 8);
        std::string pic;
        for (const Template& t : templates) if (t.id == g.show) pic = pictureOf(t);
        if (gpu::Texture* t = picture(pic)) d->AddImageRounded((ImTextureID)(intptr_t)t, a, b, ImVec2(0, 0.18f), ImVec2(1, 0.82f), on ? IM_COL32_WHITE : hot ? IM_COL32(215, 215, 215, 255) : IM_COL32(135, 135, 135, 255), 8);
        d->AddRectFilledMultiColor(ImVec2(a.x + 2, y + 24), ImVec2(b.x - 2, b.y - 2), 0, 0, IM_COL32(0, 0, 0, 225), IM_COL32(0, 0, 0, 225));
        d->AddRect(a, b, on ? ACCENT : hot ? IM_COL32(150, 154, 162, 255) : IM_COL32(52, 56, 64, 255), 8, 0, on ? 2.4f : 1.0f);
        textIn(d, ImVec2(a.x + 12, b.y - 43), left - 24, on ? ACCENT : WHITE, g.name, 17.5f);
        textIn(d, ImVec2(a.x + 12, b.y - 22), left - 24, IM_COL32(205, 208, 214, 255), g.about, 13);
        y += 94;
    }

    // ---- what to begin with
    ImGui::SetCursorScreenPos(ImVec2(top.x + left + gap, top.y));
    ImGui::BeginGroup();
    columns = std::max(1, (int)((mid + 14) / (210 + 14)));
    const float cw = std::min(300.0f, std::floor((mid - 14 * (float)(columns - 1)) / (float)columns));
    const ImVec2 size(cw, std::floor(cw * 9 / 16 + 60));
    for (size_t i = 0; i < templates.size(); i++) {
        const Template& t = templates[i];
        if (t.kind != group) continue;
        if (n++ % columns) ImGui::SameLine(0, 14);
        bool a = false, b = false;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (card(t.id.c_str(), pictureOf(t), T(t.name.c_str()), T(t.about.c_str()), size, false, a, b)) choose((int)i);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { choose((int)i); create(t, newName); }
        if (pick == (int)i) d->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), ACCENT, 9, 0, 2.4f);
    }
    ImGui::EndGroup();

    // ---- everything about it
    const Template& t = templates[(size_t)std::clamp(pick, 0, (int)templates.size() - 1)];
    const float x = top.x + left + mid + gap * 2, ph = right * 9 / 16;
    if (gpu::Texture* p = picture(pictureOf(t))) d->AddImageRounded((ImTextureID)(intptr_t)p, ImVec2(x, top.y), ImVec2(x + right, top.y + ph), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 9);
    else d->AddRectFilled(ImVec2(x, top.y), ImVec2(x + right, top.y + ph), CARD, 9);
    ImGui::SetCursorScreenPos(ImVec2(x, top.y + ph + 14));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + right);
    ImGui::PushFont(nullptr, 20); ImGui::TextUnformatted(T(t.name.c_str())); ImGui::PopFont();
    ImGui::TextUnformatted(T(t.about.c_str()));
    ImGui::Dummy(ImVec2(0, 2));
    ImGui::TextDisabled("%s", t.film ? T("Opens in the Film section. The project type can be changed at any time at the top of the editor.") : T("All scenes, scripts and models can be edited."));
    ImGui::Dummy(ImVec2(0, 8));
    if (t.blend) {
        if (ImGui::Button("Choose a .blend file…", ImVec2(right, 34))) if (const std::string f = openFileDialog("Blender|*.blend", false, ""); !f.empty()) fromBlend(f);
        if (!blendFile.empty()) ImGui::TextUnformatted(utf8(fs::u8path(blendFile).filename()).c_str());
        ImGui::Dummy(ImVec2(0, 8));
    }
    ImGui::TextUnformatted("Project name");
    ImGui::SetNextItemWidth(right);
    const bool enter = ImGui::InputText("##newname", &newName, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::TextDisabled("Location: %s", shell.projects.c_str());
    if (messageTime > 0) ImGui::TextColored(ImVec4(1, 0.5f, 0.42f, 1), "%s", message.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::BeginDisabled(t.blend && blendFile.empty());
    if ((orange("Create", ImVec2(right, 42)) || enter) && !newName.empty() && !(t.blend && blendFile.empty())) create(t, newName);
    ImGui::EndDisabled();
    ImGui::EndGroup();
}

void Hub::create(const Template& t, const std::string& name) {
    std::error_code ec;
    if (!t.blend) blendFile.clear();
    else if (blendFile.empty()) { group = t.kind; return; }     // the file first
    if (!assets::safeName(name) || name.find_first_of("<>:\"/\\|?*") != std::string::npos) { tell(T("The name contains a character that is not allowed in folder names")); return; }
    const fs::path dir = fs::u8path(shell.projects) / fs::u8path(name), file = dir / fs::u8path(name + ".vxp");
    if (fs::exists(dir, ec)) { tell(T("A project with this name already exists")); return; }
    fs::create_directories(dir, ec);
    if (ec) { tell(T("The folder could not be created: ") + ec.message()); return; }
    Json p;
    std::string err;
    if (!t.parts.empty()) {
        // a game made of common parts and its own settings
        std::string code = "import json\nCONFIG = json.loads(\"\"\"" + t.config.dump() + "\"\"\")\n";
        for (const std::string& f : t.parts) code += read(fs::u8path("examples/" + f)) + "\n";
        p = project::create(name);
        project::scene(p).ref("entities") = Json::array();
        p.ref("scripts").set("main.vx", code);
    } else if (t.file.empty()) p = project::create(name);              // nothing but a floor
    else if (!project::load("examples/" + t.file, p, err)) { tell(err); return; }
    if (t.blend) project::scene(p).ref("entities") = Json::array();      // the file brings everything
    p.set("name", name);
    p = project::withId(p);
    project::setKind(p, t.film ? "film" : "game");
    for (const std::string& w : t.with) {
        const fs::path from = fs::u8path("examples/" + w), to = dir / (fs::is_directory(from, ec) ? fs::u8path(w) : from.filename());
        fs::create_directories(to.parent_path(), ec);
        fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) { tell(T("Copying ") + w + ": " + ec.message()); return; }
    }
    if (!t.picture.empty()) {
        // its picture until the editor makes one
        TextureData x;
        const std::string s = read(fs::u8path("examples/" + t.picture));
        fs::create_directories(dir / ".vx", ec);
        if (assets::decodeImage(std::vector<uint8_t>(s.begin(), s.end()), x, err)) writePng(utf8(pictureOf(file)), x.w, x.h, x.rgba.data(), false);
    }
    if (!project::save(utf8(file), p, err)) { tell(err); return; }
    const std::vector<std::string> used = shelf::usedBy(p);
    if (used.empty()) { chosen = utf8(file); return; }
    bringing = std::make_unique<Bringing>();
    bringing->file = utf8(file);
    bringing->work = std::async(std::launch::async, [b = bringing.get(), used, to = utf8(dir)] { return shelf::bring(used, to, b->now); });
}

/** A project of its own for a lesson, then the editor with the lesson over it. */
void Hub::beginLesson(int n) {
    loadTemplates();
    for (const Template& t : templates) if (t.id == (n ? "courtyard" : "empty3d")) {
        std::error_code ec;
        const std::string base = T(n ? "My first film" : "My first game");
        std::string name = base;
        for (int i = 2; fs::exists(fs::u8path(shell.projects) / fs::u8path(name), ec); i++) name = base + " " + std::to_string(i);
        create(t, name);
        if (!chosen.empty()) wantsLesson = n;
        return;
    }
}

void Hub::learnPage(float w) {
    title("Learn");
    {
        grey("Interactive tutorials guide you through each step and detect when it is completed.");
        ImGui::Dummy(ImVec2(0, 4));
        int columns = 0;
        const ImVec2 size = grid(w, shell.phone, columns);
        bool no = false;
        if (card("lesson0", "examples/pictures/empty3d.jpg", T("Your first game"), T("10 steps: cube, physics, script"), size, false, no, no)) beginLesson(0);
        if (!shell.phone) ImGui::SameLine(0, 14);
        if (!shell.phone && card("lesson1", "examples/pictures/courtyard.jpg", T("Your first film"), T("6 steps: camera, keyframes, video"), size, false, no, no)) beginLesson(1);
        ImGui::Dummy(ImVec2(0, 14));
    }
    grey("All functions available to scripts. The same list is available in the code editor (Ctrl+Space).");
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SetNextItemWidth(std::min(w, 340.0f));
    ImGui::InputTextWithHint("##find", "Search functions…", &find);
    ImGui::Dummy(ImVec2(0, 4));
    auto list = [&](const char* name, const std::vector<vxlang::Item>& items) {
        bool any = false;
        for (const auto& i : items) any |= *i.sig && (find.empty() || contains(i.name, find) || contains(i.sig, find));
        if (!any) return;
        if (!ImGui::CollapsingHeader(L(name), ImGuiTreeNodeFlags_DefaultOpen)) return;
        for (const auto& i : items) {
            if (!*i.sig || (!find.empty() && !contains(i.name, find) && !contains(i.sig, find))) continue;
            ImGui::TextColored(accentVec(1, 0.15f), "%s", i.name);
            ImGui::SameLine(w > 520 ? 190.0f : 130.0f);
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(i.sig);
            ImGui::PopTextWrapPos();
        }
    };
    list("Game flow", vxlang::globals());
    list("Objects and behaviours", vxlang::members());
    list("math", vxlang::mathItems());
    list("random", vxlang::randomItems());
}

void Hub::settingsPage(float w) {
    title("Settings");
    ImGui::Dummy(ImVec2(0, 4));
    const std::string before = shell.projects;
    prefs.draw(shell, dev, w, false);
    if (shell.projects != before) scanned = -100;
    if (!prefs.api.empty()) otherApi.swap(prefs.api);
}

void Hub::popups() {
    const ImVec2 mid = ImGui::GetMainViewport()->GetCenter();
    const float mw = std::min(420.0f, ImGui::GetMainViewport()->Size.x - 30);
    auto begin = [&](const char* n) { ImGui::SetNextWindowPos(ImVec2(mid.x, std::max(20.0f, mid.y - (shell.wantsText ? shell.edge[3] * 0.5f : 0))), ImGuiCond_Always, ImVec2(0.5f, 0.5f)); ImGui::SetNextWindowSize(ImVec2(mw, 0)); return ImGui::BeginPopupModal(n, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar); };
    libraryQuestion(shell);
    if (askNew) { ImGui::OpenPopup("new"); askNew = false; }
    if (askRename) { ImGui::OpenPopup("rename"); askRename = false; }
    if (askDelete) { ImGui::OpenPopup("delete"); askDelete = false; }
    const float half = (mw - ImGui::GetStyle().WindowPadding.x * 2 - 8) / 2;
    if (begin("new")) {
        const Template& t = templates[(size_t)pick];
        ImGui::PushFont(nullptr, 20); ImGui::TextUnformatted(T(t.name.c_str())); ImGui::PopFont();
        ImGui::TextDisabled("%s", T(t.about.c_str()));
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::TextUnformatted("Project name");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::IsWindowAppearing() && !shell.phone) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputText("##name", &newName, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (!shell.phone) ImGui::TextDisabled("Location: %s", shell.projects.c_str());
        if (messageTime > 0) ImGui::TextColored(ImVec4(1, 0.5f, 0.42f, 1), "%s", message.c_str());
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button("Cancel", ImVec2(half, 38))) ImGui::CloseCurrentPopup();
        ImGui::SameLine(0, 8);
        if ((orange("Create", ImVec2(half, 38)) || enter) && !newName.empty()) { create(t, newName); if (!chosen.empty() || bringing) ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (bringing && !ImGui::IsPopupOpen("bring")) ImGui::OpenPopup("bring");
    if (begin("bring")) {
        if (!bringing) ImGui::CloseCurrentPopup();
        else {
            Bringing& b = *bringing;
            if (b.work.valid() && b.work.wait_for(std::chrono::seconds(0)) == std::future_status::ready) b.error = b.work.get();
            const bool over = !b.work.valid(), stopped = b.now.stop && b.error.empty();
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted("Models and materials for this project are being fetched from the library.");
            ImGui::TextDisabled("%s", T("They stay in the library of the engine: the next project has them at once."));
            if (!b.error.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.42f, 1), "%s", b.error.c_str());
            ImGui::PopTextWrapPos();
            char t[64];
            snprintf(t, sizeof t, "%.0f / %.0f MB", (double)b.now.got / 1e6, (double)b.now.of / 1e6);
            ImGui::ProgressBar(b.now.of ? std::clamp((float)((double)b.now.got / (double)b.now.of), 0.0f, 1.0f) : 0.0f, ImVec2(-1, 22), t);
            ImGui::Dummy(ImVec2(0, 4));
            if (over && b.error.empty() && !stopped) { chosen = b.file; bringing.reset(); ImGui::CloseCurrentPopup(); }
            else if (over && stopped) {
                // it was not wanted after all: what was begun goes away again
                std::error_code ec;
                fs::remove_all(fs::u8path(b.file).parent_path(), ec);
                scanned = -100;
                bringing.reset();
                ImGui::CloseCurrentPopup();
            } else if (over) {
                if (ImGui::Button("Open anyway", ImVec2(half, 38))) { chosen = b.file; bringing.reset(); ImGui::CloseCurrentPopup(); }
                ImGui::SameLine(0, 8);
                if (orange("Try again", ImVec2(half, 38))) {
                    const std::string file = b.file;
                    Json p;
                    std::string err;
                    bringing = std::make_unique<Bringing>();
                    bringing->file = file;
                    if (project::load(file, p, err)) bringing->work = std::async(std::launch::async, [n = bringing.get(), used = shelf::usedBy(p), to = utf8(fs::u8path(file).parent_path())] { return shelf::bring(used, to, n->now); });
                }
            } else if (ImGui::Button("Cancel", ImVec2(half, 38))) b.now.stop = true;
        }
        ImGui::EndPopup();
    }
    if (begin("rename")) {
        ImGui::TextUnformatted("New name");
        ImGui::SetNextItemWidth(-1);
        const bool enter = ImGui::InputText("##r", &renamed, ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::Button("Cancel", ImVec2(half, 38))) ImGui::CloseCurrentPopup();
        ImGui::SameLine(0, 8);
        if ((orange("Rename", ImVec2(half, 38)) || enter) && !renamed.empty()) {
            Json j; std::string err;
            if (project::load(menuFor, j, err)) { j.set("name", renamed); project::save(menuFor, j, err); }
            if (!err.empty()) tell(err);
            scanned = -100;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (begin("delete")) {
        const fs::path dir = fs::u8path(menuFor).parent_path();
        std::error_code ec;
        const bool alone = !fs::equivalent(dir, fs::u8path(shell.projects), ec);
        ImGui::PushTextWrapPos(0);
        ImGui::Text("Delete \"%s\"?", utf8(fs::u8path(menuFor).stem()).c_str());
        ImGui::TextDisabled(alone ? T("The project folder and all its contents will be permanently deleted.") : T("The project file will be permanently deleted."));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button("Keep project", ImVec2(half, 38))) ImGui::CloseCurrentPopup();
        ImGui::SameLine(0, 8);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.2f, 0.17f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.27f, 0.22f, 1));
        if (ImGui::Button("Delete", ImVec2(half, 38))) {
            if (alone) fs::remove_all(dir, ec); else fs::remove(fs::u8path(menuFor), ec);
            tell(ec ? ec.message() : T("Deleted"));
            scanned = -100;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::EndPopup();
    }
}

/** The sign comes together over the page while the program starts. */
static void opening(float dt) {
    static float t = 0;
    constexpr float LONG = 1.25f;
    if (t >= LONG || !settings()["opening"].boolean(true)) return;
    t += std::min(dt, 0.05f);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const float out = 1 - std::clamp((t - 0.95f) / 0.3f, 0.0f, 1.0f), size = std::min({220.0f, vp->Size.x * 0.4f, vp->Size.y * 0.4f}) * (1 + (1 - out) * 0.12f);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(16, 18, 22, (int)(255 * out)));
    drawLogo(d, vp->Pos.x + (vp->Size.x - size) / 2, vp->Pos.y + (vp->Size.y - size) / 2, size, t, out);
}

void Hub::frame(float dt) {
    opening(dt);
    if (messageTime > 0) messageTime -= dt;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 at(vp->Pos.x + shell.edge[0], vp->Pos.y + shell.edge[1]), size(vp->Size.x - shell.edge[0] - shell.edge[2], vp->Size.y - shell.edge[1] - (shell.wantsText ? 0 : shell.edge[3]));
    const bool wide = size.x > 640;
    const ImGuiWindowFlags bare = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    bg->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(31, 34, 39, 255));
    const char* names[] = {"Projects", "New", "Learn", "Settings"};
    const char* marks[] = {"folder", "plus", "script", "sliders"};
    const bool low = size.y < 460;
    const float rail = low ? 150.0f : 200.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    if (wide) {
        bg->AddRectFilled(vp->Pos, ImVec2(at.x + rail, vp->Pos.y + vp->Size.y), DARK);
        ImGui::SetNextWindowPos(at);
        ImGui::SetNextWindowSize(ImVec2(rail, size.y));
        ImGui::Begin("##rail", nullptr, bare | ImGuiWindowFlags_NoBackground);
        ImDrawList* d = ImGui::GetWindowDrawList();
        drawLogo(d, at.x + 13, at.y + 13, 38);
        d->AddText(ImGui::GetFont(), 19, ImVec2(at.x + 56, at.y + 15), WHITE, "VX Engine");
        d->AddText(ImGui::GetFont(), 12.5f, ImVec2(at.x + 56, at.y + 36), GREY, VXE_VERSION);
        for (int i = 0; i < 4; i++) {
            const ImVec2 p(at.x + 10, at.y + (low ? 66.0f : 80.0f) + (float)i * 46);
            ImGui::SetCursorScreenPos(p);
            if (ImGui::InvisibleButton(names[i], ImVec2(rail - 20, 41))) page = i;
            const bool hot = ImGui::IsItemHovered();
            if (page == i || hot) d->AddRectFilled(p, ImVec2(p.x + rail - 20, p.y + 41), page == i ? accent32(34) : IM_COL32(255, 255, 255, 14), 7);
            icons::draw(marks[i], p.x + 12, p.y + 11, 19, page == i ? ACCENT : GREY);
            d->AddText(ImVec2(p.x + 42, p.y + 12), page == i ? WHITE : IM_COL32(190, 196, 206, 255), T(names[i]));
        }
        if (!low) textIn(d, ImVec2(at.x + 16, at.y + size.y - 30), rail - 26, GREY, dev.caps().device, 12.5f);
        // the licence of DLSS wants the marks of NVIDIA where the program begins
        if (!low && dev.can(gpu::Upscaler::DLSS)) {
            textIn(d, ImVec2(at.x + 16, at.y + size.y - 50), rail - 26, GREY, T("With NVIDIA DLSS"), 12.5f);
        }
        ImGui::End();
    } else {
        const float bar = 60;
        const ImVec2 b(at.x, at.y + size.y - bar);
        bg->AddRectFilled(ImVec2(vp->Pos.x, b.y), ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), DARK);
        ImGui::SetNextWindowPos(b);
        ImGui::SetNextWindowSize(ImVec2(size.x, bar));
        ImGui::Begin("##bar", nullptr, bare | ImGuiWindowFlags_NoBackground);
        ImDrawList* d = ImGui::GetWindowDrawList();
        for (int i = 0; i < 4; i++) {
            const float cw = size.x / 4, x = b.x + cw * (float)i;
            ImGui::SetCursorScreenPos(ImVec2(x, b.y));
            if (ImGui::InvisibleButton(names[i], ImVec2(cw, bar))) page = i;
            const ImU32 c = page == i ? ACCENT : GREY;
            icons::draw(marks[i], x + cw * 0.5f - 11, b.y + 9, 22, c);
            const float tw = ImGui::GetFont()->CalcTextSizeA(13, FLT_MAX, 0, T(names[i])).x;
            d->AddText(ImGui::GetFont(), 13, ImVec2(x + (cw - tw) * 0.5f, b.y + 37), c, T(names[i]));
        }
        ImGui::End();
        size.y -= bar;
    }
    ImGui::PopStyleVar();
    const float left = wide ? rail : 0, pad = wide && !low ? 28.0f : 14.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, wide && !low ? 24.0f : 14.0f));
    ImGui::SetNextWindowPos(ImVec2(at.x + left, at.y));
    ImGui::SetNextWindowSize(ImVec2(size.x - left, size.y));
    ImGui::Begin("##page", nullptr, (bare & ~ImGuiWindowFlags_NoScrollbar) | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    fingerScroll();
    if (static int before = 0; before != page) { before = page; ImGui::SetScrollY(0); }
    const float w = ImGui::GetContentRegionAvail().x;
    if (page == 0) projectsPage(w); else if (page == 1) newPage(w); else if (page == 2) learnPage(w); else settingsPage(w);
    ImGui::Dummy(ImVec2(0, 12));
    ImGui::End();
    popups();
    if (messageTime > 0) {
        ImDrawList* d = ImGui::GetForegroundDrawList();
        const ImVec2 t = ImGui::CalcTextSize(message.c_str(), nullptr, false, size.x * 0.8f), p(at.x + (size.x - t.x) * 0.5f, at.y + size.y - t.y - 26);
        d->AddRectFilled(ImVec2(p.x - 14, p.y - 9), ImVec2(p.x + t.x + 14, p.y + t.y + 9), IM_COL32(18, 20, 24, 240), 9);
        d->AddText(nullptr, 0, p, WHITE, message.c_str(), nullptr, size.x * 0.8f);
    }
    shell.wantsText = ImGui::GetIO().WantTextInput;
}

std::string Hub::take(bool& play) { std::string c; c.swap(chosen); play = playIt; playIt = false; return c; }

bool Hub::back() {
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) { ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); return true; }
    if (page) { page = 0; return true; }
    return false;
}

std::string hadBefore(const std::string& projects, const std::string& file) {
    std::error_code ec;
    const fs::path in = fs::u8path(file), name = in.filename();
    const auto size = fs::file_size(in, ec);
    if (ec) return "";
    std::string all;
    for (const auto& d : fs::directory_iterator(fs::u8path(projects), ec)) {
        std::error_code no;
        const fs::path there = d.path() / name;
        if (!fs::is_regular_file(there, no) || fs::file_size(there, no) != size || no) continue;
        if (all.empty()) all = read(in);
        if (read(there) == all) return utf8(there);
    }
    return "";
}

void Hub::receive(const std::string& file) {
    std::error_code ec;
    if (isKeyFile(file)) { takeKeyFile(file, false); prefs.open(SettingsPage::Signing); page = 3; return; }
    if (assets::ext(file) != "vxp") { tell(T("This is not a project file (.vxp). Open a project before importing files.")); return; }
    const std::string stem = utf8(fs::u8path(file).stem());
    fs::path dir = fs::u8path(shell.projects) / fs::u8path(stem);
    if (const std::string there = hadBefore(shell.projects, file); !there.empty()) { fs::remove(fs::u8path(file), ec); chosen = there; return; }
    for (int i = 2; fs::exists(dir, ec); i++) dir = fs::u8path(shell.projects) / fs::u8path(stem + " " + std::to_string(i));
    fs::create_directories(dir, ec);
    const fs::path to = dir / fs::u8path(file).filename();
    fs::copy_file(fs::u8path(file), to, ec);
    fs::remove(fs::u8path(file), ec);
    chosen = utf8(to);
}

// ---------------------------------------------------------------------------------------------- the program around both

namespace {
std::filesystem::path known(const gpu::Device& d, const char* what) { return userFolder() / ("shaders_" + std::string(d.api() == gpu::Api::Vulkan ? "vulkan" : d.api() == gpu::Api::D3D12 ? "d3d12" : "d3d11") + what); }
}
Studio::Studio(Shell& s, gpu::Device& d, const std::string& path) : shell(s), dev(d) {
    // the shaders that were needed the last time, or those that a first scene needs: the driver begins with them at once
    std::stringstream list;
    if (std::ifstream f(known(d, ".txt")); f) list << f.rdbuf(); else list << gpu::FIRST_PIPELINES;
    shell.warm = std::make_shared<gpu::Warmer>(d, list.str(), true);
    if (path.empty()) hub = std::make_unique<Hub>(shell, dev);
    else { editor = std::make_unique<Editor>(shell, dev, path); Hub::remember(path); }
}
Studio::~Studio() {
    shell.warm.reset();
    keepShaders();
}
/** What the graphics card had to do is remembered, so that it is done before it is needed the next time. */
void Studio::keepShaders() {
    if (shell.warm && !shell.warm->over()) return;
    const std::string now = dev.pipelineList();
    if (now == kept) return;
    kept = now;
    std::set<std::string> lines;
    const auto add = [&](std::istream& in) { for (std::string l; std::getline(in, l) && lines.size() < 600;) if (!l.empty()) lines.insert(l); };
    std::stringstream a(now);
    add(a);
    { std::ifstream f(known(dev, ".txt")); if (f) add(f); }
    const auto write = [](const std::filesystem::path& to, const char* d, size_t n) {
        std::error_code ec;
        std::filesystem::path part = to;
        part += ".new";
        { std::ofstream f(part, std::ios::binary); if (!f.write(d, (std::streamsize)n)) return; }
        std::filesystem::rename(part, to, ec);
    };
    std::string all;
    for (const std::string& l : lines) all += l + "\n";
    write(known(dev, ".txt"), all.data(), all.size());
    const std::vector<uint8_t> made = dev.compiled();
    if (!made.empty()) write(known(dev, ".bin"), (const char*)made.data(), made.size());
}

void Studio::frame(float dt) {
    if (!rested) fps += (1 / std::max(dt, 1e-4f) - fps) * 0.05f;
    if (shell.fingers || ImGui::IsAnyMouseDown() || ImGui::GetIO().WantTextInput) touchedAt = ImGui::GetTime();
    if ((keptAge += dt) > 45) { keptAge = 0; keepShaders(); }
    if (editor) editor->frame(dt); else hub->frame(dt);
    Updater& up = Updater::get();
    up.frame();
    if (up.wantsQuit && !leaving) { leaving = true; close(); }           // asks about what is not saved
    rested = rest() > 0;
}

float Studio::rest() const {
    if (editor) return editor->rest();
    return shell.phone && !shell.fingers && ImGui::GetTime() - touchedAt > 1.5 ? 1 / 20.0f : 0;
}

void Studio::between() {
    if (editor) {
        editor->between();
        if (editor->wantsHub()) { editor->sleep(); editor.reset(); hub = std::make_unique<Hub>(shell, dev); }
        return;
    }
    hub->between();
    bool play = false;
    const std::string f = hub->take(play);
    const int lesson = hub->lesson();
    if (f.empty()) return;
    const std::string animation = hub->animation();
    Json test;
    std::string err;
    if (!project::load(f, test, err)) { hub->tell(err); return; }
    hub.reset();
    editor = std::make_unique<Editor>(shell, dev, f);
    if (firstLayout) editor->resetLayout();
    firstLayout = false;
    if (play) editor->playAtOnce();
    if (lesson >= 0) editor->startLesson(lesson);
    if (!animation.empty()) editor->bringFilm(animation);
    Hub::remember(f);
}

bool Studio::back() {
    if (!editor) return hub->back();
    if (!editor->back()) editor->leave();
    return true;
}

void Studio::dropFiles(const std::vector<std::string>& files) {
    if (editor) { editor->dropFiles(files); return; }
    // a project from another folder is opened where it lies
    for (const std::string& f : files) if (const std::string e = assets::ext(f); e == "vxp" || e == "vx") { hub.reset(); editor = std::make_unique<Editor>(shell, dev, f); Hub::remember(f); return; }
    for (const std::string& f : files) if (assets::ext(f) == "blend" && !shell.phone) { hub->fromBlend(f); return; }
    hub->tell(T("Drop a project file (.vxp) or a Blender file (.blend) here"));
}

void Studio::shoot(gpu::Device& dev, const std::string& file, int w, int h, UiRenderer& ui) {
    gpu::Texture* t = dev.texture({w, h, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "window picture"});
    if (dev.begin(false)) {
        ui.draw(ImGui::GetDrawData(), t);
        dev.end();
        std::vector<uint8_t> px;
        if (dev.read(t, px)) writePng(file, w, h, px.data(), false);
    }
    dev.destroy(t);
}

}  // namespace vxe
