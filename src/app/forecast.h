// How long a long work still takes: what a few places of it cost is measured before, then it is corrected by what the finished ones have really cost.
#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace vxe {

class Forecast {
public:
    /** How many places are worth a look before `total` of them are worked through; 0: too few for it. */
    static int places(int total) { return total < 200 ? 0 : std::clamp(total / 80, 4, 40); }
    /** The place to look at: in the middle of the part that it stands for. */
    static int place(int i, int n, int from, int total) { return from + (int)(((double)i + 0.5) * (total - from) / n); }
    /** Place `at` has cost that much. In the order of the places. */
    void add(double at, double cost) { known.push_back({at, std::max(0.0, cost)}); }
    bool empty() const { return known.empty(); }
    /** What everything between `a` and `b` costs, as far as the looks tell. */
    double between(double a, double b) const {
        double sum = 0;
        for (size_t i = 0; i + 1 < known.size() && b > a; i++) {
            const double x = std::max(a, known[i].first), y = std::min(b, known[i + 1].first);
            if (y > x) sum += (cost(i, x) + cost(i, y)) / 2 * (y - x);
        }
        if (known.empty() || b <= a) return 0;
        sum += std::max(0.0, std::min(b, known.front().first) - a) * known.front().second;
        sum += std::max(0.0, b - std::max(a, known.back().first)) * known.back().second;
        return sum;
    }
    /** The rest, when `spent` was needed for what lies between `from` and `now`. */
    double left(double from, double now, double total, double spent) const {
        const double all = between(from, total), did = between(from, now), rest = between(now, total);
        // the looks count as much as three hundredths of the work: the first finished places do not throw the number about
        const double sure = all * 0.03 + 1e-9;
        return rest * (spent + sure) / (did + sure);
    }

private:
    std::vector<std::pair<double, double>> known;
    double cost(size_t i, double x) const {
        const auto& [a, u] = known[i];
        const auto& [b, v] = known[i + 1];
        return b > a ? u + (v - u) * (x - a) / (b - a) : v;
    }
};

}  // namespace vxe
