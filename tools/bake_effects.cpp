// Works out the moving pictures of smoke and fire in assets/vx/effects: a real simulation of a gas (Stam's stable fluids with MacCormack advection,
// an exact pressure by Fourier transforms, swirls kept alive by vorticity confinement), drawn from the front and lit from six sides.
//   g++ -O3 -march=native -ffast-math -fopenmp -std=c++20 -Ibuild/_deps/glfw-src/deps tools/bake_effects.cpp -o bake && ./bake smoke 128 assets/vx/effects
// Every sheet has 8 × 8 pictures. <name>_a.png: light from the right, the left, the top; a: how much it hides. <name>_b.png: light from below, from the eye, from behind; a: heat.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using C = std::complex<float>;
using Grid = std::vector<float>;
static int N = 128;
static size_t at(int x, int y, int z) { return ((size_t)z * N + y) * N + x; }
static int wrap(int i) { return i & (N - 1); }

/** Between the cells; the box goes on at its other side. */
static float take(const Grid& g, float x, float y, float z) {
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const float a = x - fx, b = y - fy, c = z - fz;
    const int x0 = wrap((int)fx), y0 = wrap((int)fy), z0 = wrap((int)fz), x1 = wrap(x0 + 1), y1 = wrap(y0 + 1), z1 = wrap(z0 + 1);
    const float p = g[at(x0, y0, z0)] * (1 - a) + g[at(x1, y0, z0)] * a, q = g[at(x0, y1, z0)] * (1 - a) + g[at(x1, y1, z0)] * a;
    const float r = g[at(x0, y0, z1)] * (1 - a) + g[at(x1, y0, z1)] * a, s = g[at(x0, y1, z1)] * (1 - a) + g[at(x1, y1, z1)] * a;
    return (p * (1 - b) + q * b) * (1 - c) + (r * (1 - b) + s * b) * c;
}

static void fft(C* d, int n, bool back) {
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(d[i], d[j]); }
    for (int len = 2; len <= n; len <<= 1) {
        const float w = (back ? 2 : -2) * 3.14159265f / (float)len;
        for (int k = 0; k < len / 2; k++) {
            const C t = std::polar(1.0f, w * (float)k);
            for (int i = k; i < n; i += len) { const C u = d[i], v = d[i + len / 2] * t; d[i] = u + v; d[i + len / 2] = u - v; }
        }
    }
}
static void fft3(std::vector<C>& d, bool back) {
    #pragma omp parallel
    {
        std::vector<C> line((size_t)N * 16);
        #pragma omp for
        for (int i = 0; i < N * N; i++) fft(&d[(size_t)i * N], N, back);
        for (int axis = 1; axis < 3; axis++) {
            const size_t step = axis == 1 ? (size_t)N : (size_t)N * N;
            #pragma omp for
            for (int o = 0; o < N; o++) for (int x0 = 0; x0 < N; x0 += 16) {
                const size_t from = axis == 1 ? (size_t)o * N * N : (size_t)o * N;
                const int m = std::min(16, N - x0);
                for (int i = 0; i < N; i++) for (int k = 0; k < m; k++) line[(size_t)k * N + i] = d[from + i * step + x0 + k];
                for (int k = 0; k < m; k++) fft(&line[(size_t)k * N], N, back);
                for (int i = 0; i < N; i++) for (int k = 0; k < m; k++) d[from + i * step + x0 + k] = line[(size_t)k * N + i];
            }
        }
    }
}

static uint32_t hashed(int x, int y, int z, int s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 3266489917u + (uint32_t)s * 1274126177u; h = (h ^ (h >> 15)) * 2246822519u; h = (h ^ (h >> 13)) * 3266489917u; return h ^ (h >> 16); }
static float noise(float x, float y, float z, int s) {
    const int i = (int)std::floor(x), j = (int)std::floor(y), k = (int)std::floor(z);
    float a = x - i, b = y - j, c = z - k;
    a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); c = c * c * (3 - 2 * c);
    auto v = [&](int u, int w, int t) { return (float)(hashed(i + u, j + w, k + t, s) & 0xffff) / 32767.5f - 1; };
    auto m = [](float p, float q, float t) { return p + (q - p) * t; };
    return m(m(m(v(0, 0, 0), v(1, 0, 0), a), m(v(0, 1, 0), v(1, 1, 0), a), b), m(m(v(0, 0, 1), v(1, 0, 1), a), m(v(0, 1, 1), v(1, 1, 1), a), b), c);
}
static float rough(float x, float y, float z, int s, int octaves = 4) { float r = 0, w = 0.5f; for (int i = 0; i < octaves; i++) { r += noise(x, y, z, s + i) * w; x *= 2.03f; y *= 2.01f; z *= 1.98f; w *= 0.55f; } return r; }

struct Gas {
    Grid u, v, w, dens, heat, fuel, grow;
    explicit Gas(size_t n) : u(n), v(n), w(n), dens(n), heat(n), fuel(n), grow(n) {}
};

/** Carries a field along with the gas, forth and back again to see the mistake and take it out (MacCormack), never beyond what was there. */
static void carry(Grid& g, const Gas& a, float dt) {
    static Grid once, out;
    once.resize(g.size()); out.resize(g.size());
    #pragma omp parallel for
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const size_t i = at(x, y, z);
        const float mx = x - a.u[i] * dt * 0.5f, my = y - a.v[i] * dt * 0.5f, mz = z - a.w[i] * dt * 0.5f;
        once[i] = take(g, x - take(a.u, mx, my, mz) * dt, y - take(a.v, mx, my, mz) * dt, z - take(a.w, mx, my, mz) * dt);
    }
    #pragma omp parallel for
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const size_t i = at(x, y, z);
        const float mx = a.u[i] * dt, my = a.v[i] * dt, mz = a.w[i] * dt;
        const float back = take(once, x + mx, y + my, z + mz);
        const float px = x - mx, py = y - my, pz = z - mz;
        const int x0 = (int)std::floor(px), y0 = (int)std::floor(py), z0 = (int)std::floor(pz);
        float lo = 1e9f, hi = -1e9f;
        for (int k = 0; k < 8; k++) { const float t = g[at(wrap(x0 + (k & 1)), wrap(y0 + (k >> 1 & 1)), wrap(z0 + (k >> 2)))]; lo = std::min(lo, t); hi = std::max(hi, t); }
        out[i] = std::clamp(once[i] + (g[i] - back) * 0.5f, lo, hi);
    }
    g.swap(out);
}

/** Makes the gas flow around itself: takes out what would press it together, but lets it grow where `grow` says so. */
static void press(Gas& a) {
    static std::vector<C> p, q;                             // two real fields in one transform: u + i v, w + i grow
    const size_t n = a.u.size();
    p.resize(n); q.resize(n);
    #pragma omp parallel for
    for (long i = 0; i < (long)n; i++) { p[i] = {a.u[i], a.v[i]}; q[i] = {a.w[i], a.grow[i]}; }
    fft3(p, false); fft3(q, false);
    static std::vector<C> pp, qq;
    pp.resize(n); qq.resize(n);
    #pragma omp parallel for
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const size_t i = at(x, y, z), j = at(wrap(-x), wrap(-y), wrap(-z));
        const C I(0, 1);
        C U = (p[i] + std::conj(p[j])) * 0.5f, V = (p[i] - std::conj(p[j])) * -0.5f * I, W = (q[i] + std::conj(q[j])) * 0.5f, G = (q[i] - std::conj(q[j])) * -0.5f * I;
        const float t = 2 * 3.14159265f / (float)N, kx = t * (x < N / 2 ? x : x == N / 2 ? 0 : x - N), ky = t * (y < N / 2 ? y : y == N / 2 ? 0 : y - N), kz = t * (z < N / 2 ? z : z == N / 2 ? 0 : z - N);
        const float kk = kx * kx + ky * ky + kz * kz;
        if (kk > 0) {
            const C d = (U * kx + V * ky + W * kz + I * G) / kk;    // i k·u = grow
            const float calm = std::exp(-kk * 0.012f);
            U = (U - d * kx) * calm; V = (V - d * ky) * calm; W = (W - d * kz) * calm;
        } else U = V = W = 0;
        pp[i] = U + I * V; qq[i] = W;
    }
    fft3(pp, true); fft3(qq, true);
    const float s = 1.0f / (float)n;
    #pragma omp parallel for
    for (long i = 0; i < (long)n; i++) { a.u[i] = pp[i].real() * s; a.v[i] = pp[i].imag() * s; a.w[i] = qq[i].real() * s; }
}

/** Swirls that the grid would smear away are turned a little faster. */
static void swirl(Gas& a, float much, float dt) {
    static Grid cx, cy, cz, cl;
    const size_t n = a.u.size();
    cx.resize(n); cy.resize(n); cz.resize(n); cl.resize(n);
    #pragma omp parallel for
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const size_t i = at(x, y, z), r = at(wrap(x + 1), y, z), l = at(wrap(x - 1), y, z), t = at(x, wrap(y + 1), z), b = at(x, wrap(y - 1), z), f = at(x, y, wrap(z + 1)), k = at(x, y, wrap(z - 1));
        cx[i] = (a.w[t] - a.w[b] - a.v[f] + a.v[k]) * 0.5f; cy[i] = (a.u[f] - a.u[k] - a.w[r] + a.w[l]) * 0.5f; cz[i] = (a.v[r] - a.v[l] - a.u[t] + a.u[b]) * 0.5f;
        cl[i] = std::sqrt(cx[i] * cx[i] + cy[i] * cy[i] + cz[i] * cz[i]);
    }
    #pragma omp parallel for
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const size_t i = at(x, y, z);
        float gx = cl[at(wrap(x + 1), y, z)] - cl[at(wrap(x - 1), y, z)], gy = cl[at(x, wrap(y + 1), z)] - cl[at(x, wrap(y - 1), z)], gz = cl[at(x, y, wrap(z + 1))] - cl[at(x, y, wrap(z - 1))];
        const float m = 1.0f / (std::sqrt(gx * gx + gy * gy + gz * gz) + 1e-5f), s = much * dt * std::min(1.0f, a.dens[i] * 4 + a.heat[i] * 4);
        gx *= m; gy *= m; gz *= m;
        a.u[i] += (gy * cz[i] - gz * cy[i]) * s; a.v[i] += (gz * cx[i] - gx * cz[i]) * s; a.w[i] += (gx * cy[i] - gy * cx[i]) * s;
    }
}

int main(int argc, char** argv) {
    const std::string kind = argc > 1 ? argv[1] : "smoke";
    if (argc > 2) N = std::atoi(argv[2]);
    const std::string folder = argc > 3 ? argv[3] : ".";
    const int size = argc > 4 ? std::atoi(argv[4]) : 192, frames = 64, seed = argc > 5 ? std::atoi(argv[5]) : 3;
    const bool fire = kind == "fire";
    const size_t n = (size_t)N * N * N;
    const float S = (float)N;
    Gas a(n);
    #pragma omp parallel for
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const size_t i = at(x, y, z);
        const float px = (x + 0.5f) / S - 0.5f, py = (y + 0.5f) / S - (fire ? 0.26f : 0.42f), pz = (z + 0.5f) / S - 0.5f;
        const float r = std::sqrt(px * px + py * py * (fire ? 1.5f : 1.0f) + pz * pz), bumps = rough(px * 11, py * 11, pz * 11, seed);
        const float in = std::clamp((0.1f + bumps * (fire ? 0.06f : 0.09f) - r) * (fire ? 60 : 34), 0.0f, 1.0f);
        a.dens[i] = fire ? 0 : in * (0.75f + 0.5f * rough(px * 25, py * 25, pz * 25, seed + 20));
        a.heat[i] = in * (0.8f + 0.5f * rough(px * 17, py * 17, pz * 17, seed + 40));
        a.fuel[i] = fire ? in : 0;
        const float push = S * (fire ? 0.35f : 0.6f) * std::clamp((0.2f - r) * 20, 0.0f, 1.0f);
        a.u[i] = rough(px * 9, py * 9, pz * 9, seed + 60) * push; a.v[i] = rough(px * 9, py * 9, pz * 9, seed + 70) * push; a.w[i] = rough(px * 9, py * 9, pz * 9, seed + 80) * push;
    }
    const int steps = 3;
    const float dt = (fire ? 0.66f : 1.0f) / (float)(frames * steps);
    std::vector<Grid> dens(frames), heat(frames);
    for (int f = 0; f < frames; f++) {
        for (int s = 0; s < steps; s++) {
            const float t = (float)(f * steps + s) * dt;
            #pragma omp parallel for
            for (long i = 0; i < (long)n; i++) {
                const float burnt = fire ? std::min(a.fuel[i], dt * 3.2f * std::min(1.0f, a.heat[i] * 3)) : 0;
                a.fuel[i] -= burnt;
                a.heat[i] = fire ? std::min(1.4f, a.heat[i] + burnt * 1.9f) : a.heat[i];
                a.dens[i] += burnt * 0.32f;
                a.grow[i] = fire ? burnt / dt * 1.9f : a.dens[i] * 13 * std::exp(-t * 11);
                a.v[i] += dt * S * (fire ? 10.0f : 2.6f) * a.heat[i];
            }
            // the air around it is not still either
            const float gust = S * dt * (fire ? 9.0f : 8.0f), k = (fire ? 7 : 9) / S;
            #pragma omp parallel for
            for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
                const size_t i = at(x, y, z);
                if (a.dens[i] + a.heat[i] < 0.01f) continue;
                a.u[i] += rough(x * k, y * k - t * 4, z * k, seed + 100, 3) * gust; a.v[i] += rough(x * k, y * k - t * 4, z * k, seed + 110, 3) * gust; a.w[i] += rough(x * k, y * k - t * 4, z * k, seed + 120, 3) * gust;
            }
            const float t0 = t;
            swirl(a, fire ? S * 0.16f : S * 0.1f, dt);
            press(a);
            Grid u = a.u, v = a.v, w = a.w;
            carry(u, a, dt); carry(v, a, dt); carry(w, a, dt);
            carry(a.dens, a, dt); carry(a.heat, a, dt); if (fire) carry(a.fuel, a, dt);
            a.u.swap(u); a.v.swap(v); a.w.swap(w);
            #pragma omp parallel for
            for (long i = 0; i < (long)n; i++) {
                const float h = a.heat[i];
                a.heat[i] = fire ? std::max(0.0f, h - dt * (1.1f + 4.5f * h * h * h)) : h * (1 - dt * 2.4f);
                a.dens[i] = std::max(0.0f, a.dens[i] * (1 - dt * (fire ? 1.2f : 0.5f)) - dt * (fire ? 0.02f : 0.05f + 0.25f * t0 * t0));
            }
        }
        dens[f] = a.dens; heat[f] = a.heat;
        double sum = 0, hot = 0; for (float x : a.dens) sum += x; for (float x : a.heat) hot = std::max(hot, (double)x);
        std::printf("%d: %.0f smoke, %.2f hottest\n", f, sum, hot); std::fflush(stdout);
    }

    // the camera goes along: where the middle is and how wide it is
    std::vector<float> cx(frames), cy(frames), half(frames);
    for (int f = 0; f < frames; f++) {
        double sx = 0, sy = 0, sw = 0;
        auto weight = [&](size_t i) { return (double)std::min(1.0f, dens[f][i] * 3 + std::max(0.0f, heat[f][i] - 0.1f) * (fire ? 3 : 0)); };
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { const double w = weight(at(x, y, z)); sx += w * x; sy += w * y; sw += w; }
        cx[f] = sw > 1 ? (float)(sx / sw) : cx[std::max(0, f - 1)]; cy[f] = sw > 1 ? (float)(sy / sw) : cy[std::max(0, f - 1)];
        std::vector<double> ring((size_t)N, 0);
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) ring[(size_t)std::min(N - 1.0f, std::max(std::fabs(x - cx[f]), std::fabs(y - cy[f])))] += weight(at(x, y, z));
        double so = 0; int r = 0; for (; r < N && so < sw * 0.995; r++) so += ring[(size_t)r];
        half[f] = sw > 1 ? (float)r + 1.5f : half[std::max(0, f - 1)];
    }
    auto smooth = [&](std::vector<float>& v) { for (int k = 0; k < 40; k++) { std::vector<float> o = v; for (int f = 0; f < frames; f++) v[f] = (o[std::max(0, f - 1)] + o[f] * 2 + o[std::min(frames - 1, f + 1)]) / 4; } };
    smooth(cx); smooth(cy); smooth(half);
    float widest = 0; for (float h : half) widest = std::max(widest, h);

    std::vector<uint8_t> A((size_t)size * size * 64 * 4), B(A.size());
    const float thick = (fire ? 26.0f : 34.0f) / S;
    for (int f = 0; f < frames; f++) {
        const Grid& d = dens[f];
        // how much light comes through from each side; what is scattered often reaches deeper
        std::vector<Grid> lit(6, Grid(n));
        for (int side = 0; side < 6; side++) {
            const int axis = side / 2; const bool up = side % 2;    // light that comes from +x, −x, +y, −y, +z, −z
            #pragma omp parallel for
            for (int p = 0; p < N; p++) for (int q = 0; q < N; q++) {
                float deep = 0;
                for (int k = 0; k < N; k++) {
                    const int m = up ? k : N - 1 - k;
                    const size_t i = axis == 0 ? at(m, p, q) : axis == 1 ? at(p, m, q) : at(p, q, m);
                    deep += d[i] * thick * 0.5f;
                    lit[side][i] = 0.68f * std::exp(-deep) + 0.32f * std::exp(-deep * 0.22f);
                    deep += d[i] * thick * 0.5f;
                }
            }
        }
        const float h = half[f] * 1.06f, cz = S * 0.5f;
        #pragma omp parallel for
        for (int py = 0; py < size; py++) for (int px = 0; px < size; px++) {
            const float x = cx[f] + ((px + 0.5f) / size * 2 - 1) * h, y = cy[f] - ((py + 0.5f) / size * 2 - 1) * h;
            float see = 1, sum[6] = {}, glow = 0;
            const float step = 0.75f;
            for (float z = S - 1; z > 0; z -= step) {
                const float s = take(d, x - 0.5f, y - 0.5f, z - 0.5f), hot = fire ? take(heat[f], x - 0.5f, y - 0.5f, z - 0.5f) : 0;
                if (hot > 0.02f) glow += see * std::pow(hot, 2.2f) * step / S;
                if (s < 0.002f) continue;
                const float part = see * (1 - std::exp(-s * thick * step));
                for (int k = 0; k < 6; k++) sum[k] += part * take(lit[k], x - 0.5f, y - 0.5f, z - 0.5f);
                see *= std::exp(-s * thick * step);
                if (see < 0.004f) break;
            }
            (void)cz;
            const float edge = std::clamp((1 - std::max(std::fabs((px + 0.5f) / size * 2 - 1), std::fabs((py + 0.5f) / size * 2 - 1))) * 14, 0.0f, 1.0f);
            const float alpha = (1 - see) * edge, full = std::max(1 - see, 1e-4f);
            const size_t o = (((size_t)(f / 8) * size + py) * size * 8 + (f % 8) * size + px) * 4;
            auto byte = [](float v) { return (uint8_t)std::clamp(v * 255 + 0.5f, 0.0f, 255.0f); };
            // 0 +x right, 1 −x left, 2 +y top, 3 −y below, 4 +z the eye, 5 −z behind
            A[o] = byte(sum[0] / full); A[o + 1] = byte(sum[1] / full); A[o + 2] = byte(sum[2] / full); A[o + 3] = byte(alpha);
            B[o] = byte(sum[3] / full); B[o + 1] = byte(sum[4] / full); B[o + 2] = byte(sum[5] / full); B[o + 3] = byte(std::sqrt(std::min(1.0f, glow * (fire ? 3.0f : 0) * edge)));
        }
    }
    // what is not there takes the colour of what is near it, so nothing dark comes in at the edges when the pictures are made smaller
    for (auto* m : {&A, &B}) for (size_t i = 0; i < m->size() / 4; i++) if (A[i * 4 + 3] == 0) for (int k = 0; k < 3; k++) (*m)[i * 4 + k] = 200;
    stbi_write_png_compression_level = 9;
    stbi_write_png((folder + "/" + kind + "_a.png").c_str(), size * 8, size * 8, 4, A.data(), size * 32);
    stbi_write_png((folder + "/" + kind + "_b.png").c_str(), size * 8, size * 8, 4, B.data(), size * 32);
    std::printf("widths:"); for (int f = 0; f < frames; f += 8) std::printf(" %.2f", half[f] / widest); std::printf("\n");
}
