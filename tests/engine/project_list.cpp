// Which files are one project, and the numbers of versions. g++ -std=c++20 -Isrc tests/engine/project_list.cpp -o t && ./t
#include <cstdio>

#include "app/project_list.h"

using namespace vxe::project;

int main() {
    int bad = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { printf("FAIL %s\n", what); bad++; } };
    check(aside("_render") && aside(".vx") && aside("build") && aside("Build") && aside("Content") && !aside("LOT 737") && !aside("builder"), "folders that are not looked into");
    int compared = 0;
    const auto same = [&](const Listed& a, const Listed& b) { compared++; return a.uid.empty() || b.uid.empty() ? a.path.back() == b.path.back() : false; };
    const std::vector<Listed> l = {
        {"/p/a/x1", "/p/a", "Game", "", 10, 5}, {"/p/b/y1", "/p/b", "Game", "", 10, 9},        // a copy: equal in all
        {"/p/c/z2", "/p/c", "Game", "", 10, 7},                                                // the same name and size, but another game
        {"/p/a/old3", "/p/a", "Game", "", 12, 1},                                              // an older file in the folder of the first
        {"/p/d/q4", "/p/d", "Other", "id1", 50, 3}, {"/p/e/r5", "/p/e", "Renamed", "id1", 60, 8}, {"/p/f/s6", "/p/f", "Other", "id2", 50, 2},
    };
    const auto g = projectsOf(l, same);
    check(g.size() == 5, "five projects");
    check(g[0] == std::vector<size_t>({1, 0}), "the newest copy stands for both");
    check(g[1] == std::vector<size_t>({5, 4}), "one id, one project, whatever its name");
    check(g[2] == std::vector<size_t>({2}) && g[3] == std::vector<size_t>({6}), "others stay for themselves");
    check(compared < 10, "contents are compared only when name and size are equal");
    for (auto& [a, b] : std::vector<std::pair<std::string, std::string>>{{"1.0", "1.1"}, {"2.3.9", "2.3.10"}, {"9", "10"}, {"1.0-beta", "1.1-beta"}, {"beta", "beta 2"}, {"", "1.0"}, {"0.99", "0.100"}}) check(nextVersion(a) == b, (a + " -> " + nextVersion(a)).c_str());
    puts(bad ? "project list: FAILED" : "project list: ok");
    return bad;
}
