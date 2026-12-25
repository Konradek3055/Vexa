// Files from the internet for the plugin catalogue: https only, by the system's own library, and only when the user asks for it.
#pragma once
#include <cstdint>
#include <string>

namespace vxe {
/** GET. "" or an error. Not on phones. */
std::string fetch(const std::string& url, std::string& out, uint64_t most = 256ull << 20);
}
