# The standard library of VX

VX has its own implementation of about 200 modules of the standard library of Python 3.13, written in VX and C++. They have the names, functions and results of Python, so the
[documentation of Python](https://docs.python.org/3.13/library/) applies; what differs is on the page [VX and Python](../VX_AND_PYTHON.md). `help(name)` in the console shows the description of a function.

Which modules a program may import depends on its [profile](command-line.md#profiles). A module that a profile does not allow raises `ModuleNotFoundError` and says what it needs.

## In every profile

These modules work in `sandbox`, too, and therefore in the scripts of games.

<!-- modules: sandbox -->
| For | Modules |
|---|---|
| Numbers | `math` `cmath` `decimal` `fractions` `statistics` `random` `secrets` `numbers` `operator` |
| Text | `string` `re` `textwrap` `difflib` `unicodedata` `html` `shlex` `reprlib` `pprint` `locale` |
| Data structures | `collections` `heapq` `bisect` `array` `enum` `dataclasses` `types` `copy` `graphlib` `weakref` |
| Functions | `functools` `itertools` `contextlib` `contextvars` `abc` `typing` |
| Time | `time` `datetime` `calendar` `timeit` |
| Formats | `json` `csv` `tomllib` `configparser` `plistlib` `pickle` `struct` `base64` `binascii` `quopri` `zipfile` `zlib` `xml.etree.ElementTree` `xml.sax` `email` `mimetypes` `colorsys` |
| Checksums | `hashlib` `hmac` `uuid` |
| Asynchronous code | `asyncio` (without the network) |
| Internet addresses | `ipaddress` `urllib.parse` `http.cookies` |
| Programs | `argparse` `getopt` `logging` `sys` `atexit` `errno` `warnings` `traceback` `io` `os.path` `pathlib` (paths; reading files needs a right) |
| The language itself | `ast` `tokenize` `token` `keyword` `inspect` `importlib` `code` `codeop` `runpy` `gc` `builtins` `codecs` |
| Learning | `turtle`: in a game of VX Engine it draws on the screen, with `vx` alone it writes `turtle.svg` |
| Only in VX | `motion` |

## With files, the network and threads

These need the profile `standard`, the default of the command `vx`.

<!-- modules: standard -->
| For | Modules |
|---|---|
| Files and folders | `os` `shutil` `glob` `tempfile` `fileinput` `filecmp` `mmap` |
| Archives | `gzip` `bz2` `lzma` `tarfile` |
| Data on the disk | `sqlite3` `shelve` `dbm` |
| Network | `socket` `ssl` `select` `selectors` `socketserver` `http.client` `http.server` `urllib.request` `smtplib` `xmlrpc.client` `xmlrpc.server` `wsgiref.simple_server` `webbrowser` `netrc` |
| Working side by side | `threading` `concurrent.futures` `queue` `sched` `multiprocessing` (one process) `signal` |
| System | `platform` `getpass` `gettext` `sysconfig` `importlib.metadata` `zoneinfo` |
| Tests and measuring | `unittest` `unittest.mock` `doctest` `cProfile` `profile` `pstats` |
| Sound files | `wave` |

`subprocess` can be imported in `standard`, but starting other programs needs `trusted` or `--allow-run`.

## Only for trusted programs

`cpython` runs packages with machine code, such as numpy, in a real CPython inside the process of VX. See [VX and Python](../VX_AND_PYTHON.md#packages-with-compiled-extensions-the-cpython-bridge).

## Only in VX

### `motion`

Movement and control: values that follow others without jumps. Made for games, useful elsewhere.

```python
from motion import Smooth, Spring, PID, Curve, remap, towards, angle

height = Smooth(0, time=0.3)              # follows a goal softly, never swings over it
for _ in range(60):
    height.to(10, 1 / 60)
print(round(height.value, 1))

thrust = Curve([(0, 1), (10, 4), (20, 0)])  # a line through points
print(thrust(5), thrust(15))

print(remap(5, 0, 10, 100, 200), towards(3, 10, 2), angle(350, 10))
```
```text
9.9
2.5 2.0
150.0 5 20
```

| Name | What it does |
|---|---|
| `Smooth(value=0, time=0.3)` | `.to(goal, dt)` follows the goal and lags about `time` seconds behind; `.set(value)` jumps |
| `Spring(value=0, stiffness=60, damping=0.3)` | `.to(goal, dt)` swings to the goal; `damping=1` does not swing |
| `PID(p, i=0, d=0, low=-1, high=1, soft=0)` | `.step(error, dt)` gives the output of a controller; the integral waits while the output is at its limit; `.reset()` |
| `Curve(points, soft=False)` | called with `x` it gives `y`; `soft=True` is round and never goes beyond its points |
| `clamp(x, low=0, high=1)`, `mix(a, b, k)` | limits; a mixture of two values |
| `remap(x, a, b, c, d, limit=True)`, `smoothstep(a, b, x)` | from one range to another; a soft step from 0 to 1 |
| `towards(x, goal, step)` | one step to the goal, never past it |
| `angle(a, b)`, `towards_angle(a, goal, step)` | the short way between two angles in degrees |

### Built in

`Vec3`, `on`, `off`, `send`, `clamp` and `lerp` need no import: [Only in VX](guide.md#only-in-vx).

## Packages

Everything else comes from PyPI: `vxpm install name`. Packages written in Python run directly, packages with compiled extensions need the bridge to CPython. How well popular packages work is listed in
[VX and Python](../VX_AND_PYTHON.md#packages-from-pypi).
