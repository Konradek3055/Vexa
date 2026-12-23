# PhysX in Vexa

NVIDIA PhysX SDK, tag `ovphysx-0.8.1` (commit f87feb8a), Apache License 2.0 (`LICENSE.md`). Only the CPU part is here: no CUDA code, no samples,
no OmniPVD sources. `CMakeLists.txt` is ours: one static library, the same for Windows, Linux and Android.

Changes to NVIDIA's files, all marked `Vexa`: `foundation/PxMath.h` (no glibc symbol versions on Android), `foundation/unix/FdUnixThread.cpp` and `FdUnixMutex.cpp` (Android's C library has no `bits/local_lim.h`
and no priority ceilings), `foundation/windows/FdWindowsThread.cpp`, `pvd/include/PxProfileAllocatorWrapper.h` and the case of `winsock2.h` (MinGW).

`foundation/unix/FdUnixThread.cpp`: Android has no `pthread_cancel`, so `Thread::kill()` does nothing there (the engine never calls it).
