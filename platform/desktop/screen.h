// What the programs on a PC share: the window, the graphics device behind it, the interface drawn through it.
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../../src/engine/engine.h"
#include "../../src/render/scene.h"

struct GLFWwindow;
struct ImDrawData;

namespace vxe {

/** The name of a file in UTF-8, on every system. */
inline std::string utf8(const std::filesystem::path& p) { const auto s = p.u8string(); return std::string(s.begin(), s.end()); }

GLFWwindow* makeWindow(int w, int h, const char* title);
/** nullptr and the reason in `error` when no graphics API works. `win` may be nullptr: pictures only. */
std::unique_ptr<gpu::Device> makeDevice(GLFWwindow* win, gpu::Api api, std::string& error);
gpu::Api apiFrom(const std::string& name);

/** Draws Dear ImGui; an ImTextureID is a gpu::Texture*. */
class UiRenderer {
public:
    explicit UiRenderer(gpu::Device& d);
    ~UiRenderer();
    /** Clears the target and draws the interface; between begin() and end(). */
    void draw(ImDrawData* data, gpu::Texture* target);

private:
    gpu::Device& dev;
    gpu::Buffer *verts = nullptr, *index = nullptr;
    size_t vertCap = 0, indexCap = 0;
};

/** Pictures of games without a window (--api, --test). */
class Shots {
public:
    explicit Shots(gpu::Api api);
    ~Shots();
    std::vector<uint8_t> take(Engine& eng, int w, int h);

private:
    std::unique_ptr<gpu::Device> dev;
    std::unique_ptr<SceneRenderer> renderer;
};

}  // namespace vxe
