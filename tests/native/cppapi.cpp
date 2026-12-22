// The conversions of vx.hpp (tests/build.py).
#include "vx.hpp"

struct Counter { int n = 0; static int alive; explicit Counter(int s) : n(s) { alive++; } ~Counter() { alive--; } };
int Counter::alive = 0;
static vx::Kept saved;

VX_MODULE(m) {
    m.def("half", [](double x) { return x / 2; });
    m.def("small", [](uint8_t x) { return x; });
    m.def("greet", [](const std::string& name) { return "hello " + name; });
    m.def("words", [](std::vector<std::string> w) { std::map<std::string, int> n; for (auto& x : w) n[x]++; return n; });
    m.def("flip", [](std::map<int, std::string> d) { std::unordered_map<std::string, int> r; for (auto& [k, v] : d) r[v] = k; return r; });
    m.def("pair", [](std::pair<int, bool> p, std::tuple<double, std::string> t) { return std::make_tuple(p.second, p.first, std::get<1>(t), std::get<0>(t)); });
    m.def("maybe", [](std::optional<int> x) -> std::optional<int> { if (x) return *x + 1; return std::nullopt; });
    m.def("bytes", [](vx::Bytes b) { std::swap(b.data.front(), b.data.back()); return b; });
    m.def("grid", [](std::vector<std::vector<double>> g) { double s = 0; for (auto& r : g) for (double x : r) s += x; return s; });
    m.def("counter", [](int start) { return vx::own<Counter>(start); });
    m.def("step", [](Counter& c, int by) { return c.n += by; });
    m.def("value", [](const Counter* c) { return c->n; });
    m.def("alive", [] { return Counter::alive; });
    m.def("fail", [](std::string kind) {
        if (kind == "vx") throw vx::Error("KeyError", "gone");
        if (kind == "range") return std::vector<int>{1}.at(5);
        if (kind == "std") throw std::runtime_error("oops");
        if (kind == "memory") throw std::bad_alloc();
        throw 5;
    });
    m.def("apply", [](vx::Value f, vx::Value list) { std::vector<double> r; for (int64_t i = 0; i < list.size(); i++) r.push_back(f(list[i]).as<double>()); return r; });
    m.def("save", [](vx::Value f) { saved = vx::Kept(f); });
    m.def("saved", [](VxCtx* c, int x) { return saved.get(c)(x, "text", 1.5); });
    m.def("shape", [](vx::Value o) { o.set("area", o.attr("w").as<double>() * o.attr("h").as<double>()); });
    m.set("version", 3);
}
