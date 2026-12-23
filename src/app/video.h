// Writes a film to disk, frame by frame.
//   .mp4   H.264 and AAC: by Windows itself (the encoder of the graphics card, when there is one); on Linux by ffmpeg, when it is installed
//   .avi   every frame a JPEG, the sound as it is: made here, works everywhere, large files
//   .png   a picture for every frame (name_0001.png …) and name.wav, for other video programs
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vxe {

struct VideoOptions {
    int width = 1920, height = 1080;
    double fps = 30;
    int quality = 85;                       // 1…100
    std::vector<int16_t> sound;             // left, right, …; the whole film
    int rate = 48000;
};

class Video {
public:
    virtual ~Video() = default;
    /** RGBA rows from top to bottom. false: see error(). */
    virtual bool frame(const uint8_t* rgba) = 0;
    /** Finishes the file; the text is what went wrong, or empty. */
    virtual std::string close() = 0;
    std::string error;
    /** What makes the file, for a line in the interface. */
    std::string by;
};

/** The kind of file by its ending. */
std::unique_ptr<Video> openVideo(const std::string& path, VideoOptions o, std::string& err);
/** Can this system write .mp4? */
bool canMp4();
/** A picture as JPEG. */
std::string jpeg(const uint8_t* rgba, int w, int h, int quality);
std::string wav(const std::vector<int16_t>& sound, int rate);

}  // namespace vxe
