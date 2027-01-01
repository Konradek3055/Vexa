// The mesh that rays see of a liquid: closed, its sides look outwards, and it holds about as much as the drops do.
#include <cmath>
#include <cstdio>
#include <map>

#include "render/wetskin.h"
using namespace vxe;

int main() {
    constexpr float GAP = .06f;
    std::vector<float> drops;
    for (int x = 0; x < 40; x++) for (int y = 0; y < 15; y++) for (int z = 0; z < 40; z++) for (const float q : {(float)x * GAP, (float)y * GAP, (float)z * GAP, GAP, 0.f, 0.f, 0.f, 2.f, 0.f, 1.f, 0.f, 1.f}) drops.push_back(q);
    const auto skins = wetSkins(drops, GAP, {1, 1, 1}, 30, 50000);
    if (skins.size() != 1 || skins[0].kind != 2) { printf("WRONG: %zu skins\n", skins.size()); return 1; }
    const auto& v = skins[0].verts;
    const auto& i = skins[0].idx;
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    double volume = 0;
    const auto at = [&](uint32_t k) { return V3(v[k * 8], v[k * 8 + 1], v[k * 8 + 2]); };
    for (size_t k = 0; k + 2 < i.size(); k += 3) {
        for (size_t j = 0; j < 3; j++) edges[{i[k + j], i[k + (j + 1) % 3]}]++;
        volume += (double)at(i[k]).dot(at(i[k + 1]).cross(at(i[k + 2]))) / 6;
    }
    int open = 0;
    for (const auto& [e, n] : edges) open += !edges.count({e.second, e.first});
    const double want = 24000 * std::pow((double)GAP, 3);
    const bool few = wetSkins(drops, GAP, {1, 1, 1}, 30, 100)[0].idx.size() <= 300, far = wetSkins(drops, GAP, {100, 0, 0}, 30, 50000).empty();
    const bool good = !open && std::abs(volume / want - 1) < .15 && few && far;
    printf("wet skin: %zu triangles, %.2f of %.2f m3, %d open edges: %s\n", i.size() / 3, volume, want, open, good ? "all right" : "WRONG");
    return !good;
}
