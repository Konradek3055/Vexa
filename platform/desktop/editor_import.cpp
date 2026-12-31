// Models and packages of other programs: they are read on a thread of their own, and when the original is saved again, its model follows.
#include <chrono>

#include "../../src/app/convert/convert.h"
#include "../../src/app/convert/unity.h"
#include "editor.h"
#include "lang.h"
#include "settings.h"

namespace vxe {

namespace fs = std::filesystem;

struct Editor::Bringing {
    std::string file, asset, project;
    bool embed = false, own = false, unity = false, film = false;
    double time = 0;
    struct Read { convert::Converted model; convert::UnityResult unity; };
    std::future<Read> work;
};

static std::string leaf(const std::string& f) { return f.substr(f.find_last_of("/\\") + 1); }

void Editor::bring(const std::string& file, bool embed, const std::string& asset, bool own, bool film) {
    for (const auto& b : brought) if (b->file == file) return;
    auto b = std::make_shared<Bringing>();
    b->file = file; b->asset = asset; b->project = path; b->embed = embed; b->own = own; b->film = film;
    b->unity = project::assetKind(file) == "unity";
    if (b->unity && path.empty()) { status(T("Save the project before importing a Unity package")); return; }
    brought.push_back(b);
}

void Editor::bringFilm(const std::string& file) {
    if (path.empty()) { status(T("Save the project before importing an animation")); return; }
    bring(file, false, "", false, true);
}

void Editor::bringing() {
    static bool told = false;
    if (!told) { told = true; convert::setBlender(settings()["blender"].str()); }
    // originals that were saved again, and models of other programs that somebody put into the folder of the project
    if (brought.empty() && !play && ImGui::GetTime() - sourcesAt > 1.5) {
        sourcesAt = ImGui::GetTime();
        std::set<std::string> known;
        for (auto& [n, a] : proj["assets"].fields()) if (const std::string s = a["source"].str(); !s.empty()) {
            known.insert(s);
            const std::string f = project::sourcePath(path, s);
            const double t = project::changedAt(f);
            // a moment of rest: the other program may still be writing
            if (t && t != a["source_time"].num() && !refused.count(f + std::to_string(t))) { if (watched[f] == t) bring(f, a["data"].isStr(), n, false, a["film"].boolean(false)); else watched[f] = t; }
        }
        // a few are taken over at once; a folder full of them is a library, and nobody asked for all of it
        const auto fresh = path.empty() ? 0 : std::count_if(filesFound.begin(), filesFound.end(), [&](const auto& f) { return f.second == "source" && !known.count(f.first); });
        static std::string toldOf;
        if (fresh > 12 && toldOf != path) { toldOf = path; log(T("The project folder contains many model files. They are not imported automatically: double-click a file in the Project panel to import it.")); }
        if (fresh && fresh <= 12) for (const auto& [n, kind] : filesFound) if (kind == "source" && !known.count(n)) {
            const std::string f = project::sourcePath(path, n);
            const double t = project::changedAt(f);
            if (!t || refused.count(f + std::to_string(t))) continue;
            if (watched[f] == t) bring(f, false); else watched[f] = t;
        }
    }
    if (brought.empty()) return;
    Bringing& b = *brought.front();
    if (!b.work.valid()) {
        b.time = project::changedAt(b.file);
        b.work = std::async(std::launch::async, [file = b.file, unity = b.unity, film = b.film] {
            Bringing::Read r;
            if (unity) r.unity = convert::readUnity(file); else r.model = film ? convert::toFilm(file) : convert::toGlb(file);
            return r;
        });
    }
    if (b.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready || play) {
        statusMsg = T("Importing ") + leaf(b.file) + std::string((size_t)(ImGui::GetTime() * 2) % 4, '.');
        statusTime = std::max(statusTime, 0.5f);
        return;
    }
    const std::shared_ptr<Bringing> done = brought.front();
    brought.pop_front();
    Bringing::Read r = done->work.get();
    if (done->own) { std::error_code ec; fs::remove(fs::u8path(done->file), ec); }
    if (done->project != path) return;                          // another project is open by now
    std::string err = done->unity ? r.unity.error : r.model.error, name, made;
    std::vector<std::string> notes = done->unity ? r.unity.notes : r.model.notes;
    size_t scenes = 0, models = 0;
    if (err.empty() && done->unity) {
        const project::Brought u = project::importUnity(proj, path, done->file, r.unity);
        err = u.error; scenes = u.scenes.size(); models = u.models.size();
    } else if (err.empty()) {
        const std::string to = done->asset.empty() ? "models/" + utf8(fs::u8path(done->file).stem()) + ".glb" : done->asset;
        name = project::addFile(proj, path, to, r.model.glb, done->embed, done->own ? "" : done->file, err);
        if (!name.empty() && !done->own) proj.ref("assets").ref(name).set("source_time", done->time);
        if (!name.empty() && done->film) {
            proj.ref("assets").ref(name).set("film", true);
            // a new film only the first time: afterwards the model follows the file, and what was changed in the film stays
            if (done->asset.empty()) { 
                if (filmOn()) filmUnpose();
                // films of a scene that was empty showed nothing: the new project began with one
                std::vector<std::string> blank;
                if (!sceneJson()["entities"].size()) for (const auto& [n, f] : proj["films"].fields()) if (f["scene"].str() == sceneName) blank.push_back(n);
                made = project::filmOf(proj, utf8(fs::u8path(done->file).stem()), name, r.model.stage, sceneName);
                for (const std::string& n : blank) proj.ref("films").remove(n);
            }
        }
    }
    if (!err.empty()) { refused.insert(done->file + std::to_string(done->time)); status(T("Import: ") + leaf(done->file) + ": " + err); return; }
    for (const std::string& n : notes) log(leaf(done->file) + ": " + n);
    snapshot();
    assetScanAt = -10;
    thumbs.erase("model:" + name);
    if (!made.empty()) {
        if (!filmOn()) becomes("film");
        openFilm(made);
        viewFromGame();
    } else rebuild();
    std::string say;
    if (done->unity) say = T("Imported from Unity: ") + std::to_string(models) + T(" models, ") + std::to_string(scenes) + T(" scenes");
    else say = (done->asset.empty() ? T("Imported ") : T("Reimported: ")) + name;
    if (!notes.empty()) say += T(". See the Console for unsupported elements");
    status(say);
}

}  // namespace vxe
