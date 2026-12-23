// The engine as a server for AI programs (Model Context Protocol): Claude Code, Codex, Cursor, VS Code, Gemini CLI and others start `vxengine --mcp [folder]` and get
// tools for scenes, scripts, films, pictures and exports. See docs/MCP.md.
#pragma once

#include <string>
#include <vector>

#include "../../src/core/json.h"
#include "../../src/gpu/gpu.h"

namespace vxe {

/** Reads JSON-RPC from the standard input, one message in a line, until it ends. Projects can only be opened and files only be written inside of `folder`. */
int runMcp(const std::string& folder, gpu::Api api);

/** For the settings: what has to be typed so that a program finds this server. */
struct McpClient { const char* name; std::string text; bool command; };      // command: for a terminal; else a piece for a settings file
std::vector<McpClient> mcpClients(const std::string& program);

}  // namespace vxe
