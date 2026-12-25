#include "net.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#elif !defined(__ANDROID__)
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace vxe {

#ifdef __ANDROID__
std::string (*fetchByApp)(const std::string&, const std::string&, uint64_t) = nullptr;
#endif

static bool plainUrl(const std::string& u) {
    if (u.rfind("https://", 0) != 0 || u.size() > 2000) return false;
    return std::all_of(u.begin(), u.end(), [](unsigned char c) { return std::isalnum(c) || strchr("-._~:/%+?&=", c); });
}

std::string fetch(const std::string& url, std::string& out, uint64_t most, std::atomic<uint64_t>* so) {
    out.clear();
    if (!plainUrl(url)) return "This address cannot be loaded";
#ifdef _WIN32
    const size_t slash = url.find('/', 8);
    const std::wstring host(url.begin() + 8, slash == std::string::npos ? url.end() : url.begin() + (long long)slash), path = slash == std::string::npos ? L"/" : std::wstring(url.begin() + (long long)slash, url.end());
    // the library is loaded when it is needed, so that the engine does not depend on it
    static HMODULE dll = LoadLibraryExW(L"winhttp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return "No connection to the internet";
#define FN(name) const auto p##name = (decltype(&name))(void*)GetProcAddress(dll, #name)
    FN(WinHttpOpen); FN(WinHttpConnect); FN(WinHttpOpenRequest); FN(WinHttpSendRequest); FN(WinHttpReceiveResponse); FN(WinHttpQueryHeaders); FN(WinHttpReadData); FN(WinHttpCloseHandle); FN(WinHttpSetTimeouts);
#undef FN
    HINTERNET s = pWinHttpOpen(L"Vexa", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), c = nullptr, r = nullptr;
    if (s) pWinHttpSetTimeouts(s, 8000, 8000, 15000, 30000);
    if (s) c = pWinHttpConnect(s, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (c) r = pWinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    std::string err = "No connection to the internet";
    if (r && pWinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && pWinHttpReceiveResponse(r, nullptr)) {
        DWORD status = 0, n = sizeof status;
        pWinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr);
        err = status == 200 ? "" : status == 404 ? NOT_THERE : "The server answered with error " + std::to_string(status);
        std::string part(1 << 16, 0);
        while (err.empty()) {
            DWORD got = 0;
            if (!pWinHttpReadData(r, part.data(), (DWORD)part.size(), &got)) { err = "The connection was interrupted"; break; }
            if (!got) break;
            out.append(part.data(), got);
            if (so) *so += got;
            if (out.size() > most) err = "The file is too large";
        }
    }
    for (HINTERNET h : {r, c, s}) if (h) pWinHttpCloseHandle(h);
    if (!err.empty()) out.clear();
    return err;
#elif defined(__ANDROID__)
    if (!fetchByApp) return "Downloading is not available on this device";
    static std::atomic<int> turn{0};
    std::error_code ec;
    const std::filesystem::path f = std::filesystem::current_path(ec) / ("load" + std::to_string(++turn) + ".part");
    std::string err = fetchByApp(url, f.string(), most);
    if (std::ifstream in(f, std::ios::binary); err.empty() && in) out.assign(std::istreambuf_iterator<char>(in), {});
    else if (err.empty()) err = "The connection was interrupted";
    if (so) *so += out.size();
    std::filesystem::remove(f, ec);
    return err;
#else
    // curl of the system, without a shell
    int p[2];
    if (pipe(p)) return "No connection to the internet";
    const pid_t child = fork();
    if (child < 0) { close(p[0]); close(p[1]); return "No connection to the internet"; }
    if (!child) {
        dup2(p[1], 1);
        close(p[0]); close(p[1]);
        const int none = open("/dev/null", O_WRONLY);
        if (none >= 0) dup2(none, 2);
        execlp("curl", "curl", "-sSfL", "--proto", "=https", "--proto-redir", "=https", "--max-redirs", "3", "--connect-timeout", "8", "--max-time", "300", "--", url.c_str(), (char*)nullptr);
        _exit(127);
    }
    close(p[1]);
    char b[65536];
    bool big = false;
    for (ssize_t n; (n = ::read(p[0], b, sizeof b)) > 0;) { out.append(b, (size_t)n); if (so) *so += (uint64_t)n; if (out.size() > most) { big = true; kill(child, SIGTERM); break; } }
    close(p[0]);
    int how = 0;
    waitpid(child, &how, 0);
    if (!big && WIFEXITED(how) && WEXITSTATUS(how) == 0) return "";
    out.clear();
    return big ? "The file is too large" : WIFEXITED(how) && WEXITSTATUS(how) == 22 ? NOT_THERE : WIFEXITED(how) && WEXITSTATUS(how) == 127 ? "curl is needed to download plugins" : "No connection to the internet";
#endif
}

}  // namespace vxe
