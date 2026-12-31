# VX language guide

The guide goes through the language from top to bottom. Every example with an output below it is run by `tests/docs.py`, so it does what it says.

**Contents:** [Basics](#basics) · [Numbers](#numbers) · [Text](#text) · [Collections](#collections) · [Control flow](#control-flow) · [Functions](#functions) ·
[Comprehensions and generators](#comprehensions-and-generators) · [Pattern matching](#pattern-matching) · [Classes](#classes) · [Errors](#errors) · [Context managers](#context-managers) ·
[Modules](#modules) · [Type hints](#type-hints) · [Asynchronous code](#asynchronous-code) · [Only in VX](#only-in-vx) · [Speed](#speed) · [Limits](#limits)

## Basics

A program is a text file in UTF-8 with the ending `.vx`. Blocks are formed by indentation, four spaces by convention. `#` starts a comment.

```python
# names need no declaration, a name can refer to values of any type
count = 3
price = 9.99
title = "Tea"
ready = True
nothing = None

a, b = 1, 2          # several at once
a, b = b, a          # and swapped
print(title, count * price, ready, nothing, a, b)
```
```text
Tea 29.97 True None 2 1
```

| Operators | |
|---|---|
| `+ - * / // % **` | arithmetic; `/` always gives a fraction, `//` rounds down, `**` is the power |
| `== != < <= > >=` | comparison; they can be chained: `0 <= x < 10` |
| `and or not` | logic; `and` and `or` stop as soon as the answer is known and return the deciding value |
| `in`, `not in` | membership |
| `is`, `is not` | the same object, used for `None`: `if x is None` |
| `& \| ^ ~ << >>` | bits of integers, and set operations |
| `:=` | assignment inside an expression |

`False`, `None`, `0`, `0.0` and everything empty (`""`, `[]`, `{}`, `()`, `set()`) count as false; everything else as true.

## Numbers

`int` has no upper limit. `float` is a 64-bit number. `complex` exists as well.

```python
print(2 ** 100)
print(7 / 2, 7 // 2, 7 % 2, -7 // 2)
print(0xFF, 0b1010, 1_000_000)
print(0.1 + 0.2, round(0.1 + 0.2, 2))
print(int("42") + float("0.5"))
```
```text
1267650600228229401496703205376
3.5 3 1 -4
255 10 1000000
0.30000000000000004 0.3
42.5
```

For exact decimal numbers there is `decimal`, for fractions `fractions`, for everything else `math` and `statistics`.

## Text

A `str` is a sequence of Unicode characters and never changes; methods return a new text.

```python
s = "VX language"
print(len(s), s[0], s[-1], s[3:], s[::-1])
print(s.upper(), s.replace("VX", "The"), "lang" in s)
print("a,b,c".split(","), "-".join(["x", "y", "z"]))
print("  trimmed ".strip(), "7".zfill(3), "ab" * 3)
```
```text
11 V e language egaugnal XV
VX LANGUAGE The language True
['a', 'b', 'c'] x-y-z
trimmed 007 ababab
```

An f-string puts values into a text. After a colon stands the format, `=` also shows the expression:

```python
name, value = "pi", 3.14159265
print(f"{name} is about {value:.3f}")
print(f"[{name:>6}] [{name:<6}] [{name:^6}]")
print(f"{1234567:,} {255:#x} {0.256:.1%}")
print(f"{value * 2 = :.2f}")
```
```text
pi is about 3.142
[    pi] [pi    ] [  pi  ]
1,234,567 0xff 25.6%
value * 2 = 6.28
```

Triple quotes hold several lines, `r"…"` leaves backslashes alone, `b"…"` is a sequence of bytes. `"é".encode("utf-8")` turns text into bytes, `.decode("utf-8")` turns them back.

## Collections

| Type | Written as | Ordered | Changes | Holds |
|---|---|---|---|---|
| `list` | `[1, 2, 3]` | yes | yes | anything |
| `tuple` | `(1, 2, 3)` | yes | no | anything |
| `dict` | `{"a": 1}` | in order of insertion | yes | values under keys |
| `set` | `{1, 2, 3}` | no | yes | every value once |
| `frozenset` | `frozenset([1, 2])` | no | no | every value once |

```python
numbers = [5, 3, 8]
numbers.append(1)
numbers.sort()
print(numbers, numbers[1:3], sum(numbers), max(numbers))
print(sorted(numbers, reverse=True), numbers.index(8))

first, *rest = numbers              # unpacking
print(first, rest, [*rest, 100])
```
```text
[1, 3, 5, 8] [3, 5] 17 8
[8, 5, 3, 1] 3
1 [3, 5, 8] [3, 5, 8, 100]
```

```python
ages = {"Ann": 31, "Ben": 27}
ages["Eve"] = 45
print(ages["Ann"], ages.get("Zoe"), ages.get("Zoe", 0))
for name, age in ages.items():
    print(name, age)
del ages["Ben"]
print(ages | {"Tom": 5}, "Ben" in ages)

print({1, 2, 3} & {2, 3, 4}, {1, 2} | {5}, {1, 2, 3} - {2})
```
```text
31 None 0
Ann 31
Ben 27
Eve 45
{'Ann': 31, 'Eve': 45, 'Tom': 5} False
{2, 3} {1, 2, 5} {1, 3}
```

`collections` adds `Counter`, `defaultdict`, `deque`, `namedtuple`, `OrderedDict` and `ChainMap`; `heapq` a priority queue and `bisect` a search in sorted lists.

## Control flow

```python
def describe(n):
    if n < 0:
        return "negative"
    elif n == 0:
        return "zero"
    else:
        return "small" if n < 10 else "large"

for n in (-5, 0, 7, 70):
    print(n, describe(n))
```
```text
-5 negative
0 zero
7 small
70 large
```

`for` goes over anything that can be iterated. `range(start, stop, step)`, `enumerate(items, 1)` and `zip(a, b)` are the usual helpers. `break` leaves a loop, `continue` goes to the next round. The `else` of
a loop runs when the loop was not left with `break`:

```python
for n in range(2, 12):
    for d in range(2, n):
        if n % d == 0:
            break
    else:
        print(n, end=" ")
print()

left = 3
while left > 0:
    left -= 1
print("done", left)

for i, (fruit, price) in enumerate(zip(["apple", "pear"], [2, 3]), 1):
    print(i, fruit, price)
```
```text
2 3 5 7 11 
done 0
1 apple 2
2 pear 3
```

## Functions

```python
def greet(name, greeting="Hello", *others, loud=False, **options):
    """Text in the first line describes the function (docstring)."""
    text = f"{greeting}, {name}"
    if others:
        text += " and " + ", ".join(others)
    return text.upper() if loud else text

print(greet("Ann"))
print(greet("Ann", "Hi", "Ben", "Eve"))
print(greet("Ann", loud=True))

args, extra = ["Tom", "Hey"], {"loud": True}
print(greet(*args, **extra))
```
```text
Hello, Ann
Hi, Ann and Ben, Eve
HELLO, ANN
HEY, TOM
```

Parameters before `/` can only be given by position, those after `*` only by name: `def f(a, /, b, *, c)`. Default values are made once, when the function is defined: use `None` instead of a list or dictionary.

Functions are values. They remember the names around them (closures), and `lambda` writes a small one in a line:

```python
def counter():
    n = 0
    def step():
        nonlocal n           # change the name of the outer function
        n += 1
        return n
    return step

c = counter()
c(); c()
print(c())
print(sorted(["pear", "fig", "banana"], key=lambda word: len(word)))
```
```text
3
['fig', 'pear', 'banana']
```

`global name` inside a function changes a name of the module. A decorator wraps a function:

```python
import functools

def logged(fn):
    @functools.wraps(fn)
    def inner(*args):
        result = fn(*args)
        print(f"{fn.__name__}{args} -> {result}")
        return result
    return inner

@logged
def add(a, b):
    return a + b

add(2, 3)

@functools.cache                       # remembers results
def fib(n):
    return n if n < 2 else fib(n - 1) + fib(n - 2)

print(fib(80))
```
```text
add(2, 3) -> 5
23416728348467685
```

## Comprehensions and generators

```python
print([x * x for x in range(6) if x % 2 == 0])
print({word: len(word) for word in ("one", "three")})
print({c for c in "hello" if c in "aeiou"} == {"e", "o"})
print(sum(x * x for x in range(1000)))          # nothing is stored
```
```text
[0, 4, 16]
{'one': 3, 'three': 5}
True
332833500
```

A function with `yield` produces values one after another and waits in between:

```python
def fibonacci():
    a, b = 0, 1
    while True:
        yield a
        a, b = b, a + b

from itertools import islice, takewhile
print(list(islice(fibonacci(), 10)))
print(list(takewhile(lambda x: x < 30, fibonacci())))
```
```text
[0, 1, 1, 2, 3, 5, 8, 13, 21, 34]
[0, 1, 1, 2, 3, 5, 8, 13, 21]
```

`yield from other()` passes everything on from another generator; `send()`, `throw()` and `close()` work as in Python.

## Pattern matching

`match` compares the shape of a value and takes it apart:

```python
def area(shape):
    match shape:
        case {"kind": "circle", "r": r}:
            return 3.14159 * r * r
        case {"kind": "box", "size": [w, h]}:
            return w * h
        case (w, h) if w == h:
            return f"square {w}"
        case int() | float():
            return shape
        case _:
            return None

print(area({"kind": "circle", "r": 1}))
print(area({"kind": "box", "size": [2, 3]}))
print(area((4, 4)), area(7), area("?"))
```
```text
3.14159
6
square 4 7 None
```

## Classes

```python
class Account:
    bank = "VX Bank"                          # belongs to the class

    def __init__(self, owner, balance=0):
        self.owner = owner                    # belongs to the object
        self._balance = balance

    @property
    def balance(self):
        return self._balance

    def deposit(self, amount):
        if amount <= 0:
            raise ValueError("the amount must be positive")
        self._balance += amount
        return self

    def __repr__(self):
        return f"Account({self.owner!r}, {self._balance})"

    @classmethod
    def empty(cls, owner):
        return cls(owner)

    @staticmethod
    def valid(amount):
        return amount > 0

class Savings(Account):
    def __init__(self, owner, balance=0, rate=0.05):
        super().__init__(owner, balance)
        self.rate = rate

    def add_interest(self):
        return self.deposit(self.balance * self.rate)

s = Savings("Ann", 100)
s.deposit(100).add_interest()
print(s, s.balance, s.bank, isinstance(s, Account))
print(Account.empty("Ben"), Account.valid(-1))
```
```text
Account('Ann', 210.0) 210.0 VX Bank True
Account('Ben', 0) False
```

Special methods give a class the behaviour of built-in types: `__add__`, `__eq__`, `__lt__`, `__len__`, `__getitem__`, `__iter__`, `__contains__`, `__call__`, `__enter__`, `__hash__` and the others of
Python. Several base classes, metaclasses, descriptors, `__slots__`, `__init_subclass__` and abstract classes (`abc`) work as well.

For classes that mainly hold data there are `dataclasses` and `enum`:

```python
from dataclasses import dataclass, field, replace
from enum import Enum

class Color(Enum):
    RED = 1
    GREEN = 2

@dataclass(order=True)
class Point:
    x: float
    y: float = 0
    tags: list = field(default_factory=list, compare=False)

p = Point(3, 4)
print(p, p == Point(3, 4), p < Point(5), replace(p, x=9))
print(Color.RED, Color.GREEN.value, Color(1).name)
```
```text
Point(x=3, y=4, tags=[]) True True Point(x=9, y=4, tags=[])
Color.RED 2 RED
```

## Errors

```python
class TooHot(Exception):
    def __init__(self, degrees):
        super().__init__(f"{degrees} degrees is too hot")
        self.degrees = degrees

def heat(degrees):
    if degrees > 100:
        raise TooHot(degrees)
    return degrees

try:
    heat(50)
    heat(150)
except (ValueError, TypeError) as e:
    print("a bad value", e)
except TooHot as e:
    print("caught:", e, e.degrees)
else:
    print("runs when nothing went wrong")
finally:
    print("always runs")
```
```text
caught: 150 degrees is too hot 150
always runs
```

`raise NewError(...) from e` keeps the cause. `except*` and `ExceptionGroup` handle several errors at once. An error that nobody catches ends the program with a traceback: files, lines and the marked place.
`assert condition, "message"` checks assumptions.

## Context managers

`with` makes sure that something is closed or undone, also after an error:

```python
from contextlib import contextmanager

@contextmanager
def section(name):
    print("begin", name)
    try:
        yield name.upper()
    finally:
        print("end", name)

with section("work") as title:
    print(title)
```
```text
begin work
WORK
end work
```

Files are the usual case: `with open("a.txt") as f:`. Always use it, because VX has no reference counting: without `with`, a file is closed only when the garbage collector finds it.

## Modules

Every `.vx` file is a module; `import` finds files beside the program, packages (folders with `__init__.vx`), installed packages and the [standard library](library.md). Files that end in `.py` can be imported, too.

```
shop/
  main.vx            import prices
  prices.vx          def total(...): ...
  tools/
    __init__.vx
    tax.vx           from tools.tax import rate
```

```python
import math
import json as j
from collections import Counter

print(math.sqrt(2), j.dumps({"a": [1, 2]}), Counter("banana").most_common(1))
```
```text
1.4142135623730951 {"a": [1, 2]} [('a', 3)]
```

`if __name__ == "__main__":` holds code that runs only when the file itself is started.

## Type hints

Hints document a program and help editors. VX reads them but does not check them while the program runs; tools like `dataclasses` and `inspect` use them.

```python
type Pair[T] = tuple[T, T]

def largest[T](items: list[T], default: T | None = None) -> T | None:
    return max(items) if items else default

print(largest([3, 9, 2]), largest([], 0), largest.__annotations__["return"] is not None)
```
```text
9 0 True
```

## Asynchronous code

`async` functions wait for each other without threads. `asyncio` has tasks, queues, locks, timeouts, streams and subprocesses:

```python
import asyncio

async def work(name, seconds):
    await asyncio.sleep(seconds)
    return f"{name} done"

async def main():
    results = await asyncio.gather(work("slow", 0.02), work("fast", 0.01))
    print(results)
    try:
        async with asyncio.timeout(0.01):
            await work("too slow", 1)
    except TimeoutError:
        print("time is up")

asyncio.run(main())
```
```text
['slow done', 'fast done']
time is up
```

Threads (`threading`, `concurrent.futures`) are there as well in the profile `standard`.

## Only in VX

VX adds a few things that Python does not have.

**Vectors.** `Vec3` is a built-in type:

```python
a = Vec3(3, 0, 4)
b = Vec3(0, 1, 0)
print(a + b * 2, a.length(), a.normalized())
print(a.dot(b), a.cross(b), a.distance(b), a.lerp(b, 0.5))
```
```text
Vec3(3.00, 2.00, 4.00) 5 Vec3(0.60, 0.00, 0.80)
0 Vec3(-4.00, 0.00, 3.00) 5.0990195135927845 Vec3(1.50, 0.50, 2.00)
```

**Events.** `on` registers a function for a name, `send` calls everyone who listens, `off` ends it:

```python
@on("coin")
def collected(value):
    print("got", value)

send("coin", 5)
off("coin", collected)
send("coin", 5)
```
```text
got 5
```

**Small helpers.** `clamp(x, low, high)` and `lerp(a, b, t)` are built in; the module [`motion`](library.md#only-in-vx) has springs, smooth following and PID controllers.

**Kinder defaults.** `"level " + 3` joins text and number, and `settings.volume` reads the key `"volume"` of a dictionary when it has no method of that name:

```python
settings = {"volume": 7}
print("volume " + settings.volume)
```
```text
volume 7
```

Programs that should also run in Python must not rely on this section. All differences are listed in [VX and Python](../VX_AND_PYTHON.md).

## Speed

Loops and functions that run often are translated into machine code for x64 and ARM64 while the program runs. Nothing has to be switched on. What helps:

- Put hot loops into functions: local names are faster than global ones.
- Keep one type in a variable; a loop over `int` or `float` becomes the fastest code.
- Use built-in functions (`sum`, `min`, `sorted`, `str.join`) and comprehensions instead of loops by hand.
- `vx -m cProfile -s time program.vx` shows where the time goes, `vx -m timeit "expression"` measures one expression.
- For heavy calculations write a [module in C++](../PROJECTS.md#modules-in-c).

`--no-jit` turns machine code off, which is useful when looking for an error in VX itself.

## Limits

| Limit | Value |
|---|---|
| Integers | as large as the memory allows |
| Depth of calls | about 1000, a `RecursionError` that can be caught; the host may set another limit |
| Instructions | none in `standard`; 50 billion in `sandbox`; `--max-steps=N` |
| Memory for objects | `--max-memory=MB` |

Running out of instructions or memory ends the program and cannot be caught, so that code from strangers cannot run on.
