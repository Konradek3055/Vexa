// Settings → Signing: whose games these are. The key for Android and the certificate for Windows: one's own file, a new one, or none.
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <future>

#include "../../src/app/signing.h"
#include "../../src/core/sign.h"
#include "../../src/engine/assets.h"
#include "editor_settings.h"
#include "settings.h"

#include "lang.h"

namespace fs = std::filesystem;

namespace vxe {

namespace {

std::string slurp(const std::string& file) { std::ifstream f(fs::u8path(file), std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }
std::string fingerprint(const std::string& d) { std::string h; char c[4]; for (unsigned char x : sign::sha256(d)) { snprintf(c, sizeof c, h.empty() ? "%02X" : ":%02X", x); h += c; } return h; }

/** A key that is replaced is put aside, never deleted: games that were published with it cannot be updated without it. */
std::string putAside() {
    const fs::path now = fs::u8path(signingKeyFile());
    std::error_code ec;
    if (!fs::exists(now, ec)) return "";
    char t[32];
    const std::time_t at = std::time(nullptr);
    std::strftime(t, sizeof t, "%Y-%m-%d %H-%M-%S", std::localtime(&at));
    fs::rename(now, now.parent_path() / fs::u8path(std::string("signing_key before ") + t + ".json"), ec);
    return ec ? "The present key could not be put aside" : "";
}
std::string keep(const sign::Key& k) {
    if (const std::string e = putAside(); !e.empty()) return e;
    const fs::path to = fs::u8path(signingKeyFile());
    std::ofstream f(to, std::ios::binary);
    f << sign::toText(k);
    f.close();
    std::error_code ec;
    fs::permissions(to, fs::perms::owner_read | fs::perms::owner_write, ec);
    return f ? "" : "The key could not be written";
}

struct State {
    bool known = false, has = false, ours = false;
    std::string about, error, file, password, done;
    bool forWindows = false;                                 // the file goes to Windows, not to Android
    std::future<std::string> work;
    std::future<std::vector<signing::Certificate>> looking;
    std::vector<signing::Certificate> list;
    bool listed = false;
    std::string asked;
} s;

void read() {
    s.known = true;
    sign::Key k;
    s.has = sign::fromText(slurp(signingKeyFile()), k);
    s.ours = k.certificate.find("VX Engine user") != std::string::npos;
    s.about = s.has ? (k.rsa() ? "RSA " + std::to_string(k.modulus.size() * 8) : std::string("ECDSA P-256")) + "\nSHA-256 " + fingerprint(k.certificate) : "";
}

}  // namespace

bool isKeyFile(const std::string& file) { const std::string e = assets::ext(file); return e == "p12" || e == "pfx" || e == "jks" || e == "keystore" || e == "pem"; }
void takeKeyFile(const std::string& file, bool forWindows) { s.file = file; s.forWindows = forWindows; s.password.clear(); s.error.clear(); s.done.clear(); }

void signingRows(Shell& shell, float w) {
    const float wide = std::min(640.0f, w), button = shell.phone ? 40.0f : 0.0f;
    const auto words = [&](const char* t, bool grey = true) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide); if (grey) ImGui::TextDisabled("%s", T(t)); else ImGui::TextUnformatted(T(t)); ImGui::PopTextWrapPos(); };
    if (!s.known) read();
    const bool busy = s.work.valid();
    if (busy && s.work.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        s.error = s.work.get();
        if (s.error.empty()) { s.file.clear(); s.done = "Done"; }
        for (char& c : s.password) c = 0;
        s.password.clear();
        read();
        s.listed = false;
    }
    // ---- a file that waits for its password
    if (!s.file.empty()) {
        ImGui::SeparatorText(s.forWindows ? "Add a Windows certificate" : "Add an Android key");
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide); ImGui::TextUnformatted(fs::u8path(s.file).filename().string().c_str()); ImGui::PopTextWrapPos();
        ImGui::SetNextItemWidth(std::min(300.0f, wide));
        const bool enter = ImGui::InputTextWithHint("##password", "Password of the file", &s.password, ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        words("Used once to open the file. It is not saved.");
        ImGui::BeginDisabled(busy);
        if (ImGui::Button("Cancel", ImVec2(120, button))) s.file.clear();
        ImGui::SameLine(0, 8);
        if ((ImGui::Button("Add", ImVec2(120, button)) || enter) && !s.file.empty()) {
            s.error.clear();
            s.work = std::async(std::launch::async, [file = s.file, password = s.password, windows = s.forWindows]() -> std::string {
                if (windows) { std::string thumb, e = signing::add(file, password, thumb); if (e.empty()) remember("sign_windows", thumb); return e; }
                sign::Key k;
                std::error_code ec;
                if (fs::file_size(fs::u8path(file), ec) > (4u << 20) || ec) return "This is no key file: .p12, .pfx, .jks, .keystore or .pem is expected";
                const std::string e = sign::fromFile(slurp(file), password, k);
                return e.empty() ? keep(k) : e;
            });
        }
        ImGui::EndDisabled();
        ImGui::Dummy(ImVec2(0, 8));
    }
    if (busy) ImGui::TextDisabled("Working...");
    if (!s.error.empty()) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide); ImGui::TextColored(ImVec4(1, 0.5f, 0.42f, 1), "%s", T(s.error.c_str())); ImGui::PopTextWrapPos(); }

    ImGui::BeginDisabled(busy);
    ImGui::SeparatorText("Android");
    words(s.has ? s.ours ? "Games are signed with a key that the editor made on this computer." : "Games are signed with a key that was added from a file." : "No key yet. The editor makes one with the first export, or a key can be added here.", false);
    if (s.has) { ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide); ImGui::TextDisabled("%s", s.about.c_str()); ImGui::PopTextWrapPos(); }
    words("Keep a copy: an installed game can be updated only with the same key. A key that is replaced stays in the settings folder.");
    if (shell.phone ? (bool)shell.pick : true) {
        if (ImGui::Button("Add key file...", ImVec2(0, button))) {
            if (shell.phone) shell.pick();
            else if (const std::string f = openFileDialog("Android key|*.p12;*.pfx;*.jks;*.keystore;*.pem", false); !f.empty()) takeKeyFile(f, false);
        }
        ImGui::SameLine(0, 8);
    }
    if (ImGui::Button("New key", ImVec2(0, button))) { s.asked = "new"; ImGui::OpenPopup("New Android key"); }
    if (s.has) {
        ImGui::SameLine(0, 8);
        if (ImGui::Button("Save a copy...", ImVec2(0, button))) {
            if (shell.exportFile) shell.exportFile(signingKeyFile());
            else if (const std::string f = openFileDialog("Key|*.json", true, "signing_key.json"); !f.empty()) { std::error_code ec; fs::copy_file(fs::u8path(signingKeyFile()), fs::u8path(f), fs::copy_options::overwrite_existing, ec); s.error = ec ? "The key could not be written" : ""; }
        }
    }
    if (ImGui::BeginPopupModal("New Android key", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(420.0f, ImGui::GetMainViewport()->Size.x - 60));
        ImGui::TextUnformatted("Games that are already published need the present key for updates. It is put aside in the settings folder, and games exported from now on are signed with the new one.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 6));
        if (ImGui::Button("Cancel", ImVec2(150, 36))) ImGui::CloseCurrentPopup();
        ImGui::SameLine(0, 8);
        if (ImGui::Button("New key", ImVec2(150, 36))) { s.error.clear(); s.work = std::async(std::launch::async, [] { return keep(sign::makeRsa("VX Engine user")); }); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
#ifdef _WIN32
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::SeparatorText("Windows");
    words("A certificate for code signing tells Windows who made a game. Windows keeps the key; the editor never sees it. Without one games are exported unsigned.", false);
    if (!s.listed && !s.looking.valid()) s.looking = std::async(std::launch::async, signing::certificates);
    if (s.looking.valid() && s.looking.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { s.list = s.looking.get(); s.listed = true; }
    const std::string now = settings()["sign_windows"].str();
    if (ImGui::RadioButton("Not signed", now.empty())) remember("sign_windows", std::string());
    for (const auto& c : s.list) {
        ImGui::PushID(c.thumb.c_str());
        if (ImGui::RadioButton((c.name + "  (" + c.until + ")").c_str(), now == c.thumb)) remember("sign_windows", c.thumb);
        ImGui::SameLine(0, 12);
        if (ImGui::SmallButton("Remove")) ImGui::OpenPopup("Remove certificate");
        if (ImGui::BeginPopupModal("Remove certificate", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextUnformatted("The certificate and its key are removed from the store of this Windows user. Without a copy of the file they are gone.");
            ImGui::Dummy(ImVec2(0, 6));
            if (ImGui::Button("Cancel", ImVec2(150, 34))) ImGui::CloseCurrentPopup();
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Remove", ImVec2(150, 34))) { if (now == c.thumb) remember("sign_windows", std::string()); s.work = std::async(std::launch::async, [t = c.thumb] { return signing::remove(t); }); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (!s.listed) ImGui::TextDisabled("Looking for certificates...");
    if (ImGui::Button("Add certificate file...")) if (const std::string f = openFileDialog("Certificate|*.pfx;*.p12", false); !f.empty()) takeKeyFile(f, true);
    ImGui::SameLine(0, 8);
    if (ImGui::Button("Create test certificate")) { s.error.clear(); s.work = std::async(std::launch::async, [] { std::string t; const std::string e = signing::create("Vexa test certificate", t); if (e.empty()) remember("sign_windows", t); return e; }); }
    words("A test certificate is for trying it out: other computers do not trust it. A trusted one is bought from a certificate authority.");
#endif
    ImGui::EndDisabled();
}

}  // namespace vxe
