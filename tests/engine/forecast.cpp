// The time that a film still takes: an even start and an expensive middle must not surprise anybody.
#include "app/forecast.h"

#include <cstdio>
#include <cstdlib>
#include <functional>

using vxe::Forecast;

static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) { printf("FAIL %s\n", what); bad++; } }

/** The largest error of the promised end from `after` of the film on, as a part of the whole time. `machine`: the real frames cost that many times the measured ones. */
static double worst(const std::function<double(int)>& cost, int total, int from, double after, double machine) {
    Forecast f;
    const int n = Forecast::places(total - from);
    for (int i = 0; i < n; i++) { const int at = Forecast::place(i, n, from, total); check(at >= from && at < total, "a place in the film"); f.add(at, cost(at)); }
    double all = 0, spent = 0, most = 0;
    for (int i = from; i < total; i++) all += cost(i) * machine;
    for (int i = from; i < total; i++) {
        if (i >= from + (total - from) * after) most = std::max(most, std::abs(spent + f.left(from, i, total, spent) - all) / all);
        spent += cost(i) * machine * (0.9 + 0.2 * (rand() % 100) / 100);
    }
    check(f.left(from, total, total, spent) == 0, "nothing is left at the end");
    if (getenv("SHOW")) printf("%.3f\n", most);
    return most;
}

int main() {
    const auto even = [](int) { return 1.0; };
    const auto rises = [](int i) { return i < 2000 ? 1.0 : 1.0 + std::min(3.0, (i - 2000) / 800.0); };           // quiet first, then a scene with much more in it
    const auto jumps = [](int i) { return i / 700 % 2 ? 3.0 : 1.0; };
    check(Forecast::places(150) == 0 && Forecast::places(400) >= 4 && Forecast::places(100000) == 40, "how many places");
    check(worst(even, 3000, 0, 0, 1) < 0.02, "even");
    check(worst(rises, 9900, 0, 0, 1) < 0.04, "rises");
    check(worst(rises, 9900, 2500, 0, 1) < 0.04, "goes on in the middle");
    check(worst(jumps, 9900, 0, 0, 1) < 0.1, "jumps");
    check(worst(rises, 9900, 0, 0.2, 1.5) < 0.12, "a slower machine than at the look: soon noticed");
    puts(bad ? "forecast: bad" : "forecast ok");
    return bad;
}
