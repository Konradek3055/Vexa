// The window "Export": a finished game for Windows, Linux or Android out of the open project.
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <filesystem>

#include "../../src/app/exporter.h"
#include "editor.h"
#include "settings.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif

#include "lang.h"

namespace fs = std::filesystem;

namespace vxe {

using For = exporter::Target;             // Editor has a Target of its own

std::string signingKeyFile() { return utf8(userFolder() / "signing_key.json"); }

void showInFolder(const std::string& file) {
#ifdef _WIN32
    const std::wstring a = L"/select,\"" + fs::u8path(file).wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", a.c_str(), nullptr, SW_SHOWNORMAL);
#else
    (void)file;
#endif
}

void Editor::buildGame() {
    if (path.empty()) { status(T("Save the project first")); return; }
    if (dirty) saveProject(path);
    exportOptions = std::make_unique<exporter::Options>(exporter::Options::of(proj));
    if (!proj["export"].isObj() || !proj["export"].has("title")) exportOptions->packages = std::clamp((int)settings()["export_packages"].num(0), 0, 2);
    if (exportPlayers.self.empty()) exportPlayers = shell.players ? shell.players() : exporter::players(utf8(fs::current_path()));
    for (int i = 0; i < 3; i++) exportCan[i] = exporter::possible((For)i, exportPlayers);
    exportTo = std::clamp((int)settings()["export_to"].num(shell.phone ? 2 : 0), 0, 2);
    if (!exportCan[exportTo]) for (int i = 2; i >= 0; i--) if (exportCan[i]) exportTo = i;
    exported.clear();
    exportSays.clear();
    ImGui::OpenPopup("Export");
}

void Editor::exportDialog() {
    if (showBuild) { showBuild = false; buildGame(); }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float w = std::min(500.0f, vp->Size.x - 24), room = vp->Size.y - shell.edge[1] - shell.edge[3] - 24;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + shell.edge[1] + 12 + room * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, std::max(200.0f, room)));
    if (!ImGui::BeginPopupModal("Export", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) return;
    if (!exportOptions) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
    exporter::Options& o = *exportOptions;
    const bool busy = exporting.valid();
    if (busy && exporting.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        exportSays = exporting.get();
        if (exportSays.empty()) {
            exportFile = exportMade->first;
            char size[60];
            snprintf(size, sizeof size, "%.1f MB", (double)exportMade->second / 1048576);
            exported = exportFile;
            exportSays = "Export completed: " + utf8(fs::u8path(exportFile).filename()) + ", " + size;
            if (exportNote && !exportNote->empty()) exportSays += "\n" + *exportNote;
            log("Exported: " + exportFile);
            if (o.raise) { o.next(); proj.set("export", o.json()); dirty = true; }        // the next one is a new version
        } else log("Export: " + exportSays);
    }
    ImGui::PushFont(nullptr, 21); ImGui::TextUnformatted("Export the game"); ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 2));
    ImGui::BeginDisabled(busy);
    // ---- for what
    const float third = (ImGui::GetContentRegionAvail().x - 16) / 3;
    const char* about[] = {"A single .exe file. No installation required.", "A single executable for 64-bit Linux with Vulkan.", "An application (.apk) for Android 8 or later, 64-bit ARM."};
    for (int i = 0; i < 3; i++) {
        if (i) ImGui::SameLine(0, 8);
        ImGui::BeginDisabled(!exportCan[i]);
        const bool on = exportTo == i;
        if (on) { ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec(1, 0.15f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1)); }
        if (ImGui::Button(exporter::nameOf((For)i), ImVec2(third, 40)) && !on) { exportTo = i; exported.clear(); exportSays.clear(); remember("export_to", i); }
        if (on) ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        if (!exportCan[i] && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) { const char* why = shell.phone && i != 2 ? T("%s: desktop games can only be exported from the desktop version") : T("This installation does not include the player for %s"); ImGui::SetTooltip(why, exporter::nameOf((For)i)); }
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", T(about[exportTo]));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 2));
    // ---- the settings
    const float at = std::clamp(ImGui::CalcTextSize(T("Maximum texture size")).x + 20, std::min(130.0f, w * 0.36f), w * 0.48f);
    auto row = [&](const char* t) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(T(t)); ImGui::SameLine(at); ImGui::SetNextItemWidth(-1); };
    row("Build");
    {
        const char* kinds[] = {"Release - for players", "Development - for testing"};
        int kind = o.development;
        if (ImGui::Combo("##kind", &kind, kinds, 2)) { o.development = kind; exported.clear(); exportSays.clear(); }
        if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("A development build shows frame times, passes of the graphics card and the log in the game, records them in files and leaves a memory dump after a crash. A release build contains none of this.");
        if (o.development) { row(""); ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", exportTo == 2 ? T("In the game: touch with three fingers for the next page, with four for a report.") : T("In the game: Ctrl+F1 next page, Ctrl+F2 record 10 seconds, Ctrl+F3 report.")); ImGui::PopTextWrapPos(); }
    }
    const std::string packageBefore = exporter::packageFor(o.title);
    row("Name");
    if (ImGui::InputText("##title", &o.title) && o.package == packageBefore) o.package = exporter::packageFor(o.title);
    row("Version");
    ImGui::InputText("##version", &o.version);
    row("");
    ImGui::Checkbox("Raise the version with every export", &o.raise); if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("After an export the last number of the version and the build number become one higher.");
    row("Icon");
    if (ImGui::BeginCombo("##icon", o.icon.empty() ? T("Use project image") : o.icon.c_str())) {
        if (ImGui::Selectable("Use project image", o.icon.empty())) o.icon.clear();
        for (const AssetItem& a : assetList) if (a.kind == "image" && ImGui::Selectable(a.name.c_str(), o.icon == a.name)) o.icon = a.name;
        ImGui::EndCombo();
    }
    row("Opening picture");
    if (ImGui::BeginCombo("##opening", o.picture.empty() ? T("Use project image") : o.picture.c_str())) {
        if (ImGui::Selectable("Use project image", o.picture.empty())) o.picture.clear();
        for (const AssetItem& a : assetList) if (a.kind == "image" && ImGui::Selectable(a.name.c_str(), o.picture == a.name)) o.picture = a.name;
        ImGui::EndCombo();
    }
    row("Maximum texture size");
    {
        static const int sides[] = {0, 512, 1024, 2048, 4096, 8192};
        char now[24];
        snprintf(now, sizeof now, "%d", o.texture);
        const char* whole = exportTo == 2 ? "2048 (recommended for mobile)" : "Original";
        if (ImGui::BeginCombo("##texture", o.texture ? now : T(whole))) {
            for (int x : sides) { snprintf(now, sizeof now, "%d", x); if (ImGui::Selectable(x ? now : L(whole), o.texture == x)) o.texture = x; }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("Larger textures, including those embedded in models, are downscaled in the exported game. This reduces loading time and memory use. The project files are not changed.");
    }
    std::string wrong;
    if (exportTo == 2) {
        row("Package name");
        ImGui::InputText("##package", &o.package);
        if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("The unique identifier of the app on Android. A build with the same name and key is installed as an update.");
        wrong = exporter::checkPackage(o.package);
        row("Files for");
        const char* kinds[] = {"Installing on a phone (.apk)", "Google Play (.aab)", "Both (.apk and .aab)"};
        if (ImGui::Combo("##packages", &o.packages, kinds, 3)) { exported.clear(); exportSays.clear(); remember("export_packages", o.packages); }
        if (ImGui::IsItemHovered() && !shell.phone) ImGui::SetTooltip("An .apk can be installed right away. Google Play takes only an .aab and makes the apps for the phones out of it. The choice is kept for the next project.");
        row("Build number");
        if (ImGui::InputInt("##code", &o.code)) o.code = std::clamp(o.code, 1, 2000000000);
        const char* turns[] = {"Auto-rotate", "Landscape", "Portrait"};
        row("Display");
        ImGui::Combo("##turn", &o.turn, turns, 3);
        row("Graphics on the phone");
        const char* tiers[] = {"Light - most phones", "Advanced - strong phones", "Same as on a PC"};
        const char* tierNames[] = {"light", "advanced", "pc"};
        int tier = 0;
        for (int i = 0; i < 3; i++) if (proj["settings"]["phone_quality"].str("light") == tierNames[i]) tier = i;
        if (ImGui::Combo("##phone_quality", &tier, tiers, 3)) { Json set = proj["settings"]; set.set("phone_quality", std::string(tierNames[tier])); proj.set("settings", set); dirty = true; }
        if (tier == 2) { row(""); ImGui::PushTextWrapPos(0); ImGui::TextColored(ImVec4(1, 0.72f, 0.3f, 1), "%s", T("Full PC graphics can overheat a phone, drain the battery and run slowly or not at all. Offer players a lighter setting, too.")); ImGui::PopTextWrapPos(); }
    } else { row("Window"); ImGui::Checkbox("Start in full screen", &o.fullscreen);
        row("Files");
        const char* ways[] = {"Automatic (based on game size)", "Single file", "Game folder (Content, Engine)"};
        ImGui::Combo("##parts", &o.parts, ways, 3); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Games larger than 100 MB are exported as a folder: the program, the Content folder with separate packs for models, textures, sounds and scenes, and the Engine folder with libraries and licenses. Textures shared by several models are stored once, and packs that have not changed are not written again.");
#ifdef _WIN32
        if (exportTo == 0) {
            // certificates of this Windows user; Windows is asked beside the window
            if (!knowsCertificates && !askedCertificates.valid()) askedCertificates = std::async(std::launch::async, signing::certificates);
            if (askedCertificates.valid() && askedCertificates.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { certificates = askedCertificates.get(); knowsCertificates = true; }
            row("Signature");
            o.certificate = settings()["sign_windows"].str();
            const signing::Certificate* mine = nullptr;
            for (const auto& c : certificates) if (c.thumb == o.certificate) mine = &c;
            if (knowsCertificates && !mine) o.certificate.clear();
            if (ImGui::BeginCombo("##sign", mine ? mine->name.c_str() : knowsCertificates ? T("Not signed") : T("Looking for certificates..."))) {
                if (ImGui::Selectable("Not signed", !mine)) remember("sign_windows", std::string());
                for (const auto& c : certificates) { ImGui::PushID(c.thumb.c_str()); if (ImGui::Selectable((c.name + "  (" + c.until + ")").c_str(), &c == mine)) remember("sign_windows", c.thumb); ImGui::PopID(); }
                if (knowsCertificates && certificates.empty()) ImGui::TextDisabled("No code signing certificate in the store of this Windows user");
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Signs the program with a certificate from the store of this Windows user. Windows holds the key; the editor never sees it or its password.");
        }
#endif
        row("Startup"); ImGui::Checkbox("Show the \"Made with Vexa\" logo", &o.intro);
        std::error_code ec;
        if (exportTo == 0 && fs::exists(fs::u8path(exportPlayers.self).parent_path() / "upscalers", ec)) { row("Upscaling");
            const char* by[] = {"Automatic for the graphics card", "Vexa", "FSR", "XeSS", "NVIDIA DLSS"};
            const char* names[] = {"auto", "vexa", "fsr", "xess", "dlss"};
            int u = 1;
            for (int i = 0; i < 5; i++) if (proj["settings"]["upscaler"].str("vexa") == names[i]) u = i;
            if (ImGui::Combo("##upscaler", &u, by, 5)) { Json s = proj["settings"]; s.set("upscaler", std::string(names[u])); proj.set("settings", s); dirty = true; }
            row("Frame generation");
            const char* between[] = {"Off", "Automatic for the graphics card", "FSR", "NVIDIA DLSS"};
            const char* betweenNames[] = {"off", "auto", "fsr", "dlss"};
            int g = 0;
            for (int i = 0; i < 4; i++) if (proj["settings"]["frame_generation"].str("off") == betweenNames[i]) g = i;
            if (ImGui::Combo("##frame_generation", &g, between, 4)) { Json s = proj["settings"]; s.set("frame_generation", std::string(betweenNames[g])); proj.set("settings", s); dirty = true; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Adds frames between the rendered ones, using motion and depth. DLSS needs a GeForce RTX 40 or newer, FSR works on most cards. Requires Direct3D 12 and the upscaler libraries.");
            row("");
            ImGui::Checkbox("Include upscaler libraries (+170 MB)", &o.upscalers); if (ImGui::IsItemHovered()) ImGui::SetTooltip("The libraries are placed in Engine/Upscalers. Without them, the game uses the built-in upscaler."); }
    }
    ImGui::EndDisabled();
    // what was chosen stays with the project, however this window is closed
    if (const Json now = o.json(); now.dump() != proj["export"].dump()) { proj.set("export", now); dirty = true; setTitle(); }
    if (dirty && !busy && !ImGui::IsAnyItemActive() && !path.empty()) saveProject(path);
    ImGui::Dummy(ImVec2(0, 2));
    // ---- what happened
    ImGui::PushTextWrapPos(0);
    if (exported.empty() && !busy && !shell.phone) ImGui::TextDisabled("Destination: %s", utf8(fs::u8path(path).parent_path() / "build").c_str());
    if (!wrong.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.42f, 1), "Package: %s", wrong.c_str());
    else if (busy) ImGui::TextDisabled("Exporting%.*s", 1 + (int)(ImGui::GetTime() * 3) % 3, "...");
    else if (!exportSays.empty()) ImGui::TextColored(exported.empty() ? ImVec4(1, 0.5f, 0.42f, 1) : ImVec4(0.5f, 0.87f, 0.5f, 1), "%s", exportSays.c_str());
    if (!exported.empty() && !busy && !shell.phone) ImGui::TextDisabled("%s", exported.c_str());
    if (!exported.empty() && !busy && exportTo == 2) ImGui::TextDisabled("Signed with your key (Settings, Signing). Keep a copy of it: an installed game can be updated only with the same key.");
    ImGui::PopTextWrapPos();
    if (!exported.empty() && !busy) {
        if (shell.phone) {
            if (exportTo == 2) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("Save the file, then open it in the file manager on the phone to install the game."); ImGui::PopTextWrapPos(); }
            if (shell.exportFile) { if (ImGui::Button("Save…", ImVec2(third, 38))) shell.exportFile(exported); }
            if (exportTo == 2 && shell.exportFile) { ImGui::SameLine(0, 8); if (ImGui::Button("Save key", ImVec2(third, 38))) shell.exportFile(signingKeyFile()); }
        }
#ifdef _WIN32
        else if (ImGui::Button("Show in folder", ImVec2(190, 34))) showInFolder(exported);
#else
        (void)showInFolder;
#endif
        ImGui::Dummy(ImVec2(0, 2));
    }
    const float half = (ImGui::GetContentRegionAvail().x - 8) / 2;
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Close", ImVec2(half, 40))) { if (dirty && !path.empty()) saveProject(path); ImGui::CloseCurrentPopup(); }
    ImGui::SameLine(0, 8);
    ImGui::BeginDisabled(!wrong.empty() || !exportCan[exportTo] || o.title.empty());
    ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec(1, 0.15f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1));
    if (ImGui::Button("Export", ImVec2(half, 40))) {
        proj.set("export", o.json());
        saveProject(path);
        exported.clear(); exportSays.clear();
        const For t = (For)exportTo;
        exportFile = utf8(fs::u8path(path).parent_path() / "build" / fs::u8path(exporter::fileName(t, o)));
        exportMade = std::make_shared<std::pair<std::string, uint64_t>>();
        exportNote = std::make_shared<std::string>();
        exporting = std::async(std::launch::async, [made = exportMade, note = exportNote, t, o, p = Json::parse(proj.dump()), at = path, pl = exportPlayers, key = signingKeyFile(), out = exportFile] {
            try { return exporter::run(t, o, p, at, pl, key, out, made.get(), note.get()); } catch (std::exception& e) { return std::string(e.what()); }
        });
    }
    ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    fingerScroll();
    ImGui::EndPopup();
}

}  // namespace vxe
