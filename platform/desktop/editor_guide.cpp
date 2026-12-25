// The lessons: a card over the editor that says what to do next, a glow around the place where it is done, and a look at whether it has been done.
#include "editor.h"

#include <algorithm>
#include <cmath>

#include <imgui_internal.h>

#include "editor_film.h"
#include "lang.h"
#include "logo.h"
#include "settings.h"

namespace vxe {

namespace {

struct Step { const char *title, *text, *where; };          // where: a window, or a button that was marked with Editor::guideMark

const Step GAME[] = {
    {"Navigate the scene", "Hold the right mouse button over the scene and move the mouse to look around. While holding it, use W A S D to fly and Q, E to move down and up.", "Scene"},
    {"Add a cube to the scene", "Click the plus button at the top of the Hierarchy and choose Cube. The Hierarchy lists every object in the scene.", "Hierarchy"},
    {"Raise the cube", "Drag the green arrow upwards by about three metres, or enter 3 in the middle Position field in the Inspector.", "Scene"},
    {"Add physics", "In the Inspector, click Add component and choose Physics (dynamic body). The cube is now affected by gravity.", "Inspector"},
    {"Let the game run", "Click Play or press Ctrl+P. The cube falls.", "play"},
    {"Stop the game", "Click Stop or press Esc. The scene returns to its previous state: changes made while the game is running are not saved.", "play"},
    {"Add a behaviour", "Scripts control objects. The button below creates a script that makes the cube jump when the space bar is pressed and assigns it to the cube. The script can be edited in the Scripts tab.", "Scripts"},
    {"Test the game", "Run the game, click inside the game view and press the space bar. Then stop the game.", "play"},
    {"Save", "Press Ctrl+S. An asterisk in the title bar indicates unsaved changes.", ""},
    {"The game is complete", "Use Export at the top right to build a program for Windows, Linux or Android. The templates contain complete example games, and the Learn page documents all functions.", "export"},
};
const Step PHONE[] = {
    {"Navigate the scene", "Drag with one finger to rotate the view. Use two fingers to pan and zoom.", ""},
    {"Add a cube to the scene", "Tap the plus button at the bottom and choose Cube.", "add"},
    {"Raise the cube", "Drag the green arrow upwards by about three metres.", ""},
    {"Add physics", "Tap the sliders icon at the top right, then Add component, and choose Physics (dynamic body). Close the panel when finished.", "props"},
    {"Let the game run", "Tap Play at the bottom right. The cube falls.", "play"},
    {"Stop the game", "Tap Stop at the top. The scene returns to its previous state: changes made while the game is running are not saved.", "stop"},
    {"Add a behaviour", "Scripts control objects. The button below creates a script that makes the cube jump and assigns it to the cube. The script can be edited in the menu under Scripts.", ""},
    {"Test the game", "Run the game and tap the A button. Then stop the game.", "play"},
    {"Save", "Open the menu at the top left and tap Save.", "menu"},
    {"The game is complete", "Use Export the game in the menu to build an application. The templates contain complete example games. A separate tutorial covers films.", ""},
};
const Step PHONE_FILM[] = {
    {"Set the time", "The film project contains one camera. Drag the playhead on the timeline ruler to about 3 seconds.", "Timeline"},
    {"Move the camera", "Rotate the view with one finger and move it with two. The preview shows the camera image.", ""},
    {"Set the camera position", "Tap the plus button above the camera preview. The position is saved as a keyframe at the current time.", "here"},
    {"Preview the film", "Tap the play button above the timeline. The camera moves from the first keyframe to the second.", "run"},
    {"Render video", "Tap Render video. Lower resolutions render considerably faster. The device may become warm.", "video"},
    {"The film is complete", "Objects are animated in the same way: select an object, set the time and move it. Add contains cameras, cuts, titles and sounds.", ""},
};
const Step FILM[] = {
    {"Set the time", "The film project contains a timeline and one camera, positioned at the current view. Drag the playhead on the timeline to about 3 seconds.", "Timeline"},
    {"Move the camera", "Fly to another position in the scene using the right mouse button and W A S D. The preview in the corner shows the camera image.", "Scene"},
    {"Set the camera position", "Click the plus button next to the camera preview. The position is saved as a keyframe at the current time. The camera moves automatically between keyframes.", "here"},
    {"Preview the film", "Press the space bar or the play button above the timeline. The camera moves from the first keyframe to the second.", "Timeline"},
    {"Render video", "Click Render video to choose the resolution, file format and rendering method. Path tracing provides the highest quality and the longest rendering time.", "video"},
    {"The film is complete", "Objects are animated in the same way: select an object, set the time and move it. The plus button of the timeline adds cameras, cuts, titles and sounds.", ""},
};

}  // namespace

void Editor::guideMark(const char* name) {
    if (guide.lesson < 0) return;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    guide.marks[name] = {a.x, a.y, b.x, b.y, (float)ImGui::GetFrameCount()};
}

void Editor::startLesson(int n) {
    guide = Guide();
    guide.lesson = n;
    guide.objects = (int)sceneJson()["entities"].size();
    if ((n == 1) != filmOn()) becomes(n ? "film" : "game");
    guideBegin();
}

/** What there was when a step began: the step is done when it has changed. */
void Editor::guideBegin() {
    Guide& g = guide;
    g.done = 0;
    g.seen = false;
    g.eye = camEye; g.yaw = yaw; g.pitch = pitch;
    if (room) { g.time = room->t; g.keys = 0; for (const film::Track& t : room->film.tracks) for (auto& [p, c] : t.curves) g.keys += (int)c.keys.size(); }
}

bool Editor::guideDone() {
    Guide& g = guide;
    const bool moved = (camEye - g.eye).len() > 0.8f || std::fabs(yaw - g.yaw) + std::fabs(pitch - g.pitch) > 0.35f;
    if (g.lesson == 0) {
        Json* cube = project::entity(proj, g.cube, sceneName);
        // what the step is about is gone: the newest object takes its place
        if (!cube && g.step > 1 && sceneJson()["entities"].size()) { g.cube = (int)sceneJson()["entities"].items().back()["id"].num(); cube = project::entity(proj, g.cube, sceneName); }
        switch (g.step) {
            case 0: return moved;
            case 1: if ((int)sceneJson()["entities"].size() <= g.objects) return false; g.cube = (int)sceneJson()["entities"].items().back()["id"].num(); return true;
            case 2: return cube && gizmoAxis < 0 && !ImGui::IsAnyItemActive() && (*cube)["pos"][1].num() >= 2;
            case 3: return cube && (*cube)["body"].str() == "dynamic";
            case 4: return play != nullptr;
            case 5: return !play;
            case 6: return cube && !(*cube)["script"].str().empty();
            case 7: if (play) g.seen = true; return g.seen && !play;
            case 8: return !dirty;
            default: return false;
        }
    }
    int keys = 0;
    if (room) for (const film::Track& t : room->film.tracks) for (auto& [p, c] : t.curves) keys += (int)c.keys.size();
    switch (g.step) {
        case 0: return room && room->t > 1 && !ImGui::IsMouseDown(0);
        case 1: return moved && !ImGui::IsMouseDown(1);
        case 2: return keys > g.keys;
        case 3: return room && room->playing;
        case 4: return room && room->showRender;
        default: return false;
    }
}

/** The script of the seventh step. */
void Editor::guideScript() {
    Json* cube = project::entity(proj, guide.cube, sceneName);
    if (!cube) return;
    if (!proj["scripts"].has("jumper.vx"))
        proj.ref("scripts").set("jumper.vx", "import random\n\nclass Jumper(Behaviour):\n    def start(self):\n        self.power = 6          # how high it jumps: also in the Inspector\n\n    def update(self, dt):\n"
                                             "        if pressed(\"space\"):\n            self.entity.push(0, self.power, 0)\n            self.entity.color = random.choice([\"#ff8a3d\", \"#4fc3f7\", \"#aed581\", \"#f06292\"])\n");
    cube->set("script", "Jumper");
    select(guide.cube);
    openScript("jumper.vx");
    if (!shell.phone) ImGui::SetWindowFocus("Scripts");
    assetScanAt = -10;
    rebuild();
    snapshot();
}

void Editor::guideFrame(float dt) {
    Guide& g = guide;
    if (g.lesson < 0) return;
    const Step* steps = g.lesson ? shell.phone ? PHONE_FILM : FILM : shell.phone ? PHONE : GAME;
    const int count = g.lesson ? shell.phone ? IM_ARRAYSIZE(PHONE_FILM) : IM_ARRAYSIZE(FILM) : shell.phone ? IM_ARRAYSIZE(PHONE) : IM_ARRAYSIZE(GAME);
    g.step = std::clamp(g.step, 0, count - 1);
    const Step& s = steps[g.step];
    const bool last = g.step == count - 1;
    g.age += dt;
    if (g.done > 0) { g.done += dt; if (g.done > 0.9f && !last) { g.step++; g.age = 0; guideBegin(); return; } }
    else if (g.age > 0.4f && guideDone()) g.done = dt;

    // ---- a glow around the place
    ImDrawList* d = ImGui::GetForegroundDrawList();
    float r[4] = {};
    if (auto it = g.marks.find(s.where); it != g.marks.end() && it->second[4] >= (float)ImGui::GetFrameCount() - 1) { for (int i = 0; i < 4; i++) r[i] = it->second[(size_t)i]; r[0] -= 4; r[1] -= 4; r[2] += 4; r[3] += 4; }
    else if (*s.where && s.where[0] >= 'A' && s.where[0] <= 'Z')
        if (const ImGuiWindow* w = ImGui::FindWindowByName(filmOn() && !shell.phone ? (std::string("###") + s.where + "Film").c_str() : W(s.where)); w && w->WasActive && !w->Hidden) { r[0] = w->Pos.x + 2; r[1] = w->Pos.y + 2; r[2] = w->Pos.x + w->Size.x - 2; r[3] = w->Pos.y + w->Size.y - 2; }
    const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (r[2] > r[0] && g.done == 0 && !popup) {
        const float p = 0.5f + 0.5f * std::sin((float)ImGui::GetTime() * 4);
        for (int i = 0; i < 3; i++) d->AddRect(ImVec2(r[0] - (float)i * 2, r[1] - (float)i * 2), ImVec2(r[2] + (float)i * 2, r[3] + (float)i * 2), accent32((int)((70 + 150 * p) / (float)(1 + i * 2))), 6.0f, 0, 2.0f);
    }

    // ---- the card
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const bool lying = shell.phone && vp->Size.x > vp->Size.y, over = lying && g.lesson && filmOn();      // beside the small picture of the camera
    const float width = std::min(over ? 310.0f : 372.0f, vp->Size.x - shell.edge[0] - shell.edge[2] - 24);
    // on a phone it stays over the sheets, at the top in the middle; while something else is done there it goes away
    if (shell.phone && (drawer || (!sheet.empty() && (g.step != 3 || g.lesson)) || (g.lesson && room && room->showRender)) && g.done == 0) return;
    if (over) ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + shell.edge[0] + 232, vp->Pos.y + shell.edge[1] + 8), ImGuiCond_Always);
    else if (lying) ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - shell.edge[2] - 70, vp->Pos.y + shell.edge[1] + 14), ImGuiCond_Always, ImVec2(1, 0));
    else if (shell.phone) ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + shell.edge[1] + 68), ImGuiCond_Always, ImVec2(0.5f, 0));
    else if (!g.placed) ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * (g.lesson ? 0.32f : 0.5f), vp->WorkPos.y + vp->WorkSize.y * 0.60f), ImGuiCond_Always, ImVec2(0.5f, 1));
    g.placed = true;
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 15));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.105f, 0.114f, 0.13f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, accentVec(0.55f));
    if (ImGui::Begin("##guide", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | (shell.phone ? ImGuiWindowFlags_NoMove : 0))) {
        if (!popup) ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        ImDrawList* c = ImGui::GetWindowDrawList();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        drawLogo(c, at.x, at.y + 1, 24);
        ImGui::SetCursorScreenPos(ImVec2(at.x + 34, at.y));
        ImGui::PushFont(nullptr, 18);
        ImGui::TextUnformatted(T(s.title));
        ImGui::PopFont();
        // how far it is
        for (int i = 0; i < count; i++) {
            const float w = (width - 36 - 4 * (float)(count - 1)) / (float)count, x = at.x + (float)i * (w + 4), y = at.y + 32;
            c->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 3), i < g.step || (i == g.step && g.done > 0) ? accent32(255) : i == g.step ? accent32(130) : IM_COL32(255, 255, 255, 34), 1.5f);
        }
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + 46));
        ImGui::PushTextWrapPos(0);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.82f, 0.86f, 1));
        ImGui::TextUnformatted(T(s.text));
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 6));
        if (g.lesson == 0 && g.step == 6 && g.done == 0) { if (ImGui::Button("Create script", ImVec2(-1, 32))) guideScript(); ImGui::Dummy(ImVec2(0, 2)); }
        if (g.done > 0) { const ImVec2 p = ImGui::GetCursorScreenPos(); c->AddLine(ImVec2(p.x + 2, p.y + 14), ImVec2(p.x + 8, p.y + 20), IM_COL32(120, 220, 130, 255), 3); c->AddLine(ImVec2(p.x + 8, p.y + 20), ImVec2(p.x + 19, p.y + 7), IM_COL32(120, 220, 130, 255), 3); }
        else if (ImGui::Button(last || over ? L("Close") : L("End tutorial"), ImVec2(over ? 82.0f : ImGui::CalcTextSize(last ? T("Close") : T("End tutorial")).x + 20, 28))) g.lesson = -1;
        ImGui::SameLine(width - 18 - 196);
        ImGui::BeginDisabled(g.step == 0);
        if (ImGui::Button("Back", ImVec2(shell.phone ? 72.0f : 84.0f, 28))) { g.step--; g.age = 0; guideBegin(); }
        ImGui::EndDisabled();
        ImGui::SameLine(0, 8);
        if (!last) { if (ImGui::Button("Skip", ImVec2(shell.phone ? 84.0f : 104.0f, 28))) { if (g.lesson == 0 && g.step == 1) g.cube = 0; g.step++; g.age = 0; guideBegin(); } }
        else if (g.lesson == 0) { if (ImGui::Button("Films", ImVec2(84, 28))) startLesson(1); }
        else ImGui::Dummy(ImVec2(84, 28));
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

}  // namespace vxe
