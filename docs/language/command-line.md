# The command line: `vx` and `vxpm`

`vx` runs programs, `vxpm` manages packages: two programs, like `python` and `pip`.

**Contents:** [Running programs](#running-programs) · [Profiles](#profiles) · [Single rights](#single-rights) · [Speed and limits](#speed-and-limits) · [Projects](#projects) · [Packages](#packages) · [Environment variables](#environment-variables)

## Running programs

| Command | What it does |
|---|---|
| `vx` | interactive console |
| `vx program.vx one two` | runs a program; the arguments are in `sys.argv` |
| `vx -c "print(1 + 1)"` | runs code from the command line |
| `vx -m module` | runs a module as a program, for example `vx -m http.server`, `vx -m unittest`, `vx -m timeit "sum(range(100))"` |
| `vx --check program.vx` | looks for syntax errors without running anything |
| `vx --version` | the version |

Switches of `vx` stand before the program, everything after it belongs to the program. The exit code is 0 when the program ended normally, 1 after an error, or the number given to `sys.exit()`.

## Profiles

A profile says what a program may do. Only the person at the command line, or the application that contains VX, chooses it; a program can neither change nor extend it.

| Profile | What a program may do | Used by |
|---|---|---|
| `sandbox` | No files, network, environment, threads or other programs. Budgets for instructions, memory and recursion; the first two cannot be caught | scripts of games, code from strangers or from an AI |
| `standard` | Files, network, environment, threads. No other programs | the default of `vx` |
| `trusted` | Everything in `standard`, and starting other programs and loading machine code | build scripts, tools, numpy |

```
vx --profile sandbox downloaded.vx
vx --profile trusted build.vx
```

## Single rights

Rights can be added to a profile or taken away. With a list only the named folders or hosts are meant.

| Switch | |
|---|---|
| `--allow-read[=DIR,…]` `--deny-read` | reading files |
| `--allow-write[=DIR,…]` `--deny-write` | writing, moving and deleting files |
| `--allow-net[=HOST,…]` `--deny-net` | network |
| `--allow-env` `--deny-env` | environment variables |
| `--allow-threads` `--deny-threads` | threads |
| `--allow-run` `--deny-run` | starting other programs |

```
vx --profile sandbox --allow-read=data analyse.vx        may read the folder data, nothing else
vx --deny-net --allow-write=out convert.vx               no network, writes only into out
```

## Speed and limits

| Switch | |
|---|---|
| `--jit`, `--no-jit` | machine code for hot loops and functions; on by default, off in the sandbox |
| `--no-cache` | compiles modules again instead of using the results of the last run |
| `--max-steps=N` | stops after about N instructions; the sandbox stops after 50 billion by itself |
| `--max-memory=MB` | limit of the memory for objects |

## Projects

| Command | What it does |
|---|---|
| `vx new NAME [--cpp]` | makes a project, with `--cpp` also a module in C++ |
| `vx run [FOLDER] [arguments]` | compiles what has changed and starts the project |
| `vx build [FOLDER]` | one program file in `dist` that runs without VX |
| `vx build program.vx [-o FILE]` | the same for a single program |

`vx build` also takes `--runtime FILE` (the `vx` of another system, to build for that system), `--include FILES`, `--icon FILE`, `--windowed`, `--extract`, `--profile=NAME` and the switches of rights. They are the same
settings as in `vx.toml`: [Projects, program files and modules in C++](../PROJECTS.md).

## Packages

For all your programs, like `pip`. The packages go to `~/.vx/packages`:

```
vxpm install requests "idna>=3" "rich[jupyter]"
vxpm install -r requirements.txt
vxpm install -U requests          a newer version
vxpm uninstall requests
```

For one project. Everyone who has `vx.lock` gets exactly the same versions:

```
vxpm init                         makes vx.toml
vxpm add jinja2 click [--dev]     adds packages and installs them into vx_packages
vxpm install [--locked]           installs what vx.lock says
```

For both (inside of a project those of the project, elsewhere those of the user; `-g` always means the user):

| Command | |
|---|---|
| `vxpm list`, `vxpm tree`, `vxpm show NAME` | installed packages, what needs what, information from the index |
| `vxpm update [NAME…]`, `vxpm remove NAME…` | newer versions within the limits of `vx.toml`; removing |
| `vxpm verify` | compares the installed files with their SHA-256 hashes |
| `vxpm check [NAME…]` | imports every installed module and reports what works in VX |
| `vxpm run NAME [arguments]` | runs a command of an installed package |

`--pre` allows versions before a release, `--cpython` installs a package with machine code for the bridge to CPython (`vx --profile trusted`). No code of a package runs during the installation.
If `vxpm` is not in the `PATH`, `vx -m vxpm` does the same.

## Environment variables

| Variable | |
|---|---|
| `VX_PATH` | more folders in which `import` looks |
| `VX_CACHE` | the folder for compiled modules; empty: none |
| `VX_PYTHON` | the library of CPython for the bridge |
| `CC`, `CXX` | the compiler for modules in C and C++ |
