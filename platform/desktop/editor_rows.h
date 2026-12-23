// Rows of properties: a name on the left, a control for one field of a JSON object on the right. true: the user changed it.
#pragma once

#include <string>

#include "editor.h"

namespace vxe {

bool parseHex(const std::string& s, float c[4]);
std::string toHex(const float c[4], bool alpha);
void label(const char* t);
bool vec3Row(const char* name, Json& obj, const char* key, float speed, float def, bool* lock = nullptr);
bool colorRow(const char* name, Json& obj, const char* key, const char* def, bool alpha = false);
bool floatRow(const char* name, Json& obj, const char* key, float def, float speed, float lo, float hi, const char* fmt = "%.3g");
bool boolRow(const char* name, Json& obj, const char* key, bool def);
bool comboRow(const char* name, Json& obj, const char* key, const char* const* values, const char* const* names, int n, const char* def);
bool component(const char* title, const char* icon, bool* remove = nullptr);

}  // namespace vxe
