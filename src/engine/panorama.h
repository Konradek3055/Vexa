// A photograph of all that is around a place (HDRI): .hdr files of Radiance, as Poly Haven and others give them away, or an ordinary picture twice as wide as high.
// It is the sky, the light and what mirrors in things. The sun in it is found and becomes a light of its own, so that things throw sharp shadows.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../core/vmath.h"

namespace vxe {

struct Panorama {
    std::string name;
    int w = 0, h = 0, mips = 1;
    std::vector<uint16_t> px;               // every mip, RGBA as half floats, linear; its brightness evened out
    V3 sun;                                 // towards the sun in the picture, or nothing
    float sunLight[3] = {0, 0, 0};          // how strongly it shines, in the measure of FrameData::sunColor before the power
    float aroundSun = 0;                    // how bright the sky beside it is
    float ground[3] = {0.3f, 0.3f, 0.3f};   // the colour of what lies below, as a surface
    int version = 0;                        // another number for every one
    /** Where a direction lies in it, and back. */
    static V3 direction(float u, float v);
};

/** nullptr: it cannot be read, the reason is in err. most: the widest it may be. */
std::shared_ptr<const Panorama> readPanorama(const std::vector<uint8_t>& bytes, const std::string& name, int most, std::string& err);
/** The same for an engine: as large as makes sense here, and the last ones are kept for the next engine. */
std::shared_ptr<const Panorama> keptPanorama(const std::vector<uint8_t>& bytes, const std::string& name, std::string& err);

}  // namespace vxe
