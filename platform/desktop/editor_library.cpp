// The panel Library: previews of all photographed materials, models and skies; a click or a drag puts one into the project.
#include <chrono>
#include <fstream>
#include <future>
#include <map>
#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include "accent.h"
#include "editor.h"
#include "editor_rows.h"
#include "lang.h"
#include "shelf.h"

namespace vxe {

struct LibraryPanel {
    std::string kind = "material", category, search;
    std::future<std::pair<TextureData, std::string>> reading;
    gpu::Texture* sheet = nullptr;
    int w = 0, h = 0;
    // being downloaded, and what is to be done with it afterwards
    std::future<std::string> loading;
    std::string id;
    std::atomic<uint64_t> got{0};
    std::future<std::string> loadingAll;
    shelf::Fetching all;
    bool drop = false;
    V3 at;
    int target = 0;
    std::map<std::string, double> here;        // kind → bytes that are still missing
    ~LibraryPanel() { all.stop = true; }
};

static const char* libraryCategory(const std::string& c) {
    static const std::pair<const char*, const char*> NAMES[] = {{"brick", "Bricks"}, {"concrete", "Concrete"}, {"plaster", "Plaster"}, {"roof", "Roofs"}, {"asphalt", "Asphalt"}, {"floor", "Floors and paving"}, {"wood", "Wood"}, {"metal", "Metal"},
        {"rock", "Rock"}, {"ground", "Ground"}, {"sand", "Sand"}, {"snow", "Snow"}, {"fabric", "Fabric and leather"}, {"furniture", "Furniture"}, {"containers", "Containers"}, {"industrial", "Industrial"}, {"tools", "Tools"}, {"electronics", "Electronics"},
        {"lighting", "Lamps"}, {"structures", "Structures"}, {"food", "Food"}, {"decoration", "Decoration"}, {"rocks", "Rocks"}, {"plants", "Plants"}, {"props", "Props"}, {"clear sky", "Skies"}, {"place", "Places"}, {"interior", "Interiors"}};
    for (auto& [k, n] : NAMES) if (c == k) return T(n);
    return T("Other");
}

/** Puts it into the project and then to its place: a material onto the object, a model into the scene, a sky into the world. */
void Editor::fromLibrary(const std::string& id, bool drop, V3 at, int target) {
    if (!lib) lib = std::make_shared<LibraryPanel>();
    const shelf::Item* i = shelf::find(id);
    if (!i || play) return;
    if (path.empty()) { status(T("Save the project first: the files are placed beside it")); return; }
    if (shelf::folderOf(*i).empty()) {
        if (lib->loading.valid()) { status(T("Another item is being downloaded")); return; }
        lib->id = id; lib->drop = drop; lib->at = at; lib->target = target; lib->got = 0;
        lib->loading = std::async(std::launch::async, [i, l = lib.get()] { return shelf::download(*i, shelf::userLibrary(), &l->got); });
        return;
    }
    std::string name;
    if (const std::string err = shelf::place(*i, proj, path, name); !err.empty()) { status(T(err.c_str())); return; }
    assetScanAt = -10;
    if (i->kind == "model") dropAssetOnScene(name, "model", drop ? at : pivot(), 0);
    else if (i->kind == "sky") {
        proj.ref("scenes").ref(sceneName).ref("environment").set("sky_picture", name);
        rebuild(); snapshot();
        status(T("Sky of this scene: ") + i->name);
    } else {
        std::vector<int> to;
        if (drop && target) to.push_back(target); else if (!drop) to = chosenTop();
        for (int k : to) if (Json* e = project::entity(proj, k, sceneName)) e->set("material", name);
        rebuild(); snapshot();
        status(to.empty() ? T("Material added to the project: ") + name : T("Material applied: ") + name);
    }
}

void Editor::libraryPanel() {
    if (!lib) lib = std::make_shared<LibraryPanel>();
    LibraryPanel& l = *lib;
    using namespace std::chrono_literals;
    if (l.loading.valid() && l.loading.wait_for(0s) == std::future_status::ready) {
        if (const std::string e = l.loading.get(); e.empty()) fromLibrary(l.id, l.drop, l.at, l.target);
        else status(T(e.c_str()));
    }
    if (l.loadingAll.valid() && l.loadingAll.wait_for(0s) == std::future_status::ready) {
        const std::string e = l.loadingAll.get();
        l.here.clear();
        status(!e.empty() ? T(e.c_str()) : l.all.stop ? T("Download stopped. What was downloaded stays.") : T("The library has been downloaded"));
    }
    // beside the Project panel for whoever has a layout from before
    if (const ImGuiWindow* p = shell.phone ? nullptr : ImGui::FindWindowByName(filmOn() ? "###ProjectFilm" : "Project"); p && p->DockId) ImGui::SetNextWindowDockID(p->DockId, ImGuiCond_FirstUseEver);
    if (!panel("Library")) { ImGui::End(); return; }
    const auto& all = shelf::items();
    if (all.empty()) { ImGui::TextWrapped("%s", T("The list of the library is missing in this installation.")); ImGui::End(); return; }
    if (!l.sheet && !l.reading.valid()) l.reading = std::async(std::launch::async, [] {
        std::pair<TextureData, std::string> r;
        std::ifstream f("examples/library/pictures.jpg", std::ios::binary);
        const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        assets::decodeImage(b, r.first, r.second);
        return r;
    });
    if (!l.sheet && l.reading.wait_for(0s) == std::future_status::ready) {
        const auto r = l.reading.get();
        if (r.first.w > 0) { l.sheet = dev.texture({r.first.w, r.first.h, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED, false, "library"}, r.first.rgba.data()); l.w = r.first.w; l.h = r.first.h; }
    }
    const auto tab = [&](const char* kind, const char* name) {
        const bool on = l.kind == kind;
        if (on) ImGui::PushStyleColor(ImGuiCol_Text, accentVec(1));
        if (ImGui::Button((std::string(name) + "##" + kind).c_str())) { l.kind = kind; l.category.clear(); }
        if (on) ImGui::PopStyleColor();
        ImGui::SameLine();
    };
    tab("material", T("Materials")); tab("model", T("Models")); tab("sky", T("Skies"));
    const bool narrow = shell.phone && ImGui::GetWindowWidth() < 560;
    if (narrow) ImGui::NewLine();
    ImGui::SetNextItemWidth(narrow ? ImGui::GetContentRegionAvail().x * 0.5f : shell.phone ? 160.0f : 190.0f);
    if (ImGui::BeginCombo("##category", l.category.empty() ? T("All categories") : libraryCategory(l.category))) {
        if (ImGui::Selectable("All categories", l.category.empty())) l.category.clear();
        std::string last;
        for (const shelf::Item& i : all) if (i.kind == l.kind && i.category != last) { last = i.category; if (ImGui::Selectable((std::string(libraryCategory(last)) + "##" + last).c_str(), l.category == last)) l.category = last; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(narrow ? -1.0f : std::max(80.0f, ImGui::GetContentRegionAvail().x - (shell.phone ? 150.0f : 290.0f)));
    ImGui::InputTextWithHint("##find", "Search...", &l.search);
    if (!narrow) ImGui::SameLine();
    if (l.loadingAll.valid()) {
        char b[48];
        snprintf(b, sizeof b, "%.0f / %.0f MB", (double)l.all.got / 1e6, (double)l.all.of / 1e6);
        ImGui::ProgressBar(l.all.of ? (float)((double)l.all.got / (double)l.all.of) : 0, ImVec2(108, 0), b);
        ImGui::SameLine(0, 4);
        if (ImGui::Button("×##stop", ImVec2(26, 0))) l.all.stop = true;
        ImGui::SameLine();
    } else {
        if (!l.here.count(l.kind)) { double miss = 0; for (const shelf::Item& i : all) if (i.kind == l.kind && shelf::folderOf(i).empty()) miss += i.bytes; l.here[l.kind] = miss; }
        if (const double miss = l.here[l.kind]; miss > 0) {
            char b[64];
            snprintf(b, sizeof b, "%s (%.0f MB)", T("Download"), miss / 1e6);
            if (ImGui::Button((std::string(b) + "###all").c_str(), ImVec2(138, 0))) { l.all.got = l.all.of = 0; l.all.stop = false; l.loadingAll = std::async(std::launch::async, [kind = l.kind, p = &l.all] { return shelf::fetchAll(shelf::userLibrary(), kind, *p); }); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Downloads all items of this tab from polyhaven.com, for work without internet. Single items are downloaded when they are used.");
            ImGui::SameLine();
        }
    }
    if (shell.phone) { if (!narrow || l.loadingAll.valid() || l.here[l.kind] > 0) ImGui::NewLine(); } else { ImGui::SetNextItemWidth(-1); ImGui::SliderFloat("##size", &tileSize, 56, 140, ""); }
    ImGui::BeginChild("items");
    std::string want = l.search;
    for (char& c : want) if (c >= 'A' && c <= 'Z') c += 32;
    const float room = ImGui::GetContentRegionAvail().x;
    if (shell.phone) tileSize = tileFor(room);
    const int cols = std::max(1, (int)((room + 12) / (tileSize + 12)));
    int col = 0;
    for (size_t k = 0; k < all.size(); k++) {
        const shelf::Item& i = all[k];
        if (i.kind != l.kind || (!l.category.empty() && i.category != l.category)) continue;
        if (!want.empty() && i.words.find(want) == std::string::npos && lowered(libraryCategory(i.category)).find(want) == std::string::npos) continue;
        ImGui::PushID((int)k);
        if (col) ImGui::SameLine(0, 12);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool hit = ImGui::InvisibleButton("i", ImVec2(tileSize, tileSize + 24));
        if (ImGui::IsItemVisible()) {
            const bool hov = ImGui::IsItemHovered();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 q(p.x + tileSize, p.y + tileSize), u((float)(k % 16) * 128 / (float)std::max(1, l.w), (float)(k / 16) * 128 / (float)std::max(1, l.h)), v(u.x + 128.0f / (float)std::max(1, l.w), u.y + 128.0f / (float)std::max(1, l.h));
            if (l.sheet) dl->AddImageRounded((ImTextureID)(intptr_t)l.sheet, p, q, u, v, IM_COL32_WHITE, 5); else dl->AddRectFilled(p, q, IM_COL32(38, 41, 48, 255), 5);
            if (hov) dl->AddRect(p, q, accent32(255), 5.0f, 2.0f);
            if (l.loading.valid() && l.id == i.id) dl->AddRectFilled(ImVec2(p.x, q.y - 5), ImVec2(p.x + tileSize * (float)std::min(1.0, (double)l.got / std::max(1.0, i.bytes)), q.y), accent32(255));
            std::string n = i.name;
            if (ImGui::CalcTextSize(n.c_str()).x > tileSize) { while (n.size() > 2 && ImGui::CalcTextSize((n + "…").c_str()).x > tileSize) n.pop_back(); n += "…"; }
            dl->AddText(ImVec2(p.x + (tileSize - ImGui::CalcTextSize(n.c_str()).x) / 2, q.y + 4), IM_COL32(220, 222, 228, 255), n.c_str());
            if (hov && ImGui::BeginTooltip()) {
                ImGui::TextUnformatted(i.name.c_str());
                char b[64];
                snprintf(b, sizeof b, "%.1f MB", i.bytes / 1e6);
                ImGui::TextDisabled("%s · CC0 · %s", i.author.c_str(), b);
                if (i.triangles > 0) ImGui::TextDisabled("Triangles: %d", (int)i.triangles);
                ImGui::TextUnformatted(i.kind == "material" ? T("Click: apply to the selection. Drag onto an object.") : i.kind == "model" ? T("Click or drag: add to the scene.") : T("Click: use as the sky of this scene."));
                if (shelf::folderOf(i).empty()) ImGui::TextDisabled("%s", T("Will be downloaded from polyhaven.com."));
                ImGui::EndTooltip();
            }
        }
        if (ImGui::BeginDragDropSource()) {
            const std::string what = "library|" + i.id;
            ImGui::SetDragDropPayload("VX_ASSET", what.data(), what.size());
            ImGui::TextUnformatted(i.name.c_str());
            ImGui::EndDragDropSource();
        } else if (hit) { fromLibrary(i.id, false, V3(), 0); if (shell.phone && !l.loading.valid()) sheet.clear(); }        // back to the scene, where it is now
        col = (col + 1) % cols;
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace vxe
