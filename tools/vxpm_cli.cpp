// vxpm: the package manager of VX as a program of its own (what pip is to Python).
// It only manages packages: `vxpm script.vx` is an unknown command. The work is done by the library module `vxpm`,
// run by the vx that lies beside this program (or, when there is none, the first one in PATH).
#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>

static std::wstring quoted(const std::wstring& a) {        // the rules CommandLineToArgvW reads
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring r = L"\"";
    size_t slashes = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { slashes++; continue; }
        r.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        r += c;
    }
    return r.append(slashes * 2, L'\\') + L"\"";
}

int wmain(int argc, wchar_t** argv) {
    std::wstring self(32768, L'\0');
    self.resize(GetModuleFileNameW(nullptr, self.data(), (DWORD)self.size()));
    const std::wstring beside = self.substr(0, self.find_last_of(L"\\/") + 1) + L"vx.exe";
    std::wstring found = beside;
    if (GetFileAttributesW(beside.c_str()) == INVALID_FILE_ATTRIBUTES) {
        wchar_t path[32768];
        if (!SearchPathW(nullptr, L"vx.exe", nullptr, 32768, path, nullptr)) { fputs("vxpm: vx.exe was not found beside vxpm or in PATH\n", stderr); return 1; }
        found = path;
    }
    std::wstring line = quoted(found);
    int i = 1;
    if (i + 1 < argc && std::wstring(argv[i]) == L"--profile") { line += L" --profile " + quoted(argv[i + 1]); i += 2; }       // what packages with C code need: vxpm --profile trusted …
    line += L" pm";
    if (i == argc) line += L" help";
    for (; i < argc; i++) line += L" " + quoted(argv[i]);
    SetConsoleCtrlHandler([](DWORD) -> BOOL { return TRUE; }, TRUE);        // Ctrl+C is for vx; this program waits for its answer
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(found.c_str(), line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) { fprintf(stderr, "vxpm: cannot start vx (error %lu)\n", GetLastError()); return 1; }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    return (int)code;
}
#else
#include <climits>
#include <cstdlib>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

int main(int argc, char** argv) {
    std::string self;
#ifdef __APPLE__
    char raw[PATH_MAX];
    uint32_t size = sizeof raw;
    if (!_NSGetExecutablePath(raw, &size)) self = raw;
#else
    self = "/proc/self/exe";
#endif
    if (char* real = realpath(self.c_str(), nullptr)) { self = real; free(real); } else self.clear();
    const std::string beside = self.substr(0, self.rfind('/') + 1) + "vx";
    std::vector<char*> args{(char*)"vx"};
    int i = 1;
    if (i + 1 < argc && std::string(argv[i]) == "--profile") { args.push_back(argv[i]); args.push_back(argv[i + 1]); i += 2; }  // what packages with C code need: vxpm --profile trusted …
    args.push_back((char*)"pm");
    if (i == argc) args.push_back((char*)"help");
    for (; i < argc; i++) args.push_back(argv[i]);
    args.push_back(nullptr);
    if (!self.empty()) execv(beside.c_str(), args.data());
    execvp("vx", args.data());
    fputs("vxpm: vx was not found beside vxpm or in PATH\n", stderr);
    return 1;
}
#endif
