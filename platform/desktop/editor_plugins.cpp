// The window Plugins: what there is, what the project uses, the catalogue on the internet.
#include <algorithm>
#include <chrono>
#include <future>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "accent.h"
#include "editor.h"
#include "editor_rows.h"
#include "lang.h"
#include "plugin_shop.h"

namespace vxe {

struct PluginWindow {
    std::vector<shop::Offer> all;
    std::string chosen, search, category, says;
    bool good = true, used = false, asked = false, stale = true;
    std::vector<std::string> warn;                         // objects that use the one that is to be removed
    struct Asked { std::string error; std::vector<shop::Offer> all; };
    std::future<Asked> asking;
    std::future<std::string> loading;
    std::vector<std::string> then;                         // to be added when they have been downloaded
};

static const char* const CATEGORIES[] = {"gameplay", "player", "camera", "ai", "level", "world", "interface", "materials", "tools"};
static const char* categoryName(const std::string& c) {
    static const char* const NAMES[] = {"Gameplay", "Player", "Camera", "AI", "Level", "World", "Interface", "Materials", "Tools"};
    for (int i = 0; i < 9; i++) if (c == CATEGORIES[i]) return T(NAMES[i]);
    return T("Other");
}
/** An error or a note: what comes after the last ": " is a name and stays as it is. */
static std::string told(const std::string& s) {
    if (const char* t = T(s.c_str()); s != t) return t;
    for (size_t at = s.size(); at && (at = s.rfind(": ", at - 1)) != std::string::npos;) { const std::string head = s.substr(0, at + 2); if (const char* t = T(head.c_str()); head != t) return t + s.substr(at + 2); if (!at) break; }
    return s;
}
static std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

Json Editor::pluginComponent(const Json& c, Json e, bool fresh) {
    for (auto& [k, v] : c["set"].fields()) if (fresh || (k != "visible" && k != "shape" && k != "model")) e.set(k, v);
    if (!c["class"].str().empty()) addBehaviour(e, c["class"].str());
    if (c["props"].size()) {
        if (!e["props"].isObj()) e.set("props", Json::object());
        for (auto& [k, v] : c["props"].fields()) if (!e["props"].has(k)) e.ref("props").set(k, v);
    }
    return e;
}

/** A menu with the parts of all plugins of the project: new objects, or for the one that is chosen. */
bool Editor::pluginMenu(Json* e) {
    bool ch = false;
    for (auto& [id, p] : proj["plugins"].fields()) {
        if (!p["components"].size()) continue;
        if (!ImGui::BeginMenu((std::string(T(p["name"].str().c_str())) + "##" + id).c_str())) continue;
        for (const Json& c : p["components"].items()) {
            const std::string n = T(c["name"].str().c_str());
            if (ImGui::MenuItem((n + "##" + c["name"].str()).c_str())) {
                if (e) *e = pluginComponent(c, *e, false);
                else {
                    Json o = pluginComponent(c, project::newEntity(proj, c["set"]["shape"].str("cube")), true);
                    o.set("name", c["name"].str() + " " + std::to_string((int)o["id"].num()));
                    addEntity(o);
                }
                ch = true;
            }
            if (!c["about"].str().empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(c["about"].str().c_str()));
        }
        ImGui::EndMenu();
    }
    return ch;
}

void Editor::pluginsWindow() {
    if (!showPlugins) return;
    if (!plugWin) plugWin = std::make_shared<PluginWindow>();
    PluginWindow& w = *plugWin;
    using namespace std::chrono_literals;
    if (w.stale) { w.stale = false; const auto old = std::move(w.all); w.all = shop::here(); for (const auto& o : old) if (o.folder.empty() && std::none_of(w.all.begin(), w.all.end(), [&](const auto& x) { return x.info["id"].str() == o.info["id"].str(); })) w.all.push_back(o); }
    if (w.asking.valid() && w.asking.wait_for(0s) == std::future_status::ready) {
        auto a = w.asking.get();
        w.good = a.error.empty();
        w.says = a.error.empty() ? "" : told(a.error);
        if (a.error.empty()) { w.all = std::move(a.all); w.asked = true; }
    }
    const auto addNow = [&](const std::vector<std::string>& ids) {
        std::vector<std::string> notes;
        for (const std::string& id : ids) {
            const auto o = std::find_if(w.all.begin(), w.all.end(), [&](const auto& x) { return x.info["id"].str() == id; });
            plugins::Package p;
            std::string err = o == w.all.end() || o->folder.empty() ? std::string("The plugin cannot be found: ") + id : plugins::read(o->folder, p);
            plugins::Result r;
            if (err.empty()) { r = plugins::add(proj, path, p); err = r.error; notes.insert(notes.end(), r.notes.begin(), r.notes.end()); }
            if (!err.empty()) { w.good = false; w.says = told(err); return; }
        }
        w.good = true;
        w.says = T("Added to the project. Its components are in Add component and in the Object menu.");
        for (const std::string& n : notes) w.says += "\n" + told(n);
        assetScanAt = -10;
        rebuild();
        snapshot();
    };
    if (w.loading.valid() && w.loading.wait_for(0s) == std::future_status::ready) {
        const std::string e = w.loading.get();
        w.stale = false;
        const auto online = std::move(w.all);
        w.all = shop::here();
        for (const auto& o : online) {                      // what the catalogue has told stays known
            auto x = std::find_if(w.all.begin(), w.all.end(), [&](const auto& y) { return y.info["id"].str() == o.info["id"].str(); });
            if (x == w.all.end()) w.all.push_back(o); else { x->online = o.online; x->files = o.files; x->from = o.from; }
        }
        if (!e.empty()) { w.good = false; w.says = told(e); } else addNow(w.then);
        w.then.clear();
    }
    const bool busy = w.asking.valid() || w.loading.valid();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::min(900.0f, vp->Size.x - 20), std::min(600.0f, vp->Size.y - 40)), shell.phone ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(vp->GetCenter(), shell.phone ? ImGuiCond_Always : ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin("Plugins", &showPlugins, ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
    ImGui::SetNextItemWidth(200);
    ImGui::InputTextWithHint("##find", "Search...", &w.search);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(190);
    if (ImGui::BeginCombo("##category", w.category.empty() ? T("All categories") : categoryName(w.category))) {
        if (ImGui::Selectable("All categories", w.category.empty())) w.category.clear();
        for (const char* c : CATEGORIES) if (ImGui::Selectable((std::string(categoryName(c)) + "##" + c).c_str(), w.category == c)) w.category = c;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::Checkbox("In this project", &w.used);
    ImGui::SameLine();
    ImGui::BeginDisabled(busy || shell.phone);
    if (ImGui::Button(w.asking.valid() ? T("Loading...") : T("Online catalogue"))) w.asking = std::async(std::launch::async, [all = w.all]() mutable { PluginWindow::Asked a; a.all = std::move(all); a.error = shop::ask(a.all); return a; });
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Connects to GitHub to look for more plugins and newer versions. No information about you or your project is sent.");
    ImGui::EndDisabled();
#ifndef __ANDROID__
    ImGui::SameLine();
    if (ImGui::Button("Install from file...")) {
        const std::string f = openFileDialog("Vexa plugin (*.vxplugin;*.zip)\0*.vxplugin;*.zip\0", false);
        if (!f.empty()) installPlugin(f);
    }
#endif
    ImGui::Separator();
    const float low = w.says.empty() ? 0 : ImGui::CalcTextSize(w.says.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y + 2 * ImGui::GetStyle().ItemSpacing.y + 6;
    ImGui::BeginChild("list", ImVec2(std::min(300.0f, ImGui::GetContentRegionAvail().x * 0.42f), -low), ImGuiChildFlags_Borders);
    const std::string want = lower(w.search);
    const shop::Offer* now = nullptr;
    for (const shop::Offer& o : w.all) {
        const std::string id = o.info["id"].str(), name = T(o.info["name"].str().c_str());
        const Json& mine = proj["plugins"][id];
        if (w.chosen == id) now = &o;
        if ((w.used && !mine.isObj()) || (!w.category.empty() && o.info["category"].str() != w.category) || (!want.empty() && lower(name + " " + id + " " + T(o.info["about"].str().c_str())).find(want) == std::string::npos)) continue;
        ImGui::PushID(id.c_str());
        const ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##o", w.chosen == id, 0, ImVec2(0, 38))) { w.chosen = id; w.warn.clear(); now = &o; }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddText(ImVec2(p.x + 8, p.y + 2), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
        const bool newer = mine.isObj() && plugins::compare(std::max(o.online, o.info["version"].str(), [](const auto& a, const auto& b) { return plugins::compare(a, b) < 0; }), mine["version"].str()) > 0;
        const std::string state = newer ? T("Update available") : mine.isObj() ? T("In this project") : o.folder.empty() ? T("Online") : categoryName(o.info["category"].str());
        dl->AddText(ImVec2(p.x + 8, p.y + 20), newer || mine.isObj() ? accent32(255) : ImGui::GetColorU32(ImGuiCol_TextDisabled), state.c_str());
        ImGui::PopID();
    }
    // what the project has and nobody offers any more
    for (auto& [id, p] : proj["plugins"].fields()) if (std::none_of(w.all.begin(), w.all.end(), [&, i = id](const auto& o) { return o.info["id"].str() == i; }) && ImGui::Selectable((p["name"].str() + "##" + id).c_str(), w.chosen == id)) { w.chosen = id; w.warn.clear(); }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("about", ImVec2(0, -low), ImGuiChildFlags_Borders);
    const std::string id = w.chosen;
    const Json mine = proj["plugins"][id];
    if (now || mine.isObj()) {
        const Json& i = now ? now->info : mine;
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(accentVec(1), "%s", T(i["name"].str().c_str()));
        ImGui::TextWrapped("%s", T(i["about"].str().c_str()));
        ImGui::Spacing();
        ImGui::TextDisabled("Version %s · %s · %s", i["version"].str().c_str(), i["author"].str("?").c_str(), i["license"].str("?").c_str());
        if (now && now->size > 0) { char b[48]; snprintf(b, sizeof b, now->size < 1e6 ? "%.0f KB" : "%.1f MB", now->size < 1e6 ? now->size / 1024 : now->size / 1048576); ImGui::TextDisabled("Size: %s", b); }
        if (i["requires"].size()) { std::string n; for (const Json& r : i["requires"].items()) { const auto o = std::find_if(w.all.begin(), w.all.end(), [&](const auto& x) { return x.info["id"].str() == r.str(); }); n += (n.empty() ? "" : ", ") + std::string(o == w.all.end() ? r.str() : T(o->info["name"].str().c_str())); } ImGui::TextDisabled("Requires: %s", n.c_str()); }
        ImGui::Spacing();
        const bool there = now && !now->folder.empty();
        const bool online = now && !now->online.empty() && (!there || plugins::compare(now->online, now->info["version"].str()) > 0);
        const std::string newest = !now ? "" : online ? now->online : now->info["version"].str();
        const bool update = mine.isObj() && !newest.empty() && plugins::compare(newest, mine["version"].str()) > 0;
        ImGui::BeginDisabled(busy || play != nullptr);
        if ((!mine.isObj() || update) && now) {
            const std::string text = w.loading.valid() ? T("Loading...") : update ? T("Update to version ") + newest : online ? T("Download and add to the project") : T("Add to the project");
            ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec(1, 0.15f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1));
            const bool hit = ImGui::Button((text + "###go").c_str(), ImVec2(-1, 34));
            ImGui::PopStyleColor(3);
            if (hit) {
                std::vector<const shop::Offer*> need;
                const std::string err = shop::withNeeds(w.all, proj, id, need);
                std::vector<shop::Offer> load;
                w.then.clear();
                for (const shop::Offer* o : need) { w.then.push_back(o->info["id"].str()); if (o->folder.empty() || (!o->online.empty() && plugins::compare(o->online, o->info["version"].str()) > 0)) load.push_back(*o); }
                if (!err.empty()) { w.good = false; w.says = told(err); }
                else if (path.empty()) { w.good = false; w.says = T("Save the project first: the files of the plugin are placed beside it"); }
                else if (load.empty()) addNow(w.then);
                else { w.says.clear(); w.loading = std::async(std::launch::async, [load] { std::string e; for (const auto& o : load) if (e.empty()) e = shop::download(o); return e; }); }
            }
        }
        if (mine.isObj()) {
            if (w.warn.empty()) {
                if (ImGui::Button("Remove from the project", ImVec2(-1, 28))) { w.warn = plugins::usedBy(proj, id); if (w.warn.empty()) w.warn.push_back(""); }
            } else {
                if (!w.warn[0].empty()) { std::string l; for (const std::string& s : w.warn) l += (l.empty() ? "" : ", ") + s; ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "Still used by: %s", l.c_str()); }
                const float half = (ImGui::GetContentRegionAvail().x - 8) / 2;
                if (ImGui::Button("Remove", ImVec2(half, 28))) {
                    const plugins::Result r = plugins::remove(proj, path, id);
                    w.good = r.error.empty();
                    w.says = r.error.empty() ? T("Removed from the project.") : told(r.error);
                    for (const std::string& n : r.notes) w.says += "\n" + told(n);
                    w.warn.clear();
                    assetScanAt = -10;
                    rebuild();
                    snapshot();
                }
                ImGui::SameLine(0, 8);
                if (ImGui::Button("Cancel", ImVec2(-1, 28))) w.warn.clear();
            }
        }
        ImGui::EndDisabled();
        if (i["components"].size()) {
            ImGui::SeparatorText("Components");
            for (const Json& c : i["components"].items()) { ImGui::BulletText("%s", T(c["name"].str().c_str())); if (!c["about"].str().empty()) { ImGui::Indent(); ImGui::TextDisabled("%s", T(c["about"].str().c_str())); ImGui::Unindent(); } }
        }
        if (i["scripts"].size()) {
            ImGui::SeparatorText("Scripts");
            if (i["scripts"].isArr()) for (const Json& s : i["scripts"].items()) { ImGui::BulletText("%s", s.str().c_str()); if (mine.isObj() && proj["scripts"].has(s.str())) { ImGui::SameLine(); if (ImGui::SmallButton((std::string(T("Open")) + "##" + s.str()).c_str())) { openScript(s.str()); ImGui::SetWindowFocus("Scripts"); } } }
            ImGui::TextDisabled("%s", T("The first lines of each script describe how to use it."));
        }
        ImGui::PopTextWrapPos();
    } else ImGui::TextWrapped("%s", T("Plugins add what not every game needs. A plugin is copied into the project, so it can be modified, and it becomes part of the exported game. Unused plugins do not make a game larger."));
    ImGui::EndChild();
    if (!w.says.empty()) { ImGui::Spacing(); ImGui::PushTextWrapPos(0); ImGui::TextColored(w.good ? ImVec4(0.5f, 0.87f, 0.5f, 1) : ImVec4(1, 0.5f, 0.42f, 1), "%s", w.says.c_str()); ImGui::PopTextWrapPos(); }
    ImGui::End();
}

/** A file .vxplugin: into the folder of the user, from where every project can take it. */
void Editor::installPlugin(const std::string& file) {
    if (!plugWin) plugWin = std::make_shared<PluginWindow>();
    plugins::Package p;
    std::string err = plugins::read(file, p);
    if (err.empty()) err = plugins::keep(p, shop::userPlugins());
    showPlugins = true;
    plugWin->stale = true;
    plugWin->good = err.empty();
    plugWin->says = err.empty() ? std::string(T("Installed. It can now be added to any project.")) : std::string(told(err));
    if (err.empty()) { plugWin->chosen = p.info["id"].str(); plugWin->category.clear(); plugWin->search.clear(); }
}

}  // namespace vxe
