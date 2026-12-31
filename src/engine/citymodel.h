// Houses of a real country from CityGML, as the files that stream_world() reads (stream.cpp says how they look).
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vxe {

/** The tiles: where their first corner lies in the coordinates of the survey (metres, east and north), and how long a side is. */
struct CityGrid { double west = 0, north = 0, tile = 2048; };
using CityTiles = std::map<std::pair<int, int>, std::string>;

/** The houses of one CityGML file (LoD1). Returns how many. */
size_t readBuildings(std::string_view gml, const CityGrid& g, CityTiles& out);
/** All of a ZIP file into <folder>/<x>_<z>.vxb; what lies there already is kept. Returns an error, or nothing. */
std::string storeBuildings(const std::string& zip, const std::string& folder, const CityGrid& g, size_t& made);

}  // namespace vxe
