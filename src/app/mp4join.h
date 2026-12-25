// Puts .mp4 files one behind the other without touching their pictures: a long film is written in short parts, so that an interrupted one can go on.
#pragma once

#include <string>
#include <vector>

namespace vxe {

/** The pictures in a finished .mp4; 0: it has none, or it is broken. */
int mp4Frames(const std::string& path);
/** `parts` in their order become `out`, with the sound of `sound` (an .mp4 or .m4a, or empty). All parts come from the same encoder with the same choices. "" or what went wrong. */
std::string joinMp4(const std::vector<std::string>& parts, const std::string& sound, double fps, const std::string& out);

}  // namespace vxe
