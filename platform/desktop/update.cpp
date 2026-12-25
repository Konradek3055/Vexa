#include "update.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <imgui.h>

#include "../../src/app/exporter.h"
#include "../../src/core/sign.h"
#include "accent.h"
#include "lang.h"
#include "net.h"
#include "settings.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wintrust.h>
#endif

// CMakeLists.txt gives them to this file alone: the commit that this program is made of, and where its sources lie when it was not built by the release
#ifndef VEXA_BUILD
#define VEXA_BUILD ""
#endif
#ifndef VEXA_SOURCE
#define VEXA_SOURCE ""
#endif

namespace fs = std::filesystem;

namespace vxe {

#if !defined(_WIN32) && !defined(__ANDROID__)
static const bool linux_ = true;
#else
static const bool linux_ = false;
#endif
static const char* const REPO = "Konradek3055/Vexa";
static std::string u8(const fs::path& p) { const auto s = p.u8string(); return std::string(s.begin(), s.end()); }

static bool stable() { return settings()["update_channel"].str("nightly") == "stable"; }
/** Where the files of the channel lie: the newest release that is not a preview, or the build of every change. */
static std::string files() { return std::string("https://github.com/") + REPO + (stable() ? "/releases/latest/download/" : "/releases/download/nightly/"); }

Updater& Updater::get() { static Updater u; return u; }

Updater::Kind Updater::kind() {
    static const Kind k = [] {
#ifdef __ANDROID__
        return Package;
#else
        std::error_code ec;
        const fs::path dir = fs::u8path(exporter::selfPath()).parent_path(), src = fs::u8path(VEXA_SOURCE);
#ifdef _WIN32
        if (fs::exists(dir / "unins000.exe", ec)) return Setup;
        const fs::path script = src / "update.bat";
#else
        const fs::path script = src / "update.sh";
#endif
        if (*VEXA_SOURCE && fs::exists(script, ec) && fs::exists(src / ".git", ec) && fs::equivalent(dir, src / "out" / "VXEngine", ec)) return Source;
        return Page;
#endif
    }();
    return k;
}

Updater::News Updater::ask() {
    News n;
    std::string s, to = "beta";
    const std::string mine = VEXA_BUILD, base = files();
    try {
        if (kind() != Source || stable()) {
            if (n.error = fetch(base + "build.json", s, 1 << 20); !n.error.empty()) { if (stable() && n.error == NOT_THERE) n.error = "There is no stable version yet"; return n; }
            const Json j = Json::parse(s);
            to = n.commit = j["commit"].str();
            if (j["format"].str() != "vexa-build" || (to.size() != 40 && to.size() != 64) || to.find_first_not_of("0123456789abcdef") != std::string::npos) { n.error = "The answer of the server cannot be read"; return n; }
            if (to == mine) { n.none = true; return n; }
            const char* const file = kind() == Setup ? "VexaSetup-x64.exe" : "VXEngine-android-arm64.apk";
            if (kind() == Setup || kind() == Package) { n.file = file; n.sum = j["files"][file]["sha256"].str(); n.size = j["files"][file]["size"].num(); }
        }
        if (mine.empty()) return n;
        // what has changed: the first lines of the commits, the newest first
        const std::string e = fetch(std::string("https://api.github.com/repos/") + REPO + "/compare/" + mine + "..." + to, s, 64 << 20);
        if (!e.empty()) { if (kind() == Source) n.error = e; return n; }
        const Json c = Json::parse(s);
        n.none = c["ahead_by"].num() < 1;                                                     // the same, or this copy is newer than the published one
        n.newer = c["status"].str() == "behind";
        for (const Json& q : c["commits"].items()) {
            std::string t = q["commit"]["message"].str();
            t = t.substr(0, t.find('\n'));
            if (t.size() > 400) { t.resize(400); while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); t += "…"; }
            n.changes.insert(n.changes.begin(), t);
            if (n.changes.size() > 60) n.changes.pop_back();
        }
    } catch (std::exception&) { n.error = "The answer of the server cannot be read"; }
    return n;
}

void Updater::look(bool aloud) {
    if (asking.valid() || loading.valid()) return;
    loud = aloud;
    said.clear();
    asking = std::async(std::launch::async, [] { return ask(); });
}

#ifdef _WIN32
/** The certificate of a signed program as its SHA-1, "" when there is no signature or the file was changed after it. The root may be unknown to Windows: ours is. */
static std::string signer(const std::wstring& file) {
    const HMODULE trust = LoadLibraryExW(L"wintrust.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), crypt = LoadLibraryExW(L"crypt32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!trust || !crypt) return "";
#define FN(dll, name) const auto p##name = (decltype(&name))(void*)GetProcAddress(dll, #name)
    FN(trust, WinVerifyTrust); FN(crypt, CryptQueryObject); FN(crypt, CryptMsgGetParam); FN(crypt, CryptMsgClose); FN(crypt, CertFindCertificateInStore); FN(crypt, CertGetCertificateContextProperty); FN(crypt, CertFreeCertificateContext); FN(crypt, CertCloseStore);
#undef FN
    if (!pWinVerifyTrust || !pCryptQueryObject || !pCryptMsgGetParam || !pCertFindCertificateInStore || !pCertGetCertificateContextProperty) return "";
    WINTRUST_FILE_INFO info = {};
    info.cbStruct = sizeof info; info.pcwszFilePath = file.c_str();
    WINTRUST_DATA d = {};
    d.cbStruct = sizeof d; d.dwUIChoice = WTD_UI_NONE; d.fdwRevocationChecks = WTD_REVOKE_NONE; d.dwUnionChoice = WTD_CHOICE_FILE; d.pFile = &info; d.dwStateAction = WTD_STATEACTION_VERIFY; d.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG r = pWinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &action, &d);
    d.dwStateAction = WTD_STATEACTION_CLOSE;
    pWinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &action, &d);
    if (r != ERROR_SUCCESS && r != (LONG)CERT_E_UNTRUSTEDROOT && r != (LONG)CERT_E_CHAINING) return "";
    HCERTSTORE store = nullptr;
    HCRYPTMSG msg = nullptr;
    std::string out;
    if (pCryptQueryObject(CERT_QUERY_OBJECT_FILE, file.c_str(), CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED_EMBED, CERT_QUERY_FORMAT_FLAG_BINARY, 0, nullptr, nullptr, nullptr, &store, &msg, nullptr)) {
        DWORD n = 0;
        pCryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, nullptr, &n);
        std::vector<BYTE> b(n + 1);
        if (n && pCryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, b.data(), &n)) {
            const auto* s = (const CMSG_SIGNER_INFO*)b.data();
            CERT_INFO want = {};
            want.Issuer = s->Issuer; want.SerialNumber = s->SerialNumber;
            if (const CERT_CONTEXT* c = pCertFindCertificateInStore(store, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, 0, CERT_FIND_SUBJECT_CERT, &want, nullptr)) {
                BYTE hash[20];
                DWORD size = sizeof hash;
                if (pCertGetCertificateContextProperty(c, CERT_HASH_PROP_ID, hash, &size)) out.assign((const char*)hash, size);
                pCertFreeCertificateContext(c);
            }
        }
        if (msg) pCryptMsgClose(msg);
        if (store) pCertCloseStore(store, 0);
    }
    return out;
}
#endif

void Updater::take() {
#if !defined(_WIN32) && !defined(__ANDROID__)
    said = std::string(T("Close the editor and run: ")) + (kind() == Source ? std::string(VEXA_SOURCE) + "/update.sh" : std::string("curl -fsSL https://raw.githubusercontent.com/") + REPO + "/beta/install.sh | sh");
    return;
#endif
    if (kind() == Source) { ready = "source"; wantsQuit = true; return; }
    if (kind() == Page) {
#ifdef _WIN32
        ShellExecuteW(nullptr, L"open", (L"https://github.com/" + std::wstring(REPO, REPO + strlen(REPO)) + (stable() ? L"/releases/latest" : L"/releases/tag/nightly")).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
        return;
    }
    if (loading.valid() || news.file.empty()) return;
    got = 0;
    said.clear();
    loading = std::async(std::launch::async, [from = files(), n = news.file, sum = news.sum, this]() -> std::string {
        std::string s, hex;
        if (const std::string e = fetch(from + n, s, 1ull << 30, &got); !e.empty()) return "!" + e;
        for (unsigned char c : sign::sha256(s)) { hex += "0123456789abcdef"[c >> 4]; hex += "0123456789abcdef"[c & 15]; }
        if (hex != sum) return std::string("!") + "The downloaded file is not the announced one. A newer version may be being published right now: try again in a few minutes.";
        std::error_code ec;
        const fs::path dir = engineFolder() / "update", f = dir / fs::u8path(n);
        fs::create_directories(dir, ec);
        std::ofstream o(f, std::ios::binary | std::ios::trunc);
        o.write(s.data(), (std::streamsize)s.size());
        o.close();
        if (!o) return std::string("!") + "Writing failed: is the disk full?";
#ifdef _WIN32
        // only from whoever has made this copy
        if (const std::string me = signer(fs::u8path(exporter::selfPath()).wstring()); !me.empty() && signer(f.wstring()) != me) { fs::remove(f, ec); return std::string("!") + "The signature of the update is not the one of this program. It was not installed."; }
#endif
        return u8(f);
    });
}

void Updater::afterQuit() {
    if (!wantsQuit || ready.empty()) return;
#ifdef _WIN32
    if (kind() == Setup) ShellExecuteW(nullptr, L"open", fs::u8path(ready).wstring().c_str(), L"/SILENT /SUPPRESSMSGBOXES /NORESTART /relaunch=1", nullptr, SW_SHOWNORMAL);
    else if (kind() == Source) ShellExecuteW(nullptr, L"open", (fs::u8path(VEXA_SOURCE) / "update.bat").wstring().c_str(), std::wstring(news.commit.begin(), news.commit.end()).c_str(), fs::u8path(VEXA_SOURCE).wstring().c_str(), SW_SHOWNORMAL);
#endif
}

void Updater::list(float height) {
    ImGui::BeginChild("changes", ImVec2(0, height), ImGuiChildFlags_Borders);
    ImGui::PushTextWrapPos(0);
    if (news.changes.empty()) ImGui::TextDisabled("The list of changes is not available.");
    for (const std::string& c : news.changes) { ImGui::Bullet(); ImGui::SameLine(); ImGui::TextUnformatted(c.c_str()); }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
}

void Updater::frame() {
    using namespace std::chrono_literals;
    if (!started) {
        started = true;
        const double now = (double)std::time(nullptr);
        if (settings()["update_check"].boolean(true) && *VEXA_BUILD && !getenv("VXE_WINDOW") && !getenv("VXE_SHOT") && now - settings()["update_asked"].num(0) > 6 * 3600) { remember("update_asked", now); look(false); }
    }
    if (asking.valid() && asking.wait_for(0s) == std::future_status::ready) {
        news = asking.get();
        good = news.error.empty();
        said = !good ? T(news.error.c_str()) : news.none ? news.newer ? T("This copy is newer than the last published version.") : T("This is the newest version.") : T("A new version is available.");
        if (good && !news.none && (loud || settings()["update_skip"].str() != (news.commit.empty() ? news.changes.empty() ? "" : news.changes[0] : news.commit))) open = !loud;
    }
    if (loading.valid() && loading.wait_for(0s) == std::future_status::ready) {
        const std::string r = loading.get();
        good = r[0] != '!';
        if (!good) said = T(r.c_str() + 1);
        else if (kind() == Package) { said = T("The system now asks whether the update is to be installed."); if (installPackage) installPackage(r); }
        else { ready = r; wantsQuit = true; }
    }
    if (!open) return;
    const ImGuiViewport* v = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(v->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(620.0f, v->Size.x - 24), std::min(460.0f, v->Size.y - 24)));
    if (ImGui::Begin("New version of VX Engine", &open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextUnformatted(T("What has changed:"));
        const float low = 34 + ImGui::GetStyle().ItemSpacing.y * 2 + (said.empty() ? 0 : ImGui::CalcTextSize(said.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y + 6);
        list(-low);
        if (!said.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextColored(good ? ImVec4(0.7f, 0.73f, 0.78f, 1) : ImVec4(1, 0.5f, 0.42f, 1), "%s", said.c_str()); ImGui::PopTextWrapPos(); }
        const float third = (ImGui::GetContentRegionAvail().x - 16) / 3;
        if (loading.valid()) {
            char b[48];
            snprintf(b, sizeof b, "%.0f / %.0f MB", (double)got / 1e6, news.size / 1e6);
            ImGui::ProgressBar(news.size > 0 ? (float)((double)got / news.size) : 0, ImVec2(-1, 32), got ? b : T("Loading..."));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec(1, 0.15f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1));
            const bool yes = ImGui::Button((std::string(kind() == Page && !linux_ ? T("Open the download page") : T("Update")) + "###yes").c_str(), ImVec2(third, 32));
            ImGui::PopStyleColor(3);
            if (yes) take();
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Later", ImVec2(third, 32))) open = false;
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Skip this version", ImVec2(-1, 32))) { remember("update_skip", news.commit.empty() ? news.changes.empty() ? std::string() : news.changes[0] : news.commit); open = false; }
        }
    }
    ImGui::End();
}

void Updater::settingsRows(float width) {
    const bool now = stable();
    ImGui::SetNextItemWidth(std::min(300.0f, width));
    if (ImGui::BeginCombo("##channel", now ? T("Stable") : T("Nightly"))) {
        const auto choose = [&](const char* name, const char* about, bool on) {
            if (ImGui::Selectable(T(name), now == on) && now != on) { remember("update_channel", std::string(on ? "stable" : "nightly")); news = {}; said.clear(); remember("update_skip", std::string()); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(about));
        };
        choose("Stable", "Tested versions with a number. Fewer updates.", true);
        choose("Nightly", "The build of every change, as soon as it has passed the tests. May have rough edges.", false);
        ImGui::EndCombo();
    }
    if (ImGui::Button(asking.valid() ? T("Loading...") : T("Check for updates"))) look(true);
    if (!news.none && good && !news.error.size() && (news.commit.size() || news.changes.size())) {
        if (ImGui::GetItemRectSize().x + ImGui::CalcTextSize(T("Show changes and update...")).x + 30 < width) ImGui::SameLine();
        if (ImGui::Button("Show changes and update...")) open = true;
    }
    if (!said.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextColored(good ? ImVec4(0.7f, 0.73f, 0.78f, 1) : ImVec4(1, 0.5f, 0.42f, 1), "%s", said.c_str()); ImGui::PopTextWrapPos(); }
    if (!*VEXA_BUILD) ImGui::TextDisabled("This copy does not know its version, so updates cannot be compared.");
}

}  // namespace vxe
