// Pictures between the pictures, on Direct3D 12: a library of AMD (FSR) or NVIDIA (DLSS) works out what was to be seen between the last frame and this one,
// and a thread of its own shows all of them in even steps. See docs/engine/rendering.md, "Frame generation".
#pragma once
#ifdef _WIN32
#include <d3d12.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "gpu.h"

namespace vxe::gpu {

constexpr int MOST_BETWEEN = 7;             // no library makes more of them for one frame

/** The pictures of a Betweens as Direct3D has them. The inputs are readable by compute shaders, the results are unordered access views. */
struct Between12 { ID3D12Resource *shown, *plain, *depth, *motion, *out[MOST_BETWEEN]; };

/** Shows finished pictures in even steps: its own thread, its own queue of the card, its own swap chain. */
class Presenter12 {
public:
    static constexpr int SLOTS = 3;         // pictures of the game that may be on the way: one is drawn, one is shown, one waits
    Presenter12(ID3D12Device* d, IDXGIFactory4* f, HWND window, int w, int h, bool tearing);
    ~Presenter12();                         // shows what it still has, then lets go of the window
    struct Job { ID3D12Resource* pictures[MOST_BETWEEN + 1] = {}; int count = 0, slot = 0; ID3D12Fence* done = nullptr; uint64_t value = 0; bool vsync = true; };
    void show(const Job& j);
    /** Until the pictures of this slot are not needed any more. */
    void waitFor(int slot);
    /** Until everything that was handed over is being shown: the next frame may begin. */
    void waitRoom();
    long long shown() const { return pictures.load(); }
    /** What went wrong on the thread, S_OK: nothing. */
    HRESULT failed() const { return bad.load(); }
private:
    static constexpr int BUFFERS = 4;
    template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    void run();
    bool put(ID3D12Resource* picture, bool vsync);
    void until(double t);
    Ptr<ID3D12CommandQueue> queue;
    Ptr<IDXGISwapChain3> swap;
    Ptr<ID3D12Resource> back[BUFFERS];
    Ptr<ID3D12CommandAllocator> alloc[BUFFERS];
    Ptr<ID3D12GraphicsCommandList> list;
    Ptr<ID3D12Fence> fence;
    uint64_t fenceNo = 0, at[BUFFERS] = {};
    HANDLE event = nullptr, room = nullptr, timer = nullptr;
    bool tearing = false;
    std::mutex lock;
    std::condition_variable changed;
    std::vector<Job> jobs;
    int busySlot[SLOTS] = {};
    bool stop = false;
    double waited = 0;                      // how long the game stood still for this thread since the last frame
    std::atomic<long long> pictures{0};
    std::atomic<HRESULT> bad{S_OK};
    std::thread thread;
};

}  // namespace vxe::gpu
#endif
