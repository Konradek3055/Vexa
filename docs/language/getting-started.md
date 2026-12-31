# Getting started with VX

VX is a general-purpose programming language with the syntax of Python 3.13, its own compiler and its own virtual machine written in C++20. If you know Python,
you already know VX. If you do not, this page and the [language guide](guide.md) are enough to begin.

## Install

| System | How |
|---|---|
| Windows x64 | [`VexaSetup-x64.exe`](https://github.com/Konradek3055/Vexa/releases/tag/nightly): the language, the package manager and the engine. No administrator rights are needed |
| Linux x64, Linux ARM64, Termux on Android | `curl -fsSL https://raw.githubusercontent.com/Konradek3055/Vexa/beta/install.sh \| sh` |
| From source | `g++ -std=c++20 -O2 src/vx/*.cpp tools/vx_cli.cpp -o vx -ldl -lpthread` |

Check the installation:

```
vx --version
```

## The first program

Save this as `hello.vx`:

```python
name = "world"
for i in range(3):
    print(f"Hello, {name}! ({i + 1})")
```
```text
Hello, world! (1)
Hello, world! (2)
Hello, world! (3)
```

Run it:

```
vx hello.vx
```

`vx` without a file opens an interactive console. `vx -c "print(2 ** 100)"` runs a line of code, `vx --check hello.vx` only looks for syntax errors.

## A program that does something

This program counts the words of a text file. It shows arguments, files, a dictionary and sorting:

```python
import sys

def count_words(text):
    counts = {}
    for word in text.lower().split():
        word = word.strip(".,;:!?\"'()")
        if word:
            counts[word] = counts.get(word, 0) + 1
    return counts

if len(sys.argv) > 1:
    with open(sys.argv[1], encoding="utf-8") as file:
        text = file.read()
else:
    text = "The cat saw the dog. The dog slept."

for word, count in sorted(count_words(text).items(), key=lambda item: (-item[1], item[0])):
    print(f"{count:3} {word}")
```
```text
  3 the
  2 dog
  1 cat
  1 saw
  1 slept
```

`vx words.vx book.txt` counts the words of `book.txt`.

## Packages

`vxpm` installs packages from PyPI that are written in Python:

```
vxpm install requests
```

```python
import requests
print(requests.get("https://example.com").status_code)
```

## A project

A project has a folder of its own, a list of its packages and can become one file that runs on computers without VX:

```
vx new hello          a new project
cd hello
vx run                start it
vx build              dist/hello or dist\hello.exe
```

See [Projects, program files and modules in C++](../PROJECTS.md).

## Where to go next

| Page | What it covers |
|---|---|
| [Language guide](guide.md) | The whole language, with examples |
| [Standard library](library.md) | Which modules exist, and which of them work in the sandbox |
| [Command line](command-line.md) | `vx` and `vxpm`, every switch |
| [Projects](../PROJECTS.md) | Projects, program files, modules in C and C++ |
| [VX and Python](../VX_AND_PYTHON.md) | What is the same, what is different, tested packages |
| [VX Engine](../engine/getting-started.md) | Games written in VX |
