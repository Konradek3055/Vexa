// Files from the internet for the plugin catalogue: https only, by the system's own library, and only when the user asks for it.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>

namespace vxe {
/** What fetch() says to 404. */
inline constexpr const char* NOT_THERE = "The server does not have this file";
/** GET. "" or an error. `got` grows with the bytes. */
std::string fetch(const std::string& url, std::string& out, uint64_t most = 256ull << 20, std::atomic<uint64_t>* got = nullptr);
#ifdef __ANDROID__
/** Java has the network there: the app says how (platform/android/app/main.cpp). Loads the address into the file; "" or an error. */
extern std::string (*fetchByApp)(const std::string& url, const std::string& file, uint64_t most);
#endif
}
