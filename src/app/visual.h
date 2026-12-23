// Visual scripts of VX, in two shapes with one library of nodes:
//   blueprints: nodes joined by wires, like in Unreal: events, actions, values, variables, functions, waiting in the middle;
//   blocks: pieces that click together, like in Scratch.
// Both live in project.graphs[name] and compile to an ordinary VX behaviour class "Graph_<name>".
//
// Blueprint: {"variables": [{"name", "type", "value", "public"}], "nodes": [{"id", "type", "x", "y", "in": {pin: value}, "params": {}}],
//             "links": [{"from", "out", "to", "in"}], "notes": [{"x", "y", "w", "h", "text"}],
//             "functions": [{"name", "inputs": [{"name", "type"}], "outputs": […], "nodes", "links"}]}
// Blocks:    {"kind": "blocks", "variables": […], "stacks": [{"x", "y", "blocks": [BLOCK]}]}
//             BLOCK = {"type", "in": {pin: value or {"block": BLOCK}}, "params": {}, "bodies": {exit: [BLOCK]}}
#pragma once

#include <string>
#include <vector>

#include "../core/json.h"

namespace vxe {
namespace visual {

enum class PinType { Exec, Number, Bool, Text, Vector, Object, List, Any };
const char* typeName(PinType t);
PinType typeFrom(const std::string& name);
/** Can a wire go from an output of one type to an input of the other? */
bool fits(PinType from, PinType to);

/** def: of an input its value without a wire; of an output of a value node the VX expression. kind: how the value is edited – "", key, choice:a|b, asset:model|image|sound|prefab|scene, code, color. */
struct Pin { std::string id, name; PinType type = PinType::Any; std::string def, kind; };
struct Param { std::string id, name, kind, def; };           // cannot be wired; kind also: number, bool, text, var, function

struct NodeDef {
    enum Kind { Event, Action, Value };
    std::string type, title, group, help;
    Kind kind = Action;
    std::vector<Pin> execOuts, ins, outs;
    std::vector<Param> params;
    std::string code;                                       // lines of an action, see visual.cpp
    bool waits = false;                                     // the steps after it may come later
    bool blocks = true;                                     // is there a block for it?
};

const std::vector<NodeDef>& nodeDefs();
const std::vector<std::string>& groups();
const NodeDef* def(const std::string& type);
/** The definition with the pins that depend on the graph: variables, functions, numbers of exits. */
NodeDef defOf(const Json& graph, const Json& node);
Json defsJson();

std::string className(const std::string& graphName);
/** VX code of the behaviour class. trace: the game tells which nodes run (engine function _trace). */
std::string compile(const std::string& graphName, const Json& graph, std::string& err, bool trace = false);
/** The same program as a blueprint. */
Json blueprintFrom(const Json& blocks);
Json newBlueprint();
Json newBlocks();

}  // namespace visual
}  // namespace vxe
