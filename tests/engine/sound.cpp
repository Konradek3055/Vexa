// The mixer without a sound card: loops outlive many short sounds, loud mixes are not cut off, muffle takes the high notes, pitch is right.
#include "audio/audio.h"
#include <cmath>
#include <cstdio>
#include <cstring>

static std::shared_ptr<const std::vector<uint8_t>> tone(double hz, double seconds, double loud) {
    const int n = (int)(seconds * 44100);
    auto b = std::make_shared<std::vector<uint8_t>>(44 + n * 2);
    uint8_t* p = b->data();
    const auto u32 = [&](int at, uint32_t v) { std::memcpy(p + at, &v, 4); };
    const auto u16 = [&](int at, uint16_t v) { std::memcpy(p + at, &v, 2); };
    std::memcpy(p, "RIFF", 4); u32(4, 36 + n * 2); std::memcpy(p + 8, "WAVEfmt ", 8); u32(16, 16); u16(20, 1); u16(22, 1); u32(24, 44100); u32(28, 88200); u16(32, 2); u16(34, 16); std::memcpy(p + 36, "data", 4); u32(40, n * 2);
    for (int i = 0; i < n; i++) u16(44 + i * 2, (uint16_t)(int16_t)(std::sin(6.283185307 * hz * i / 44100) * loud * 32767));
    return b;
}
static float level(const std::vector<float>& v, double hz) {       // how much of one note is in it
    double a = 0, b = 0;
    const size_t n = v.size() / 2;
    for (size_t i = 0; i < n; i++) { a += v[i * 2] * std::sin(6.283185307 * hz * i / 44100); b += v[i * 2] * std::cos(6.283185307 * hz * i / 44100); }
    return (float)(2 * std::sqrt(a * a + b * b) / n);
}
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL %s\n", what); bad++; } }

int main() {
    using vxe::audio::Mixer;
    std::vector<float> out(44100 * 2);
    const auto run = [&](Mixer& m, int times = 1) { for (int i = 0; i < times; i++) m.mix(out.data(), 44100); };
    { Mixer m; m.setMaster(1); const int id = m.play(tone(200, 1, .2), 1, 0, 1, true, false); auto s = tone(900, .5, .01); for (int i = 0; i < 300; i++) m.play(s, 1, 0, 1, false, false);
      run(m, 3); check(m.playing(id), "a loop is thrown out by short sounds"); check(std::fabs(level(out, 200) - .2f) < .01f, "level of a loop"); }
    { Mixer m; m.setMaster(1); for (int i = 0; i < 12; i++) m.play(tone(300, 1, .5), 1, 0, 1, true, false); run(m, 2);
      float top = 0; int flat = 0; for (size_t i = 0; i < out.size(); i += 2) { top = std::max(top, std::fabs(out[i])); flat += std::fabs(out[i]) >= .984f; }
      check(top <= 1, "louder than the card can play"); check(flat < 44100 / 5, "waves are cut off"); check(level(out, 900) < .08f, "the limiter distorts"); }
    { Mixer m; m.setMaster(1); const int a = m.play(tone(100, 1, .2), 1, 0, 1, true, false), b = m.play(tone(8000, 1, .2), 1, 0, 1, true, false); run(m); const float hi = level(out, 8000);
      m.set(a, 1, 0, 1, .8f); m.set(b, 1, 0, 1, .8f); run(m, 2); check(hi > .19f, "clear"); check(level(out, 8000) < .01f, "muffled: high notes"); check(level(out, 100) > .18f, "muffled: low notes"); }
    { Mixer m; m.setMaster(1); m.play(tone(500, 1, .4), 1, 0, 1.5f, true, false); run(m, 2); check(level(out, 750) > .39f, "pitch"); check(level(out, 44100 - 750) < .5f, "pitch"); }
    { Mixer m; const int id = m.play(tone(500, .1, .4), 1, 0, 1, false, false); run(m); check(!m.playing(id), "a short sound ends"); check(m.play(std::make_shared<std::vector<uint8_t>>(7), 1, 0, 1, false, false) == 0, "no sound file"); }
    if (!bad) puts("sound ok");
    return bad;
}
