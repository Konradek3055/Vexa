// The library: photographed materials, models and skies (Poly Haven, CC0). The list and the previews come with the program (examples/library); the files
// themselves are fetched from Poly Haven: all at once by get_assets.bat or in the panel, or each one when it is wanted.
#pragma once
#include <atomic>
#include <string>
#include <vector>

#include "../../src/core/json.h"

namespace vxe::shelf {

struct Item { std::string id, kind, category, name, author, words; Json files; double relief = 0, size = 1, triangles = 0, bytes = 0; };
/** What there is; empty when the list is missing. Read once. */
const std::vector<Item>& items();
const Item* find(const std::string& id);
/** The folder with all files of it, or "". */
std::string folderOf(const Item& i);
/** Gets it into the folder `to`/id: "" or an error. Every file is compared with its SHA-256. `got` grows by the bytes. */
std::string download(const Item& i, const std::string& to, std::atomic<uint64_t>* got = nullptr);
std::string userLibrary();
struct Fetching { std::atomic<uint64_t> got{0}, of{0}; std::atomic<bool> stop{false}; };
/** All of one kind, or everything ("") that is not there yet. */
std::string fetchAll(const std::string& to, const std::string& kind, Fetching& p);
/** Copies it into the project. name: the material, or the file of the model or sky. */
std::string place(const Item& i, Json& proj, const std::string& projectPath, std::string& name);

}  // namespace vxe::shelf
