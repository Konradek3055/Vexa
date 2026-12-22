// Renderer for OpenGL ES 3.0 (Android, windowless mode) / OpenGL 3.3 core (PC) – the same code, other headers.
//
// Passes: shadow map of the sun → sky → opaque objects (PBR: textures, normals, point and spot
// lights, skinning on the GPU) → outline of the selection → transparent (farthest first) → particles → editor lines
// → image effects (bloom, SSAO, vignette – only when on) → 2D (HUD, text, sprites).
#pragma once

#include <string>
#include <vector>

#include "../engine/engine.h"
#include "gl.h"

namespace vxe {

class Renderer {
public:
    /** Call with an active GL context. Returns an empty text or a shader compile error. */
    std::string init();
    void draw(const FrameData& fd, std::vector<MeshData>& meshes, std::vector<TextureData>& textures);
    /** After the context was lost (Android) – the resources have to be made again. */
    void lost();
    /** Number of draw calls in the last frame (editor statistics). */
    int drawCalls() const { return calls; }
    int triangles() const { return tris; }

private:
    struct GpuMesh { GLuint vao = 0, vbo = 0, ibo = 0, skinVbo = 0; GLsizei count = 0; int version = 0; bool skinned = false; };
    struct GpuTex { GLuint id = 0; int version = 0; };
    std::vector<GpuMesh> gpu;
    std::vector<GpuTex> gtex;
    GLuint prog3d = 0, prog2d = 0, progDepth = 0, progSky = 0, progLine = 0, progPost = 0, progBright = 0, progBlur = 0;
    GLuint atlas = 0, vao2d = 0, vbo2d = 0, vaoEmpty = 0, vaoPart = 0, vboPart = 0, vaoLine = 0, vboLine = 0;
    GLuint shadowTex = 0, shadowFbo = 0, boneTex = 0, whiteTex = 0;
    bool shadowOk = false;
    // image effects: scene (MSAA) → resolved to textures → bloom at 1/4 → composition
    GLuint msFbo = 0, msColor = 0, msDepth = 0, sceneFbo = 0, sceneTex = 0, sceneDepth = 0;
    GLuint blurFbo[2] = {0, 0}, blurTex[2] = {0, 0};
    int postW = 0, postH = 0, samples = 0;
    bool postOk = false;
    GLint u3[64]{};
    GLint u2mvp = -1, u2tex = -1, u2mode = -1, uDepthMvp = -1, uDepthBones = -1, uDepthBoneOff = -1, uDepthSkinned = -1;
    int calls = 0, tris = 0;
    bool ready = false;
    void drawMesh(GpuMesh& m);
    GpuMesh& upload(size_t i, MeshData& md);
    GLuint texture(int i, std::vector<TextureData>& t);
    bool ensurePost(int w, int h);
};

}  // namespace vxe
