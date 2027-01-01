// VX Engine as an app: the editor on a phone, drawn with Vulkan. Android's part is Main.java; here are the window, the fingers and the loop.
#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <dlfcn.h>
#include <unistd.h>

#include "../../desktop/hub.h"
#include "../../desktop/devtools.h"
#include "../../desktop/launch.h"
#include "../../desktop/screen.h"
#include "../../desktop/settings.h"
#include "../../desktop/lang.h"
#include "../../desktop/net.h"
#include "../../desktop/update.h"

namespace fs = std::filesystem;
using namespace vxe;

namespace {

/** What a game told, also in a file (Android/data/<package>/files/log.txt): a phone that closed it can still be asked why. */
FILE* diary = nullptr;
void say(const std::string& s) {
    __android_log_write(ANDROID_LOG_INFO, "vxengine", s.c_str());
    if (diary) { fprintf(diary, "%s\n", s.c_str()); fflush(diary); }
}
/** How much memory the program holds now, in megabytes: its own, and what lies in files as well. */
std::string held() {
    std::ifstream f("/proc/self/status");
    std::string own, file;
    for (std::string l; std::getline(f, l);) { if (l.rfind("RssAnon:", 0) == 0) own = l.substr(8); if (l.rfind("RssFile:", 0) == 0) file = l.substr(8); }
    return std::to_string(std::atol(own.c_str()) / 1024) + " MB + " + std::to_string(std::atol(file.c_str()) / 1024) + " MB";
}

// ---- what Java tells from its own threads
struct FromJava {
    std::mutex lock;
    struct Typed { std::string text; int key; };
    std::vector<Typed> typed;
    std::vector<std::string> files;
    int edge[4] = {};
} java;

std::string text(JNIEnv* env, jstring s) {                  // UTF-16 → UTF-8; Java's own "UTF-8" writes emoji in its own way
    if (!s) return "";
    const jsize n = env->GetStringLength(s);
    const jchar* c = env->GetStringChars(s, nullptr);
    std::string o;
    for (jsize i = 0; i < n; i++) {
        uint32_t u = c[i];
        if (u >= 0xD800 && u < 0xDC00 && i + 1 < n && c[i + 1] >= 0xDC00 && c[i + 1] < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (c[++i] - 0xDC00u);
        if (u < 0x80) o += (char)u;
        else if (u < 0x800) { o += (char)(0xC0 | u >> 6); o += (char)(0x80 | (u & 63)); }
        else if (u < 0x10000) { o += (char)(0xE0 | u >> 12); o += (char)(0x80 | (u >> 6 & 63)); o += (char)(0x80 | (u & 63)); }
        else { o += (char)(0xF0 | u >> 18); o += (char)(0x80 | (u >> 12 & 63)); o += (char)(0x80 | (u >> 6 & 63)); o += (char)(0x80 | (u & 63)); }
    }
    env->ReleaseStringChars(s, c);
    return o;
}

/** Calls a method of Main. */
class Java {
public:
    explicit Java(ANativeActivity* a) : activity(a) { a->vm->AttachCurrentThread(&env, nullptr); cls = (jclass)env->NewGlobalRef(env->GetObjectClass(a->clazz)); }
    jclass type() const { return cls; }
    ~Java() { env->DeleteGlobalRef(cls); activity->vm->DetachCurrentThread(); }
    void call(const char* name) { env->CallVoidMethod(activity->clazz, env->GetMethodID(cls, name, "()V")); clear(); }
    void call(const char* name, bool v) { env->CallVoidMethod(activity->clazz, env->GetMethodID(cls, name, "(Z)V"), (jboolean)v); clear(); }
    void call(const char* name, int v) { env->CallVoidMethod(activity->clazz, env->GetMethodID(cls, name, "(I)V"), (jint)v); clear(); }
    void call(const char* name, const std::string& s) {
        jstring j = make(s);
        env->CallVoidMethod(activity->clazz, env->GetMethodID(cls, name, "(Ljava/lang/String;)V"), j);
        clear();
        env->DeleteLocalRef(j);
    }
    std::string ask(const char* name) {
        auto j = (jstring)env->CallObjectMethod(activity->clazz, env->GetMethodID(cls, name, "()Ljava/lang/String;"));
        if (env->ExceptionCheck()) { clear(); return ""; }
        std::string s = text(env, j);
        env->DeleteLocalRef(j);
        return s;
    }

private:
    ANativeActivity* activity;
    JNIEnv* env = nullptr;
    jclass cls = nullptr;
    void clear() { if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); } }
    jstring make(const std::string& s) {
        std::u16string o;
        for (size_t i = 0; i < s.size();) {
            const auto c = (unsigned char)s[i];
            const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            uint32_t u = n == 1 ? c : c & (0xFFu >> (n + 1));
            for (int k = 1; k < n && i + (size_t)k < s.size(); k++) u = u << 6 | ((unsigned char)s[i + (size_t)k] & 63u);
            i += (size_t)n;
            if (u >= 0x10000) { o += (char16_t)(0xD800 + ((u - 0x10000) >> 10 & 0x3FF)); o += (char16_t)(0xDC00 + (u & 0x3FF)); } else o += (char16_t)u;
        }
        return env->NewString((const jchar*)o.data(), (jsize)o.size());
    }
};

/** The downloads of the editor: a method of Java, from whichever thread wants something. */
JavaVM* vm = nullptr;
jclass mainClass = nullptr;
std::string load(const std::string& url, const std::string& file, uint64_t most) {
    JNIEnv* env = nullptr;
    const bool ours = vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK;
    if (ours && vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return "Downloading is not available on this device";
    std::string err = "The connection was interrupted";
    if (const jmethodID m = env->GetStaticMethodID(mainClass, "load", "(Ljava/lang/String;Ljava/lang/String;J)Ljava/lang/String;")) {
        jstring u = env->NewStringUTF(url.c_str()), f = env->NewStringUTF(file.c_str());       // plain letters only: checked before
        auto r = (jstring)env->CallStaticObjectMethod(mainClass, m, u, f, (jlong)most);
        if (!env->ExceptionCheck()) { err = text(env, r); env->DeleteLocalRef(r); }
        else env->ExceptionClear();
        env->DeleteLocalRef(u); env->DeleteLocalRef(f);
    } else env->ExceptionClear();
    if (ours) vm->DetachCurrentThread();
    return err;
}

/** Tells the screen how many pictures a second come: at 120 Hz most of them would be the same, and a warm phone slows down. Android 11 and newer. */
void screenRate(ANativeWindow* w, float rate) {
    using F = int32_t (*)(ANativeWindow*, float, int8_t);
    static const F f = (F)dlsym(RTLD_DEFAULT, "ANativeWindow_setFrameRate");
    static ANativeWindow* of = nullptr;
    static float was = -1;
    if (!f || !w || (w == of && rate == was)) return;
    of = w; was = rate;
    f(w, rate, 0);
}

/** Older phones, and screens that keep their own speed: not more pictures than wanted. A little less than the whole time, the screen itself does the rest. */
void keepRate(std::chrono::steady_clock::time_point last, float rate) {
    if (rate > 0) std::this_thread::sleep_until(last + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(0.88 / (double)rate)));
}

struct App {
    android_app* android = nullptr;
    std::unique_ptr<gpu::Device> dev;
    std::unique_ptr<UiRenderer> ui;
    std::unique_ptr<Studio> studio;
    Shell shell;
    bool window = false, active = false, failed = false;
    // fingers
    struct Finger { int id; float x, y; };
    std::vector<Finger> fingers;
    std::vector<Finger> tapped;              // came down since the last picture: a short tap on a slow phone is seen, too
    bool back = false;                       // the key "back" in a game
    bool mouse = false;                      // the first finger plays the mouse until a second one comes
    float midX = 0, midY = 0, spread = 0;
    bool two = false;
};

void command(android_app* a, int32_t c) {
    App& app = *(App*)a->userData;
    if (c == APP_CMD_INIT_WINDOW && a->window) {
        app.window = true;
        if (app.dev) app.dev->attach(a->window, ANativeWindow_getWidth(a->window), ANativeWindow_getHeight(a->window));
    } else if (c == APP_CMD_TERM_WINDOW) {
        app.window = false;
        if (app.dev) app.dev->attach(nullptr, 0, 0);
    } else if (c == APP_CMD_GAINED_FOCUS || c == APP_CMD_RESUME) app.active = true;
    else if (c == APP_CMD_PAUSE) { app.active = false; if (app.studio) app.studio->sleep(); }
}

ImGuiKey keyOf(int c) {
    switch (c) {
        case AKEYCODE_DEL: return ImGuiKey_Backspace; case AKEYCODE_FORWARD_DEL: return ImGuiKey_Delete; case AKEYCODE_ENTER: return ImGuiKey_Enter;
        case AKEYCODE_TAB: return ImGuiKey_Tab; case AKEYCODE_DPAD_LEFT: return ImGuiKey_LeftArrow; case AKEYCODE_DPAD_RIGHT: return ImGuiKey_RightArrow;
        case AKEYCODE_DPAD_UP: return ImGuiKey_UpArrow; case AKEYCODE_DPAD_DOWN: return ImGuiKey_DownArrow; case AKEYCODE_ESCAPE: return ImGuiKey_Escape;
        case AKEYCODE_SPACE: return ImGuiKey_Space; case AKEYCODE_MOVE_HOME: return ImGuiKey_Home; case AKEYCODE_MOVE_END: return ImGuiKey_End;
        case AKEYCODE_PAGE_UP: return ImGuiKey_PageUp; case AKEYCODE_PAGE_DOWN: return ImGuiKey_PageDown;
        case AKEYCODE_SHIFT_LEFT: return ImGuiKey_LeftShift; case AKEYCODE_SHIFT_RIGHT: return ImGuiKey_RightShift; case AKEYCODE_CTRL_LEFT: return ImGuiKey_LeftCtrl;
        default:
            if (c >= AKEYCODE_A && c <= AKEYCODE_Z) return (ImGuiKey)(ImGuiKey_A + (c - AKEYCODE_A));
            if (c >= AKEYCODE_0 && c <= AKEYCODE_9) return (ImGuiKey)(ImGuiKey_0 + (c - AKEYCODE_0));
            return ImGuiKey_None;
    }
}

/** In an exported game: the fingers, and "back" is the key Escape. */
int32_t gameInput(App& app, AInputEvent* e) {
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY && AKeyEvent_getKeyCode(e) == AKEYCODE_BACK) { if (AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_UP) app.back = true; return 1; }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t raw = AMotionEvent_getAction(e), act = raw & AMOTION_EVENT_ACTION_MASK;
    const auto which = (size_t)((raw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    if (act == AMOTION_EVENT_ACTION_DOWN || act == AMOTION_EVENT_ACTION_POINTER_DOWN) { const size_t i = act == AMOTION_EVENT_ACTION_DOWN ? 0 : which; app.tapped.push_back({AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i), AMotionEvent_getY(e, i)}); }
    app.fingers.clear();
    if (act != AMOTION_EVENT_ACTION_UP && act != AMOTION_EVENT_ACTION_CANCEL)
        for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) if (act != AMOTION_EVENT_ACTION_POINTER_UP || i != which) app.fingers.push_back({AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i), AMotionEvent_getY(e, i)});
    return 1;
}

int32_t input(android_app* a, AInputEvent* e) {
    App& app = *(App*)a->userData;
    if (!app.studio) return gameInput(app, e);
    ImGuiIO& io = ImGui::GetIO();
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        const int code = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
        if (code == AKEYCODE_BACK) {
            if (act == AKEY_EVENT_ACTION_UP && !app.studio->back()) ANativeActivity_finish(a->activity);
            return 1;
        }
        const ImGuiKey k = keyOf(code);
        const int meta = AKeyEvent_getMetaState(e);
        io.AddKeyEvent(ImGuiMod_Ctrl, (meta & AMETA_CTRL_ON) != 0);
        io.AddKeyEvent(ImGuiMod_Shift, (meta & AMETA_SHIFT_ON) != 0);
        if (k == ImGuiKey_None) return 0;
        io.AddKeyEvent(k, act == AKEY_EVENT_ACTION_DOWN);
        return 1;
    }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t raw = AMotionEvent_getAction(e), act = raw & AMOTION_EVENT_ACTION_MASK;
    const auto which = (size_t)((raw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const float s = 1 / app.shell.scale;
    if (AInputEvent_getSource(e) == AINPUT_SOURCE_MOUSE) {  // a mouse or a trackpad at the phone
        io.AddMousePosEvent(AMotionEvent_getX(e, 0) * s, AMotionEvent_getY(e, 0) * s);
        const int b = AMotionEvent_getButtonState(e);
        io.AddMouseButtonEvent(0, (b & AMOTION_EVENT_BUTTON_PRIMARY) != 0);
        io.AddMouseButtonEvent(1, (b & AMOTION_EVENT_BUTTON_SECONDARY) != 0);
        if (act == AMOTION_EVENT_ACTION_SCROLL) io.AddMouseWheelEvent(0, AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_VSCROLL, 0));
        return 1;
    }
    app.fingers.clear();
    const bool up = act == AMOTION_EVENT_ACTION_UP || act == AMOTION_EVENT_ACTION_CANCEL;
    if (!up)
        for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) {
            if (act == AMOTION_EVENT_ACTION_POINTER_UP && i == which) continue;
            app.fingers.push_back({AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i) * s, AMotionEvent_getY(e, i) * s});
        }
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    if (act == AMOTION_EVENT_ACTION_DOWN && !app.fingers.empty()) {
        io.AddMousePosEvent(app.fingers[0].x, app.fingers[0].y);
        io.AddMouseButtonEvent(0, true);
        app.mouse = true;
    } else if (app.fingers.size() > 1 && app.mouse) {       // two fingers are a gesture, not a click
        io.AddMouseButtonEvent(0, false);
        app.studio->letGo();
        app.mouse = false;
    } else if (app.mouse && !app.fingers.empty()) io.AddMousePosEvent(app.fingers[0].x, app.fingers[0].y);
    else if (up && app.mouse) {
        io.AddMouseButtonEvent(0, false);
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        app.mouse = false;
    }
    return 1;
}

void gesture(App& app) {
    Shell& sh = app.shell;
    sh.pinch = 1; sh.panX = sh.panY = 0;
    sh.fingers = (int)app.fingers.size();
    sh.touches.clear();
    for (const App::Finger& f : app.fingers) sh.touches.push_back({f.id, f.x, f.y, true});
    if (app.fingers.size() < 2) { app.two = false; return; }
    const App::Finger &a = app.fingers[0], &b = app.fingers[1];
    const float mx = (a.x + b.x) / 2, my = (a.y + b.y) / 2, d = std::max(20.0f, std::hypot(a.x - b.x, a.y - b.y));
    if (app.two) { sh.panX = mx - app.midX; sh.panY = my - app.midY; sh.pinch = d / app.spread; }
    app.midX = mx; app.midY = my; app.spread = d; app.two = true;
}

/** The examples and templates of the APK, again after every update. The projects of the user lie elsewhere and are never touched. */
void unpack(AAssetManager* am, const fs::path& to) {
    auto read = [&](const std::string& name, std::string& out) {
        AAsset* a = AAssetManager_open(am, name.c_str(), AASSET_MODE_BUFFER);
        if (!a) return false;
        out.assign((const char*)AAsset_getBuffer(a), (size_t)AAsset_getLength64(a));
        AAsset_close(a);
        return true;
    };
    std::string list, was;
    if (!read("examples.txt", list)) return;                // the first line changes with the contents
    const fs::path stamp = to / ".stamp";
    if (std::ifstream f(stamp); f) std::getline(f, was);
    size_t at = list.find('\n');
    if (at == std::string::npos || was == list.substr(0, at)) return;
    const std::string now = list.substr(0, at++);
    std::error_code ec;
    fs::remove_all(to, ec);
    while (at < list.size()) {
        size_t end = list.find('\n', at);
        if (end == std::string::npos) end = list.size();
        const std::string name = list.substr(at, end - at);
        at = end + 1;
        std::string bytes;
        if (name.empty() || !read("examples/" + name, bytes)) continue;
        const fs::path f = to / fs::u8path(name);
        fs::create_directories(f.parent_path(), ec);
        std::ofstream(f, std::ios::binary).write(bytes.data(), (std::streamsize)bytes.size());
    }
    std::ofstream(stamp) << now;
}

/** A file out of the APK. */
bool asset(AAssetManager* am, const std::string& name, std::string& out) {
    AAsset* a = AAssetManager_open(am, name.c_str(), AASSET_MODE_BUFFER);
    if (!a) return false;
    const void* b = AAsset_getBuffer(a);
    if (b) out.assign((const char*)b, (size_t)AAsset_getLength64(a));
    AAsset_close(a);
    return b != nullptr;
}

/** Android closes a program that leaves a touch unanswered for five seconds. While a game reads its world or the driver translates shaders nobody asks for events, so a thread
    takes the touches of that time away. Whoever asks for events himself holds `asking`. */
class Patience {
public:
    std::mutex asking;
    explicit Patience(android_app* app) : t([this, app] {
        while (!stop) {
            usleep(200'000);
            const std::unique_lock l(asking, std::try_to_lock);
            if (!l || !app->inputQueue || now() - asked < 3000) continue;
            for (AInputEvent* e = nullptr; AInputQueue_getEvent(app->inputQueue, &e) >= 0;) if (!AInputQueue_preDispatchEvent(app->inputQueue, e)) AInputQueue_finishEvent(app->inputQueue, e, 0);
        }
    }) {}
    ~Patience() { stop = true; t.join(); }
    void heard() { asked = now(); }
private:
    static int64_t now() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    std::atomic<int64_t> asked{now()};
    std::atomic<bool> stop{false};
    std::thread t;
};

/** An exported game: no editor, only the game on the whole screen. */
void game(App& app, const std::string& source) {
    android_app* a = app.android;
    Java main(a->activity);
    const std::string mine = a->activity->internalDataPath ? a->activity->internalDataPath : "";
    if (const char* big = a->activity->externalDataPath ? a->activity->externalDataPath : a->activity->internalDataPath) diary = fopen((std::string(big) + "/log.txt").c_str(), "w");
    // a start that never came to an end left its mark: the next one is content with less
    int failed = 0;
    { std::ifstream f(mine + "/starting"); f >> failed; }
    failed = std::clamp(failed, 0, 3);
    { std::ofstream f(mine + "/starting"); f << failed + 1; }
    if (failed) say("The last " + std::to_string(failed) + " starts did not come to an end: smaller pictures, simpler light");
    std::error_code none;
    fs::create_directories(mine + "/pixels", none);
    assets::keepPicturesIn(mine + "/pixels");
    assets::largestPicture(failed ? 1024 >> failed : 4096);
    say("Memory: " + std::to_string(sysconf(_SC_PHYS_PAGES) / 1024 * sysconf(_SC_PAGESIZE) / 1024) + " MB in the phone");
    Patience patience(a);
    const Json proj = Json::parse(source);
    Engine engine;
    engine.setTouchUi(true);
    engine.developing = proj["export"]["development"].boolean();
    std::error_code gone;
    if (a->activity->internalDataPath) engine.setSaves(std::string(a->activity->internalDataPath) + "/saves");
    vm = a->activity->vm; mainClass = main.type(); fetchByApp = load;
    std::filesystem::current_path(a->activity->internalDataPath ? a->activity->internalDataPath : "/", gone);      // parts of downloads lie there
    if (const char* big = a->activity->externalDataPath ? a->activity->externalDataPath : a->activity->internalDataPath) engine.setDownloads(std::string(big) + "/downloads", [](const std::string& u, std::string& o, uint64_t m) { return fetch(u, o, m); });
    std::string equal;
    asset(a->activity->assetManager, std::string("game/") + exporter::SAME_FILES, equal);
    const AssetReader reads = [am = a->activity->assetManager, same = exporter::sameFiles(equal)](const std::string& n, std::vector<uint8_t>& out) {
        std::string s;
        const auto it = same.find(n);
        if (!assets::safeName(n) || !asset(am, "game/" + (it == same.end() ? n : it->second), s)) return false;
        out.assign(s.begin(), s.end());
        return true;
    };
    engine.setAssetReader(reads);
    audio::Device sound;
    std::unique_ptr<SceneRenderer> renderer;
    ViewState view;
    SceneAssets own;
    /** The events that wait. false: the app is closed. */
    const auto events = [a, &patience](int wait) {
        const std::lock_guard l(patience.asking);
        patience.heard();
        android_poll_source* src = nullptr;
        while (ALooper_pollOnce(wait, nullptr, nullptr, (void**)&src) >= 0) { if (src) src->process(a, src); if (a->destroyRequested) break; src = nullptr; wait = 0; }
        return !a->destroyRequested;
    };
    const auto shows = [&] { return app.window && app.active && !app.failed && a->window; };
    /** The card, as soon as there is a window for it. */
    const auto card = [&] {
        if (app.dev || !shows()) return;
        const int w = ANativeWindow_getWidth(a->window), h = ANativeWindow_getHeight(a->window);
        if (w < 1 || h < 1) return;
        gpu::Options o;
        o.api = gpu::Api::Vulkan;
        o.window.native = a->window; o.window.w = w; o.window.h = h;
        { std::ifstream f(mine + "/shaders.bin", std::ios::binary); if (f && !failed) o.cache.assign(std::istreambuf_iterator<char>(f), {}); }
        std::string err;
        app.dev = gpu::create(o, err);
        if (!app.dev) { say("No graphics: " + err); app.failed = true; main.call("sorry", "This phone has no graphics driver that the game can use (Vulkan 1.1).\n\n" + err); return; }
        say("Graphics: " + app.dev->caps().device + (app.dev->caps().astc ? ", ASTC" : app.dev->caps().bc ? ", BC" : "") + ", " + std::to_string(w) + " x " + std::to_string(h));
        renderer = std::make_unique<SceneRenderer>(*app.dev);
        renderer->phone = true;
        renderer->patient = false;                           // nobody waits for a picture: it comes when it is ready, and the game goes on
        const std::string tier = proj["settings"]["phone_quality"].str("light");
        if (failed) renderer->phoneMost = Quality::PhoneLight;
        renderer->phoneTier = failed || tier == "light" ? Quality::PhoneLight : tier == "pc" ? Quality::PhoneFull : Quality::PhoneAdvanced;
        renderer->setQuality(Quality::of(failed ? 0 : renderer->phoneTier == Quality::PhoneLight ? 1 : 2).forPhone(renderer->phoneTier));
    };
    while (!app.dev && !app.failed) { if (!events(50)) return; card(); }
    if (app.dev) {
        const exporter::Options look = exporter::Options::of(proj);
        std::string picture, icon, error;
        asset(a->activity->assetManager, std::string("game/") + exporter::LAUNCH_PICTURE, picture);
        asset(a->activity->assetManager, std::string("game/") + exporter::LAUNCH_ICON, icon);
        LaunchHost host{[&](int& w, int& h) {
                            if (!events(shows() ? 0 : 100)) return false;
                            w = shows() ? ANativeWindow_getWidth(a->window) : 0; h = shows() ? ANativeWindow_getHeight(a->window) : 0;
                            return true;
                        },
                        [&] { return !app.fingers.empty(); }};
        auto opening = std::make_unique<Launch>(host, *app.dev, *renderer, look.title, picture, icon, !look.icon.empty());
        say("Opening");
        const bool open = opening->load(engine, proj, reads, view, own, error);
        say("Read: " + held());
        if (!error.empty()) { say("Error: " + error); main.call("sorry", "The game cannot start.\n\n" + error); }
        if (open) {
            opening->play("load", look.intro ? LAUNCH_LEAST : 0.8f, true);
            if (look.intro) { opening->play("made", MADE_SECONDS, true); opening->play("leave", LEAVE_SECONDS, false); }
        }
        opening.reset();
    }
    if (shows()) sound.open(&engine.mixer());
    const float want = 1 / (float)std::clamp(proj["settings"]["keep_fps"].num(60), 20.0, 240.0);
    auto last = std::chrono::steady_clock::now();
    bool heard = shows();
    std::unique_ptr<DevTools> tools;
    if (engine.developing && app.dev) tools = std::make_unique<DevTools>(std::string(a->activity->externalDataPath ? a->activity->externalDataPath : a->activity->internalDataPath) + "/development", proj["export"]["title"].str("Game"), proj["export"]["version"].str("1.0"), *app.dev);
    int most = 0;
    float gameMs = 0, drawMs = 0;
    size_t told = 0;
    float ran = 0;
    int kept = 0;
    app.shell.scale = 1;
    while (!a->destroyRequested) {
        const bool draws = app.window && app.active && !app.failed;
        if (draws != heard) { heard = draws; if (draws) sound.open(&engine.mixer()); else sound.close(); }
        if (draws) { screenRate(a->window, 1 / want); keepRate(last, 1 / want); }
        if (draws && app.dev) app.dev->ready();              // then the fingers: what they do is shown at once
        if (!events(draws ? 0 : 200)) break;
        if (!(app.window && app.active) || app.failed) { last = std::chrono::steady_clock::now(); continue; }
        const int w = ANativeWindow_getWidth(a->window), h = ANativeWindow_getHeight(a->window);
        if (w < 1 || h < 1) continue;
        card();
        if (!app.dev) continue;
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        Input in;
        for (const App::Finger& f : app.fingers) in.touches.push_back({f.id, f.x, f.y, true});
        for (const App::Finger& f : app.tapped) if (std::none_of(in.touches.begin(), in.touches.end(), [&](const Touch& t) { return t.id == f.id; })) in.touches.push_back({f.id, f.x, f.y, true});
        app.tapped.clear();
        if (app.back) { in.keysDown.push_back("escape"); app.back = false; }
        const auto t0 = std::chrono::steady_clock::now();
        engine.frame(std::min(dt, 0.25f), w, h, in);
        if (tools) {
            // three fingers at once: the next page; four: a report
            const int fingers = (int)app.fingers.size();
            most = std::max(most, fingers);
            if (!fingers) { if (most == 3) tools->nextPage(); else if (most > 3) tools->report(engine, *renderer); most = 0; }
            tools->frame(engine, *renderer, dt, gameMs, drawMs);
        }
        gameMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        app.dev->resize(w, h);
        renderer->follow(engine.frameData(), view);
        renderer->pace(dt, want);
        if (!app.dev->begin()) { usleep(5000); continue; }
        const auto t2 = std::chrono::steady_clock::now();
        renderer->draw(view, own, engine.frameData(), engine.meshes(), engine.textures(), app.dev->backbuffer());
        drawMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t2).count();
        app.dev->end(true);
        engine.takeAudio();                                 // names for hosts with a sound of their own; here the mixer plays
        if (static bool first = true; first) { first = false; say("Shows: the game " + proj["export"]["title"].str()); }
        ran += dt;
        if (kept == 0 && ran > 8) {                          // it runs: the next start may have everything again
            kept = 1;
            fs::remove(mine + "/starting", none);
            char t[80];
            snprintf(t, sizeof t, "Runs: %.0f ms a frame, ", (double)(dt * 1000));
            say(t + held());
        }
        if ((kept == 1 && ran > 30) || (kept == 2 && ran > 180)) {      // what the driver made of the shaders, for the next start
            kept++;
            if (const std::vector<uint8_t> made = app.dev->compiled(); !made.empty()) {
                { std::ofstream f(mine + "/shaders.new", std::ios::binary); f.write((const char*)made.data(), (std::streamsize)made.size()); }
                fs::rename(mine + "/shaders.new", mine + "/shaders.bin", none);
            }
        }
        for (; told < engine.log().size() && told < 2000; told++) say(engine.log()[told]);
        app.dev->messages.clear();
    }
    fs::remove(mine + "/starting", none);                      // it was closed, it did not fall
    sound.close();
    if (app.dev) app.dev->wait();
    if (renderer) { renderer->drop(view); renderer->drop(own); }
    renderer.reset();
    app.dev.reset();
}

void run(App& app) {
    android_app* a = app.android;
    if (std::string source; asset(a->activity->assetManager, "game/game.vxp", source)) { game(app, source); return; }
    Java main(a->activity);
    static Java* m;
    m = &main;
    const fs::path home = a->activity->internalDataPath;
    std::error_code ec;
    fs::create_directories(home, ec);
    if (chdir(home.c_str()) != 0) say("no folder of the app");
    app.shell.phone = true;
    app.shell.projects = (home / "projects").string();
    app.shell.scale = std::clamp((float)AConfiguration_getDensity(a->config) / 160.0f * (float)settings()["zoom"].num(1), 0.8f, 5.0f);
    app.shell.pick = [] { m->call("choose"); };
    app.shell.exportFile = [](const std::string& p) { m->call("export", p); };
    app.shell.players = [] { exporter::Players p; p.self = p.apk = m->ask("self"); return p; };
    app.shell.place = [](const std::string& name, float x, float y) { say("Place: " + name + " " + std::to_string((int)x) + " " + std::to_string((int)y)); };
    Updater::get().installPackage = [](const std::string& f) { m->call("install", f); };
    vm = a->activity->vm; mainClass = main.type(); fetchByApp = load;
    app.shell.turn = [](int how) { m->call("turn", how); };
    app.shell.turn((int)settings()["turn"].num(0));
    unpack(a->activity->assetManager, home / "examples");
    char speaks[2] = {'e', 'n'};
    AConfiguration_getLanguage(a->config, speaks);
    systemLanguage(std::string(speaks, 2));
    applyLanguage();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
        if (!getenv("VXE_GPU_DEBUG")) ImGui::GetIO().ConfigErrorRecoveryEnableTooltip = false;      // mistakes of ours are for the log
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;
    for (const char* f : {"/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf", "/system/fonts/DroidSans.ttf"})
        if (fs::exists(f, ec)) { io.Fonts->AddFontFromFileTTF(f, 16.0f); break; }
    if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();
    for (const char* f : {"/system/fonts/DroidSansMono.ttf", "/system/fonts/CutiveMono.ttf"})
        if (fs::exists(f, ec)) { io.Fonts->AddFontFromFileTTF(f, 15.0f); break; }
    ImGui::StyleColorsDark();
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    static std::string clip;
    pio.Platform_GetClipboardTextFn = [](ImGuiContext*) { clip = m->ask("clipboard"); return clip.c_str(); };
    pio.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* t) { m->call("copy", t); };

    auto last = std::chrono::steady_clock::now();
    bool keyboard = false;
    int quiet = 0;
    while (!a->destroyRequested) {
        const bool draws = app.window && app.active && !app.failed;
        const float rest = draws && app.studio ? app.studio->rest() : 0, rate = app.studio ? app.studio->rate() : 60;
        if (draws) { screenRate(a->window, rate); if (rest <= 0) keepRate(last, rate); }
        if (draws && app.dev) app.dev->ready();              // then the fingers: what they do is shown at once
        android_poll_source* src = nullptr;
        int wait = draws ? (int)(rest * 1000) : 200;         // nothing moves: the phone stays cool until a finger comes
        while (ALooper_pollOnce(wait, nullptr, nullptr, (void**)&src) >= 0) { if (src) src->process(a, src); if (a->destroyRequested) break; src = nullptr; if (!draws) break; wait = 0; }
        if (a->destroyRequested) break;
        if (!(app.window && app.active) || app.failed) { last = std::chrono::steady_clock::now(); continue; }
        const int w = ANativeWindow_getWidth(a->window), h = ANativeWindow_getHeight(a->window);
        if (w < 1 || h < 1) continue;
        if (static int seen = 0; seen != w * 10000 + h) { seen = w * 10000 + h; char t[60]; snprintf(t, sizeof t, "Window: %d %d", w, h); say(t); }
        if (!app.dev) {
            gpu::Options o;
            o.api = gpu::Api::Vulkan;
            o.window.native = a->window; o.window.w = w; o.window.h = h;
            std::string err;
            app.dev = gpu::create(o, err);
            if (!app.dev) { say("No graphics: " + err); app.failed = true; main.call("sorry", "This phone has no graphics driver that the engine can use (Vulkan 1.1).\n\n" + err); continue; }
            say("Graphics: " + app.dev->caps().device);
            app.ui = std::make_unique<UiRenderer>(*app.dev);
            app.studio = std::make_unique<Studio>(app.shell, *app.dev, "");
        }
        {
            std::lock_guard<std::mutex> l(java.lock);
            for (const auto& t : java.typed) {
                if (t.key) { const ImGuiKey k = keyOf(t.key); if (k != ImGuiKey_None) { io.AddKeyEvent(k, true); io.AddKeyEvent(k, false); } }
                else io.AddInputCharactersUTF8(t.text.c_str());
            }
            java.typed.clear();
            for (const std::string& f : java.files) { if (f[0] == '!') app.studio->tell(f.substr(1)); else app.studio->receive(f); }
            java.files.clear();
            float edge[4];
            for (int i = 0; i < 4; i++) edge[i] = (float)java.edge[i] / app.shell.scale;
            if (memcmp(edge, app.shell.edge, sizeof edge)) { memcpy(app.shell.edge, edge, sizeof edge); char t[80]; snprintf(t, sizeof t, "Edges: %.0f %.0f %.0f %.0f", (double)edge[0], (double)edge[1], (double)edge[2], (double)edge[3]); say(t); }
        }
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        gesture(app);
        app.dev->resize(w, h);
        if (!app.dev->begin()) { usleep(5000); continue; }
        io.DisplaySize = ImVec2((float)w / app.shell.scale, (float)h / app.shell.scale);
        io.DisplayFramebufferScale = ImVec2(app.shell.scale, app.shell.scale);
        io.DeltaTime = std::clamp(dt, 0.0001f, 0.25f);
        ImGui::NewFrame();
        app.studio->frame(dt);
        ImGui::Render();
        app.ui->draw(ImGui::GetDrawData(), app.dev->backbuffer());
        app.dev->end(true);
        if (static bool first = true; first) { first = false; say("First picture"); }
        app.studio->between();
        if (static std::string shown; app.studio->shows() != shown) { shown = app.studio->shows(); say("Shows: " + shown); }
        if (static int n = 0; ++n == 20 || n == 200) { char t[80]; snprintf(t, sizeof t, "A frame takes %.0f ms", (double)(1000 / std::max(app.studio->framesPerSecond(), 0.01f))); say(t); }
        for (const std::string& s : app.dev->messages) say(s);
        app.dev->messages.clear();
        // the keyboard goes away only when nothing wanted it for a few frames: moving to the next field must not close it
        quiet = app.shell.wantsText ? 0 : quiet + 1;
        if (app.shell.wantsText != keyboard && (app.shell.wantsText || quiet > 8)) { keyboard = app.shell.wantsText; main.call("keyboard", keyboard); }
        if (app.studio->wantsQuit()) ANativeActivity_finish(a->activity);
    }
    if (app.studio) { app.studio->sleep(); app.dev->wait(); }
    app.studio.reset();
    app.ui.reset();
    app.dev.reset();
    ImGui::DestroyContext();
}

}  // namespace

extern "C" {
JNIEXPORT void JNICALL Java_dev_vexa_engine_Main_typed(JNIEnv* env, jclass, jstring s) { std::string t = text(env, s); std::lock_guard<std::mutex> l(java.lock); if (t == "\n") java.typed.push_back({"", AKEYCODE_ENTER}); else java.typed.push_back({t, 0}); }
JNIEXPORT void JNICALL Java_dev_vexa_engine_Main_key(JNIEnv*, jclass, jint c) { std::lock_guard<std::mutex> l(java.lock); java.typed.push_back({"", c}); }
JNIEXPORT void JNICALL Java_dev_vexa_engine_Main_picked(JNIEnv* env, jclass, jstring s) { std::string t = text(env, s); std::lock_guard<std::mutex> l(java.lock); if (!t.empty()) java.files.push_back(t); }
JNIEXPORT void JNICALL Java_dev_vexa_engine_Main_edges(JNIEnv*, jclass, jint l, jint t, jint r, jint b) { std::lock_guard<std::mutex> g(java.lock); java.edge[0] = l; java.edge[1] = t; java.edge[2] = r; java.edge[3] = b; }
}

void android_main(android_app* a) {
    App app;
    app.android = a;
    a->userData = &app;
    a->onAppCmd = command;
    a->onInputEvent = input;
    try { run(app); } catch (std::exception& e) {
        say(std::string("Error: ") + e.what());
        { Java j(a->activity); j.call("sorry", std::string(e.what())); }
        while (!a->destroyRequested) { android_poll_source* s = nullptr; if (ALooper_pollOnce(-1, nullptr, nullptr, (void**)&s) >= 0 && s) s->process(a, s); } }
}
