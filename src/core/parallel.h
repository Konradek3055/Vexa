// Work that can be shared by all cores: parallelFor(n, f) calls f(0) … f(n − 1) from several threads and comes back when all are done.
#pragma once

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace vxe {

template <class F> void parallelFor(size_t n, F&& f) {
    const size_t cores = std::min<size_t>(n, std::clamp(std::thread::hardware_concurrency(), 1u, 16u));
    if (cores <= 1) { for (size_t i = 0; i < n; i++) f(i); return; }
    std::atomic<size_t> next{0};
    const auto work = [&] { for (size_t i; (i = next++) < n;) f(i); };
    std::vector<std::thread> t;
    for (size_t i = 1; i < cores; i++) t.emplace_back(work);
    work();
    for (std::thread& x : t) x.join();
}

}  // namespace vxe
