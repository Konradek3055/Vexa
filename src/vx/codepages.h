// Single-byte text encodings: what the bytes 0x80-0xFF mean. The data is in codepages.cpp (generated).
#pragma once
#include <cstddef>
#include <cstdint>

namespace vx {

struct CodePage { const char* name; uint16_t high[128]; };         // 0 = undefined
struct CodePageName { const char* name; int page; };                // lower case, letters and digits only; sorted
extern const CodePage CODE_PAGES[];
extern const CodePageName CODE_PAGE_NAMES[];
extern const size_t CODE_PAGE_NAMES_N;

}  // namespace vx
