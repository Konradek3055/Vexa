// Sound of the VX engine: mixer (synthesised effects, tones, music from a seed, WAV/MP3/OGG/FLAC files, 3D sound)
// and output to the sound card (miniaudio: Windows/Linux/Android). The same code on every platform.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace vxe {
namespace audio {

constexpr int RATE = 44100;

struct Voice;

class Mixer {
public:
    Mixer();
    ~Mixer();
    /** Script event: "sfx:jump", "tone:440:0.2", "music:7:0.8", "music:stop". */
    void event(const std::string& e);
    /** Sound file from memory (shared bytes – many voices may play the same file). Returns the voice id or 0. */
    int play(std::shared_ptr<const std::vector<uint8_t>> bytes, float volume, float pan, float pitch, bool loop, bool isMusic, float muffle = 0);
    void stop(int id);
    /** Goes to a place in the file, in seconds. */
    void seek(int id, double seconds);
    /** muffle: 0 clear … 1 as if behind a thick wall or kilometres away: only the low notes are left. */
    void set(int id, float volume, float pan, float pitch, float muffle = 0);
    bool playing(int id);
    void stopAll();
    /** Fills a buffer: frames of stereo (float, interleaved L R). Called from the sound card's thread. */
    void mix(float* out, int frames);
    void setMaster(float v) { master = v; }
    void setMuted(bool m) { muted = m; }

private:
    std::mutex mu;
    std::vector<std::unique_ptr<Voice>> voices;
    int nextId = 1;
    float master = 0.9f;
    bool muted = false;
    float held = 1;          // the limiter: how much everything is turned down, so that loud moments are not cut off
    // synthesiser (port of games/Synth.kt – sounds the same on phone and PC)
    struct Beep { double f0, f1; int len, wave, i = 0; double phase = 0; };
    std::vector<Beep> beeps;
    struct Song { bool on = false; std::vector<int> mel, melLen, bass; int steps = 0; float stepSec = 0.25f; bool drums = false; int voices = 1, wave = 0; float detune = 0; long long pos = 0; double mPhase = 0, bPhase = 0; };
    Song song;
    uint32_t noise = 12345;
    int decodeFails = 0;
};

/** How long a sound file is; 0: it cannot be read. */
double seconds(const std::vector<uint8_t>& file);

/** Output to the device (absent in windowless mode). */
class Device {
public:
    ~Device();
    bool open(Mixer* m);
    void close();
private:
    void* dev = nullptr;
};

}  // namespace audio
}  // namespace vxe
