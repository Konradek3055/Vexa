// Visual scripts of VX: a node graph (PC – like Blueprints) or blocks (phone – like Scratch). The same format
// in the project: project.graphs[name] = {"nodes":[{id,type,x,y,params}], "links":[{from,out,to,in}]}.
// A graph compiles to an ordinary VX behaviour class "Graf_<name>" – it works like a script written by hand.
#pragma once

#include <string>
#include <vector>

#include "../core/json.h"

namespace vxe {
namespace visual {

enum class PinType { Exec, Number, Bool, Text, Object, Any };

struct Pin { std::string name; PinType type; std::string param; };   // param: name of the node's parameter for the default value
struct Param { std::string key, label, kind, def; };                // kind: number, text, bool, key, choice:a|b|c, asset:model|image|sound|prefab|scene

struct NodeDef {
    std::string type, title, category, help;   // category: event, action, flow, data
    bool execIn = false;
    std::vector<std::string> execOuts;
    std::vector<Pin> ins, outs;
    std::vector<Param> params;
};

const std::vector<NodeDef>& nodeDefs();
const NodeDef* def(const std::string& type);
/** Node definitions as JSON (for the block editor on Android). */
Json defsJson();
/** Class name of a graph. */
std::string className(const std::string& graphName);
/** VX code of the behaviour class of a graph; errors (e.g. a data loop) go to err. */
std::string compile(const std::string& graphName, const Json& graph, std::string& err);

}  // namespace visual
}  // namespace vxe
