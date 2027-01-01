// Small waves that things make: a sheet of numbers around the camera on which waves run, meet, and come back from what stands in the water. Wakes, rings of drops and foam come out of it by themselves.
#pragma once

#include <cstdint>
#include <vector>

namespace vxe {

class Ripples {
public:
    static constexpr int N = 256;
    static constexpr float CELL = 0.25f;                     // metres: the sheet is 64 m wide
    /** The sheet goes along with the camera; what leaves it is forgotten. */
    void follow(double x, double z);
    /** Something at a place, `radius` wide, presses the water down (or lifts it) by `deep` metres and stirs it: foam 0 … 1. */
    void press(float x, float z, float radius, float deep, float foam);
    void step(float seconds);
    /** Metres above the calm surface. */
    float at(float x, float z) const;
    bool awake() const { return alive; }
    void clear();
    /** Height and foam for the card: two halves for every cell, the first row is the one with the smallest z. And where the sheet begins. */
    void picture(std::vector<uint16_t>& out, float& x0, float& z0) const;
    unsigned changed = 0;                                    // counts up with every step

private:
    std::vector<float> h, v, f;
    std::vector<float> next;
    long long ox = 0, oz = 0;                                // the cell in the corner
    bool alive = false, placed = false;
    float rest = 0, still = 0;
    size_t cell(long long x, long long z) const { return (size_t)(z & (N - 1)) * N + (size_t)(x & (N - 1)); }
    bool inside(long long x, long long z) const { return x > ox && z > oz && x < ox + N - 1 && z < oz + N - 1; }
};

}  // namespace vxe
