// Which animation a figure shows, decided by what it does: states (a clip, or several that blend by a number such as the speed) and transitions between
// them with conditions. Made in the editor (Animation → States) or in a script, kept in the project under "animators".
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../core/json.h"
#include "assets.h"

namespace vxe {

struct Animator {
    struct Condition { std::string value; char is = '>'; float than = 0; };       // > < = !, or t: true once, then it is used up
    struct Transition { int from = -1, to = 0; std::vector<Condition> when; float fade = 0.2f, after = -1; };    // from -1: any state; after: earliest when so much of the clip has run (1: to its end)
    struct Clip { std::string name; float at = 0; };
    struct State { std::string name, by; std::vector<Clip> clips; float speed = 1; bool loop = true; };          // by: the number that blends the clips, sorted by `at`
    int start = 0;
    std::vector<State> states;
    std::vector<Transition> transitions;
    int find(const std::string& state) const;
    /** Throws std::runtime_error with what is wrong. */
    static std::shared_ptr<const Animator> parse(const Json& j);
};

/** One figure with an animator. */
struct AnimatorRun {
    struct Pose { std::vector<V3> t, s; std::vector<Quat> r; };
    std::shared_ptr<const Animator> a;
    std::map<std::string, float> values;    // speed, up, turn and ground are measured, the others come from scripts
    int state = 0, before = -1;             // before: the state that fades away; -2: a frozen pose does
    float ran = 0, ranBefore = 0;           // how often the clip has run through
    float fade = 0, fadeLen = 0;
    bool off = false;                       // play() has taken over
    bool moved = false;                     // `last` holds a place
    V3 last;
    float lastTurn = 0;
    Pose shown;                             // the last picture
    Pose frozen;

    AnimatorRun(std::shared_ptr<const Animator> of) : a(std::move(of)), state(a->start) {}
    void go(int to, float fadeTime);
    /** Measures how the figure moves. */
    void watch(const V3& pos, float turn, bool ground, float dt);
    /** Follows the transitions, lets time go on and gives the pose. */
    void pose(const ModelAsset& m, float dt, std::vector<V3>& T, std::vector<Quat>& R, std::vector<V3>& S);

private:
    float duration(const ModelAsset& m, int state, int& one, int& two, float& w) const;
    void sample(const ModelAsset& m, int state, float ran, Pose& p) const;
};

}  // namespace vxe
