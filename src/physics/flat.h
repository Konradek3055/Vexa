// Physics of flat games (Box2D v3) for scripts: body2d(), joint2d(), ground2d(), raycast2d(). It works in the units of the 2D screen, y goes down.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "../vx/vx.h"

namespace vxe {

class Flat {
public:
    Flat();
    ~Flat();
    /** The functions and the class Body2D. */
    void bind(vx::VM& vm);
    /** Moves everything, writes the results into the objects and calls on_touch2d(a, b). `error` gets the errors of scripts. */
    void step(vx::VM& vm, float dt, const std::function<void(const std::string&)>& error);
    void clear();
    void mark(vx::VM& vm);
    int count() const;

private:
    struct World;
    std::unique_ptr<World> w;
};

}  // namespace vxe
