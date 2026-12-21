// Library modules written in VX, packed by tools/embed_lib.py.
#pragma once

namespace vx {

struct LibModule {
    const char* name;
    int level;                      // weakest profile that may import it: 0 sandbox, 1 standard, 2 trusted
    const char* const* parts;       // pieces of the source, ends with nullptr
};
extern const LibModule LIB_MODULES[];

}  // namespace vx
