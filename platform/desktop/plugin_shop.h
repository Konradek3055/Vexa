// Where plugins come from: those that come with the program (examples/plugins), those that the user has downloaded or opened (his folder), and the
// catalogue on GitHub, which is asked only when the user wants to see it.
#pragma once
#include <string>
#include <vector>

#include "../../src/app/plugins.h"

namespace vxe::shop {

struct Offer {
    Json info;
    std::string folder;             // here on this computer, or ""
    std::string online;             // the version of the catalogue, or ""
    Json files;                     // of the catalogue: path → {size, sha256}
    std::string from;               // of the catalogue: where they lie
    double size = 0;
};
std::string userPlugins();
/** What there is on this computer, by id; the newest version of each. */
std::vector<Offer> here();
/** Asks the catalogue; adds what is only there. "" or an error. */
std::string ask(std::vector<Offer>& all);
/** Downloads one into the folder of the user. */
std::string download(const Offer& o);
/** The plugin and everything that it needs, in the order in which they have to be added; "" or an error. */
std::string withNeeds(const std::vector<Offer>& all, const Json& proj, const std::string& id, std::vector<const Offer*>& out);

}  // namespace vxe::shop
