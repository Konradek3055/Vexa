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
std::string fetchKinds(const std::string& to, const std::vector<std::string>& kinds, Fetching& p);
/** The packs of the library: "material", "model", "sky". How much of each is here, and a fetch that goes on whatever window is open. */
struct Pack { const char *kind, *name; uint64_t bytes = 0, here = 0; int count = 0, have = 0; };
const std::vector<Pack>& packs(bool again = false);      // looked up at most every two seconds
/** Gets these kinds one after the other, beside the program. */
void get(const std::vector<std::string>& kinds);
void stopGetting();
/** 0 … 1 while something is fetched, else -1; `error`: why the last one ended early. */
float getting(std::string& error);
/** Deletes what was fetched of one kind. Projects have copies of their own. */
void removePack(const std::string& kind);

/** The items that a project uses: those whose folder library/id it names. */
std::vector<std::string> usedBy(const Json& proj);
/** Copies them into the folder of a project, after what is not here yet was fetched. "" or an error. With `fetch` off only those that are here; the others are left out of it and returned in `missing`. */
std::string bring(const std::vector<std::string>& ids, const std::string& projectFolder, Fetching& p, bool fetch = true, std::vector<std::string>* missing = nullptr);

/** Copies it into the project. name: the material, or the file of the model or sky. */
std::string place(const Item& i, Json& proj, const std::string& projectPath, std::string& name);

}  // namespace vxe::shelf
