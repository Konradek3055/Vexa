// The first screen of VX Engine: projects with their pictures, templates for new ones, a list of all functions, settings.
// The same on a PC and on a phone; it arranges itself by the size of the window.
#pragma once

#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "editor.h"
#include "editor_settings.h"
#include "shelf.h"

namespace vxe {

/** Where the projects are: as it was chosen, or a folder in the documents of the user. */
std::string projectsFolder();
/** A project in that folder which is the very same file, or "": it is opened instead of being copied once more. */
std::string hadBefore(const std::string& projects, const std::string& file);

class Hub {
public:
    Hub(Shell& shell, gpu::Device& dev);
    ~Hub();
    void frame(float dt);
    void between();
    /** The project that was chosen, once; `play`: start the game at once. */
    std::string take(bool& play);
    /** The lesson that it is opened for, once; -1: none. */
    int lesson() { const int l = wantsLesson; wantsLesson = -1; return l; }
    /** The file of Blender that becomes the film of the new project, once; "": none. */
    std::string animation() { std::string a; std::swap(a, blendFile); return a; }
    /** A new film project from this file. */
    void fromBlend(const std::string& file);
    std::string wantsApi() const { return otherApi; }
    bool wantsQuit() const { return quit; }
    void close() { quit = true; }
    void receive(const std::string& file);
    void tell(const std::string& text) { message = text; messageTime = 4; }
    bool back();
    std::string shows() const { return "projects"; }
    /** A project was opened: it goes to the top of the list. */
    static void remember(const std::string& path);

private:
    struct Project { std::string path, name, when; long long time = 0; int objects = 0; bool ours = false; std::vector<std::string> copies; };
    struct Template { std::string id, name, about, kind, file, picture; std::vector<std::string> with, parts; Json config; bool film = false, blend = false; };
    struct Picture { gpu::Texture *tex = nullptr, *soft = nullptr; long long stamp = 0; bool tried = false; };
    Shell& shell;
    gpu::Device& dev;
    SettingsPage prefs;
    int page = 0;                       // 0 projects, 1 new, 2 learn, 3 settings
    std::vector<Project> projects;
    std::vector<Template> templates;
    std::map<std::string, Picture> pictures;
    std::map<std::string, bool> equal;  // files that were compared
    std::vector<gpu::Texture*> old;
    std::string chosen, otherApi, search, find, message, newName, renamed, menuFor, blendFile;
    bool playIt = false, quit = false, askDelete = false, askRename = false, askNew = false;
    float messageTime = 0;
    double scanned = -100;
    int pick = 0, wantsLesson = -1;
    int loads = 0;                      // pictures read in this frame

    void scan();
    void loadTemplates();
    gpu::Texture* picture(const std::string& file);
    bool card(const char* id, const std::string& pic, const std::string& title, const std::string& sub, ImVec2 size, bool menu, bool& wantsMenu, bool& wantsPlay);
    void projectsPage(float w);
    void newPage(float w);
    std::string group = "Start";                // the kind of project that is chosen on the page "New"
    bool newOpened = false;
    void learnPage(float w);
    void beginLesson(int n);
    void settingsPage(float w);
    void popups();
    void create(const Template& t, const std::string& name);
    /** A new project that waits for models and materials of the library. */
    struct Bringing { shelf::Fetching now; std::future<std::string> work; std::string file, error; };
    std::unique_ptr<Bringing> bringing;
};

/** The program around both: shows the hub, then the editor with the chosen project, then the hub again. */
class Studio {
public:
    Studio(Shell& shell, gpu::Device& dev, const std::string& path);
    ~Studio();
    void frame(float dt);
    void between();
    bool wantsQuit() const { return editor ? editor->wantsQuit() : hub->wantsQuit(); }
    std::string wantsApi() const { return editor ? editor->wantsApi() : hub->wantsApi(); }
    std::string file() const { return editor ? editor->file() : ""; }
    void shootWindow(const std::string& file, int w, int h, UiRenderer& ui) { shoot(dev, file, w, h, ui); }
    void resetLayout() { if (editor) editor->resetLayout(); else firstLayout = true; }
    void dropFiles(const std::vector<std::string>& files);
    /** The window is to be closed. */
    void close() { if (editor) editor->close(); else hub->close(); }
    void receive(const std::string& file) { if (editor) editor->receive(file); else hub->receive(file); }
    void tell(const std::string& t) { if (editor) editor->tell(t); else hub->tell(t); }
    bool back();
    void sleep() { if (editor) editor->sleep(); }
    void letGo() { if (editor) editor->letGo(); }
    std::string shows() const { return editor ? editor->shows() : hub->shows(); }
    float framesPerSecond() const { return fps; }
    /** Phones: how long the next picture may wait when nothing happens, in seconds. */
    float rest() const;
    /** Phones: pictures a second that are wanted, 0 as many as the screen shows. */
    float rate() const { return editor ? editor->rate() : 60; }
    bool loads() const { return editor && editor->loads(); }

private:
    static void shoot(gpu::Device& dev, const std::string& file, int w, int h, UiRenderer& ui);
    Shell& shell;
    gpu::Device& dev;
    std::unique_ptr<Hub> hub;
    std::unique_ptr<Editor> editor;
    bool firstLayout = false, leaving = false;
    float fps = 60, keptAge = 0;
    double touchedAt = 0;
    bool rested = false;
    std::string kept;                       // the pipelines that are in the file
    void keepShaders();
};

}  // namespace vxe
