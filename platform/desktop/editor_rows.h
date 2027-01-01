// Rows of properties: a name on the left, a control for one field of a JSON object on the right. true: the user changed it.
#pragma once

#include <string>

#include "editor.h"

namespace vxe {

bool parseHex(const std::string& s, float c[4]);
std::string toHex(const float c[4], bool alpha);
/** A text of the program: it is shown in the chosen language. */
void label(const char* t);
/** A name of the user, as it is. */
void labelOf(const std::string& name);
bool vec3Row(const char* name, Json& obj, const char* key, float speed, float def, bool* lock = nullptr);
bool colorRow(const char* name, Json& obj, const char* key, const char* def, bool alpha = false);
/** Smoke, fire and the like: what they are called in a project and for people. */
extern const char* const EFFECTS[9];
extern const char* const EFFECT_NAMES[9];
extern const char* const LIQUIDS[8];
extern const char* const LIQUID_NAMES[8];
bool floatRow(const char* name, Json& obj, const char* key, float def, float speed, float lo, float hi, const char* fmt = "%.3g");
bool boolRow(const char* name, Json& obj, const char* key, bool def);
bool comboRow(const char* name, Json& obj, const char* key, const char* const* values, const char* const* names, int n, const char* def);
bool component(const char* title, const char* icon, bool* remove = nullptr);

/** Small letters, for searching. */
inline std::string lowered(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

}  // namespace vxe
