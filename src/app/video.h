// Writes a film to disk, frame by frame.
//   .mp4   H.264 and AAC: by Windows itself (the encoder of the graphics card, when there is one); on Linux by ffmpeg, when it is installed;
//          on Android by the encoders of the phone (H.264, H.265)
//          codec: "h265" or "av1" instead, where Windows has an encoder for them (new cards do), or by ffmpeg
//          The encoder of the card (NVIDIA, AMD, Intel) comes before the processor, in Windows and in ffmpeg; Video::by says which one it was
//   .mov .webm .mkv   ProRes for cutting, VP9 for the web, FFV1 without any loss: by ffmpeg, when it is installed or lies beside the program
//   .gif   short loops: made here
//   .avi   every frame a JPEG, the sound as it is: made here, works everywhere, large files
//   .png .jpg   a picture for every frame (name_0001.png …) and name.wav, for other video programs
//   .wav   only the sound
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
    std::string codec;                      // see VideoKind; empty: by the ending of the file
    std::vector<int16_t> sound;             // left, right, …; the whole film
    int rate = 48000;
    int encoder = 0;                        // H.264, H.265, AV1: 0 the card, or else the processor; 1 only the card; 2 the processor
    double megabytes = 0;                   // about how large the file may become; 0: `quality` decides
    int frames = 0;                         // how many will come (needed for megabytes)
    double megabits = 0;                    // for the picture, in a second; 0: `quality` or `megabytes` decide
    double keys = 0;                        // seconds from one whole picture to the next, 0: as the encoder likes
    int soundKbit = 192;                    // for the sound, in a second
    bool deep = false;                      // H.265 and AV1: 10 bits for a colour instead of 8, so that skies have no steps
    int care = 1;                           // of the processor: 0 fast, 1 normal, 2 slow and smaller
};

class Video {
public:
    virtual ~Video() = default;
    /** RGBA rows from top to bottom. false: see error(). */
    virtual bool frame(const uint8_t* rgba) = 0;
    /** This frame is there already (files with a picture for each, and long .mp4). */
    virtual void skip() {}
    /** Finishes the file; the text is what went wrong, or empty. */
    virtual std::string close() = 0;
    std::string error;
    /** What makes the file, for a line in the interface. */
    std::string by;
};

struct VideoKind { const char *codec, *end, *name; bool quality; };
/** Everything that can be made, in the order of a menu. */
const std::vector<VideoKind>& videoKinds();
/** Does this system have what it needs? */
bool canVideo(const std::string& codec);
/** The kind of file by its codec, or by its ending. Works beside the caller: frames are written by a thread of its own. */
std::unique_ptr<Video> openVideo(const std::string& path, VideoOptions o, std::string& err);
/** Can this system write .mp4? */
bool canMp4();
/** A long .mp4 is written in parts, in a folder "name.parts" beside it, until it is finished. */
bool inParts(const std::string& path, int frames);
/** How many frames an interrupted try has left there. */
int partsThere(const std::string& path, int frames);
/** Removes them. */
void forgetParts(const std::string& path);
/** The n-th file (from 1) of a film that is written as pictures. */
std::string pictureName(const std::string& path, int n);
/** A picture as JPEG. */
std::string jpeg(const uint8_t* rgba, int w, int h, int quality);
std::string wav(const std::vector<int16_t>& sound, int rate);

}  // namespace vxe
