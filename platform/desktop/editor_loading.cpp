// The window that is there while a project comes: models and pictures are read by all cores on threads of their own, brought to the graphics card in small portions, and the
// driver translates the shaders. The program goes on answering all the time and says what it is at.
#include <algorithm>
#include <cmath>

#include "accent.h"
#include "editor.h"
#include "lang.h"
#include "logo.h"

namespace vxe {

Editor::Loading::~Loading() { p.stop = true; if (worker.joinable()) worker.join(); }

/** Reads what the scene needs, then calls `then` (which makes the scene), then shows it. */
void Editor::load(std::function<void()> then) {
    loading = std::make_unique<Loading>();
    loading->then = std::move(then);
    loading->began = ImGui::GetTime();
    Loading* l = loading.get();
    // copies: nothing here may be touched by two threads
    loading->worker = std::thread([l, project = proj, scene = sceneName, read = reader()] {
        try { preload(project, scene, read, l->p); } catch (std::exception&) {}
        l->read = true;
    });
}

/** false: there is nothing to wait for. */
bool Editor::loadingFrame() {
    if (!loading) return false;
    Loading& l = *loading;
    shell.busy = true;
    if (l.stage == 0 && l.read) {
        l.worker.join();
        l.stage = 1;
        l.then();
        if (edit) edit->frame(0, 64, 64, {});                             // the scene asks for its models here and not in the first picture
    } else if (l.stage == 1) {
        if (renderer.prepare(editAssets, edit->meshes(), edit->textures(), 0.04, l.onCard, l.forCard)) l.stage = 2;
    }
    const bool shaders = !shell.warm || shell.warm->over();
    if (l.stage == 2 && (shaders || ImGui::GetTime() - l.warmSince > 90)) {
        const double took = ImGui::GetTime() - l.began;
        focusScene = 3;                                                     // the scene lies on top, not the panel that was made last
        loading.reset();
        if (took > 1) { char s[32]; snprintf(s, sizeof s, "%.1f s", took); status(std::string(T("Project loaded in ")) + s); }
        return false;
    }
    if (l.stage < 2) l.warmSince = ImGui::GetTime();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (!shell.phone) {                                                     // the arrangement of the panels stays alive, or they would forget which one lay on top
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("##sections", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
        for (const char* n : {"game", "film"}) ImGui::DockSpace(ImGui::GetID(n), ImVec2(0, 0), ImGuiDockNodeFlags_KeepAliveOnly);
        ImGui::End();
    }
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.08f, 0.09f, 1));
    ImGui::Begin("##loading", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::GetTime() - l.began > 0.12) {
        ImDrawList* d = ImGui::GetWindowDrawList();
        const float w = std::min(520.0f, vp->Size.x - 48), x = vp->Pos.x + (vp->Size.x - w) / 2, tall = shell.phone ? 230.0f : 320.0f, logo = shell.phone ? 64.0f : 110.0f;
        float y = vp->Pos.y + (vp->Size.y - tall) / 2;
        drawLogo(d, vp->Pos.x + (vp->Size.x - logo) / 2, y, logo);
        y += logo + 16;
        const std::string name = proj["name"].str().empty() ? path.substr(path.find_last_of("/\\") + 1) : proj["name"].str();
        const ImVec2 ns = ImGui::CalcTextSize(name.c_str());
        d->AddText(ImVec2(vp->Pos.x + (vp->Size.x - ns.x) / 2, y), IM_COL32(235, 238, 244, 255), name.c_str());
        y += ns.y + 18;
        // three things that take time, each a part of the bar
        const auto part = [](int done, int total, bool over) { return over ? 1.0f : total > 0 ? std::min(1.0f, (float)done / (float)total) : 0.0f; };
        const int sd = shell.warm ? shell.warm->done() : 0, st = shell.warm ? shell.warm->total() : 0;
        const float a = part(l.p.done, l.p.total, l.stage > 0), b = part(l.onCard, l.forCard, l.stage > 1), c = part(sd, st, shaders), all = a * 0.55f + b * 0.2f + c * 0.25f;
        l.shown = std::max(l.shown, l.shown + (all - l.shown) * std::min(1.0f, ImGui::GetIO().DeltaTime * 10));
        d->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 8), IM_COL32(40, 44, 52, 255), 4);
        if (l.shown > 0.01f) d->AddRectFilled(ImVec2(x, y), ImVec2(x + std::max(8.0f, w * l.shown), y + 8), accent32(), 4);
        y += 20;
        const auto row = [&](const char* what, int done, int total, bool over, bool waits) {
            const ImU32 col = over ? IM_COL32(120, 128, 140, 255) : waits ? IM_COL32(84, 90, 100, 255) : IM_COL32(214, 218, 226, 255);
            d->AddText(ImVec2(x + 18, y), col, what);
            char n[48];
            if (total > 0) snprintf(n, sizeof n, "%d / %d", over ? total : done, total); else snprintf(n, sizeof n, "%s", over ? "" : "…");
            d->AddText(ImVec2(x + w - ImGui::CalcTextSize(n).x, y), col, n);
            const ImVec2 m(x + 6, y + ns.y / 2);
            if (over) { d->AddLine(ImVec2(m.x - 4, m.y), ImVec2(m.x - 1, m.y + 3), accent32(), 1.8f); d->AddLine(ImVec2(m.x - 1, m.y + 3), ImVec2(m.x + 5, m.y - 4), accent32(), 1.8f); }
            else if (!waits) { const float t = (float)ImGui::GetTime() * 6; d->PathArcTo(m, 5, t, t + 4.2f, 14); d->PathStroke(accent32(), 0, 1.8f); }
            else d->AddCircle(m, 4, col, 12, 1.2f);
            y += ns.y + 7;
        };
        row(T("Models and textures"), l.p.done, l.p.total, l.stage > 0, false);
        row(T("Uploading to the graphics card"), l.onCard, l.forCard, l.stage > 1, l.stage < 1);
        row(T("Shaders"), sd, st, shaders, false);
        const std::string now = l.stage == 0 ? l.p.what() : "";
        y += 4;
        if (!now.empty()) d->AddText(ImVec2(x + 18, y), IM_COL32(110, 117, 129, 255), now.c_str());
        else if (l.stage == 2 && !shaders) d->AddText(nullptr, 0, ImVec2(x + 18, y), IM_COL32(110, 117, 129, 255), T("The driver is compiling shaders. The result is cached, so the next start will be faster"), nullptr, w - 18);
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    return true;
}

}  // namespace vxe
