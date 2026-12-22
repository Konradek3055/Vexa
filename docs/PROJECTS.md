# Projects, program files and modules in C++

## A project

```
vx new hello            a project in VX
vx new hello --cpp      … with a module in C++
cd hello
vx run                  compile what has changed, start the program
vx build                dist/hello (dist\hello.exe): one file that runs without VX
```

```
hello/
  vx.toml               settings, also the packages of `vx pm`
  src/main.vx           the program; other modules beside it are found by `import`
  native/fast/*.cpp *.h     `import fast`: a module in C or C++ (native/fast.cpp is enough for a small one)
  vx_packages/          packages from `vx pm add`
  build/  dist/         made by vx, not for Git
```

`vx.toml` needs only what differs from the defaults:

```toml
[project]
name = "hello"
version = "0.1.0"

[build]
main = "src/main.vx"
include = ["data/**", "src/plugin_*.vx"]   # files the program reads, and modules imported by a computed name
exclude = ["*/tests/*"]
profile = "standard"                       # what the finished program may do: sandbox, standard, trusted
options = ["--deny-net"]                   # more switches of vx
windowed = false                           # Windows: true = no console window; an error opens a message box
icon = "app.ico"                           # Windows, when the program is built on Windows
extract = false                            # true: write the source files to disk too when the program starts

[native.fast]                              # only when the defaults are not enough
sources = ["native/fast/*.cpp", "third_party/lib.c"]
include = ["third_party/include"]
define = ["FAST=1"]
flags = ["-O3"]
libs = ["z"]
libdirs = ["third_party/lib"]
```

`vx run` takes the profile of the project when it asks for less than usual. A project that asks for `trusted` starts only with
`vx run --profile trusted`: the user decides that, not the project. The C++ of a project is machine code and can do anything, so run and
build only projects you trust, as with any other compiler.

## One program file

`vx build` follows the `import` lines from the main program, and puts the modules, the packages, the files of `include` and the interpreter into
one file. `vx build program.vx` does the same for a single program without a project.

- All arguments belong to the program. Its rights were chosen when it was built.
- `sys.frozen` is `True`, and `sys._MEIPASS` is the folder of the program (as in PyInstaller). Beside `__file__` are also the files of `include`.
- Source code stays in memory. Data files and modules in C++ are written once to a private folder of the user
  (`%LOCALAPPDATA%\vx\cache\apps`, `~/.cache/vx/apps`; `VX_CACHE` changes it) and compared with the program at every start.
- A SHA-256 sum finds a damaged file. It is no signature; sources in the file are packed, not encrypted.
- Modules beside the program file, `VX_PATH` and packages of the user are not looked at.
- For another system: `vx build --runtime vx-linux-arm64` with the `vx` of that system (from the releases). A project with C++ has to be built on
  the system it is for.
- Not supported yet: macOS, and packages that need the CPython bridge (numpy).

## Modules in C++

`#include "vx.hpp"` and write ordinary functions. Their types say how arguments and results are converted, wrong arguments are a `TypeError`,
C++ exceptions become exceptions of VX. `vx run` finds the header by itself.

```cpp
#include "vx.hpp"

struct Counter { int n = 0; };

VX_MODULE(m) {
    m.def("mean", [](const std::vector<double>& xs) {
        if (xs.empty()) throw vx::Error("ValueError", "no numbers");
        double sum = 0;
        for (double x : xs) sum += x;
        return sum / xs.size();
    });
    m.def("counter", [] { return vx::own<Counter>(); });        // an object of C++ that VX keeps
    m.def("step", [](Counter& c, int by) { return c.n += by; });
    m.set("version", 1);
}
```

Types: `bool`, integers, `float`, `double`, `std::string`, `vx::Bytes`, `std::vector`, `std::map`, `std::unordered_map`, `std::pair`, `std::tuple`,
`std::optional`, own classes made with `vx::own<T>`, and `vx::Value` for everything else (attributes, items, calls). `vx::Kept` keeps a value
after the call, `vx::Unlocked` lets other threads run during long work.

Plain C uses the table in `include/vx_api.h`; everything else is built on it. The table only grows at its end, so a module does not have to be
compiled again for a newer VX.

The compiler: MSVC (found by itself), g++ or clang; `CC` and `CXX` choose another. Outside a project, `import` loads `NAME.vxn` files only in the
`trusted` profile.

## The cache of compiled modules

Modules are kept in compiled form (`~/.cache/vx`, `%LOCALAPPDATA%\vx\cache`) and used again while the source and the build of VX are the same.
Programs without the right to write files do not write there. `--no-cache` or `VX_CACHE=` (empty) turns it off.
