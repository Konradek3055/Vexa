#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "between_d3d12.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace vxe::gpu {

namespace {
double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void must(HRESULT r, const char* what) { if (FAILED(r)) { char t[96]; snprintf(t, sizeof t, "%s failed (0x%08x)", what, (unsigned)r); throw std::runtime_error(t); } }
}  // namespace

Presenter12::Presenter12(ID3D12Device* d, IDXGIFactory4* f, HWND window, int w, int h, bool tear) : tearing(tear) {
    D3D12_COMMAND_QUEUE_DESC q = {};
    q.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;                 // a picture that is due does not wait for the next frame to be drawn
    must(d->CreateCommandQueue(&q, IID_PPV_ARGS(queue.GetAddressOf())), "the queue of the screen");
    DXGI_SWAP_CHAIN_DESC1 s = {};
    s.Width = (UINT)w; s.Height = (UINT)h; s.Format = DXGI_FORMAT_R8G8B8A8_UNORM; s.SampleDesc.Count = 1;
    s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; s.BufferCount = BUFFERS; s.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; s.Scaling = DXGI_SCALING_NONE;
    s.Flags = (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0) | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    Ptr<IDXGISwapChain1> one;
    must(f->CreateSwapChainForHwnd(queue.Get(), window, &s, nullptr, nullptr, one.GetAddressOf()), "CreateSwapChainForHwnd");
    f->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
    must(one.As(&swap), "IDXGISwapChain3");
    swap->SetMaximumFrameLatency(2);
    room = swap->GetFrameLatencyWaitableObject();
    for (int i = 0; i < BUFFERS; i++) {
        must(swap->GetBuffer((UINT)i, IID_PPV_ARGS(back[i].GetAddressOf())), "GetBuffer");
        must(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(alloc[i].GetAddressOf())), "CreateCommandAllocator");
    }
    must(d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc[0].Get(), nullptr, IID_PPV_ARGS(list.GetAddressOf())), "CreateCommandList");
    list->Close();
    must(d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf())), "CreateFence");
    event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, Windows 10 1803 */, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    thread = std::thread([this] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); run(); });
}

Presenter12::~Presenter12() {
    { std::lock_guard<std::mutex> l(lock); stop = true; }
    changed.notify_all();
    if (thread.joinable()) thread.join();
    if (fence->GetCompletedValue() < fenceNo && SUCCEEDED(fence->SetEventOnCompletion(fenceNo, event))) WaitForSingleObject(event, 2000);
    if (room) CloseHandle(room);
    if (event) CloseHandle(event);
    if (timer) CloseHandle(timer);
}

void Presenter12::show(const Job& j) {
    { std::lock_guard<std::mutex> l(lock); jobs.push_back(j); busySlot[j.slot]++; }
    changed.notify_all();
}
void Presenter12::waitFor(int slot) { std::unique_lock<std::mutex> l(lock); const double t = now(); changed.wait(l, [&] { return !busySlot[slot]; }); waited += now() - t; }
void Presenter12::waitRoom() { std::unique_lock<std::mutex> l(lock); const double t = now(); changed.wait(l, [&] { return jobs.empty(); }); waited += now() - t; }

/** Sleeps until shortly before, then looks at the clock: Windows wakes nobody to the tenth of a millisecond. */
void Presenter12::until(double t) {
    for (;;) {
        const double left = t - now();
        if (left <= 0) return;
        if (left > 0.0012 && timer) {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)((left - 0.0008) * 1e7);
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) { WaitForSingleObject(timer, 100); continue; }
        }
        YieldProcessor();
    }
}

bool Presenter12::put(ID3D12Resource* picture, bool vsync) {
    if (room) WaitForSingleObjectEx(room, 200, FALSE);
    const UINT i = swap->GetCurrentBackBufferIndex();
    if (fence->GetCompletedValue() < at[i] && SUCCEEDED(fence->SetEventOnCompletion(at[i], event))) WaitForSingleObject(event, INFINITE);
    HRESULT r = alloc[i]->Reset();
    if (SUCCEEDED(r)) r = list->Reset(alloc[i].Get(), nullptr);
    if (SUCCEEDED(r)) {
        D3D12_RESOURCE_BARRIER b = {};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {back[i].Get(), 0, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST};
        list->ResourceBarrier(1, &b);
        list->CopyResource(back[i].Get(), picture);
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        list->ResourceBarrier(1, &b);
        r = list->Close();
    }
    if (FAILED(r)) { bad = r; return false; }
    ID3D12CommandList* l = list.Get();
    queue->ExecuteCommandLists(1, &l);
    at[i] = ++fenceNo;
    queue->Signal(fence.Get(), fenceNo);
    r = swap->Present(vsync ? 1 : 0, !vsync && tearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
    if (FAILED(r)) { bad = r; return false; }
    pictures++;
    return true;
}

void Presenter12::run() {
    double last = 0, came = 0, every = 1.0 / 60;                      // when the last picture was shown, when the last frame was ready, how long a frame takes
    for (;;) {
        Job j;
        double stood = 0;
        {
            std::unique_lock<std::mutex> l(lock);
            changed.wait(l, [&] { return stop || !jobs.empty(); });
            if (jobs.empty()) return;
            j = jobs.front();
            jobs.erase(jobs.begin());
            stood = std::exchange(waited, 0.0);
        }
        changed.notify_all();                                         // the game may go on: its next frame is drawn while this one is shown
        if (FAILED(bad.load())) {}
        else {
            if (j.done->GetCompletedValue() < j.value && SUCCEEDED(j.done->SetEventOnCompletion(j.value, event))) WaitForSingleObject(event, INFINITE);
            const double t = now();
            // what the frame itself took: the time that the game stood still because of this thread says nothing about it
            const double took = std::clamp(t - came - stood, 0.0005, 0.25);
            if (came > 0) every = took > every * 2.5 || took < every * 0.4 ? took : every + (took - every) * 0.12;
            came = t;
            // a little faster than the frames come: what is shown does not become the reason that the game waits
            const double step = every / j.count * 0.98;
            double due = std::clamp(last + step, t, t + step);
            for (int i = 0; i < j.count; i++) {
                until(due);
                if (!put(j.pictures[i], j.vsync)) break;
                last = now();
                due = std::max(due, last - step * 0.5) + step;
            }
            // the copies are made before anyone draws into these pictures again
            if (fence->GetCompletedValue() < fenceNo && SUCCEEDED(fence->SetEventOnCompletion(fenceNo, event))) WaitForSingleObject(event, 1000);
        }
        { std::lock_guard<std::mutex> l(lock); busySlot[j.slot]--; }
        changed.notify_all();
    }
}

}  // namespace vxe::gpu
#endif
