// Long .mp4 files: written in parts, interrupted, continued.   video_parts <folder>     (needs ffmpeg)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "app/mp4join.h"
#include "app/video.h"

using namespace vxe;
namespace fs = std::filesystem;

static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)

static std::vector<uint8_t> picture(int n, int w, int h) {
    // the number of the frame as bright and dark squares
    std::vector<uint8_t> p((size_t)w * h * 4, 255);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const int bit = x * 10 / w; for (int c = 0; c < 3; c++) p[(size_t)(y * w + x) * 4 + c] = (n >> bit & 1) ? 220 : 30; }
    return p;
}
static std::string read(const std::string& cmd) { std::string r; FILE* f = popen(cmd.c_str(), "r"); char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) r.append(b, n); pclose(f); return r; }

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    const int W = 160, H = 64, N = 500;
    for (const char* codec : {"h264", "h265"}) for (double fps : {30.0, 29.97, 24.0}) {
        const std::string out = dir + "/" + codec + ".mp4";
        VideoOptions o;
        o.width = W; o.height = H; o.fps = fps; o.codec = codec; o.frames = N; o.encoder = 2;
        o.sound.resize((size_t)std::llround(N / fps * o.rate) * 2);
        for (size_t i = 0; i < o.sound.size(); i++) o.sound[i] = (int16_t)(6000 * std::sin((double)(i / 2) * 0.05));
        std::string err;
        CHECK(inParts(out, N) && !inParts(out, 60));
        int from = 0;
        for (int stop : {0, 170, 171, 410, N}) {                        // stopped at once, within a part, after one more frame, …
            auto v = openVideo(out, o, err);
            CHECK(v);
            if (!v) return 1;
            for (int i = 0; i < from; i++) v->skip();
            for (int i = from; i < stop; i++) CHECK(v->frame(picture(i, W, H).data()));
            const std::string e = v->close();
            if (!e.empty()) printf("%s\n", e.c_str());
            CHECK(e.empty());
            if (stop < N) { CHECK(!fs::exists(out)); from = partsThere(out, N); CHECK(from == stop); }
        }
        CHECK(fs::exists(out) && !fs::exists(dir + "/" + codec + ".parts"));
        CHECK(mp4Frames(out) == N);
        // every frame is there, once and in its order
        const std::string raw = read("ffmpeg -loglevel error -i " + out + " -vsync passthrough -f rawvideo -pix_fmt gray - 2>&1");
        CHECK(raw.size() == (size_t)W * H * N);
        int wrong = 0;
        for (int n = 0; n < N && raw.size() == (size_t)W * H * N; n++) { int is = 0; for (int b = 0; b < 10; b++) if ((uint8_t)raw[(size_t)n * W * H + 32 * W + b * 16 + 8] > 125) is |= 1 << b; wrong += is != n; }
        CHECK(wrong == 0);
        // and at its time
        const std::string times = read("ffprobe -v error -select_streams v -show_entries frame=pts_time -of csv=p=0 " + out);
        double worst = 0; int k = 0;
        for (size_t a = 0; a < times.size(); k++) { worst = std::max(worst, std::fabs(atof(times.c_str() + a) - k / fps)); a = times.find('\n', a); if (a == std::string::npos) break; a++; }
        CHECK(k == N); CHECK(worst < 0.002);
        const double heard = atof(read("ffprobe -v error -select_streams a -show_entries stream=duration -of csv=p=0 " + out).c_str());
        CHECK(std::fabs(heard - N / fps) < 0.05);
        CHECK(read("ffmpeg -v warning -i " + out + " -f null - 2>&1").empty());
        printf("%s %.2f: %d wrong, worst time %.5f, sound %.3f of %.3f s\n", codec, fps, wrong, worst, heard, N / fps);
        fs::remove(out);
    }
    // broken files are said to be broken
    { std::ofstream(dir + "/x.mp4", std::ios::binary) << std::string("\0\0\0\x20" "ftypisom", 12); CHECK(mp4Frames(dir + "/x.mp4") == 0); CHECK(!joinMp4({dir + "/x.mp4"}, "", 30, dir + "/y.mp4").empty()); }
    printf(bad ? "video parts: FAILED\n" : "video parts: all right\n");
    return bad != 0;
}
