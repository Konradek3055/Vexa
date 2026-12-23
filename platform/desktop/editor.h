// Editor of VX Engine (PC) in the style of Unity/Unreal: toolbar with Play/Pause/Step, Hierarchy (scenes, tree,
// dragging), Scene view (flying camera, handles for move/rotate/scale, grid, colliders), Game view,
// Inspector with components, Project browser (assets with thumbnails, import by dropping files), script
// editor with colours and suggestions, Console, Animation (clip preview), Graphs (visual scripts).
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../../src/app/project.h"
#include <imgui.h>

#include "../../src/app/visual.h"
#include "screen.h"

struct GLFWwindow;
class TextEditor;

namespace vxe {

struct Thumb { gpu::Texture* tex = nullptr; int w = 0, h = 0; bool tried = false; };

struct AssetItem {
    std::string name;      // asset name (relative path) or script file / prefab / scene / graph
    std::string kind;      // model, image, sound, script, prefab, scene, graph, other
    std::string folder;    // folder in the browser
    bool embedded = false;
};

class Editor {
public:
    Editor(GLFWwindow* win, gpu::Device& dev, std::string path);
    ~Editor();
    /** One frame of the interface (call between ImGui::NewFrame and ImGui::Render). */
    void frame(float dt);
    bool wantsQuit() const { return quit; }
    /** Another graphics API was chosen: the program opens the window again with it. */
    std::string wantsApi() const { return otherApi; }
    const std::string& file() const { return path; }
    /** What may only happen between two frames of the graphics device. */
    void between();
    /** A picture of the whole interface as it was drawn last (tests). */
    void shootWindow(const std::string& file, int w, int h, UiRenderer& ui);
    void setTitle();
    /** Default window layout (first start or Window → Restore the window layout). */
    std::function<void(unsigned)> layout;
    void resetLayout() { layoutPending = true; }
    /** Files dropped on the window (Explorer) → import into the project. */
    void dropFiles(const std::vector<std::string>& files);

private:
    GLFWwindow* win;
    gpu::Device& dev;
    std::string otherApi;
    std::string path;
    Json proj;
    std::string sceneName;            // the edited scene
    bool dirty = false;
    bool quit = false;
    bool layoutPending = false;
    int focusScene = 0;
    std::unique_ptr<Engine> edit;     // the scene in the editor (without scripts)
    std::unique_ptr<Engine> play;     // the running game
    bool paused = false, stepOnce = false;
    std::unique_ptr<audio::Device> sound;
    SceneRenderer renderer;
    SceneAssets editAssets, playAssets;
    std::vector<gpu::Texture*> old;       // no longer needed, but perhaps still in the interface of this frame
    bool wantShot = false;
    int selected = 0;
    std::string statusMsg;
    float statusTime = 0;
    float fps = 60, frameTime = 1.0f / 60;
    // history of changes
    std::vector<std::string> undo, redo;
    std::string undoBase;
    std::vector<std::string> console;
    // scene view: flying camera (as in Unity: RMB + WSAD, Alt+LMB orbit, middle button – pan)
    struct Target { gpu::Texture* color = nullptr; ViewState view; int w = 0, h = 0; };
    Target sceneRT, gameRT;
    V3 camEye{8, 7, 12};
    float yaw = 3.75f, pitch = -0.42f, pivotDist = 14;
    float flySpeed = 8;
    int gizmoMode = 1;                // 0 hand (Q), 1 move (W), 2 rotate (E), 3 scale (R)
    bool localSpace = false;
    bool snap = false;
    float snapMove = 0.5f, snapRot = 15, snapScale = 0.1f;
    int gizmoAxis = -1;               // 0..2 axis, 3..5 plane (YZ, XZ, XY), 6 everything
    float gizmoAccum[3] = {0, 0, 0};
    Json gizmoStartVal;
    bool showGrid = true, showColliders = true, showStats = false;
    int gameAspect = 0;               // 0 any, 1 16:9, 2 9:16, 3 4:3
    bool gameTicked = false;
    int gameW = 1280, gameH = 720;
    V3 gizmoStartPos;                 // position/rotation/scale at the beginning of a drag
    V3 gizmoStartHit;
    float gizmoStartAngle = 0;
    float gizmoStartMouse[2] = {0, 0};
    void tickPlay(float dt, const Input& in);
    // panels
    bool showApi = false, showAbout = false, showImport = false, showNewScene = false;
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
    std::map<std::string, Thumb> thumbs;
    // scripts
    std::unique_ptr<TextEditor> code;
    std::string codeFile = "main.vx";
    std::string codeError;
    int codeErrorLine = -1;
    bool codeFocus = false;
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
    void snapshot();
    void doUndo();
    void doRedo();
    void startPlay();
    void stopPlay();
    void saveProject(const std::string& p);
    void openProject(const std::string& p);
    void newProject();
    void log(const std::string& s);
    void status(const std::string& s);
    AssetReader reader() const;
    Json& sceneJson();
    Json* selEntity();
    void select(int id);
    void addEntity(Json e, bool atPivot = true);
    void deleteEntity(int id);
    void duplicateEntity(int id);
    void makePrefab(int id);
    void focusSelected();
    void applySelected();
    void switchScene(const std::string& name);
    void openScript(const std::string& file, int line = -1);
    std::vector<std::string> behaviourClasses();

    // ---- windows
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
    void animationPanel();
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
    void statusBar();
    void profilerPanel();
    void setQuality(int level);
    void saveSettings() const;
    void loadSettings();
    void buildGame();
    std::map<std::string, float> passAverage;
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
    bool assetField(const char* label, Json& obj, const char* key, const char* kind);
    void dropAssetOnScene(const std::string& name, const std::string& kind, V3 at, int targetId);
};

/** File dialog of the system (Windows); elsewhere an empty text = use the text field. */
std::string openFileDialog(const char* filter, bool save, const std::string& def = "");

/** Colour of a group of nodes and blocks. */
ImU32 groupColor(const std::string& group);

/** Icons drawn as vectors (no icon fonts). */
namespace icons {
void draw(const char* kind, float x, float y, float s, unsigned col);
bool button(const char* id, const char* kind, bool active, const char* tip, float size = 26);
}

}  // namespace vxe
