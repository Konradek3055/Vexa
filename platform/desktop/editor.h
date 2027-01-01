// Editor of VX Engine (PC) in the style of Unity/Unreal: toolbar with Play/Pause/Step, Hierarchy (scenes, tree,
// dragging), Scene view (flying camera, handles for move/rotate/scale, grid, colliders), Game view,
// Inspector with components, Project browser (assets with thumbnails, import by dropping files), script
// editor with colours and suggestions, Console, Animation (clip preview), Graphs (visual scripts).
#pragma once

#include <algorithm>
#include <filesystem>
#include <atomic>
#include <functional>
#include <future>
#include <thread>
#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../src/app/exporter.h"
#include "../../src/app/signing.h"
#include "../../src/app/project.h"
#include <imgui.h>

#include "../../src/app/visual.h"
#include "../../src/engine/preload.h"
#include "screen.h"

class TextEditor;

namespace vxe {

inline bool fingers = false;               // made for fingers: higher rows
class SceneRenderer;
/** What the settings say about ray tracing. */
void loadRays(SceneRenderer& r);
/** Path tracing, the level (a RayLevel, -1: by the quality) and a switch for every part. quality -1: there is none to go by. True: something was changed. */
bool rayRows(int& level, RayParts& parts, int quality, float at, float width);
/** The same for the settings: path tracing, the level and a switch for every part. True: something was changed. */
bool raySettings(gpu::Device& dev, int quality, float at, float width);
/** Like a checkbox, but looks like what it is: on or off. */
bool toggle(const char* id, bool* on);
inline float labelWidth = 136;             // where the values of the Inspector begin

struct Thumb { gpu::Texture* tex = nullptr; int w = 0, h = 0; bool tried = false; };

struct AssetItem {
    std::string name;      // asset name (relative path) or script file / prefab / scene / graph
    std::string kind;      // model, image, sound, script, prefab, scene, graph, other
    std::string folder;    // folder in the browser
    bool embedded = false;
};

/** What the editor asks of the program around it: a window on a PC, the app on a phone. */
struct Shell {
    std::function<void(const std::string&)> title = [](const std::string&) {};
    std::function<void(const std::string&)> exportFile;  // phones: the user chooses where a copy of this file goes
    std::function<exporter::Players()> players;          // phones: where the app itself lies
    float edge[4] = {};                               // left, top, right, bottom: the camera hole and the keyboard, in units
    std::function<void(int)> turn;                    // phones: 0 the screen turns with the phone, 1 always lying, 2 always standing
    std::function<void(const std::string&, float, float)> place;     // tests: where an entry of the menu lies, in pixels
    std::function<void()> pick;                       // phones: the file chooser of the system; the file comes back through dropFiles()
    std::function<bool(bool, float&, float&)> hold;   // holds and hides the pointer for a game; how far the hand has moved since the last frame. false: it cannot
    std::function<void(Input&)> controls;             // a gamepad or a flight stick, for the game that runs
    bool phone = false;                               // big buttons, sheets instead of docked panels
    float scale = 1;                                  // pixels in a unit of the interface
    std::string projects;                             // the folder with the projects
    bool busy = false;                                // a game runs or something is being made: no rest in the background
    float pinch = 1, panX = 0, panY = 0;              // two fingers in this frame
    int fingers = 0;
    std::vector<Touch> touches;                       // all of them, in units of the interface
    bool wantsText = false;                           // the keyboard of the phone should be there
    std::shared_ptr<gpu::Warmer> warm;                // shaders that are translated beside everything else
};

/** Turn of a matrix in degrees, as the engine takes it. */
V3 eulerFrom(const M4& m);

/** Opens the folder of a file, with the file marked. */
void showInFolder(const std::string& file);

/** The key of the user for Android games, in the folder of the user. */
std::string signingKeyFile();
void applyTheme(bool phone);
std::string openFileDialog(const char* filter, bool save, const std::string& def = "");
/** A finger that moves up or down over a list scrolls it, whatever it began on. */
void fingerScroll();
/** The size of tiles that fill the width of a phone. */
float tileFor(float room);

class Editor {
public:
    Editor(Shell& shell, gpu::Device& dev, std::string path);
    ~Editor();
    /** One frame of the interface (call between ImGui::NewFrame and ImGui::Render). */
    void frame(float dt);
    bool wantsQuit() const { return quit; }
    /** The window is to be closed: at once, or after a question when something is not saved. */
    void close() { ask([this] { quit = true; }); }
    /** Another graphics API was chosen: the program opens the window again with it. */
    std::string wantsApi() const { return otherApi; }
    const std::string& file() const { return path; }
    /** What may only happen between two frames of the graphics device. */
    void between();
    void setTitle();
    /** Default window layout (first start or Window → Restore the window layout). */
    std::function<void(unsigned)> layout;
    void resetLayout() { layoutPending = true; }
    /** Files dropped on the window (Explorer) → import into the project. */
    void dropFiles(const std::vector<std::string>& files);
    /** Phones: a file the user chose. A project becomes a project of the app, anything else a file of the open project. */
    void receive(const std::string& file);
    /** Phones: a message of the program around the editor. */
    void tell(const std::string& text) { status(text); }
    /** Phones: the button "back". false: there is nothing left to close. */
    bool back();
    /** Phones: the app goes to the background and may never return. */
    void sleep();
    /** Phones: what is on the screen, for the log and the tests. */
    std::string shows() const { return play ? "game" : !sheet.empty() ? sheet : drawer ? "menu" : "scene"; }
    float framesPerSecond() const { return fps; }
    /** Phones: nothing moves and nobody touches it. How long the next picture may wait, in seconds; 0: not at all. A finger ends it at once. */
    float rest() const;
    float rate() const { const float g = goal(); return g > 0 ? 1 / g : 0; }
    bool loads() const { return loading != nullptr; }
    /** A second finger came: what the first one began is dropped. */
    void letGo();
    /** Back to the projects: at once, or after a question when something is not saved. */
    void leave();
    bool wantsHub() const { return toHub; }
    /** A lesson over the editor: 0 the first game, 1 the first film. */
    void startLesson(int n);
    /** The game starts with the first frame. */
    void playAtOnce() { startSoon = 3; }
    /** A film from a file of Blender; it comes while the editor is open already. */
    void bringFilm(const std::string& file);

private:
    Shell& shell;
    gpu::Device& dev;
    std::string otherApi;
    std::string path;
    Json proj;
    std::string sceneName;            // the edited scene
    bool dirty = false;
    bool quit = false, askLeave = false, toHub = false;
    std::function<void()> afterAsk;   // what waits for the question "save?"
    void ask(std::function<void()> then);
    // copies of what is not saved
    std::future<void> copying;
    double copiedAt = 0;
    std::string copied;               // what the last copy holds
    bool askCopy = false;
    // another program (an AI through MCP, a version control) may write the project too
    std::filesystem::file_time_type fileSeen{};
    double fileLooked = 0;
    bool askOther = false;
    void stampFile();
    void lookAtFile();
    std::string copyFile() const;
    void keepCopy();
    void dropCopy();
    void findCopy();
    int startSoon = 0;
    bool layoutPending = false;
    int focusScene = 0;
    std::unique_ptr<Engine> edit;     // the scene in the editor (without scripts)
    std::unique_ptr<Engine> play;     // the running game
    bool paused = false, stepOnce = false;
    bool gameHasKeys = false;                        // the keyboard goes to the running game and not to the buttons of the editor
    // phones: the scene that is looked at and does not change is not drawn again and again
    uint64_t sceneLook = 0;
    double sceneStill = 0, sceneDrawn = 0, touchedAt = 0;
    int sceneSame = 0;
    bool sceneMoves = false, rested = false;
    bool sceneRests(const FrameData& fd);
    std::unique_ptr<audio::Device> sound;
    SceneRenderer renderer;
    SceneAssets editAssets, playAssets;
    std::vector<gpu::Texture*> old;       // no longer needed, but perhaps still in the interface of this frame
    bool wantShot = false, wantPicture = false;
    int selected = 0;
    std::string statusMsg;
    float statusTime = 0;
    float fps = 60, frameTime = 1.0f / 60;
    // history of changes
    struct Change { size_t head = 0, tail = 0; std::string middle; };
    std::vector<Change> undo, redo;                     // from what is now to what was, and to what comes again
    Json undoTree;                                    // the project as the last step has it: compared with it in no time
    std::string undoText;                             // the same as a text, written when somebody needs it
    bool undoWritten = false;
    const std::string& undoBase() { if (!undoWritten) { undoText = undoTree.dump(); undoWritten = true; } return undoText; }
    void setUndoBase() { undoTree = proj; undoText.clear(); undoWritten = false; }
    std::vector<std::string> console;
    // scene view: flying camera (as in Unity: RMB + WSAD, Alt+LMB orbit, middle button – pan)
    struct Target { gpu::Texture* color = nullptr; ViewState view; int w = 0, h = 0; };
    Target sceneRT, gameRT, filmRT;
    V3 camEye{8, 7, 12};
    float yaw = 3.75f, pitch = -0.42f, pivotDist = 14;
    float flySpeed = 8;
    int gizmoMode = 4;                // 0 hand (Q), 1 move (W), 2 rotate (E), 3 scale (R), 4 all of them (T)
    bool localSpace = false;
    bool snap = false;
    float snapMove = 0.5f, snapRot = 15, snapScale = 0.1f;
    float mouseSpeed = 1, mouseUp = 1, wheelSpeed = 1, handleSize = 1;     // from the settings
    float codeSize = 15;
    size_t undoSteps = 200;
    int gizmoAxis = -1;               // 0..2 axis, 3..5 plane (YZ, XZ, XY), 6 everything
    float gizmoAccum[3] = {0, 0, 0};
    Json gizmoStartVal;
    bool showGrid = true, showColliders = true, showStats = false;
    int gameAspect = 0;               // 0 any, 1 16:9, 2 9:16, 3 4:3
    bool gameTicked = false;
    int gameW = 1280, gameH = 720;
    V3 gizmoStartPos;                 // position/rotation/scale at the beginning of a drag
    V3 gizmoStartHit;
    float gizmoStartAngle = 0, gizmoLastAngle = 0;
    int gizmoKind = 1;                // which of them is dragged
    V3 gizmoAxes[3];
    float gizmoStartMouse[2] = {0, 0};
    void tickPlay(float dt, const Input& in);
    // panels
    bool showApi = false, showSettings = false, showImport = false, showNewScene = false;
    std::unique_ptr<class SettingsPage> settingsPage;
    std::string importPath;
    bool importEmbed = false;
    std::string newSceneName = "level2";
    std::string hierarchyFilter, assetFilter;
    std::string assetFolder = "";     // current folder of the browser
    float tileSize = 84;
    int renameId = 0;
    std::string renameBuf;
    std::vector<AssetItem> assetList;
    double assetScanAt = -10;
    std::future<std::vector<std::pair<std::string, std::string>>> scanning;
    std::vector<std::pair<std::string, std::string>> filesFound;
    std::map<std::string, Thumb> thumbs;
    // small pictures of files: read beside the program, kept as files of their own for the next time
    struct ThumbRead { std::string key, name, keep; int w = 0, h = 0; std::vector<uint8_t> px; std::shared_ptr<const ReadModel> model; };
    std::future<ThumbRead> thumbRead;
    std::vector<std::pair<std::string, std::string>> thumbKeep;             // to be written: which one, where
    std::future<void> thumbWrite;
    bool readThumb(const std::string& key, const std::string& name, const std::string& kind);
    void thumbFrame();
    void keepThumbs();
    // scripts
    std::unique_ptr<TextEditor> code;
    std::string codeFile = "main.vx";
    std::string codeError;
    int codeErrorLine = -1;
    int codeFocus = 0;
    // animation (preview in the editor)
    std::string animClip;
    float animT = 0;
    bool animPlaying = true;
    // graphs (visual scripts)
    std::string graphFile;
    struct GraphView {
        std::string file, fn;                                     // the function that is open; empty = the events
        float panX = 40, panY = 40, zoom = 1;
        std::set<int> sel;
        int linkNode = -1, menuNode = -1;                         // a wire that is being drawn, and the one that waits for a new node
        std::string linkPin, menuPin;
        bool linkOut = true, menuOut = true, framing = false, fit = true, code = false, pending = false;
        float frameX = 0, frameY = 0, addX = 0, addY = 0;
        std::string compiledFrom, source, error;
        Json held;                                                // blocks in the hand
        float holdX = 0, holdY = 0;
        std::string group = "Events";
    };
    GraphView gview;

    // ---- core
    void rebuild();
    void viewFromGame();
    void snapshot();
    void keepStep();
    void doUndo();
    void stepBack(std::vector<Change>& from, std::vector<Change>& to, const char* say);
    void doRedo();
    void startPlay();
    void stopPlay();
    void saveProject(const std::string& p);
    void openProject(const std::string& p);
    void newProject();
    void log(const std::string& s);
    void status(const std::string& s);
    AssetReader reader() const;
    // the window while a project comes, editor_loading.cpp
    struct Loading {
        ~Loading();
        std::function<void()> then;
        std::thread worker;
        std::atomic<bool> read{false};
        Progress p;
        int stage = 0, onCard = 0, forCard = 0;               // 0 files are read, 1 on the way to the card, 2 shaders are left
        double began = 0, warmSince = 0;
        float shown = 0;
    };
    std::unique_ptr<Loading> loading;
    void load(std::function<void()> then);
    bool loadingFrame();
    Json& sceneJson();
    Json* selEntity();
    void select(int id, bool more = false);
    // ---- several objects (editor_many.cpp)
    std::set<int> also;                               // chosen together with `selected`
    int reveal = 0;                                   // the hierarchy scrolls to it
    /** A brush that paints copies of what was selected when it was turned on: trees, stones, lamps. */
    struct Strew { bool on = false, busy = false, changed = false, turn = true, lean = false; Json from; float below = 0, radius = 5, gap = 2, size[2] = {0.8f, 1.2f}; int group = 0; std::set<int> without; std::vector<std::pair<int, V3>> made; std::string scene; } strew;
    void strewBegin();
    bool strewBrush(float mx, float my, float vw, float vh, bool hovered);
    /** Where one can walk, shown in the scene. */
    struct Walkable { bool on = false; int seen = -1; double at = -10; V3 from{1e9f, 0, 0}; std::vector<std::pair<V3, V3>> border, ground; } walkable;
    void walkableLines(FrameData& fd);
    void addBot(Json& e);
    bool showArrange = false, manyTaps = false, touched = false;
    double lookedAt = 0;
    void selectThese(const std::vector<int>& ids);
    std::vector<int> chosen();
    std::vector<int> chosenTop();
    bool isChosen(int id) const { return id && (id == selected || also.count(id)); }
    std::unordered_map<int, Json*> objects();
    static M4 frameInWorld(const std::unordered_map<int, Json*>& at, int id);
    Json takeObjects(const std::vector<int>& top, bool keepParent);
    std::vector<int> putObjects(const Json& list, const std::function<void(Json&, bool)>& change);
    void copyChosen();
    void pasteObjects();
    void duplicateChosen(V3 by = V3(1, 0, 0));
    void deleteThese(std::vector<int> ids);
    void hangOn(const std::vector<int>& ids, int parent);
    void groupChosen();
    void ungroupChosen();
    void changeChosen(const std::vector<int>& ids, const std::function<void(Json&, int)>& f);
    static void shiftWorld(Json& e, const M4& parentFrame, V3 by);
    bool boundsOf(int id, V3& lo, V3& hi);
    std::set<int> withChildren(const std::vector<int>& ids);
    void toGround(const std::vector<int>& ids, bool step = true);
    void lineUp(int axis, int where);
    void evenGaps(int axis);
    void rowOfCopies(int count, V3 step, V3 turn);
    // editor_tools.cpp
    void copiesAt(int count, const std::function<void(int, V3&, V3&)>& place);
    void gridOfCopies(int x, int y, int z, V3 step);
    void circleOfCopies(int count, float radius, bool turn);
    void mirrorCopies(int axis);
    void selectAlike();
    void giveLook();
    void nameMany(const std::string& name);
    struct Wrong { int id; std::string text; int fix; };      // fix: 0 nothing, 1 its parent is forgotten, 2 it is deleted
    std::vector<Wrong> checked;
    long long checkedAt = -1;                                 // `changes` when the scene was looked over
    bool showCheck = false;
    void checkScene();
    void checkWindow();
    void scatterCopies(int count, float radius, bool turn, float least, float most, bool lean);
    void arrangeWindow();
    struct Mate { int id; Json start; M4 place, parent; };
    std::vector<Mate> mates;                          // the others, while one is dragged
    Json mateStart;
    M4 mateParent;
    void matesBegin();
    void matesFollow();
    void sameForOthers(const Json& before, const Json& now);
    void hideChosen();
    void lockChosen();
    std::set<int> lockedOnes();
    void lookFrom(float yaw, float pitch);
    void keepView(int n);
    void goToView(int n);
    void objectKeys(bool scene);
    /** A step for undo when nothing is held: at once after a change, otherwise now and then. */
    void keepWhenIdle(bool changed);
    static Change stepTo(const std::string& from, const std::string& to);
    static std::string taken(const std::string& from, const Change& s);
    void refresh(const Json& was);
    void addEntity(Json e, bool atPivot = true);
    void makePrefab(int id);
    void focusSelected();
    void openPanel(const char* name);     // comes to the front; on a phone it slides in
    void applySelected();
    void switchScene(const std::string& name);
    void openScript(const std::string& file, int line = -1);
    std::vector<std::string> behaviourClasses();

    // ---- windows
    /** ImGui::Begin; on a phone the panel fills its sheet. */
    bool panel(const char* name);
    void phoneFrame(float dt);
    bool phoneButton(const char* id, const char* icon, float x, float y, float size, bool on, const char* tip, float width = 0);
    /** Size of a picture for that many units. */
    int pixels(int units) const { return std::max(16, (int)((float)units * std::max(1.0f, shell.scale))); }
    void phoneMenu();
    void longPress();
    void shareProject();
    void applyQuality(int level);
    void upscalingMenu();
    void raysMenu();
    void makePicture(const Target& from);
    /** Nothing in the scene: a script makes the whole game when it starts. */
    bool scriptOnly();
    int gamePicture = 0;
    float goal() const;                               // seconds a frame may take, 0: any
    ImVec2 sheetAt, sheetSize;
    std::string sheet;                                // the panel that is open on a phone
    bool drawer = false;                              // the menu
    void menuBar();
    void toolbar();
    void hierarchy();
    void inspector();
    void inspectorPlay();
    void worldSettings();
    void sceneView(float dt);
    void gameView(float dt);
    void projectPanel();
    void scriptPanel();
    void consolePanel();
    /** The behaviours of an object, "Health, Inventory" in the project. */
    static std::vector<std::string> behavioursOf(const Json& e);
    static void addBehaviour(Json& e, const std::string& cls);
    // library (editor_library.cpp)
    std::shared_ptr<struct LibraryPanel> lib;
    void libraryPanel();
    void fromLibrary(const std::string& id, bool drop, V3 at, int target);
    // plugins (editor_plugins.cpp)
    bool showPlugins = false;
    std::shared_ptr<struct PluginWindow> plugWin;
    void pluginsWindow();
    void installPlugin(const std::string& file);
    bool pluginMenu(Json* e);
    static Json pluginComponent(const Json& component, Json e, bool fresh);
    void animationPanel();
    struct AnimatorView { std::string name, state, pull, typed, typedOf; int arrow = -1, of = -1; float pan[2] = {0, 0}; bool dragged = false; } animatorView;
    void animatorPanel(const ModelAsset* m);
    static void renameState(Json& animator, const std::string& was, const std::string& now);
    void graphPanel();
    bool graphSide(Json& g, bool blocks);
    bool blueprintCanvas(Json& whole, Json& part);
    bool blockCanvas(Json& g);
    static void cleanStacks(Json& stacks);
    void canvasMove(ImVec2 at, ImVec2 size, bool hovered);
    bool valueField(Json& holder, const std::string& key, visual::PinType type, const std::string& kind, const std::string& def, float w, const Json& graph);
    void copyNodes(const Json& g);
    bool pasteNodes(Json& g, double x, double y);
    void dialogs();
    void settingsPanel();
    void statusBar();
    void profilerPanel();
    // ---- short ways (editor_quick.cpp)
    bool lightPanel();
    void finder();
    bool wantFinder = false, wantLight = false;
    std::string findText;
    int findAt = 0;
    // ---- lessons (editor_guide.cpp)
    struct Guide {
        int lesson = -1, step = 0, cube = 0, objects = 0, keys = 0;
        float age = 0, done = 0;                          // of the step; since it was done
        bool placed = false, seen = false;
        V3 eye;
        float yaw = 0, pitch = 0;
        double time = 0;
        std::map<std::string, std::array<float, 5>> marks;       // where buttons are, and in which frame that was
    };
    Guide guide;
    void guideMark(const char* name);                     // the button before it can be shown by a lesson
    void guideBegin();
    bool guideDone();
    void guideScript();
    void guideFrame(float dt);
    // ---- films (editor_film.cpp)
    std::unique_ptr<struct FilmRoom> room;
    int changes = 0;                                  // of the scene in the editor: a picture that was put together before is old
    float viewFov = 55;                               // of the scene view; a camera of a film has its own
    V3 viewUp{0, 1, 0};
    bool filmOn() const;
    void showFilm(bool on);
    void enter();
    void becomes(const std::string& kind);
    void kindDialog();
    double assetNotesAt = 0;
    bool askKind = false, askOtherKind = false;
    Json& filmJson();
    double filmSnap(double t) const;
    void filmChanged();
    void openFilm(const std::string& name);
    void newFilm();
    void filmPose();
    bool filmUnpose();
    void filmBegin(float dt);
    void filmEnd();
    void filmRun(bool on);
    void filmSounds(double t);
    void filmSoundsFrom(double t);
    double filmSoundLength(const std::string& file);
    void filmJump(int way);
    void filmKeyHere();
    void filmCameraHere();
    void filmShow(const char* window);                // its tab comes to the front
    void filmPicture(int w, int h);
    void filmLines(FrameData& fd);
    void filmOverlay(ImVec2 origin, float w, float h);
    std::string trackTitle(const Json& t);
    Json filmValue(const Json& track, const std::string& prop);
    void filmMoveKeys(double by);
    void filmDeleteSelected();
    void filmCopy();
    void filmPaste();
    void filmAddMenu();
    void filmAddSound(const std::string& file, double t);
    void timelinePanel();
    void filmCurves(ImVec2 a, ImVec2 b, bool over, bool& hit);
    void filmPanel();
    bool filmSizeRow(Json& f);
    bool filmSamplesRow(Json& f);
    void filmDialogs();
    void filmWork();
    void filmDrop();
    void setQuality(int level);
    void saveSettings() const;
    float settingsAge = 0;
    void loadSettings();
    void renameMaterial(const std::string& from, const std::string& to);
    // ---- terrain and water
    Terrain* selectedTerrain(std::string* name = nullptr);
    /** A brush is chosen and a terrain is selected. */
    bool terrainOn() { return terrainTool && selectedTerrain(); }
    void keepTerrain(const std::string& name);
    void newTerrain();
    void seeFar(float metres);
    void newWater();
    void newDecal();
    bool inspectorWater(Json& e);
    void inspectorTerrain(const std::string& name);
    bool terrainBrush(float mx, float my, float vw, float vh, bool hovered, float dt);
    int terrainTool = 0, brushLayer = 0;
    float brushRadius = 6, brushStrength = 0.4f, flattenTo = 0;
    bool brushing = false;
    std::vector<std::pair<V3, V3>> brushRing;
    struct { float size = 120, height = 18, rough = 0.4f; int points = 129, seed = 1; bool island = false; } hills;
    void buildGame();
    void exportDialog();
    std::unique_ptr<exporter::Options> exportOptions;
    exporter::Players exportPlayers;
    bool exportCan[3] = {};
    int exportTo = 0;
    std::string exportFile, exported, exportSays;
    std::shared_ptr<std::pair<std::string, uint64_t>> exportMade;
    std::shared_ptr<std::string> exportNote;                // what to know about an export that went well
    std::future<std::vector<signing::Certificate>> askedCertificates;
    std::vector<signing::Certificate> certificates;
    bool knowsCertificates = false;                // where the program ended up, and how large it all is
    std::future<std::string> exporting;
    std::map<std::string, float> passAverage;
    /** What the editor itself takes of a frame, by part: for the profiler. */
    struct Spent { std::map<std::string, float>& into; const char* name; std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now(); ~Spent() { into[name] += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count(); } };
    std::map<std::string, float> spentNow, spentAverage;
    std::vector<float> history;
    bool showBuild = false;
    int testFrame = 0;

    // ---- scene view
    V3 camFwd() const;
    V3 pivot() const { return camEye + camFwd() * pivotDist; }
    void ensureTarget(Target& t, int w, int h);
    void dropThumbs();
    bool toScreen(V3 p, float& sx, float& sy, float vw, float vh) const;
    void mouseRay(float mx, float my, float vw, float vh, V3& o, V3& d) const;
    bool gizmo(float ox, float oy, float mx, float my, float vw, float vh, bool hovered, bool draw);
    void axisWidget(float ox, float oy, float vw);
    V3 groundAt(float mx, float my, float vw, float vh, float y = 0);

    // ---- assets
    void scanAssets();
    Thumb& thumb(const AssetItem& a);
    void makeThumb(const std::string& name, const std::string& kind, Thumb& t);
    void importFile(const std::string& file, bool embed);
    /** Files of other programs are read on a thread of their own. `asset`: this model is made anew; `own`: the file is a copy that may go afterwards. */
    void bring(const std::string& file, bool embed, const std::string& asset = "", bool own = false, bool film = false);
    void bringing();
    struct Bringing;
    std::deque<std::shared_ptr<Bringing>> brought;
    std::set<std::string> refused;                              // files that could not be read, with their time: not again and again
    std::map<std::string, double> watched;
    double sourcesAt = 0;
    bool assetField(const char* label, Json& obj, const char* key, const char* kind);
    void dropAssetOnScene(const std::string& name, const std::string& kind, V3 at, int targetId);
};

/** What can be imported, for the dialog. */
inline constexpr const char* IMPORT_FILES = "Assets|*.glb;*.gltf;*.obj;*.blend;*.fbx;*.stl;*.ply;*.usd;*.usda;*.usdc;*.usdz;*.abc;*.dae;*.unitypackage;*.unity;*.prefab;*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.wav;*.mp3;*.ogg;*.flac;*.cube;*.vx|All files|*.*";

/** File dialog of the system (Windows); elsewhere an empty text = use the text field. */

/** Colour of a group of nodes and blocks. */
ImU32 groupColor(const std::string& group);

/** Icons drawn as vectors (no icon fonts). */
namespace icons {
void draw(const char* kind, float x, float y, float s, unsigned col);
bool button(const char* id, const char* kind, bool active, const char* tip, float size = 26);
}

}  // namespace vxe
