#include "signing.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace vxe::signing {

bool isThumb(const std::string& s) { return s.size() == 40 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); }); }

#ifdef _WIN32
namespace {

/** Runs a script of ours in PowerShell, which every Windows has, without a window. `file` and `thumb` go in as variables, never as a part of the script. false: it could not be started or took too long. */
bool shell(const char* script, const std::string& file, const std::string& thumb, std::string& out, const std::string& password = "") {
    wchar_t root[MAX_PATH];
    const UINT n = GetSystemDirectoryW(root, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    const std::wstring exe = std::wstring(root, n) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    // UTF-16 as base64: no quoting, no surprises
    static const wchar_t B[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string wide;
    for (const char* p = script; *p; p++) { wide += *p; wide += '\0'; }
    std::wstring line = L"\"" + exe + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand ";
    for (size_t i = 0; i < wide.size(); i += 3) {
        const unsigned a = (unsigned char)wide[i], b = i + 1 < wide.size() ? (unsigned char)wide[i + 1] : 0, c = i + 2 < wide.size() ? (unsigned char)wide[i + 2] : 0;
        line += B[a >> 2]; line += B[(a & 3) << 4 | b >> 4];
        line += i + 1 < wide.size() ? B[(b & 15) << 2 | c >> 6] : L'='; line += i + 2 < wide.size() ? B[c & 63] : L'=';
    }
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE in = nullptr, write = nullptr;
    if (!CreatePipe(&in, &write, &sa, 0)) return false;
    SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
    SetEnvironmentVariableW(L"VXE_SIGN_FILE", fs::u8path(file).c_str());
    SetEnvironmentVariableW(L"VXE_SIGN_THUMB", fs::u8path(thumb).c_str());
    if (!password.empty()) { std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, password.data(), (int)password.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, password.data(), (int)password.size(), w.data(), (int)w.size()); SetEnvironmentVariableW(L"VXE_SIGN_PASS", w.c_str()); SecureZeroMemory(w.data(), w.size() * 2); }
    STARTUPINFOW si{};
    si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = write; si.hStdError = write;
    PROCESS_INFORMATION pi{};
    const bool ok = CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    SetEnvironmentVariableW(L"VXE_SIGN_FILE", nullptr);
    SetEnvironmentVariableW(L"VXE_SIGN_THUMB", nullptr);
    SetEnvironmentVariableW(L"VXE_SIGN_PASS", nullptr);
    CloseHandle(write);
    if (!ok) { CloseHandle(in); return false; }
    char buf[4096];
    for (DWORD got = 0; ReadFile(in, buf, sizeof buf, &got, nullptr) && got;) if (out.size() < 1u << 20) out.append(buf, got);
    CloseHandle(in);
    const bool ended = WaitForSingleObject(pi.hProcess, 10000) == WAIT_OBJECT_0;
    if (!ended) TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return ended;
}

/** The rest of the line that begins with a word. */
std::string after(const std::string& all, const std::string& word) {
    const size_t i = all.find(word);
    if (i == std::string::npos || (i && all[i - 1] != '\n')) return "";
    const size_t a = i + word.size(), b = all.find_first_of("\r\n", a);
    return all.substr(a, b == std::string::npos ? b : b - a);
}

}  // namespace

std::vector<Certificate> certificates() {
    std::string out;
    std::vector<Certificate> all;
    if (!shell("[Console]::OutputEncoding=[Text.Encoding]::UTF8; Get-ChildItem Cert:\\CurrentUser\\My -CodeSigningCert | Where-Object { $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } | "
               "ForEach-Object { $_.Thumbprint + '|' + $_.NotAfter.ToString('yyyy-MM-dd') + '|' + $_.GetNameInfo('SimpleName', $false) }", "", "", out)) return all;
    for (size_t i = 0; i < out.size();) {
        size_t e = out.find('\n', i);
        if (e == std::string::npos) e = out.size();
        std::string l = out.substr(i, e - i);
        while (!l.empty() && l.back() == '\r') l.pop_back();
        i = e + 1;
        if (l.size() > 52 && l[40] == '|' && l[51] == '|' && isThumb(l.substr(0, 40))) all.push_back({l.substr(0, 40), l.substr(52), l.substr(41, 10)});
    }
    return all;
}

std::string add(const std::string& file, const std::string& password, std::string& thumb) {
    std::string out;
    if (!shell("[Console]::OutputEncoding=[Text.Encoding]::UTF8; $ErrorActionPreference='Stop'; try { $a = @{ FilePath = $env:VXE_SIGN_FILE; CertStoreLocation = 'Cert:\\CurrentUser\\My' }; "
               "if ($env:VXE_SIGN_PASS) { $a.Password = ConvertTo-SecureString $env:VXE_SIGN_PASS -AsPlainText -Force }; "
               "$c = Import-PfxCertificate @a | Where-Object HasPrivateKey | Select-Object -First 1; if (-not $c) { 'error There is no key in this file' } "
               "elseif (-not ($c.EnhancedKeyUsageList | Where-Object ObjectId -eq '1.3.6.1.5.5.7.3.3')) { Remove-Item $c.PSPath; 'error This certificate is not made for signing code' } else { 'thumb ' + $c.Thumbprint } "
               "} catch { 'error ' + $_.Exception.Message }", file, "", out, password)) return "Windows PowerShell could not be started";
    if (const std::string e = after(out, "error "); !e.empty()) return e;
    thumb = after(out, "thumb ");
    return isThumb(thumb) ? "" : "Windows did not take the certificate";
}
std::string create(const std::string& name, std::string& thumb) {
    std::string clean, out;
    for (char c : name) if (std::isalnum((unsigned char)c) || c == ' ' || c == '-' || (c & 0x80)) clean += c;
    if (clean.empty()) clean = "Vexa test";
    if (!shell("[Console]::OutputEncoding=[Text.Encoding]::UTF8; $ErrorActionPreference='Stop'; try { $c = New-SelfSignedCertificate -Type CodeSigningCert -Subject ('CN=' + $env:VXE_SIGN_FILE) -CertStoreLocation Cert:\\CurrentUser\\My "
               "-NotAfter (Get-Date).AddYears(3) -KeyExportPolicy Exportable; 'thumb ' + $c.Thumbprint } catch { 'error ' + $_.Exception.Message }", clean, "", out)) return "Windows PowerShell could not be started";
    if (const std::string e = after(out, "error "); !e.empty()) return e;
    thumb = after(out, "thumb ");
    return isThumb(thumb) ? "" : "Windows did not make the certificate";
}
std::string remove(const std::string& thumb) {
    if (!isThumb(thumb)) return "The certificate is not chosen correctly";
    std::string out;
    if (!shell("try { Remove-Item ('Cert:\\CurrentUser\\My\\' + $env:VXE_SIGN_THUMB) -DeleteKey -ErrorAction Stop; 'done' } catch { 'error ' + $_.Exception.Message }", "", thumb, out)) return "Windows PowerShell could not be started";
    return after(out, "error ");
}

std::string sign(const std::string& program, const std::string& thumb, std::string& by, std::string& note) {
    if (!isThumb(thumb)) return "The certificate is not chosen correctly";
    std::string out;
    if (!shell("[Console]::OutputEncoding=[Text.Encoding]::UTF8; $ErrorActionPreference='Stop'; try { $c = Get-Item ('Cert:\\CurrentUser\\My\\' + $env:VXE_SIGN_THUMB); $s = $null; "
               "foreach ($t in 'http://timestamp.digicert.com','http://timestamp.sectigo.com','') { "
               "$a = @{ LiteralPath = $env:VXE_SIGN_FILE; Certificate = $c; HashAlgorithm = 'SHA256' }; if ($t) { $a.TimestampServer = $t }; "
               "try { $s = Set-AuthenticodeSignature @a } catch { $s = $null; $why = $_.Exception.Message; continue }; "
               "if ($s.SignerCertificate -and ($s.TimeStamperCertificate -or -not $t)) { break } }; "
               "if (-not $s -or -not $s.SignerCertificate) { 'error ' + $(if ($s) { $s.StatusMessage } else { $why }) } else { "
               "$v = Get-AuthenticodeSignature -LiteralPath $env:VXE_SIGN_FILE; if ($v.Status -eq 'HashMismatch' -or $v.Status -eq 'NotSigned') { 'error ' + $v.StatusMessage } else { "
               "'by ' + $v.SignerCertificate.GetNameInfo('SimpleName', $false); 'time ' + [bool]$v.TimeStamperCertificate; 'trust ' + ($v.Status -eq 'Valid') } } "
               "} catch { 'error ' + $_.Exception.Message }", program, thumb, out)) return "Windows PowerShell could not be started";
    if (const std::string e = after(out, "error "); !e.empty()) return e;
    by = after(out, "by ");
    if (by.empty()) return "Windows did not sign the program";
    if (after(out, "time ") != "True") note = "No time server answered: the signature is valid until the certificate expires.";
    if (after(out, "trust ") != "True") note += (note.empty() ? "" : " ") + std::string("Windows does not trust this certificate by itself (a self-signed one).");
    return "";
}
#else
std::vector<Certificate> certificates() { return {}; }
std::string add(const std::string&, const std::string&, std::string&) { return "Windows certificates can be added only on Windows"; }
std::string create(const std::string&, std::string&) { return "Windows certificates can be made only on Windows"; }
std::string remove(const std::string&) { return ""; }
std::string sign(const std::string&, const std::string&, std::string&, std::string&) { return "Windows programs can be signed only on Windows"; }
#endif

}  // namespace vxe::signing
