// JNI bridge: Android application (Kotlin) ↔ VX engine (C++). All calls for one game come from one thread.
// Two ways to draw: with Vulkan and the renderer of the PC version (vkAttach, vkFrame, vkDetach with a Surface), or, on phones without
// Vulkan 1.1, with the old OpenGL ES renderer (surfaceCreated and frame, from the thread of a GLSurfaceView).
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include "../../src/app/project.h"
#include "../../src/app/visual.h"

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/engine/engine.h"
#include "../../src/render/renderer.h"
#include "../../src/render/scene.h"

namespace {

struct Host {
    vxe::Engine engine;
    vxe::Renderer renderer;
    vxe::audio::Device audio;
    std::string loadError;
    jobject assetsRef = nullptr;
    AAssetManager* assets = nullptr;
    std::string base, filesDir;
    // Vulkan
    std::unique_ptr<vxe::gpu::Device> dev;
    std::unique_ptr<vxe::SceneRenderer> scene;
    vxe::ViewState view;
    vxe::SceneAssets own;
    ANativeWindow* window = nullptr;
    ~Host() {
        if (dev) { dev->wait(); if (scene) { scene->drop(view); scene->drop(own); } scene.reset(); dev.reset(); }
        if (window) ANativeWindow_release(window);
    }
};

std::string str(JNIEnv* env, jstring s) {
    if (!s) return "";
    const char* c = env->GetStringUTFChars(s, nullptr);
    std::string r(c);
    env->ReleaseStringUTFChars(s, c);
    return r;
}

/** touches: id, x, y of every finger; buttons: bits 0…5 = left, right, up, down, A, B of a keyboard or a gamepad. */
vxe::Input inputOf(JNIEnv* env, jfloatArray touches, jint buttons) {
    vxe::Input in;
    if (touches) {
        jsize n = env->GetArrayLength(touches);
        jfloat* t = env->GetFloatArrayElements(touches, nullptr);
        for (jsize i = 0; i + 2 < n; i += 3) in.touches.push_back({(int)t[i], t[i + 1], t[i + 2], true});
        env->ReleaseFloatArrayElements(touches, t, JNI_ABORT);
    }
    const char* names[] = {"left", "right", "up", "down", "space", "x"};
    for (int i = 0; i < 6; i++) if (buttons & (1 << i)) in.keysDown.push_back(names[i]);
    return in;
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL Java_pl_virtualexchange_vxengine_VxNative_create(JNIEnv* env, jclass, jstring script, jobject assetMgr, jstring base,
                                                                         jstring filesDir) {
    auto* h = new Host();
    std::string src = str(env, script);
    // Game assets: first the project folder in the application's storage, then the files built into the APK (assets/vx/...)
    if (assetMgr) { h->assetsRef = env->NewGlobalRef(assetMgr); h->assets = AAssetManager_fromJava(env, h->assetsRef); }
    h->base = str(env, base);
    h->filesDir = str(env, filesDir);
    if (!h->filesDir.empty()) h->engine.setSaves(h->filesDir + "/saves");
    h->engine.setAssetReader([h](const std::string& name, std::vector<uint8_t>& out) {
        if (!h->filesDir.empty()) {
            if (FILE* f = std::fopen((h->filesDir + "/" + name).c_str(), "rb")) {
                std::fseek(f, 0, SEEK_END);
                long n = std::ftell(f);
                std::fseek(f, 0, SEEK_SET);
                out.resize(n > 0 ? (size_t)n : 0);
                size_t got = n > 0 ? std::fread(out.data(), 1, (size_t)n, f) : 0;
                std::fclose(f);
                if ((long)got == n) return true;
            }
        }
        if (!h->assets) return false;
        AAsset* a = AAssetManager_open(h->assets, (h->base + name).c_str(), AASSET_MODE_BUFFER);
        if (!a) return false;
        off_t n = AAsset_getLength(a);
        out.resize((size_t)n);
        int got = AAsset_read(a, out.data(), (size_t)n);
        AAsset_close(a);
        return got == n;
    });
    // Project (.vxp, JSON) or a VX script alone; "\x01" at the beginning = editor mode (no scripts, no sound)
    bool editor = !src.empty() && src[0] == '\x01';
    if (editor) src.erase(0, 1);
    if (!editor) h->audio.open(&h->engine.mixer());
    if (!src.empty() && src[0] == '{') {
        try { h->loadError = h->engine.loadProject(vxe::Json::parse(src), editor); }
        catch (std::exception& e) { h->loadError = e.what(); }
        if (editor) h->engine.setEditorOverlay(true);
    } else h->loadError = h->engine.load(src);
    return (jlong)h;
}

// ---- project editor on the phone (called from the GL thread)

JNIEXPORT void JNICALL Java_pl_virtualexchange_vxengine_VxNative_editorReload(JNIEnv* env, jclass, jlong handle, jstring project) {
    auto* h = (Host*)handle;
    try { h->loadError = h->engine.loadProject(vxe::Json::parse(str(env, project)), true); }
    catch (std::exception& e) { h->loadError = e.what(); }
}

JNIEXPORT void JNICALL Java_pl_virtualexchange_vxengine_VxNative_editorCamera(JNIEnv*, jclass, jlong handle, jfloat px, jfloat py, jfloat pz,
                                                                             jfloat tx, jfloat ty, jfloat tz, jint selected) {
    auto* h = (Host*)handle;
    h->engine.setEditorCamera(vxe::V3(px, py, pz), vxe::V3(tx, ty, tz), 55);
    h->engine.setSelected(selected);
}

JNIEXPORT jint JNICALL Java_pl_virtualexchange_vxengine_VxNative_editorPick(JNIEnv*, jclass, jlong handle, jfloat x, jfloat y) {
    return ((Host*)handle)->engine.pick(x, y);
}

/** Information about a model: {"height", "min_y", "clips": [...]} – to fit the scale after adding it. */
JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_modelInfo(JNIEnv* env, jclass, jlong handle, jstring name) {
    auto* h = (Host*)handle;
    vxe::Json o = vxe::Json::object();
    if (const vxe::ModelAsset* m = h->engine.model(h->engine.modelIndex(str(env, name)))) {
        o.set("height", (double)(m->bmax.y - m->bmin.y));
        o.set("width", (double)(m->bmax.x - m->bmin.x));
        o.set("min_y", (double)m->bmin.y);
        vxe::Json c = vxe::Json::array();
        for (auto& clip : m->clips) c.push(clip.name);
        o.set("clips", c);
    }
    return env->NewStringUTF(o.dump().c_str());
}

/** Definitions of the blocks / nodes of visual scripts (JSON). */
JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_graphDefs(JNIEnv* env, jclass) {
    return env->NewStringUTF(vxe::visual::defsJson().dump().c_str());
}

/** Checks a whole project: {"file": "error or empty"}. */
JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_checkProject(JNIEnv* env, jclass, jstring project) {
    try { return env->NewStringUTF(vxe::project::check(vxe::Json::parse(str(env, project))).dump().c_str()); }
    catch (std::exception& e) { return env->NewStringUTF((std::string("{\"project\":\"") + e.what() + "\"}").c_str()); }
}

JNIEXPORT void JNICALL Java_pl_virtualexchange_vxengine_VxNative_destroy(JNIEnv* env, jclass, jlong handle) {
    auto* h = (Host*)handle;
    h->audio.close();
    if (h->assetsRef) env->DeleteGlobalRef(h->assetsRef);
    delete h;
}

/** The application is paused: the sound stops (device closed), after the return it plays on. */
JNIEXPORT void JNICALL Java_pl_virtualexchange_vxengine_VxNative_setPaused(JNIEnv*, jclass, jlong handle, jboolean paused) {
    auto* h = (Host*)handle;
    if (paused) h->audio.close();
    else h->audio.open(&h->engine.mixer());
}

JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_surfaceCreated(JNIEnv* env, jclass, jlong handle) {
    auto* h = (Host*)handle;
    h->renderer.lost();
    return env->NewStringUTF(h->renderer.init().c_str());
}

JNIEXPORT void JNICALL Java_pl_virtualexchange_vxengine_VxNative_frame(JNIEnv* env, jclass, jlong handle, jfloat dt, jint w, jint h_,
                                                                      jfloatArray touches, jint buttons) {
    auto* h = (Host*)handle;
    h->engine.frame(dt, w, h_, inputOf(env, touches, buttons));
    h->renderer.draw(h->engine.frameData(), h->engine.meshes(), h->engine.textures());
}

/** Gives the game a Surface to draw on (surfaceChanged of a SurfaceView). quality: 0 low … 3 ultra. Returns "" or why there is no Vulkan: then use OpenGL ES. */
JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_vkAttach(JNIEnv* env, jclass, jlong handle, jobject surface, jint w, jint h_, jint quality) {
    auto* h = (Host*)handle;
    ANativeWindow* win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    if (!win) return env->NewStringUTF("no surface");
    std::string err;
    try {
        if (h->dev) h->dev->attach(win, w, h_);
        else {
            vxe::gpu::Options o;
            o.api = vxe::gpu::Api::Vulkan;
            o.window.native = win; o.window.w = w; o.window.h = h_;
            h->dev = vxe::gpu::create(o, err);
            if (h->dev) { h->scene = std::make_unique<vxe::SceneRenderer>(*h->dev); h->scene->quality = vxe::Quality::of(quality); }
        }
    } catch (std::exception& e) { err = e.what(); }
    if (h->window) ANativeWindow_release(h->window);
    h->window = win;
    return env->NewStringUTF(err.c_str());
}

/** The Surface goes away (surfaceDestroyed); must return before Android destroys it. The game stays. */
JNIEXPORT void JNICALL Java_pl_virtualexchange_vxengine_VxNative_vkDetach(JNIEnv*, jclass, jlong handle) {
    auto* h = (Host*)handle;
    if (h->dev) h->dev->attach(nullptr, 0, 0);
    if (h->window) ANativeWindow_release(h->window);
    h->window = nullptr;
}

/** One frame: the game and its picture. Returns "" or an error of the graphics. */
JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_vkFrame(JNIEnv* env, jclass, jlong handle, jfloat dt, jint w, jint h_, jfloatArray touches, jint buttons) {
    auto* h = (Host*)handle;
    std::string err;
    try {
        h->engine.frame(dt, w, h_, inputOf(env, touches, buttons));
        if (h->dev && h->window) {
            h->dev->resize(w, h_);
            h->scene->follow(h->engine.frameData(), h->view);
            if (h->dev->begin()) { h->scene->draw(h->view, h->own, h->engine.frameData(), h->engine.meshes(), h->engine.textures(), h->dev->backbuffer()); h->dev->end(true); }
        }
    } catch (std::exception& e) { err = e.what(); }
    return env->NewStringUTF(err.c_str());
}

JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_takeAudio(JNIEnv* env, jclass, jlong handle) {
    std::string out;
    for (auto& a : ((Host*)handle)->engine.takeAudio()) { out += a; out += '\n'; }
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_error(JNIEnv* env, jclass, jlong handle) {
    return env->NewStringUTF(((Host*)handle)->engine.error().c_str());
}

JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_log(JNIEnv* env, jclass, jlong handle) {
    std::string out;
    for (auto& l : ((Host*)handle)->engine.log()) { out += l; out += '\n'; }
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT jstring JNICALL Java_pl_virtualexchange_vxengine_VxNative_check(JNIEnv* env, jclass, jstring script) {
    return env->NewStringUTF(vx::VM::check(str(env, script)).c_str());
}

}  // extern "C"
