// What a game keeps from one time to the next: save_game(), load_game(). A script names a save, never a file; the program that runs the game chooses the folder.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "bind.h"
#include "engine.h"

namespace vxe {

namespace fs = std::filesystem;

namespace {
constexpr size_t LARGEST = 16u << 20, MOST = 200;

/** "slot 1" → "game-slot 1.json": letters and digits stay, everything else becomes %XX, so that no name leads out of the folder or means a device. */
std::string fileOf(const std::string& name) {
    static const char* const HEX = "0123456789ABCDEF";
    std::string r = "game-";
    for (const char c : name) {
        const auto b = (unsigned char)c;
        if ((b >= '0' && b <= '9') || (b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || b == ' ' || b == '-' || b == '_') r += c;
        else { r += '%'; r += HEX[b >> 4]; r += HEX[b & 15]; }
    }
    return r + ".json";
}
std::string nameOf(const std::string& file) {
    if (file.size() < 11 || file.rfind("game-", 0) || file.compare(file.size() - 5, 5, ".json")) return "";
    std::string r;
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (size_t i = 5; i < file.size() - 5; i++) {
        if (file[i] == '%' && i + 2 < file.size() - 5 && digit(file[i + 1]) >= 0 && digit(file[i + 2]) >= 0) { r += (char)(digit(file[i + 1]) << 4 | digit(file[i + 2])); i += 2; }
        else r += file[i];
    }
    return r;
}
}  // namespace

void Engine::bindSaves() {
    VM& vm = *vmp;
    auto def = [&](const char* n, vx::NativeFn f) { vm.defineNative(n, std::move(f)); };
    const auto named = [](VM& vm, int argc, Value* a) {
        if (argc < 1 || !a[0].isObj() || a[0].o()->type != vx::OT::Str) vm.error("The name of a save has to be text");
        const std::string n = ((ObjStr*)a[0].o())->s;
        if (n.empty() || n.size() > 64) vm.error("The name of a save has 1 to 64 letters");
        return n;
    };
    const auto all = [this] {
        std::vector<std::pair<fs::file_time_type, std::string>> l;
        std::error_code ec;
        for (fs::directory_iterator i(fs::u8path(saves), ec), end; !ec && i != end; i.increment(ec)) {
            const auto u = i->path().filename().generic_u8string();
            if (const std::string n = nameOf(std::string(u.begin(), u.end())); !n.empty()) { std::error_code no; l.push_back({i->last_write_time(no), n}); }
        }
        std::sort(l.begin(), l.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        return l;
    };
    def("_save", [this, named, all](VM& vm, int argc, Value* a, const KwArgs*) {
        const std::string name = named(vm, argc, a);
        const bool gone = argc < 2 || a[1].isNil();
        const std::string text = gone ? "" : vm.toStr(a[1]);
        if (text.size() > LARGEST) vm.error("save_game(): more than 16 MB");
        if (saves.empty()) {
            if (gone) kept.erase(name);
            else { if (!kept.count(name) && kept.size() >= MOST) vm.error("save_game(): more than 200 saves"); kept[name] = text; }
            return Value::nil();
        }
        const fs::path dir = fs::u8path(saves), to = dir / fs::u8path(fileOf(name)), part = dir / fs::u8path(fileOf(name) + ".new");
        std::error_code ec;
        if (gone) { fs::remove(to, ec); return Value::nil(); }
        fs::create_directories(dir, ec);
        if (!fs::exists(to, ec) && all().size() >= MOST) vm.error("save_game(): more than 200 saves");
        // whole or not at all: the save before stays until the new one is on the disk
        bool good = false;
        { std::ofstream f(part, std::ios::binary); good = (f << text) && f.flush(); }
        if (good) { fs::rename(part, to, ec); good = !ec; }
        if (!good) { fs::remove(part, ec); vm.error("save_game(): the save cannot be written to the disk"); }
        return Value::nil();
    });
    def("_saved", [this, named](VM& vm, int argc, Value* a, const KwArgs*) {
        const std::string name = named(vm, argc, a);
        if (saves.empty()) { const auto it = kept.find(name); return it == kept.end() ? Value::nil() : vm.strv(it->second); }
        const fs::path from = fs::u8path(saves) / fs::u8path(fileOf(name));
        std::error_code ec;
        if (const auto size = fs::file_size(from, ec); ec || size > LARGEST) return Value::nil();
        std::ifstream f(from, std::ios::binary);
        std::stringstream s;
        if (!f || !(s << f.rdbuf())) return Value::nil();
        return vm.strv(s.str());
    });
    // the names, the latest first
    def("saved_games", [this, all](VM& vm, int, Value*, const KwArgs*) {
        ObjList* l = vm.list();
        vm.roots.push_back(Value::obj(l));
        if (saves.empty()) for (auto& [n, t] : kept) l->v.push_back(vm.strv(n));
        else for (auto& [t, n] : all()) l->v.push_back(vm.strv(n));
        vm.roots.pop_back();
        return Value::obj(l);
    });
    // for scene_state() and restore_scene() of the prelude: the fields of an object as a dictionary of its own, a class by its name, an object by its number
    def("_fields", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 1 || !a[0].isObj() || a[0].o()->type != vx::OT::Inst) vm.error("_fields(): expected an object");
        auto& f = ((ObjInst*)a[0].o())->fields;
        vx::ObjDict* d = vm.alloc<vx::ObjDict>();
        vm.roots.push_back(Value::obj(d));
        for (size_t i = 0; i < f.size(); i++) { const auto e = f.at(i); d->set(Value::obj(e.first), e.second); }
        vm.roots.pop_back();
        return Value::obj(d);
    });
    def("_class", [](VM& vm, int argc, Value* a, const KwArgs*) {
        const Value* v = argc > 0 && a[0].isObj() && a[0].o()->type == vx::OT::Str ? vm.globals->look(a[0]) : nullptr;
        return v && v->isObj() && v->o()->type == vx::OT::Class ? *v : Value::nil();
    });
    def("_with_id", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc > 0 && a[0].isNum()) for (auto& e : ents) if (!e->dead && fieldNum(vm, e->inst, "_id", -1) == a[0].n()) return Value::obj(e->inst);
        return Value::nil();
    });
}

}  // namespace vxe
