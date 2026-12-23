// The language of the interface. English is written in the code; other languages are files, assets/vx/lang/*.json: {"name": …, "texts": {"English": "translated"}}.
//
// Include this file last. From there on ImGui means `ui`: the same functions, but what is written between quotes in a call is translated. Variables are shown as they
// are, because they may be names of the user; for tables of texts there is T(). tools/strings.py checks the files against the code.
#pragma once

#include <algorithm>
#include <cmath>
#include <imgui.h>

#include "accent.h"
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace vxe {

/** The text in the language that was chosen, or as it is. The answer stays valid until another language is chosen. */
const char* T(const char* english);
/** For a label: what is shown changes with the language, the identity does not. */
const char* L(const char* english);
/** For the name of a window: always with its identity behind it. */
const char* W(const char* english);

struct Language { std::string code, name; };
/** Those that are there; English first. */
const std::vector<Language>& languages();
/** "" = that of the system. */
void setLanguage(const std::string& code);
const std::string& language();
/** Where a phone says which language it speaks. */
void systemLanguage(const std::string& code);

}  // namespace vxe

namespace ui {
using namespace ImGui;
using vxe::L; using vxe::T; using vxe::W;
template <size_t N> using Lit = const char (&)[N];

/** Colours a slider up to its value. */
inline void filled(float a, float b, float v, ImGuiSliderFlags g) {
    if (!(b > a) || !ImGui::IsItemVisible()) return;
    float k = (g & ImGuiSliderFlags_Logarithmic) && a > 0 ? std::log(std::max(v, a) / a) / std::log(b / a) : (v - a) / (b - a);
    k = std::clamp(k, 0.0f, 1.0f);
    const ImVec2 p = ImGui::GetItemRectMin(), q(p.x + ImGui::CalcItemWidth(), ImGui::GetItemRectMax().y);
    const float x = p.x + (std::min(q.x, ImGui::GetItemRectMax().x) - p.x) * k;
    if (x > p.x + 2) ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(x, q.y), vxe::accent32(52), ImGui::GetStyle().FrameRounding, k < 0.98f ? ImDrawFlags_RoundCornersLeft : ImDrawFlags_RoundCornersAll);
}

// ---- labels
template <size_t N> bool Button(Lit<N> l, const ImVec2& s = {}) { return ImGui::Button(L(l), s); }
inline bool Button(const std::string& l, const ImVec2& s = {}) { return ImGui::Button(l.c_str(), s); }
template <size_t N> bool SmallButton(Lit<N> l) { return ImGui::SmallButton(L(l)); }
template <size_t N> bool MenuItem(Lit<N> l, const char* k = nullptr, bool on = false, bool can = true) { return ImGui::MenuItem(L(l), k, on, can); }
template <size_t N> bool MenuItem(Lit<N> l, const char* k, bool* on, bool can = true) { return ImGui::MenuItem(L(l), k, on, can); }
template <size_t N> bool BeginMenu(Lit<N> l, bool can = true) { return ImGui::BeginMenu(L(l), can); }
template <size_t N> bool Checkbox(Lit<N> l, bool* v) { return ImGui::Checkbox(L(l), v); }
template <size_t N> bool RadioButton(Lit<N> l, bool on) { return ImGui::RadioButton(L(l), on); }
template <size_t N> bool Selectable(Lit<N> l, bool on = false, ImGuiSelectableFlags f = 0, const ImVec2& s = {}) { return ImGui::Selectable(L(l), on, f, s); }
template <size_t N> bool CollapsingHeader(Lit<N> l, ImGuiTreeNodeFlags f = 0) { return ImGui::CollapsingHeader(L(l), f); }
template <size_t N> bool TreeNode(Lit<N> l) { return ImGui::TreeNode(L(l)); }
template <size_t N> bool TreeNodeEx(Lit<N> l, ImGuiTreeNodeFlags f = 0) { return ImGui::TreeNodeEx(L(l), f); }
template <size_t N> bool DragFloat(Lit<N> l, float* v, float s = 1, float a = 0, float b = 0, const char* f = "%.3f", ImGuiSliderFlags g = 0) { return ImGui::DragFloat(L(l), v, s, a, b, f, g); }
template <size_t N> bool SliderFloat(Lit<N> l, float* v, float a, float b, const char* f = "%.3f", ImGuiSliderFlags g = 0) { const bool c = ImGui::SliderFloat(L(l), v, a, b, f, g); filled(a, b, *v, g); return c; }
template <size_t N> bool SliderInt(Lit<N> l, int* v, int a, int b, const char* f = "%d", ImGuiSliderFlags g = 0) { const bool c = ImGui::SliderInt(L(l), v, a, b, f, g); filled((float)a, (float)b, (float)*v, g); return c; }
template <size_t N> bool InputInt(Lit<N> l, int* v, int s = 1, int f = 100, ImGuiInputTextFlags g = 0) { return ImGui::InputInt(L(l), v, s, f, g); }
template <size_t N> bool ColorEdit3(Lit<N> l, float* c, ImGuiColorEditFlags f = 0) { return ImGui::ColorEdit3(L(l), c, f); }
template <size_t N> bool ColorEdit4(Lit<N> l, float* c, ImGuiColorEditFlags f = 0) { return ImGui::ColorEdit4(L(l), c, f); }
template <size_t N, size_t M, class... A> bool InputTextWithHint(Lit<N> l, Lit<M> h, A&&... a) { return ImGui::InputTextWithHint(L(l), T(h), std::forward<A>(a)...); }
template <size_t N> bool BeginCombo(Lit<N> l, const char* v, ImGuiComboFlags f = 0) { ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg)); const bool c = ImGui::BeginCombo(L(l), T(v), f); ImGui::PopStyleColor(); return c; }
/** The entries of a table are texts of the program. */
template <size_t N> bool Combo(Lit<N> l, int* v, const char* const items[], int n, int high = -1) {
    static thread_local std::vector<const char*> t;
    t.clear();
    for (int i = 0; i < n; i++) t.push_back(T(items[i]));
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    const bool c = ImGui::Combo(L(l), v, t.data(), n, high);
    ImGui::PopStyleColor();
    return c;
}
template <size_t N> bool Combo(Lit<N> l, int* v, const char* zeros, int high = -1) { return ImGui::Combo(L(l), v, zeros, high); }
template <size_t N> void SeparatorText(Lit<N> l) { ImGui::SeparatorText(T(l)); }
template <size_t N> void TableSetupColumn(Lit<N> l, ImGuiTableColumnFlags f = 0, float w = 0, ImGuiID id = 0) { ImGui::TableSetupColumn(T(l), f, w, id); }

// a text without arguments is a format too: "100%%"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-security"
#endif

// what is not written between quotes stays as it is
#define VXE_RAW(F) template <class P, class... A> requires std::is_pointer_v<P> auto F(const P& l, A&&... a) { return ImGui::F(l, std::forward<A>(a)...); }
VXE_RAW(Button) VXE_RAW(SmallButton) VXE_RAW(MenuItem) VXE_RAW(BeginMenu) VXE_RAW(Checkbox) VXE_RAW(RadioButton)
VXE_RAW(Selectable) VXE_RAW(CollapsingHeader) VXE_RAW(TreeNode) VXE_RAW(TreeNodeEx) VXE_RAW(DragFloat) VXE_RAW(SliderFloat)
VXE_RAW(SliderInt) VXE_RAW(InputInt) VXE_RAW(ColorEdit3) VXE_RAW(ColorEdit4) VXE_RAW(BeginCombo) VXE_RAW(Combo)
VXE_RAW(TableSetupColumn) VXE_RAW(SeparatorText) VXE_RAW(Text) VXE_RAW(TextDisabled) VXE_RAW(TextWrapped) VXE_RAW(SetTooltip)
#undef VXE_RAW
template <size_t N, class... A> bool TreeNodeEx(Lit<N> id, ImGuiTreeNodeFlags f, const char* format, A... a) { return ImGui::TreeNodeEx(id, f, format, a...); }

// ---- texts; a translation has the same % as the original (setLanguage throws the others away)
template <size_t N> void TextUnformatted(Lit<N> t) { ImGui::TextUnformatted(T(t)); }
template <class P> requires std::is_pointer_v<P> void TextUnformatted(const P& t, const char* end = nullptr) { ImGui::TextUnformatted(t, end); }
template <size_t N, class... A> void Text(Lit<N> f, A... a) { ImGui::Text(T(f), a...); }
template <size_t N, class... A> void TextDisabled(Lit<N> f, A... a) { ImGui::TextDisabled(T(f), a...); }
template <size_t N, class... A> void TextWrapped(Lit<N> f, A... a) { ImGui::TextWrapped(T(f), a...); }
template <size_t N, class... A> void TextColored(const ImVec4& c, Lit<N> f, A... a) { ImGui::TextColored(c, T(f), a...); }
template <class P, class... A> requires std::is_pointer_v<P> void TextColored(const ImVec4& c, const P& t, A... a) { ImGui::TextColored(c, t, a...); }
template <size_t N, class... A> void SetTooltip(Lit<N> f, A... a) { ImGui::SetTooltip(T(f), a...); }
template <size_t N, class... A> void SetItemTooltip(Lit<N> f, A... a) { ImGui::SetItemTooltip(T(f), a...); }

// ---- windows: whoever speaks of one by its name means the same one in every language
inline bool Begin(const char* n, bool* open = nullptr, ImGuiWindowFlags f = 0) { return ImGui::Begin(W(n), open, f); }
inline void SetWindowFocus() { ImGui::SetWindowFocus(); }
inline void SetWindowFocus(const char* n) { ImGui::SetWindowFocus(W(n)); }
inline void DockBuilderDockWindow(const char* n, ImGuiID d) { ImGui::DockBuilderDockWindow(W(n), d); }
inline ImGuiWindow* FindWindowByName(const char* n) { return ImGui::FindWindowByName(W(n)); }
inline void OpenPopup(const char* n, ImGuiPopupFlags f = 0) { ImGui::OpenPopup(W(n), f); }
inline bool BeginPopup(const char* n, ImGuiWindowFlags f = 0) { return ImGui::BeginPopup(W(n), f); }
inline bool BeginPopupModal(const char* n, bool* open = nullptr, ImGuiWindowFlags f = 0) { return ImGui::BeginPopupModal(W(n), open, f); }
inline bool IsPopupOpen(const char* n, ImGuiPopupFlags f = 0) { return ImGui::IsPopupOpen(n ? W(n) : nullptr, f); }
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
}  // namespace ui

#define ImGui ui
