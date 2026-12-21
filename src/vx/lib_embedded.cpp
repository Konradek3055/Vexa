// Made by tools/embed_lib.py from src/vx/lib/*.vx – do not edit; run the script after changing a module.
#include "lib_embedded.h"

namespace vx {
namespace {
const char* const M0[] = {R"VX(class _Feature:
    def __init__(self, name): self._name = name
    def getOptionalRelease(self): return (3, 0, 0, "final", 0)
    def getMandatoryRelease(self): return (3, 0, 0, "final", 0)
    def __repr__(self): return f"_Feature({self._name!r})"
all_feature_names = ["nested_scopes", "generators", "division", "absolute_import", "with_statement", "print_function", "unicode_literals", "barry_as_FLUFL", "generator_stop", "annotations"]
for _n in all_feature_names: globals()[_n] = _Feature(_n)
)VX", nullptr};
const char* const M1[] = {R"VX(from codecs import encode, decode, lookup, register, unregister, register_error, lookup_error, escape_encode, escape_decode, utf_8_encode, utf_8_decode, latin_1_encode, latin_1_decode, ascii_encode, ascii_decode, charmap_build, charmap_encode, charmap_decode
)VX", nullptr};
const char* const M2[] = {R"VX(# Abstract base classes of containers. isinstance() goes by the special methods an object has, like in Python.
from abc import ABCMeta, abstractmethod
__all__ = ["Awaitable", "Coroutine", "AsyncIterable", "AsyncIterator", "AsyncGenerator", "Hashable", "Iterable", "Iterator", "Generator", "Reversible", "Sized", "Container", "Callable",
           "Collection", "Set", "MutableSet", "Mapping", "MutableMapping", "MappingView", "KeysView", "ItemsView", "ValuesView", "Sequence", "MutableSequence", "ByteString", "Buffer"]
_children = {}
def _registered(cls, c):
    for r in cls.__dict__.get("_abc_registry", ()):
        if c is r or issubclass(c, r): return True
    for s in _children.get(cls, ()):
        if _registered(s, c): return True
    return False
def _has(c, names):
    for n in names:
        f = getattr(c, n, None)
        if f is None: return False
    return True
class _Meta(ABCMeta):
    """A class is a subclass when it has the methods in _needs, or is one of the built-in types in _types."""
    def __init__(cls, name, bases, ns, **kw):
        super().__init__(name, bases, ns)
        for b in bases:
            if isinstance(b, _Meta): _children.setdefault(b, []).append(cls)
    def __subclasscheck__(cls, c):
        if cls in getattr(c, "__mro__", ()): return True
        ns = cls.__dict__
        if "_types" in ns and c.__name__ in ns["_types"]: return True
        if "_types" in ns and any(getattr(b, "__name__", "") in ns["_types"] and not isinstance(b, ABCMeta) for b in getattr(c, "__mro__", ())): return True
        if "_needs" in ns and _has(c, ns["_needs"]): return True
        return _registered(cls, c)
    def __getitem__(cls, item): return cls
class Hashable(metaclass=_Meta):
    _abstract_kind = True
    @abstractmethod
    def __hash__(self): return 0
    @classmethod
    def __class_getitem__(cls, i): return cls
def _hashable(cls, c):
    for b in getattr(c, "__mro__", (c,)):
        d = getattr(b, "__dict__", {})
        if "__hash__" in d: return d["__hash__"] is not None
        if "__eq__" in d: return False
    return c.__name__ not in ("list", "dict", "set", "bytearray", "deque")
class _HashMeta(_Meta):
    def __subclasscheck__(cls, c): return _hashable(cls, c)
Hashable = _HashMeta("Hashable", (), {"_abstract_kind": True})
class Awaitable(metaclass=_Meta):
    _abstract_kind, _needs, _types = True, ("__await__",), ("coroutine",)
class Coroutine(Awaitable):
    _abstract_kind, _needs, _types = True, ("__await__", "send", "throw", "close"), ("coroutine",)
class AsyncIterable(metaclass=_Meta): _abstract_kind, _needs, _types = True, ("__aiter__",), ("async_generator",)
class AsyncIterator(AsyncIterable):
    _abstract_kind, _needs, _types = True, ("__aiter__", "__anext__"), ("async_generator",)
    def __aiter__(self): return self
class AsyncGenerator(AsyncIterator): _abstract_kind, _needs, _types = True, ("__aiter__", "__anext__", "asend", "athrow", "aclose"), ("async_generator",)
_ITERS = ("generator", "map", "filter", "zip", "enumerate", "object_iterator")
class Iterable(metaclass=_Meta):
    _abstract_kind, _needs, _types = True, ("__iter__",), _ITERS + ("str", "list", "dict", "tuple", "set", "frozenset", "bytes", "bytearray", "range", "dict_keys", "dict_values", "dict_items")
class Iterator(Iterable):
    _abstract_kind, _needs, _types = True, ("__iter__", "__next__"), _ITERS
    def __iter__(self): return self
class Generator(Iterator): _abstract_kind, _needs, _types = True, ("__iter__", "__next__", "send", "throw", "close"), ("generator",)
class Reversible(Iterable): _abstract_kind, _needs, _types = True, ("__iter__", "__reversed__"), ("list", "tuple", "dict", "range", "str", "bytes", "bytearray", "dict_keys", "dict_values", "dict_items")
class Sized(metaclass=_Meta): _abstract_kind, _needs = True, ("__len__",)
class Container(metaclass=_Meta): _abstract_kind, _needs = True, ("__contains__",)
class Callable(metaclass=_Meta):
    _abstract_kind, _needs, _types = True, ("__call__",), ("function", "builtin_function_or_method", "method", "type")
    def __class_getitem__(cls, i): return cls
class _CallMeta(_Meta):
    def __instancecheck__(cls, x): return callable(x)
Callable = _CallMeta("Callable", (), {"_abstract_kind": True, "_needs": ("__call__",), "_types": ("function", "builtin_function_or_method", "method", "type")})
class Collection(Sized, Iterable, Container): _abstract_kind, _needs = True, ("__len__", "__iter__", "__contains__")
class Buffer(metaclass=_Meta): _abstract_kind, _types = True, ("bytes", "bytearray", "memoryview")

class Set(Collection):
    _abstract_kind, _types = True, ("set", "frozenset", "dict_keys", "dict_items")
    @classmethod
    def _from_iterable(cls, it): return cls(it)
    def __le__(self, o): return len(self) <= len(o) and all(x in o for x in self) if isinstance(o, Set) else NotImplemented
    def __lt__(self, o): return len(self) < len(o) and self <= o if isinstance(o, Set) else NotImplemented
    def __ge__(self, o): return len(self) >= len(o) and all(x in self for x in o) if isinstance(o, Set) else NotImplemented
    def __gt__(self, o): return len(self) > len(o) and self >= o if isinstance(o, Set) else NotImplemented
    def __eq__(self, o): return len(self) == len(o) and self <= o if isinstance(o, Set) else NotImplemented
    __hash__ = None
    def __and__(self, o): return self._from_iterable([x for x in o if x in self]) if isinstance(o, Iterable) else NotImplemented
    __rand__ = __and__
    def __or__(self, o): return self._from_iterable([x for s in (self, o) for x in s]) if isinstance(o, Iterable) else NotImplemented
    __ror__ = __or__
    def __sub__(self, o): return self._from_iterable([x for x in self if x not in o])
    def __rsub__(self, o): return self._from_iterable([x for x in o if x not in self])
    def __xor__(self, o): return (self - o) | (o - self)
    __rxor__ = __xor__
    def isdisjoint(self, o): return not any(x in self for x in o)
    def _hash(self): return hash(frozenset(self))
class MutableSet(Set):
    _abstract_kind, _types = True, ("set",)
    def remove(self, x):
        if x not in self: raise KeyError(x)
        self.discard(x)
    def pop(self):
        for x in self:
            self.discard(x)
            return x
        raise KeyError
    def clear(self):
        while self: self.pop()
    def __ior__(self, it):
        for x in it: self.add(x)
        return self
    def __iand__(self, it):
        for x in list(self - it): self.discard(x)
        return self
    def __isub__(self, it):
        for x in list(it): self.discard(x)
        return self
    def __ixor__(self, it):
        for x in list(it): self.discard(x) if x in self else self.add(x)
        return self
class MappingView(Sized):
    _abstract_kind, _types = True, ("dict_keys", "dict_values", "dict_items")
    _needs = ("_mapping",)
    def __init__(self, m): self._mapping = m
    def __len__(self): return len(self._mapping)
    def __repr__(self): return f"{type(self).__name__}({self._mapping!r})"
class KeysView(MappingView, Set):
    _abstract_kind, _types, _needs = True, ("dict_keys",), ("_mapping", "_keys")
    _keys = True
    @classmethod
    def _from_iterable(cls, it): return set(it)
    def __contains__(self, k): return k in self._mapping
    def __iter__(self): return iter(self._mapping)
class ItemsView(MappingView, Set):
    _abstract_kind, _types, _needs = True, ("dict_items",), ("_mapping", "_items")
    _items = True
    @classmethod
    def _from_iterable(cls, it): return set(it)
    def __contains__(self, kv):
        k, v = kv
        try: return self._mapping[k] == v
        except KeyError: return False
    def __iter__(self):
        for k in self._mapping: yield k, self._mapping[k]
class ValuesView(MappingView, Collection):
    _abstract_kind, _types, _needs = True, ("dict_values",), ("_mapping", "_values")
    _values = True
    def __contains__(self, v): return any(self._mapping[k] == v for k in self._mapping)
    def __iter__(self):
        for k in self._mapping: yield self._mapping[k]
class Mapping(Collection):
    _abstract_kind, _types = True, ("dict", "mappingproxy")
    def get(self, k, default=None):
        try: return self[k]
        except KeyError: return default
    def __contains__(self, k):
        try: self[k]
        except KeyError: return False
        return True
    def keys(self): return KeysView(self)
    def items(self): return ItemsView(self)
    def values(self): return ValuesView(self)
    def __eq__(self, o): return dict(self.items()) == dict(o.items()) if isinstance(o, Mapping) else NotImplemented
    __hash__ = None
_missing = object()
class MutableMapping(Mapping):
    _abstract_kind, _types = True, ("dict",)
    def pop(self, k, default=_missing):
        try: v = self[k]
        except KeyError:
            if default is _missing: raise
            return default
        del self[k]
        return v
    def popitem(self):
        for k in self:
            v = self[k]
            del self[k]
            return k, v
        raise KeyError
    def clear(self):
        for k in list(self): del self[k]
    def update(self, o=(), /, **kw):
        if isinstance(o, Mapping) or hasattr(o, "keys"):
            for k in o.keys(): self[k] = o[k]
        else:
            for k, v in o: self[k] = v
        for k, v in kw.items(): self[k] = v
    def setdefault(self, k, default=None):
        try: return self[k]
        except KeyError: self[k] = default
        return default
class Sequence(Reversible, Collection):
    _abstract_kind, _types = True, ("list", "tuple", "str", "range", "bytes", "bytearray", "memoryview", "deque")
    def __iter__(self):
        i = 0
        while True:
            try: v = self[i]
            except IndexError: return
            yield v
            i += 1
    def __contains__(self, x): return any(v is x or v == x for v in self)
    def __reversed__(self):
        for i in range(len(self) - 1, -1, -1): yield self[i]
    def index(self, x, start=0, stop=None):
        for i in range(start, len(self) if stop is None else min(stop, len(self))):
            if self[i] is x or self[i] == x: return i
        raise ValueError
    def count(self, x): return sum([1 for v in self if v is x or v == x])
class ByteString(Sequence): _abstract_kind, _types = True, ("bytes", "bytearray")
class MutableSequence(Sequence):
    _abstract_kind, _types = True, ("list", "bytearray", "deque")
    def append(self, x): self.insert(len(self), x)
    def clear(self):
        while len(self): self.pop()
    def reverse(self):
        n = len(self)
        for i in range(n // 2): self[i], self[n - i - 1] = self[n - i - 1], self[i]
    def extend(self, it):
        for x in list(it) if it is self else it: self.append(x)
    def pop(self, i=-1):
        v = self[i]
        del self[i]
        return v
    def remove(self, x): del self[self.index(x)]
    def __iadd__(self, it):
        self.extend(it)
        return self
)VX", nullptr};
const char* const M3[] = {R"VX(class BaseExceptionGroup(BaseException):
    def __new__(cls, message, exceptions):
        if not isinstance(message, str):
            raise TypeError(f"argument 1 must be str, not {type(message).__name__}")
        excs = tuple(exceptions)
        if not excs:
            raise ValueError("second argument (exceptions) must be a non-empty sequence")
        for i, e in enumerate(excs):
            if not isinstance(e, BaseException):
                raise ValueError(f"Item {i} of second argument (exceptions) is not an exception")
        if cls is BaseExceptionGroup and all(isinstance(e, Exception) for e in excs):
            cls = ExceptionGroup
        if issubclass(cls, Exception) and not all(isinstance(e, Exception) for e in excs):
            raise TypeError("Cannot nest BaseExceptions in an ExceptionGroup")
        self = BaseException.__new__(cls)
        self.message, self.exceptions, self.args = message, excs, (message, list(excs))
        return self
    def __init__(self, message, exceptions): pass
    def __str__(self):
        n = len(self.exceptions)
        return f"{self.message} ({n} sub-exception{'' if n == 1 else 's'})"
    def __repr__(self): return f"{type(self).__name__}({self.message!r}, {list(self.exceptions)!r})"
    def derive(self, excs): return BaseExceptionGroup(self.message, excs)
    def _with(self, excs):
        if not excs:
            return None
        g = self.derive(excs)
        g.__cause__, g.__context__ = self.__cause__, self.__context__
        notes = getattr(self, "__notes__", None)
        if notes: g.__notes__ = list(notes)
        return g
    def split(self, cond):
        test = cond if not isinstance(cond, (type, tuple)) else lambda e: isinstance(e, cond)
        if test(self): return self, None
        yes, no = [], []
        for e in self.exceptions:
            if isinstance(e, BaseExceptionGroup):
                a, b = e.split(cond)
                if a is not None: yes.append(a)
                if b is not None: no.append(b)
            else:
                (yes if test(e) else no).append(e)
        return self._with(yes), self._with(no)
    def subgroup(self, cond): return self.split(cond)[0]
    def __class_getitem__(cls, item): return cls

class ExceptionGroup(BaseExceptionGroup, Exception): pass

def _split_group(exc, kind):
    if exc is None:
        return None, None
    for k in kind if isinstance(kind, tuple) else (kind,):
        if not isinstance(k, type) or not issubclass(k, BaseException):
            raise TypeError("catching classes that do not inherit from BaseException is not allowed")
        if issubclass(k, BaseExceptionGroup):
            raise TypeError("catching ExceptionGroup with except* is not allowed. Use except instead.")
    if isinstance(exc, BaseExceptionGroup):
        return exc.split(kind)
    if isinstance(exc, kind):
        return BaseExceptionGroup("", [exc]), None
    return None, exc

def _join_group(original, rest, new):
    """End of a try/except* statement: raises what was not handled together with what the handlers raised."""
    if not new:
        if rest is not None:
            raise rest
        return
    if len(new) == 1 and rest is None:
        raise new[0]
    raise BaseExceptionGroup("", new + ([rest] if rest is not None else []))
)VX", nullptr};
const char* const M4[] = {R"VX(# profile: standard
# open(): file objects on top of the native file handles.
import _os, io

_opened = {}

class _Base:
    closed = False
    def _check(self, ok=True, what=""):
        if self.closed:
            raise ValueError("I/O operation on closed file.")
        if not ok:
            raise io.UnsupportedOperation("not " + what)
    def readable(self): return self._reads
    def writable(self): return self._writes
    def seekable(self): return True
    def isatty(self): return False
    def fileno(self): return self._id
    def flush(self):
        self._check()
        _os.fflush(self._id)
    def close(self):
        if not self.closed:
            self.closed = True
            _opened.pop(self._id, None)
            _os.fclose(self._id)
    def __enter__(self):
        self._check()
        return self
    def __exit__(self, *exc): self.close()
    def __iter__(self):
        self._check(self._reads, "readable")
        return self
    def __next__(self):
        line = self.readline()
        if not line:
            raise StopIteration
        return line
    def readlines(self, hint=-1): return list(self)
    def writelines(self, lines):
        for l in lines:
            self.write(l)

class BinaryFile(_Base):
    def __init__(self, id, name, mode, reads, writes):
        self._id, self.name, self.mode, self._reads, self._writes = id, name, mode, reads, writes
    def read(self, n=-1):
        self._check(self._reads, "readable")
        return _os.fread(self._id, None if n is None or n < 0 else n)
    read1 = read
    def readinto(self, b):
        d = self.read(len(b))
        b[:len(d)] = d
        return len(d)
    def readline(self, n=-1):
        self._check(self._reads, "readable")
        return _os.freadline(self._id, None if n is None or n < 0 else n)
    def write(self, data):
        self._check(self._writes, "writable")
        if isinstance(data, str):
            raise TypeError("a bytes-like object is required, not 'str'")
        return _os.fwrite(self._id, data if isinstance(data, (bytes, bytearray)) else bytes(data))
    def seek(self, pos, whence=0):
        self._check()
        return _os.fseek(self._id, pos, whence)
    def tell(self):
        self._check()
        return _os.ftell(self._id)
    def truncate(self, size=None):
        self._check(self._writes, "writable")
        return _os.ftruncate(self._id, self.tell() if size is None else size)
    def __repr__(self): return f"<file name={self.name!r} mode={self.mode!r}>"

class TextFile(_Base):
    def __init__(self, id, name, mode, reads, writes, encoding, errors, newline):
        self._id, self.name, self.mode, self._reads, self._writes = id, name, mode, reads, writes
        self.encoding, self.errors, self.newlines = encoding, errors, None
        self._nl = newline
        self._crlf = newline is None and _os.name == "nt"
        self._wide = encoding.lower().replace("-", "").replace("_", "").startswith(("utf16", "utf32"))
        self._pending = None            # UTF-16/32: the text is read whole, "\n" is not one byte
    @property
    def buffer(self): return BinaryFile(self._id, self.name, self.mode + "b", self._reads, self._writes)
    def _decode(self, data):
        t = data.decode(self.encoding, self.errors)
        return t.replace("\r\n", "\n").replace("\r", "\n") if self._nl is None and "\r" in t else t
    def _whole(self):
        if self._pending is None:
            self._pending = io.StringIO(self._decode(_os.fread(self._id, None)))
        return self._pending
    def read(self, n=-1):
        self._check(self._reads, "readable")
        if self._wide:
            return self._whole().read(n)
        if n is None or n < 0:
            return self._decode(_os.fread(self._id, None))
        out = ""
        while len(out) < n:                 # n characters, not bytes: complete the last one
            b = _os.fread(self._id, n - len(out))
            if not b:
                break
            while b[-1] >= 0x80 and self.encoding.lower() in ("utf-8", "utf8"):
                k = len(b) - 1
                while k > 0 and b[k] & 0xC0 == 0x80:
                    k -= 1
                need = 2 if b[k] < 0xE0 else 3 if b[k] < 0xF0 else 4
                more = _os.fread(self._id, need - (len(b) - k)) if need > len(b) - k else b""
                if not more:
                    break
                b += more
            if b.endswith(b"\r") and self._nl is None:
                c = _os.fread(self._id, 1)
                b += c
            out += self._decode(b)
        return out
    def readline(self, n=-1):
        if self._wide:
            self._check(self._reads, "readable")
            return self._whole().readline(n)
        if self.closed or not self._reads:
            self._check(self._reads, "readable")
        b = _os.freadline(self._id, None if n is None or n < 0 else n)
        return self._decode(b)
    def write(self, s):
        self._check(self._writes, "writable")
        if not isinstance(s, str):
            raise TypeError(f"write() argument must be str, not {type(s).__name__}")
        t = s
        if self._crlf or self._nl == "\r\n":
            t = t.replace("\n", "\r\n")
        elif self._nl == "\r":
            t = t.replace("\n", "\r")
        enc = self.encoding
        if enc in ("utf-16", "utf-32", "utf-8-sig") and _os.ftell(self._id):
            enc = {"utf-16": "utf-16-le", "utf-32": "utf-32-le", "utf-8-sig": "utf-8"}[enc]      # one byte order mark only
        _os.fwrite(self._id, t.encode(enc, self.errors))
        return len(s)
    def seek(self, pos, whence=0):
        self._check()
        if whence == 1 and pos or whence == 2 and pos:
            raise io.UnsupportedOperation("can't do nonzero " + ("cur" if whence == 1 else "end") + "-relative seeks")
        self._pending = None
        return _os.fseek(self._id, pos, whence)
    def tell(self):
        self._check()
        return _os.ftell(self._id)
    def truncate(self, size=None):
        self._check(self._writes, "writable")
        return _os.ftruncate(self._id, self.tell() if size is None else size)
    def reconfigure(self, **kw): pass
    def __repr__(self): return f"<file name={self.name!r} mode={self.mode!r} encoding={self.encoding!r}>"

def open(file, mode="r", buffering=-1, encoding=None, errors=None, newline=None, closefd=True, opener=None):
    kind = [c for c in mode if c in "rwax"]
    if len(kind) != 1 or any(c not in "rwaxbt+" for c in mode) or "b" in mode and "t" in mode or len(set(mode)) != len(mode):
        raise ValueError(f"invalid mode: {mode!r}")
    if "b" in mode and (encoding is not None or errors is not None or newline is not None):
        raise ValueError("binary mode doesn't take an encoding, errors or newline argument")
    if isinstance(file, int):
        raise ValueError("open() by file descriptor is not supported")
    id = _os.fopen(file, kind[0] + "b" + ("+" if "+" in mode else ""))
    name = file if isinstance(file, (str, bytes)) else str(file)
    reads, writes = kind[0] == "r" or "+" in mode, kind[0] != "r" or "+" in mode
    f = BinaryFile(id, name, mode, reads, writes) if "b" in mode else TextFile(id, name, mode, reads, writes, encoding or "utf-8", errors or "strict", newline)
    if writes:
        _opened[id] = f
    return f

def _at_end():                  # files left open at the end of the program
    for f in list(_opened.values()):
        f.close()
)VX", nullptr};
const char* const M5[] = {R"VX(# Classes of the json module; parsing and writing are native (stdlib.cpp).
__all__ = ["dump", "dumps", "load", "loads", "JSONDecoder", "JSONDecodeError", "JSONEncoder"]

class JSONDecodeError(ValueError):
    def __init__(self, msg, doc, pos):
        self.lineno = doc.count("\n", 0, pos) + 1
        self.colno = pos - doc.rfind("\n", 0, pos)
        ValueError.__init__(self, f"{msg}: line {self.lineno} column {self.colno} (char {pos})")
        self.msg, self.doc, self.pos = msg, doc, pos
    def __reduce__(self): return type(self), (self.msg, self.doc, self.pos)

class JSONEncoder:
    item_separator, key_separator = ", ", ": "
    def __init__(self, *, skipkeys=False, ensure_ascii=True, check_circular=True, allow_nan=True, sort_keys=False, indent=None, separators=None, default=None):
        self.skipkeys, self.ensure_ascii, self.check_circular, self.allow_nan, self.sort_keys, self.indent = skipkeys, ensure_ascii, check_circular, allow_nan, sort_keys, indent
        if separators is not None: self.item_separator, self.key_separator = separators
        elif indent is not None: self.item_separator = ","
        if default is not None:
            self.default = default
    def default(self, o):
        raise TypeError(f"Object of type {type(o).__name__} is not JSON serializable")
    def encode(self, o):
        if type(self).iterencode is not JSONEncoder.iterencode: return "".join(self.iterencode(o))
        return self._text(o)
    def _text(self, o):
        import json
        return json.dumps(o, default=self.default, skipkeys=self.skipkeys, ensure_ascii=self.ensure_ascii, allow_nan=self.allow_nan, sort_keys=self.sort_keys,
                          indent=self.indent, separators=(self.item_separator, self.key_separator))
    def iterencode(self, o, _one_shot=False): yield self._text(o)

class JSONDecoder:
    def __init__(self, *, object_hook=None, parse_float=None, parse_int=None, parse_constant=None, strict=True, object_pairs_hook=None):
        self.object_hook, self.parse_float, self.parse_int, self.parse_constant = object_hook, parse_float, parse_int, parse_constant
        self.strict, self.object_pairs_hook = strict, object_pairs_hook
    def _options(self):
        return dict(object_hook=self.object_hook, parse_float=self.parse_float, parse_int=self.parse_int, parse_constant=self.parse_constant, strict=self.strict, object_pairs_hook=self.object_pairs_hook)
    def decode(self, s):
        import json
        return json.loads(s, **self._options())
    def raw_decode(self, s, idx=0):
        import json
        if s.isascii(): return json.loads(s, _at=idx, **self._options())
        value, end = json.loads(s, _at=len(s[:idx].encode()), **self._options())
        return value, len(s.encode()[:end].decode())

def detect_encoding(b):
    if b.startswith((b"\xff\xfe\0\0", b"\0\0\xfe\xff")): return "utf-32"
    if b.startswith((b"\xff\xfe", b"\xfe\xff")): return "utf-16"
    if b.startswith(b"\xef\xbb\xbf"): return "utf-8-sig"
    if len(b) >= 4:
        if not b[0]: return "utf-16-be" if b[1] else "utf-32-be"
        if not b[1]: return "utf-16-le" if b[2] or b[3] else "utf-32-le"
    elif len(b) == 2:
        if not b[0]: return "utf-16-be"
        if not b[1]: return "utf-16-le"
    return "utf-8"
)VX", nullptr};
const char* const M6[] = {R"VX(# Random generators as objects, and the distributions the random module does not have natively. The published algorithms are used in the
# same order as in Python, so a seed gives the same numbers in both.
import math as _m
from itertools import accumulate as _accumulate
from bisect import bisect as _bisect

_NEW = bytes(2500)
LOG4 = _m.log(4.0)
SG_MAGICCONST = 1.0 + _m.log(4.5)
NV_MAGICCONST = 4 * _m.exp(-0.5) / _m.sqrt(2.0)
TWOPI = 2 * _m.pi

def _index(x):
    try: f = x.__index__
    except AttributeError: raise TypeError(f"'{type(x).__name__}' object cannot be interpreted as an integer") from None
    return f()

class Random:
    VERSION = 3
    def __init__(self, x=None):
        self._state = bytearray(_NEW)
        self.gauss_next = None
        self.seed(x)

    # ---- the generator
    def seed(self, a=None, version=2):
        if a is None:
            a = int.from_bytes(__urandom(32), "little")
        elif isinstance(a, (str, bytes, bytearray)):
            if version == 1:
                a = a.decode("latin-1") if isinstance(a, bytes) else str(a)
                x = ord(a[0]) << 7 if a else 0
                for c in a: x = ((1000003 * x) ^ ord(c)) & 0xFFFFFFFFFFFFFFFF
                a = x ^ len(a)
            else:
                from hashlib import sha512
                if isinstance(a, str): a = a.encode()
                a = int.from_bytes(bytes(a) + sha512(bytes(a)).digest(), "big")
        elif not isinstance(a, (int, float)):
            raise TypeError("The only supported seed types are:\nNone, int, float, str, bytes, and bytearray.")
        __twister(0, self._state, abs(a) if isinstance(a, int) else abs(hash(a)))
        self.gauss_next = None
    def getstate(self): return (3, __twister(3, self._state), self.gauss_next)
    def setstate(self, state):
        version, words, self.gauss_next = state
        if version != 3: raise ValueError(f"state with version {version} passed to Random.setstate() of version 3")
        __twister(4, self._state, tuple(words))
    def __getstate__(self): return self.getstate()
    def __setstate__(self, state):
        self._state = bytearray(_NEW)
        self.setstate(state)
    def __reduce__(self): return (type(self), (), self.getstate())
    def random(self): return __twister(1, self._state)
    def getrandbits(self, k, /): return __twister(2, self._state, _index(k))
    def randbytes(self, n): return __twister(5, self._state, _index(n))
    def _randbelow(self, n):
        bits = n.bit_length()
        while (r := self.getrandbits(bits)) >= n: pass
        return r

    # ---- integers and sequences
    def randrange(self, start, stop=None, step=1):
        start = _index(start)
        if stop is None:
            if step != 1: raise TypeError("Missing a non-None stop argument")
            if start > 0: return self._randbelow(start)
            raise ValueError("empty range for randrange()")
        stop, step = _index(stop), _index(step)
        if step == 0: raise ValueError("zero step for randrange()")
        n = len(range(start, stop, step)) if abs(stop - start) < 1 << 40 else (stop - start + step - (1 if step > 0 else -1)) // step
        if n <= 0: raise ValueError(f"empty range in randrange({start}, {stop})" if step == 1 else f"empty range in randrange({start}, {stop}, {step})")
        return start + step * self._randbelow(n)
    def randint(self, a, b): return self.randrange(a, b + 1)
    def choice(self, seq):
        if not len(seq): raise IndexError("Cannot choose from an empty sequence")
        return seq[self._randbelow(len(seq))]
    def shuffle(self, x):
        for i in reversed(range(1, len(x))):
            j = self._randbelow(i + 1)
            x[i], x[j] = x[j], x[i]
    def sample(self, population, k, *, counts=None):
        if isinstance(population, (set, frozenset, dict)) or not hasattr(population, "__getitem__"):
            raise TypeError("Population must be a sequence.  For dicts or sets, use sorted(d).")
        n = len(population)
        if counts is not None:
            sums = list(_accumulate(counts))
            if len(sums) != n: raise ValueError("The number of counts does not match the population")
            total = sums.pop() if sums else 0
            if not isinstance(total, int): raise TypeError("Counts must be integers")
            if total < 0: raise ValueError("Counts must be non-negative")
            return [population[_bisect(sums, s)] for s in self.sample(range(total), k=k)]
        if not 0 <= k <= n: raise ValueError("Sample larger than population or is negative")
        out = [None] * k
        limit = 21                          # a small set costs less than a copy of a long list
        if k > 5: limit += 4 ** _m.ceil(_m.log(k * 3, 4))
        if n <= limit:
            pool = list(population)
            for i in range(k):
                j = self._randbelow(n - i)
                out[i] = pool[j]
                pool[j] = pool[n - i - 1]
        else:
            taken = set()
            for i in range(k):
                while (j := self._randbelow(n)) in taken: pass
                taken.add(j)
                out[i] = population[j]
        return out
    def choices(self, population, weights=None, *, cum_weights=None, k=1):
        n = len(population)
        if cum_weights is None:
            if weights is None:
                return [population[_m.floor(self.random() * n)] for _ in range(k)]
            if isinstance(weights, int): raise TypeError(f"The number of choices must be a keyword argument: k={weights!r}")
            cum_weights = list(_accumulate(weights))
        elif weights is not None: raise TypeError("Cannot specify both weights and cumulative weights")
        if len(cum_weights) != n: raise ValueError("The number of weights does not match the population")
        total = cum_weights[-1] + 0.0
        if total <= 0: raise ValueError("Total of weights must be greater than zero")
        if not _m.isfinite(total): raise ValueError("Total of weights must be finite")
        return [population[_bisect(cum_weights, self.random() * total, 0, n - 1)] for _ in range(k)]

    # ---- real distributions
    def uniform(self, a, b): return a + (b - a) * self.random()
    def triangular(self, low=0.0, high=1.0, mode=None):
        u = self.random()
        if high == low: return low
        c = 0.5 if mode is None else (mode - low) / (high - low)
        if u > c: u, c, low, high = 1.0 - u, 1.0 - c, high, low
        return low + (high - low) * _m.sqrt(u * c)
    def normalvariate(self, mu=0.0, sigma=1.0):
        while True:
            u = self.random()
            v = 1.0 - self.random()
            z = NV_MAGICCONST * (u - 0.5) / v
            if z * z / 4.0 <= -_m.log(v): return mu + z * sigma
    def gauss(self, mu=0.0, sigma=1.0):
        z, self.gauss_next = self.gauss_next, None
        if z is None:
            angle = self.random() * TWOPI
            r = _m.sqrt(-2.0 * _m.log(1.0 - self.random()))
            z = _m.cos(angle) * r
            self.gauss_next = _m.sin(angle) * r
        return mu + z * sigma
    def lognormvariate(self, mu=0.0, sigma=1.0): return _m.exp(self.normalvariate(mu, sigma))
    def expovariate(self, lambd=1.0): return -_m.log(1.0 - self.random()) / lambd
    def vonmisesvariate(self, mu, kappa):
        if kappa <= 1e-6: return TWOPI * self.random()
        s = 0.5 / kappa
        r = s + _m.sqrt(1.0 + s * s)
        while True:
            z = _m.cos(_m.pi * self.random())
            d = z / (r + z)
            u = self.random()
            if u < 1.0 - d * d or u <= (1.0 - d) * _m.exp(d): break
        q = 1.0 / r
        angle = _m.acos((q + z) / (1.0 + q * z))
        return (mu + angle if self.random() > 0.5 else mu - angle) % TWOPI
    def gammavariate(self, alpha, beta):
        if alpha <= 0.0 or beta <= 0.0: raise ValueError("gammavariate: alpha and beta must be > 0.0")
        if alpha > 1.0:                                             # Cheng 1977
            a = _m.sqrt(2.0 * alpha - 1.0)
            b, c = alpha - LOG4, alpha + a
            while True:
                u = self.random()
                if not 1e-7 < u < 0.9999999: continue
                w = 1.0 - self.random()
                v = _m.log(u / (1.0 - u)) / a
                x = alpha * _m.exp(v)
                z = u * u * w
                r = b + c * v - x
                if r + SG_MAGICCONST - 4.5 * z >= 0.0 or r >= _m.log(z): return x * beta
        if alpha == 1.0: return -_m.log(1.0 - self.random()) * beta
        while True:                                                 # Kennedy & Gentle, ALGORITHM GS
            b = (_m.e + alpha) / _m.e
            p = b * self.random()
            x = p ** (1.0 / alpha) if p <= 1.0 else -_m.log((b - p) / alpha)
            u = self.random()
            if u <= x ** (alpha - 1.0) if p > 1.0 else u <= _m.exp(-x): return x * beta
    def betavariate(self, alpha, beta):
        y = self.gammavariate(alpha, 1.0)
        return y / (y + self.gammavariate(beta, 1.0)) if y else 0.0
    def paretovariate(self, alpha): return (1.0 - self.random()) ** (-1.0 / alpha)
    def weibullvariate(self, alpha, beta): return alpha * (-_m.log(1.0 - self.random())) ** (1.0 / beta)
    def binomialvariate(self, n=1, p=0.5):
        if n < 0: raise ValueError("n must be non-negative")
        if p <= 0.0 or p >= 1.0:
            if p == 0.0: return 0
            if p == 1.0: return n
            raise ValueError("p must be in the range 0.0 <= p <= 1.0")
        if n == 1: return int(self.random() < p)
        if p > 0.5: return n - self.binomialvariate(n, 1.0 - p)
        if n * p < 10.0:                                            # jumps between successes (Devroye)
            x = y = 0
            c = _m.log2(1.0 - p)
            if not c: return x
            while True:
                y += _m.floor(_m.log2(self.random()) / c) + 1
                if y > n: return x
                x += 1
        spread = _m.sqrt(n * p * (1.0 - p))                         # BTRS (Hörmann 1993)
        b = 1.15 + 2.53 * spread
        a = -0.0873 + 0.0248 * b + 0.01 * p
        c = n * p + 0.5
        vr = 0.92 - 4.2 / b
        ready = False
        while True:
            u = self.random() - 0.5
            us = 0.5 - abs(u)
            k = _m.floor((2.0 * a / us + b) * u + c)
            if k < 0 or k > n: continue
            v = self.random()
            if us >= 0.07 and v <= vr: return k
            if not ready:
                alpha = (2.83 + 5.1 / b) * spread
                lpq = _m.log(p / (1.0 - p))
                m = _m.floor((n + 1) * p)
                h = _m.lgamma(m + 1) + _m.lgamma(n - m + 1)
                ready = True
            v *= alpha / (a / (us * us) + b)
            if _m.log(v) <= h - _m.lgamma(k + 1) - _m.lgamma(n - k + 1) + (k - m) * lpq: return k

class SystemRandom(Random):
    """Numbers from the operating system: no seed, no state."""
    def __init__(self, x=None): self.gauss_next = None
    def random(self): return (int.from_bytes(__urandom(7), "big") >> 3) * 2.0 ** -53
    def getrandbits(self, k, /):
        if k < 0: raise ValueError("number of bits must be non-negative")
        return int.from_bytes(__urandom((k + 7) // 8), "big") >> (-k % 8)
    def randbytes(self, n): return __urandom(n)
    def seed(self, *a, **kw): return None
    def getstate(self, *a, **kw): raise NotImplementedError("System entropy source does not have state.")
    setstate = getstate

class _Shared(Random):              # the generator of the VM, shared with the native functions of the module
    def __init__(self):
        self._state = self.gauss_next = None
_inst = _Shared()
_inst.__class__ = Random
for _n in ("seed", "getstate", "setstate", "getrandbits", "randbytes", "randrange", "randint", "choice", "shuffle", "sample", "choices", "triangular", "normalvariate",
)VX", R"VX(           "gauss", "lognormvariate", "expovariate", "vonmisesvariate", "gammavariate", "betavariate", "paretovariate", "weibullvariate", "binomialvariate"):
    globals()[_n] = getattr(_inst, _n)
__all__ = ["Random", "SystemRandom", "betavariate", "binomialvariate", "choice", "choices", "expovariate", "gammavariate", "gauss", "getrandbits", "getstate",
           "lognormvariate", "normalvariate", "paretovariate", "randbytes", "randint", "random", "randrange", "sample", "seed", "setstate", "shuffle",
           "triangular", "uniform", "vonmisesvariate", "weibullvariate"]
)VX", nullptr};
const char* const M7[] = {R"VX(# The calendar half of the module `time` (loaded on first use); clocks are native.
import time as _t
from datetime import _strftime, _strptime as _parse, _ord2ymd, _ymd2ord, _MONTHNAMES, _DAYNAMES
class struct_time(tuple):
    n_fields, n_sequence_fields, n_unnamed_fields = 11, 9, 0
    def __new__(cls, seq, zone=None, off=None):
        self = tuple.__new__(cls, tuple(seq)[:9])
        self.tm_zone, self.tm_gmtoff = zone, off
        return self
    def __repr__(self): return "time.struct_time(" + ", ".join([f"{n}={v}" for n, v in zip(_FIELDS, self)]) + ")"
_FIELDS = ["tm_year", "tm_mon", "tm_mday", "tm_hour", "tm_min", "tm_sec", "tm_wday", "tm_yday", "tm_isdst"]
for _i, _n in enumerate(_FIELDS): setattr(struct_time, _n, property(lambda s, i=_i: s[i]))
def _zone(t):
    f = getattr(_t, "_local", None)
    return f(t) if f else (0, 0, "UTC")
def _fields(t, dst, zone, off):
    days, s = divmod(int(t // 1) + off, 86400)
    n = days + 719163
    y, m, d = _ord2ymd(n)
    return struct_time((y, m, d, s // 3600, s // 60 % 60, s % 60, (n + 6) % 7, n - _ymd2ord(y, 1, 1) + 1, dst), zone, off)
def gmtime(t=None): return _fields(_t.time() if t is None else t, 0, "UTC", 0)
def localtime(t=None):
    t = _t.time() if t is None else t
    off, dst, zone = _zone(int(t // 1))
    return _fields(t, int(dst), zone, int(off))
def mktime(t):
    days = _ymd2ord(t[0] + (t[1] - 1) // 12, (t[1] - 1) % 12 + 1, 1) + t[2] - 1 - 719163
    s = days * 86400 + t[3] * 3600 + t[4] * 60 + t[5]
    offs = sorted({int(_zone(s - 86400)[0]), int(_zone(s + 86400)[0])}, reverse=True)
    ok = [o for o in offs if _zone(s - o)[0] == o] or offs
    if t[8] in (0, 1): ok = [o for o in ok if int(_zone(s - o)[1]) == t[8]] or ok
    return float(s - ok[0])
def strftime(fmt, t=None):
    t = localtime() if t is None else t
    class _Z:
        def tzname(self): return getattr(t, "tm_zone", None) or ""
        def utcoffset(self):
            from datetime import timedelta
            return timedelta(seconds=getattr(t, "tm_gmtoff", None) or 0)
        def timestamp(self): return mktime(t)
    return _strftime(fmt, t[0], t[1] or 1, t[2] or 1, t[3], t[4], t[5], 0, t[6], t[7] or 1, _Z())
def strptime(text, fmt="%a %b %d %H:%M:%S %Y"):
    y, m, d, h, mi, s, us, wd, yday, tz, zone = _parse(text, fmt)
    n = _ymd2ord(y, m, d)
    return struct_time((y, m, d, h, mi, s, (n + 6) % 7 if wd is None or y != 1900 else wd, n - _ymd2ord(y, 1, 1) + 1, 0 if zone in ("UTC", "GMT") else -1), zone, None if tz is None else int(tz.total_seconds()))
def asctime(t=None):
    t = localtime() if t is None else t
    return f"{_DAYNAMES[t[6]][:3]} {_MONTHNAMES[t[1]][:3]} {t[2]:2} {t[3]:02}:{t[4]:02}:{t[5]:02} {t[0]}"
def ctime(t=None): return asctime(localtime(t))
def tzset(): pass
_y = gmtime()[0]
_jan, _jul = [_zone((_ymd2ord(_y, m, 1) - 719163) * 86400) for m in (1, 7)]
_std, _sum = (_jul, _jan) if _jan[1] else (_jan, _jul)
timezone, altzone, daylight = -int(_std[0]), -int(_sum[0]), int(_std[0] != _sum[0])
tzname = (_std[2], _sum[2])
CLOCK_REALTIME, CLOCK_MONOTONIC, CLOCK_PROCESS_CPUTIME_ID = 0, 1, 2
def clock_gettime(c): return _t.time() if c == 0 else _t.monotonic() if c == 1 else _t.process_time()
class _ClockInfo:
    def __init__(self, **kw): self.__dict__.update(kw)
def get_clock_info(name): return _ClockInfo(implementation="C++ std::chrono", monotonic=name != "time", adjustable=name == "time", resolution=1e-09)
)VX", nullptr};
const char* const M8[] = {R"VX(import math as _m

class complex:
    __slots__ = ("real", "imag")
    def __new__(cls, real=0, imag=0):
        if type(real) is complex and not imag and cls is complex:
            return real
        self = object.__new__(cls)
        if isinstance(real, str):
            real = _parse(real)
        elif hasattr(real, "__complex__") and not isinstance(real, complex):
            real = real.__complex__()
        if isinstance(real, complex):
            real, i0 = real.real, real.imag
        else:
            i0 = 0.0
        if isinstance(imag, complex):
            real, imag = real - imag.imag, imag.real
        _set(self, "real", float(real))
        _set(self, "imag", float(i0 + imag))
        return self
    def __setattr__(self, n, v): raise AttributeError("readonly attribute")
    def __repr__(self):
        r, i = self.real, self.imag
        t = _part(i) + "j"
        if r == 0 and _m.copysign(1, r) > 0:
            return t
        return "(" + _part(r) + (t if t[0] == "-" else "+" + t) + ")"
    __str__ = __repr__
    def __format__(self, spec):
        if not spec:
            return str(self)
        if spec[-1] not in "eEfFgG":
            raise ValueError("invalid format specifier for complex")
        i = format(self.imag, spec)
        return format(self.real, spec) + (i if i[0] in "+-" else "+" + i) + "j"
    def __eq__(self, o):
        if isinstance(o, complex): return self.real == o.real and self.imag == o.imag
        if isinstance(o, (int, float)): return self.imag == 0 and self.real == o
        return NotImplemented
    def __hash__(self): return hash(self.real) if self.imag == 0 else hash((self.real, self.imag))
    def __bool__(self): return self.real != 0 or self.imag != 0
    def __neg__(self): return complex(-self.real, -self.imag)
    def __pos__(self): return self
    def __abs__(self): return _m.hypot(self.real, self.imag)
    def __add__(self, o):
        o = _c(o)
        return o if o is NotImplemented else complex(self.real + o.real, self.imag + o.imag)
    __radd__ = __add__
    def __sub__(self, o):
        o = _c(o)
        return o if o is NotImplemented else complex(self.real - o.real, self.imag - o.imag)
    def __rsub__(self, o):
        o = _c(o)
        return o if o is NotImplemented else o - self
    def __mul__(self, o):
        o = _c(o)
        if o is NotImplemented: return o
        a, b, c, d = self.real, self.imag, o.real, o.imag
        return complex(a * c - b * d, a * d + b * c)
    __rmul__ = __mul__
    def __truediv__(self, o):
        o = _c(o)
        if o is NotImplemented: return o
        a, b, c, d = self.real, self.imag, o.real, o.imag
        if c == 0 and d == 0:
            raise ZeroDivisionError("division by zero")
        if abs(c) >= abs(d):
            r = d / c
            n = c + d * r
            return complex((a + b * r) / n, (b - a * r) / n)
        r = c / d
        n = c * r + d
        return complex((a * r + b) / n, (b * r - a) / n)
    def __rtruediv__(self, o):
        o = _c(o)
        return o if o is NotImplemented else o / self
    def __pow__(self, o):
        o = _c(o)
        if o is NotImplemented: return o
        if o.imag == 0 and o.real == int(o.real) and abs(o.real) <= 100:
            n, r, b = int(abs(o.real)), complex(1, 0), self
            while n:
                if n & 1: r = r * b
                b = b * b
                n >>= 1
            return r if o.real >= 0 else complex(1, 0) / r
        if not self:
            if o.real <= 0: raise ZeroDivisionError("zero to a negative or complex power")
            return complex(0, 0)
        length, angle = _m.log(abs(self)), _m.atan2(self.imag, self.real)
        w = o * complex(length, angle)
        e = _m.exp(w.real)
        return complex(e * _m.cos(w.imag), e * _m.sin(w.imag))
    def __rpow__(self, o):
        o = _c(o)
        return o if o is NotImplemented else o ** self
    def __complex__(self): return self
    def conjugate(self): return complex(self.real, -self.imag)
    @classmethod
    def from_number(cls, x): return cls(x)

_set = object.__setattr__
def _part(x):
    if x != x or x in (_m.inf, -_m.inf): return str(x)
    return str(int(x)) if x == int(x) and abs(x) < 1e16 and not (x == 0 and _m.copysign(1, x) < 0) else "-0" if x == 0 else repr(x)
def _c(o):
    if isinstance(o, complex): return o
    if isinstance(o, (int, float)): return complex(o, 0)
    return NotImplemented
def _parse(s):
    t = s.strip().lower()
    if t[:1] == "(" and t[-1:] == ")": t = t[1:-1].strip()
    try:
        if not t.endswith("j"):
            return complex(float(t), 0)
        t = t[:-1]
        k = len(t) - 1
        while k > 0 and not (t[k] in "+-" and t[k - 1] != "e"):
            k -= 1
        re, im = (t[:k], t[k:]) if k > 0 else ("", t)
        return complex(float(re) if re else 0, 1 if im in ("", "+") else -1 if im == "-" else float(im))
    except ValueError:
        raise ValueError("complex() arg is a malformed string") from None

class memoryview:
    format = "B"
    itemsize = 1
    ndim = 1
    def __init__(self, obj):
        if isinstance(obj, memoryview):
            self.obj, self._at = obj.obj, obj._at
        elif isinstance(obj, (bytes, bytearray)):
            self.obj, self._at = obj, range(len(obj))
        else:
            raise TypeError(f"memoryview: a bytes-like object is required, not '{type(obj).__name__}'")
        self.readonly = isinstance(self.obj, bytes)
    @property
    def nbytes(self): return len(self._at)
    @property
    def shape(self): return (len(self._at),)
    def __len__(self): return len(self._at)
    def __iter__(self):
        for i in self._at: yield self.obj[i]
    def __getitem__(self, i):
        if isinstance(i, slice):
            m = memoryview(self)
            m._at = self._at[i]
            return m
        return self.obj[self._at[i]]
    def __setitem__(self, i, v):
        if self.readonly: raise TypeError("cannot modify read-only memory")
        if isinstance(i, slice):
            at, data = self._at[i], bytes(v)
            if len(at) != len(data): raise ValueError("memoryview assignment: lvalue and rvalue have different structures")
            for k, b in zip(at, data): self.obj[k] = b
        else:
            self.obj[self._at[i]] = v
    def tobytes(self): return bytes(self.obj[self._at.start:self._at.stop]) if self._at.step == 1 and self._at else bytes([self.obj[i] for i in self._at])
    __bytes__ = tobytes
    def tolist(self): return list(self)
    def hex(self): return self.tobytes().hex()
    def release(self): pass
    def __enter__(self): return self
    def __exit__(self, *a): pass
    def __eq__(self, o): return self.tobytes() == bytes(o) if isinstance(o, (bytes, bytearray, memoryview)) else NotImplemented
    def __hash__(self):
        if not self.readonly: raise ValueError("cannot hash writable memoryview object")
        return hash(self.tobytes())
    def __repr__(self): return "<memory>"

class GenericAlias:                     # list[int]
    __slots__ = ("__origin__", "__args__", "__parameters__")
    def __init__(self, origin, args):
        _set(self, "__origin__", origin)
        _set(self, "__args__", args if isinstance(args, tuple) else (args,))
        _set(self, "__parameters__", _parameters(self.__args__))
    def __call__(self, *a, **kw): return self.__origin__(*a, **kw)
    def __getattr__(self, n):
        if n.startswith("__") and n not in ("__name__", "__qualname__", "__module__", "__doc__"): raise AttributeError(n)
        return getattr(self.__origin__, n)
    def __mro_entries__(self, bases): return (self.__origin__,)
    def __getitem__(self, item): return type(self)(self.__origin__, _substitute(self.__args__, self.__parameters__, item))
    def __instancecheck__(self, v): raise TypeError("isinstance() argument 2 cannot be a parameterized generic")
    def __subclasscheck__(self, v): raise TypeError("issubclass() argument 2 cannot be a parameterized generic")
    def __or__(self, o): return _union_type(self, o)
    def __ror__(self, o): return _union_type(o, self)
    def __eq__(self, o): return isinstance(o, GenericAlias) and self.__origin__ == o.__origin__ and self.__args__ == o.__args__
    def __hash__(self): return hash((self.__origin__, self.__args__))
    def __iter__(self): raise TypeError("'types.GenericAlias' object is not iterable")
    def __repr__(self): return f"{_type_name(self.__origin__)}[{', '.join([_type_name(a) for a in self.__args__]) or '()'}]"
_generic_alias = GenericAlias
def _type_name(t):
    if t is ...: return "..."
    if t is None or t is _NoneT: return "None"
    if isinstance(t, (list, tuple)): return "[" + ", ".join([_type_name(x) for x in t]) + "]"
    if isinstance(t, type):
        m = getattr(t, "__module__", "builtins")
        return t.__qualname__ if m == "builtins" else m + "." + t.__qualname__
    return repr(t)
def _parameters(args):
    out = []
    for a in args:
        for p in (a,) if type(a).__name__ in ("TypeVar", "ParamSpec", "TypeVarTuple") else getattr(a, "__parameters__", ()) if not isinstance(a, type) else ():
            if p not in out: out.append(p)
    return tuple(out)
def _substitute(args, params, item):
    item = item if isinstance(item, tuple) else (item,)
    if not params: raise TypeError("there are no type variables left to substitute")
    if len(item) != len(params): raise TypeError(f"Too {'many' if len(item) > len(params) else 'few'} arguments: actual {len(item)}, expected {len(params)}")
    m = dict(zip(params, item))
    def one(a):
        if type(a).__name__ == "TypeVar": return m.get(a, a)
        ps = getattr(a, "__parameters__", ()) if not isinstance(a, type) else ()
        return a[tuple([m[p] for p in ps])] if ps else a
    return tuple([one(a) for a in args])

class UnionType:                        # int | None
    def __init__(self, args): self.__args__ = args
    def __instancecheck__(self, v):
        for a in self.__args__:
            if v is None if a is None or a is _NoneT else isinstance(v, a): return True
        return False
    def __subclasscheck__(self, c): return any(issubclass(c, a) for a in self.__args__ if a is not None)
    def __or__(self, o): return _union_type(self, o)
    def __ror__(self, o): return _union_type(o, self)
    __parameters__ = property(lambda self: _parameters(self.__args__))
    def __getitem__(self, item):
        out = None
        for a in _substitute(self.__args__, self.__parameters__, item): out = a if out is None else _union_type(out, a)
        return out
    def __eq__(self, o): return isinstance(o, UnionType) and set(self.__args__) == set(o.__args__)
    def __hash__(self): return hash(frozenset(self.__args__))
    def __repr__(self): return " | ".join([_type_name(a) for a in self.__args__])
_NoneT = type(None)
def _union_type(a, b):
    out = []
    for x in (a, b):
        for y in x.__args__ if isinstance(x, UnionType) else (x,):
            y = _NoneT if y is None else y
            if y not in out: out.append(y)
    return out[0] if len(out) == 1 else UnionType(tuple(out))

class _Code:
    def __init__(self, file, name, line): self.co_filename, self.co_name, self.co_qualname, self.co_firstlineno = file, name, name, line
class _Frame:
    def __init__(self, file, name, line):
        self.f_code = _Code(file, name, line)
        self.f_lineno = line
        self.f_globals, self.f_locals, self.f_back = {"__name__": name, "__file__": file}, {}, None
class traceback:
    def __init__(self, next, frame, line):
        self.tb_next, self.tb_frame, self.tb_lineno, self.tb_lasti = next, frame, line, 0
    @staticmethod
    def of(exc):
        tb = None
        for file, line, name in reversed(__exc_trace(exc)):
            tb = traceback(tb, _Frame(file, name, line), line)
        return tb
_Traceback = traceback

class property_base:                    # what `class X(property)` inherits from
    __stands_for__ = "property"
)VX", R"VX(    def __init__(self, fget=None, fset=None, fdel=None, doc=None):
        self.fget, self.fset, self.fdel = fget, fset, fdel
        self.__doc__ = doc if doc is not None else getattr(fget, "__doc__", None)
    def __set_name__(self, owner, name): self.__name__ = name
    def __get__(self, obj, cls=None):
        if obj is None: return self
        if self.fget is None: raise AttributeError("property has no getter")
        return self.fget(obj)
    def __set__(self, obj, v):
        if self.fset is None: raise AttributeError("property has no setter")
        self.fset(obj, v)
    def __delete__(self, obj):
        if self.fdel is None: raise AttributeError("property has no deleter")
        self.fdel(obj)
    def getter(self, f): return type(self)(f, self.fset, self.fdel, self.__doc__)
    def setter(self, f): return type(self)(self.fget, f, self.fdel, self.__doc__)
    def deleter(self, f): return type(self)(self.fget, self.fset, f, self.__doc__)
class staticmethod_base:
    __stands_for__ = "staticmethod"
    def __init__(self, f): self.__func__ = self.__wrapped__ = f
    def __get__(self, obj, cls=None): return self.__func__
    def __call__(self, *a, **kw): return self.__func__(*a, **kw)
class classmethod_base:
    __stands_for__ = "classmethod"
    def __init__(self, f): self.__func__ = self.__wrapped__ = f
    def __get__(self, obj, cls=None): return self.__func__.__get__(type(obj) if cls is None else cls)
_property_base, _staticmethod_base, _classmethod_base = property_base, staticmethod_base, classmethod_base

class super:                            # super(C, obj), and `s = super()`
    def __init__(self, cls, obj=None):
        if cls is None: raise RuntimeError("super(): __class__ cell not found")
        if not isinstance(cls, type): raise TypeError(f"super() argument 1 must be a type, not {type(cls).__name__}")
        if obj is not None and not type.__instancecheck__(cls, obj) and not (isinstance(obj, type) and issubclass(obj, cls)): raise TypeError("super(type, obj): obj must be an instance or subtype of type")
        _set(self, "_c", cls)
        _set(self, "_o", obj)
    def __getattribute__(self, n):
        c, o = _get(self, "_c"), _get(self, "_o")
        if n == "__class__": return super
        if n in ("__thisclass__", "__self__", "__self_class__"): return c if n == "__thisclass__" else o if n == "__self__" else o if isinstance(o, type) else type(o)
        return __super_attr(o, c, n)
    def __repr__(self): return f"<super: <class '{_get(self, '_c').__name__}'>, <{type(_get(self, '_o')).__name__} object>>"
_get = object.__getattribute__
for _k in (complex, memoryview, super): _k.__module__ = "builtins"
)VX", nullptr};
const char* const M9[] = {R"VX(class ABCMeta(type):
    def __init__(cls, name, bases, ns, **kw):
        cls._abc_registry = []
        update_abstractmethods(cls)
    def __call__(cls, *args, **kw):
        if cls.__abstractmethods__:
            names = sorted(cls.__abstractmethods__)
            raise TypeError(f"Can't instantiate abstract class {cls.__name__} without an implementation for abstract method" + ("s " if len(names) > 1 else " ") + ", ".join([f"'{n}'" for n in names]))
        return super().__call__(*args, **kw)
    def register(cls, sub):
        if not isinstance(sub, type): raise TypeError("Can only register classes")
        cls._abc_registry.append(sub)
        return sub
    def __instancecheck__(cls, obj): return cls.__subclasscheck__(type(obj))
    def __subclasscheck__(cls, c):
        if cls in getattr(c, "__mro__", ()): return True
        hook = getattr(cls, "__subclasshook__", None)
        if hook is not None:
            r = hook(c)
            if r is not NotImplemented: return bool(r)
        for r in cls.__dict__.get("_abc_registry", ()):
            if c is r or issubclass(c, r): return True
        return False

def _is_abstract(v):
    if getattr(v, "__isabstractmethod__", False): return True
    if isinstance(v, property): return any(getattr(f, "__isabstractmethod__", False) for f in (v.fget, v.fset, v.fdel))
    return getattr(getattr(v, "__func__", None), "__isabstractmethod__", False)
def update_abstractmethods(cls):
    names = {k for k, v in cls.__dict__.items() if _is_abstract(v)}
    for b in cls.__mro__[1:]:
        for k in getattr(b, "__abstractmethods__", ()):
            for c in cls.__mro__:
                if k in c.__dict__:
                    if _is_abstract(c.__dict__[k]): names.add(k)
                    break
    cls.__abstractmethods__ = frozenset(names)
    return cls
def get_cache_token(): return 0
class ABC(metaclass=ABCMeta): pass
def abstractmethod(f):
    if isinstance(f, (property, staticmethod, classmethod)): return f
    f.__isabstractmethod__ = True
    return f
)VX", nullptr};
const char* const M10[] = {R"VX(import sys, re as _re
SUPPRESS, OPTIONAL, ZERO_OR_MORE, ONE_OR_MORE, PARSER, REMAINDER = "==SUPPRESS==", "?", "*", "+", "A...", "..."
class ArgumentError(Exception):
    def __init__(self, argument, message):
        self.argument_name = None if argument is None else "/".join(argument.option_strings) or (argument.metavar if isinstance(argument.metavar, str) and argument.metavar != SUPPRESS else None) or (argument.dest if argument.dest != SUPPRESS else None) or ("{" + ",".join(map(str, argument.choices)) + "}" if argument.choices else None)
        self.message = message
    def __str__(self): return self.message if self.argument_name is None else f"argument {self.argument_name}: {self.message}"
class ArgumentTypeError(Exception): pass
class Namespace:
    def __init__(self, **kw): self.__dict__.update(kw)
    def __eq__(self, o): return self.__dict__ == o.__dict__ if isinstance(o, Namespace) else NotImplemented
    def __contains__(self, k): return k in self.__dict__
    def __repr__(self): return "Namespace(" + ", ".join([f"{k}={v!r}" if k.isidentifier() else f"**{{{k!r}: {v!r}}}" for k, v in self.__dict__.items()]) + ")"
class FileType:
    def __init__(self, mode="r", bufsize=-1, encoding=None, errors=None): self._mode, self._encoding, self._errors = mode, encoding, errors
    def __call__(self, s):
        if s == "-": return sys.stdin if "r" in self._mode else sys.stdout
        try: return open(s, self._mode, encoding=self._encoding, errors=self._errors)
        except OSError as e: raise ArgumentTypeError(f"can't open '{s}': {e}")

class HelpFormatter:
    def __init__(self, prog, indent_increment=2, max_help_position=24, width=None, color=False):
        if width is None:
            try:
                import shutil
                width = shutil.get_terminal_size().columns - 2
            except (ImportError, OSError): width = 78
        self._prog, self._indent, self._width, self._level = prog, indent_increment, width, 0
        self._max = min(max_help_position, max(width - 20, indent_increment * 2))
        self._out = []
    def add_usage(self, usage, actions, groups, prefix=None):
        if usage is not SUPPRESS: self._out.append(self._format_usage(usage, actions, groups, prefix))
    def add_text(self, text):
        if text is not SUPPRESS and text is not None: self._out.append(self._format_text(text))
    def format_help(self): return _re.sub(r"\n\n\n+", "\n\n", "".join(self._out)).strip("\n") + "\n"
    def _format_text(self, text):
        if "%(prog)" in text: text = text % {"prog": self._prog}
        return self._fill_text(text, max(self._width, 11), "") + "\n\n"
    def _fill_text(self, text, width, indent):
        import textwrap
        return textwrap.fill(_re.sub(r"\s+", " ", text).strip(), width, initial_indent=indent, subsequent_indent=indent)
    def _split_lines(self, text, width):
        import textwrap
        return textwrap.wrap(_re.sub(r"\s+", " ", text).strip(), width)
    def _format_usage(self, usage, actions, groups, prefix):
        prefix = "usage: " if prefix is None else prefix
        if usage is not None: return f"{prefix}{usage % {'prog': self._prog}}\n\n"
        opts, pos = [a for a in actions if a.option_strings], [a for a in actions if not a.option_strings]
        parts = [self._parts(opts, groups), self._parts(pos, groups)]
        text = " ".join([self._prog] + parts[0] + parts[1])
        if len(prefix) + len(text) > self._width:
            def lines(parts, indent, first=None):
                out, line, n = [], [first] if first else [], len(first) if first else len(indent) - 1
                if first: n = len(prefix) + len(first)
                for p in parts:
                    if n + 1 + len(p) > self._width and line:
                        out.append(indent + " ".join(line))
                        line, n = [], len(indent) - 1
                    line.append(p)
                    n += len(p) + 1
                if line: out.append(indent + " ".join(line))
                if first: out[0] = out[0][len(indent):]
                return out
            if len(prefix) + len(self._prog) <= 0.75 * self._width:
                indent = " " * (len(prefix) + len(self._prog) + 1)
                l = lines(parts[0], indent, self._prog) + lines(parts[1], indent) if parts[0] else lines(parts[1], indent, self._prog) if parts[1] else [self._prog]
            else:
                indent = " " * len(prefix)
                l = lines(parts[0] + parts[1], indent)
                if len(l) > 1: l = lines(parts[0], indent) + lines(parts[1], indent)
                l = [self._prog] + l
            text = "\n".join(l)
        return f"{prefix}{text}\n\n"
    def _parts(self, actions, groups):
        out, done = [], set()
        for a in actions:
            if id(a) in done or a.help is SUPPRESS: continue
            g = next((g for g in groups if a in g._group_actions and all([x in actions for x in g._group_actions])), None)
            if g:
                items = [x for x in g._group_actions if x.help is not SUPPRESS]
                done.update([id(x) for x in g._group_actions])
                s = " | ".join([self._usage(x, False) for x in items])
                out.append(f"({s})" if g.required and len(items) > 1 else s if g.required else f"[{s}]")
            else: out.append(self._usage(a, True))
        return out
    def _usage(self, a, brackets):
        if not a.option_strings:
            d = self._get_default_metavar_for_positional(a)
            s = self._format_args(a, d)
            return s[1:-1] if not brackets and s[0] == "[" and s[-1] == "]" else s
        s = a.format_usage() if a.nargs == 0 else a.option_strings[0] + " " + self._format_args(a, self._get_default_metavar_for_optional(a))
        return f"[{s}]" if brackets and not a.required else s
    def _get_default_metavar_for_optional(self, a): return a.dest.upper()
    def _get_default_metavar_for_positional(self, a): return a.dest
    def _metavar(self, a, default):
        m = a.metavar if a.metavar is not None else "{" + ",".join(map(str, a.choices)) + "}" if a.choices is not None else default
        return m if isinstance(m, tuple) else (m,)
    def _format_args(self, a, default):
        m, n = self._metavar(a, default), a.nargs
        if n is None: return m[0]
        if n == "?": return f"[{m[0]}]"
        if n == "*": return f"[{m[0]} [{m[1]} ...]]" if len(m) == 2 else f"[{m[0]} ...]"
        if n == "+": return f"{m[0]} [{m[-1]} ...]"
        if n == REMAINDER: return "..."
        if n == PARSER: return f"{m[0]} ..."
        if n == SUPPRESS: return ""
        return " ".join(m if len(m) == n else m * n)
    def _invocation(self, a):
        if not a.option_strings: return " ".join(self._metavar(a, self._get_default_metavar_for_positional(a)))
        if a.nargs == 0: return ", ".join(a.option_strings)
        return ", ".join(a.option_strings) + " " + self._format_args(a, self._get_default_metavar_for_optional(a))
    def _get_help_string(self, a): return a.help
    def _expand_help(self, a):
        p = {k: getattr(v, "__name__", v) for k, v in {**vars(a), "prog": self._prog}.items() if v is not SUPPRESS}
        if p.get("choices") is not None: p["choices"] = ", ".join(map(str, p["choices"]))
        return self._get_help_string(a) % p
    def _entries(self, actions, level=1):
        for a in actions:
            if a.help is SUPPRESS: continue
            yield a, level
            if isinstance(a, _SubParsersAction):
                for x in self._entries(a._choices_actions, level + 1): yield x
    def add_section(self, title, description, actions):
        rows = list(self._entries(actions))
        if not rows and not description: return
        self._out.append("\n" + (f"{title}:\n" if title and title is not SUPPRESS else ""))
        if description: self._out.append(self._fill_text(description % {"prog": self._prog} if "%(prog)" in description else description, self._width - self._indent, " " * self._indent) + "\n\n")
        self._rows += [(a, l) for a, l in rows]
        for a, l in rows: self._out.append((a, l))
    _rows = ()
    def finish(self):
        longest = max([len(self._invocation(a)) + l * self._indent for a, l in self._rows], default=0)
        at = min(longest + 2, self._max)
        self._out = [self._action(x, at) if isinstance(x, tuple) else x for x in self._out]
    def _action(self, row, at):
        a, l = row
        ind, head = " " * (l * self._indent), self._invocation(a)
        if not a.help or not a.help.strip(): return f"{ind}{head}\n"
        lines = self._split_lines(self._expand_help(a), max(self._width - at, 11))
        room = at - len(ind) - 2
        if len(head) <= room: out = ind + head.ljust(room) + "  " + lines[0] + "\n"
        else: out = f"{ind}{head}\n{' ' * at}{lines[0]}\n"
        return out + "".join([" " * at + x + "\n" for x in lines[1:]])
class RawDescriptionHelpFormatter(HelpFormatter):
    def _fill_text(self, text, width, indent): return "".join([indent + l for l in text.splitlines(keepends=True)])
class RawTextHelpFormatter(RawDescriptionHelpFormatter):
    def _split_lines(self, text, width): return text.splitlines()
class ArgumentDefaultsHelpFormatter(HelpFormatter):
    def _get_help_string(self, a):
        h = a.help or ""
        return h + " (default: %(default)s)" if "%(default)" not in h and a.default is not SUPPRESS and (a.option_strings or a.nargs in ("?", "*")) and a.help else h
class MetavarTypeHelpFormatter(HelpFormatter):
    def _get_default_metavar_for_optional(self, a): return a.type.__name__
    def _get_default_metavar_for_positional(self, a): return a.type.__name__

class Action:
    def __init__(self, option_strings, dest, nargs=None, const=None, default=None, type=None, choices=None, required=False, help=None, metavar=None, deprecated=False):
        self.option_strings, self.dest, self.nargs, self.const, self.default, self.type, self.choices, self.required, self.help, self.metavar, self.deprecated = option_strings, dest, nargs, const, default, type, choices, required, help, metavar, deprecated
    def format_usage(self): return self.option_strings[0]
    def __call__(self, parser, namespace, values, option_string=None): raise NotImplementedError(".__call__() not defined")
    def __repr__(self): return type(self).__name__ + "(" + ", ".join([f"{n}={getattr(self, n)!r}" for n in ("option_strings", "dest", "nargs", "const", "default", "type", "choices", "required", "help", "metavar", "deprecated")]) + ")"
class _StoreAction(Action):
    def __init__(self, option_strings, dest, nargs=None, const=None, **kw):
        if nargs == 0: raise ValueError("nargs for store actions must be != 0; if you have nothing to store, actions such as store true or store const may be more appropriate")
        if const is not None and nargs != "?": raise ValueError("nargs must be '?' to supply const")
        super().__init__(option_strings, dest, nargs, const, **kw)
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, values)
class _StoreConstAction(Action):
    def __init__(self, option_strings, dest, const=None, default=None, required=False, help=None, metavar=None, deprecated=False): super().__init__(option_strings, dest, 0, const, default, None, None, required, help, metavar, deprecated)
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, self.const)
class _StoreTrueAction(_StoreConstAction):
    def __init__(self, option_strings, dest, default=False, required=False, help=None, deprecated=False): super().__init__(option_strings, dest, True, default, required, help, None, deprecated)
class _StoreFalseAction(_StoreConstAction):
    def __init__(self, option_strings, dest, default=True, required=False, help=None, deprecated=False): super().__init__(option_strings, dest, False, default, required, help, None, deprecated)
)VX", R"VX(def _items(x): return [] if x is None else list(x) if isinstance(x, (list, tuple)) else x.copy()
class _AppendAction(Action):
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, _items(getattr(ns, self.dest, None)) + [values])
class _AppendConstAction(_StoreConstAction):
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, _items(getattr(ns, self.dest, None)) + [self.const])
class _ExtendAction(_AppendAction):
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, _items(getattr(ns, self.dest, None)) + list(values))
class _CountAction(Action):
    def __init__(self, option_strings, dest, default=None, required=False, help=None, deprecated=False): super().__init__(option_strings, dest, 0, None, default, None, None, required, help, None, deprecated)
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, (getattr(ns, self.dest, None) or 0) + 1)
class _HelpAction(Action):
    def __init__(self, option_strings, dest=SUPPRESS, default=SUPPRESS, help=None, deprecated=False): super().__init__(option_strings, dest, 0, None, default, None, None, False, help, None, deprecated)
    def __call__(self, parser, ns, values, option_string=None):
        parser.print_help()
        parser.exit()
class _VersionAction(Action):
    def __init__(self, option_strings, version=None, dest=SUPPRESS, default=SUPPRESS, help=None, deprecated=False):
        super().__init__(option_strings, dest, 0, None, default, None, None, False, "show program's version number and exit" if help is None else help, None, deprecated)
        self.version = version
    def __call__(self, parser, ns, values, option_string=None):
        f = parser._get_formatter()
        f.add_text(self.version or parser.version)
        parser._print_message(f.format_help(), sys.stdout)
        parser.exit()
class BooleanOptionalAction(Action):
    def __init__(self, option_strings, dest, default=None, required=False, help=None, deprecated=False):
        names = []
        for o in option_strings:
            names.append(o)
            if o.startswith("--"): names.append("--no-" + o[2:])
        super().__init__(names, dest, 0, None, default, None, None, required, help, None, deprecated)
    def __call__(self, parser, ns, values, option_string=None): setattr(ns, self.dest, not option_string.startswith("--no-"))
    def format_usage(self): return " | ".join(self.option_strings)
class _SubParsersAction(Action):
    class _ChoicesPseudoAction(Action):
        def __init__(self, name, aliases, help): super().__init__([], name, metavar=name + (f" ({', '.join(aliases)})" if aliases else ""), help=help)
    def __init__(self, option_strings, prog, parser_class, dest=SUPPRESS, required=False, help=None, metavar=None):
        self._prog_prefix, self._parser_class, self._name_parser_map, self._choices_actions = prog, parser_class, {}, []
        super().__init__(option_strings, dest, PARSER, None, None, None, self._name_parser_map, required, help, metavar)
    def add_parser(self, name, *, deprecated=False, **kw):
        if kw.get("prog") is None: kw["prog"] = f"{self._prog_prefix} {name}"
        aliases = kw.pop("aliases", ())
        if name in self._name_parser_map: raise ValueError(f"conflicting subparser: {name}")
        if "help" in kw: self._choices_actions.append(self._ChoicesPseudoAction(name, aliases, kw.pop("help")))
        p = self._parser_class(**kw)
        for n in (name, *aliases): self._name_parser_map[n] = p
        return p
    def __call__(self, parser, ns, values, option_string=None):
        name, rest = values[0], values[1:]
        if self.dest is not SUPPRESS: setattr(ns, self.dest, name)
        if name not in self._name_parser_map: raise ArgumentError(self, f"unknown parser {name!r} (choices: {', '.join(self._name_parser_map)})")
        sub, extra = self._name_parser_map[name].parse_known_args(rest, None)
        for k, v in vars(sub).items(): setattr(ns, k, v)
        if extra: ns.__dict__.setdefault("_unrecognized_args", []).extend(extra)

_ACTIONS = {None: _StoreAction, "store": _StoreAction, "store_const": _StoreConstAction, "store_true": _StoreTrueAction, "store_false": _StoreFalseAction, "append": _AppendAction, "append_const": _AppendConstAction, "count": _CountAction, "help": _HelpAction, "version": _VersionAction, "parsers": _SubParsersAction, "extend": _ExtendAction}
class _Container:
    def __init__(self, description, prefix_chars, argument_default, conflict_handler): self.description, self.prefix_chars, self.argument_default, self.conflict_handler, self._registry = description, prefix_chars, argument_default, conflict_handler, {}
    def register(self, kind, name, value): self._registry[(kind, name)] = value
    def _lookup(self, kind, name, default=None): return self._registry.get((kind, name), default)
    def set_defaults(self, **kw):
        self._root._defaults.update(kw)
        for a in self._root._actions:
            if a.dest in kw: a.default = kw[a.dest]
    def get_default(self, dest):
        for a in self._root._actions:
            if a.dest == dest and a.default is not None: return a.default
        return self._root._defaults.get(dest)
    def add_argument(self, *names, **kw):
        c = self.prefix_chars
        if not names or len(names) == 1 and names[0][0] not in c:
            if names and "dest" in kw: raise TypeError("dest supplied twice for positional argument, did you mean metavar?")
            dest = names[0] if names else kw.pop("dest")
            if "required" in kw: raise TypeError("'required' is an invalid argument for positionals")
            if kw.get("nargs") not in ("?", "*", REMAINDER, SUPPRESS, 0) or kw.get("nargs") == "*" and "default" not in kw: kw["required"] = kw.get("nargs") != "*"
            names = []
        else:
            for n in names:
                if n[0] not in c: raise ValueError(f"invalid option string {n!r}: must start with a character {c!r}")
            dest = kw.pop("dest", None)
            if dest is None:
                long = [n for n in names if len(n) > 1 and n[1] in c]
                dest = (long or names)[0].lstrip(c)
                if not dest: raise TypeError(f"dest= is required for options like {names[0]!r}")
                dest = dest.replace("-", "_")
        if "default" not in kw: 
            if dest in self._root._defaults: kw["default"] = self._root._defaults[dest]
            elif self.argument_default is not None: kw["default"] = self.argument_default
        kind = kw.pop("action", None)
        cls = self._root._lookup("action", kind) or _ACTIONS.get(kind) if not isinstance(kind, type) else kind
        if cls is None: raise ValueError(f"unknown action {kind!r}")
        if kind in ("store_true", "store_false", "store_const", "count", "append_const", "help", "version") and not names and "required" in kw: del kw["required"]
        a = cls(option_strings=list(names), dest=dest, **kw)
        t = self._root._lookup("type", a.type, a.type)
        if t is not None and not callable(t): raise TypeError(f"{t!r} is not callable")
        if a.nargs not in (None, "?", "*", "+", PARSER, REMAINDER, SUPPRESS) and not isinstance(a.nargs, int): raise ValueError(f"invalid nargs value: {a.nargs!r}")
        if isinstance(a.metavar, tuple) and isinstance(a.nargs, int) and len(a.metavar) != a.nargs: raise ValueError("length of metavar tuple does not match nargs")
        return self._add_action(a)
    def _add_action(self, a):
        p = self._root
        clash = [o for o in a.option_strings if o in p._option_string_actions]
        if clash:
            if p.conflict_handler != "resolve": raise ArgumentError(a, f"conflicting option string{'s' if len(clash) > 1 else ''}: {', '.join(clash)}")
            for o in clash:
                old = p._option_string_actions.pop(o)
                old.option_strings.remove(o)
                if not old.option_strings:
                    p._actions.remove(old)
                    for g in p._action_groups:
                        if old in g._group_actions: g._group_actions.remove(old)
        p._actions.append(a)
        a.container = self
        for o in a.option_strings: p._option_string_actions[o] = a
        self._place(a)
        return a
    def add_argument_group(self, *a, **kw):
        g = _ArgumentGroup(self, *a, **kw)
        self._root._action_groups.append(g)
        return g
    def add_mutually_exclusive_group(self, *, required=False):
        g = _MutuallyExclusiveGroup(self, required)
        self._root._mutually_exclusive_groups.append(g)
        return g
class _ArgumentGroup(_Container):
    def __init__(self, container, title=None, description=None, **kw):
        super().__init__(description, kw.get("prefix_chars", container.prefix_chars), kw.get("argument_default", container.argument_default), kw.get("conflict_handler", container.conflict_handler))
        self._root, self.title, self._group_actions = container._root, title, []
    def _place(self, a): self._group_actions.append(a)
class _MutuallyExclusiveGroup(_ArgumentGroup):
    def __init__(self, container, required=False):
        super().__init__(container)
        self.required, self._container = required, container
    def _place(self, a):
        if a.required: raise ValueError("mutually exclusive arguments must be optional")
        self._group_actions.append(a)
        self._container._place(a)
class ArgumentParser(_Container):
    def __init__(self, prog=None, usage=None, description=None, epilog=None, parents=(), formatter_class=HelpFormatter, prefix_chars="-", fromfile_prefix_chars=None, argument_default=None, conflict_handler="error", add_help=True, allow_abbrev=True, exit_on_error=True, *, suggest_on_error=False, color=False):
        super().__init__(description, prefix_chars, argument_default, conflict_handler)
        self._root = self
        self.prog = prog if prog is not None else (sys.argv[0] if sys.argv else "").replace("\\", "/").split("/")[-1]
        self.usage, self.epilog, self.formatter_class, self.fromfile_prefix_chars, self.add_help, self.allow_abbrev, self.exit_on_error = usage, epilog, formatter_class, fromfile_prefix_chars, add_help, allow_abbrev, exit_on_error
        self._actions, self._option_string_actions, self._action_groups, self._mutually_exclusive_groups, self._defaults, self._subparsers = [], {}, [], [], {}, None
        self._positionals, self._optionals = self.add_argument_group("positional arguments"), self.add_argument_group("options")
        if add_help:
            p = "-" if "-" in prefix_chars else prefix_chars[0]
            self.add_argument(p + "h", p * 2 + "help", action="help", default=SUPPRESS, help="show this help message and exit")
        for x in parents:
            for g in x._action_groups:
                into = self._positionals if g is x._positionals else self._optionals if g is x._optionals else next((h for h in self._action_groups if h.title == g.title), None) or self.add_argument_group(g.title, g.description)
                for a in g._group_actions: into._add_action(a)
            for g in x._mutually_exclusive_groups:
                m = self.add_mutually_exclusive_group(required=g.required)
                m._group_actions += g._group_actions
            self._defaults.update(x._defaults)
    def _place(self, a): (self._optionals if a.option_strings else self._positionals)._group_actions.append(a)
    def add_subparsers(self, **kw):
        if self._subparsers is not None: raise ValueError("cannot have multiple subparser arguments")
        kw.setdefault("parser_class", type(self))
        self._subparsers = self.add_argument_group(kw.pop("title", "subcommands"), kw.pop("description", None)) if "title" in kw or "description" in kw else self._positionals
        if kw.get("prog") is None:
            f = self._get_formatter()
)VX", R"VX(            f.add_usage(self.usage, [a for a in self._actions if not a.option_strings], self._mutually_exclusive_groups, "")
            kw["prog"] = f.format_help().strip()
        cls = kw.pop("action", None) or _SubParsersAction
        a = cls(option_strings=[], **kw)
        self._actions.append(a)
        self._subparsers._group_actions.append(a)
        return a
    def _get_formatter(self): return self.formatter_class(prog=self.prog)
    def format_usage(self):
        f = self._get_formatter()
        f.add_usage(self.usage, self._actions, self._mutually_exclusive_groups)
        return f.format_help()
    def format_help(self):
        f = self._get_formatter()
        f._rows = []
        f.add_usage(self.usage, self._actions, self._mutually_exclusive_groups)
        f.add_text(self.description)
        for g in self._action_groups: f.add_section(g.title, g.description, g._group_actions)
        f._out.append("\n")
        f.add_text(self.epilog)
        f.finish()
        return f.format_help()
    def _print_message(self, text, file=None):
        if text: (file or sys.stderr).write(text)
    def print_usage(self, file=None): self._print_message(self.format_usage(), file or sys.stdout)
    def print_help(self, file=None): self._print_message(self.format_help(), file or sys.stdout)
    def exit(self, status=0, message=None):
        if message: self._print_message(message, sys.stderr)
        sys.exit(status)
    def error(self, message):
        self.print_usage(sys.stderr)
        self.exit(2, f"{self.prog}: error: {message}\n")
    def convert_arg_line_to_args(self, line): return [line]
    def parse_args(self, args=None, namespace=None):
        ns, extra = self.parse_known_args(args, namespace)
        if extra:
            m = "unrecognized arguments: " + " ".join(extra)
            if self.exit_on_error: self.error(m)
            raise ArgumentError(None, m)
        return ns
    def parse_known_args(self, args=None, namespace=None):
        args = list(sys.argv[1:] if args is None else args)
        ns = Namespace() if namespace is None else namespace
        for a in self._actions:
            if a.dest is not SUPPRESS and not hasattr(ns, a.dest) and a.default is not SUPPRESS: setattr(ns, a.dest, a.default)
        for k, v in self._defaults.items():
            if not hasattr(ns, k): setattr(ns, k, v)
        if not self.exit_on_error: ns, extra = self._parse(args, ns)
        else:
            try: ns, extra = self._parse(args, ns)
            except ArgumentError as e: self.error(str(e))
        if "_unrecognized_args" in ns.__dict__: extra += ns.__dict__.pop("_unrecognized_args")
        return ns, extra
    parse_intermixed_args, parse_known_intermixed_args = parse_args, parse_known_args
    def _expand(self, args):
        out = []
        for a in args:
            if not a or a[0] not in (self.fromfile_prefix_chars or ""): out.append(a)
            else:
                try:
                    with open(a[1:]) as f: out += self._expand([x for l in f.read().splitlines() for x in self.convert_arg_line_to_args(l)])
                except OSError as e: raise ArgumentError(None, str(e))
        return out
    def _option(self, s):
        """None: a positional argument; otherwise (action or None, option text, attached value)."""
        c = self.prefix_chars
        if not s or s[0] not in c: return None
        if s in self._option_string_actions: return self._option_string_actions[s], s, None
        if len(s) == 1: return None
        name, eq, value = s.partition("=")
        if eq and name in self._option_string_actions: return self._option_string_actions[name], name, value
        found = []
        if s[1] in c:
            if self.allow_abbrev: found = [(self._option_string_actions[o], o, value if eq else None) for o in self._option_string_actions if o.startswith(name)]
        else:
            for o, a in self._option_string_actions.items():
                if o == s[:2]: found.append((a, o, s[2:]))
                elif self.allow_abbrev and o.startswith(name) and len(o) > 2 and o[1] not in c: found.append((a, o, value if eq else None))
        if len(found) > 1 and len({id(f[0]) for f in found}) > 1:
            exact = [f for f in found if f[1] == s[:2]]
            if s[1] not in c and exact: return exact[0]
            raise ArgumentError(None, f"ambiguous option: {s} could match {', '.join([f[1] for f in found])}")
        if found: return found[0]
        if _re.match(r"-(?:\d+(?:_\d+)*(?:\.\d+(?:_\d+)*)?|\.\d+(?:_\d+)*)$", s) and not any([_re.match(r"-\d|-\.\d", o) for o in self._option_string_actions]): return None
        if " " in s: return None
        return None, s, None
    @staticmethod
    def _count(a, avail):
        """Largest number of values that fit, or -1."""
        n = a.nargs
        if n is None: return 1 if avail >= 1 else -1
        if n == "?": return min(1, avail)
        if n in ("*", REMAINDER): return avail
        if n in ("+", PARSER): return avail if avail >= 1 else -1
        if n == SUPPRESS: return 0
        return n if avail >= n else -1
    @staticmethod
    def _least(a): return {None: 1, "?": 0, "*": 0, REMAINDER: 0, "+": 1, PARSER: 1, SUPPRESS: 0}.get(a.nargs, a.nargs)
    def _parse(self, args, ns):
        if self.fromfile_prefix_chars: args = self._expand(args)
        kinds, dash = [], False
        for s in args:
            kinds.append(None if dash else "--" if s == "--" else self._option(s))
            if s == "--": dash = True
        extra, seen, given = [], set(), set()
        pos = [a for a in self._actions if not a.option_strings]
        def take(a, values, name=None):
            seen.add(id(a))
            v = self._get_values(a, values)
            if v is not a.default or a.option_strings:
                given.add(id(a))
                for g in self._mutually_exclusive_groups:
                    if a in g._group_actions:
                        for b in g._group_actions:
                            if b is not a and id(b) in given: raise ArgumentError(a, f"not allowed with argument {ArgumentError(b, '').argument_name}")
            if v is not SUPPRESS: a(self, ns, v, name)
        def positionals(i, final=False):
            """Gives the values from i to the next option to as many positional arguments as fit."""
            j = i
            while j < len(args) and (kinds[j] is None or kinds[j] == "--"): j += 1
            rest = pos[:]
            if rest and any([a.nargs in (REMAINDER, PARSER) for a in rest]): pass
            avail = [k for k in range(i, j) if kinds[k] != "--"]
            n, use = len(avail), []
            for k in range(len(rest), 0, -1):                 # the longest run of arguments whose minimum fits
                if sum([self._least(a) for a in rest[:k]]) <= n:
                    use = rest[:k]
                    break
            at = 0
            if not final and use and n == 0 and j < len(args): return i          # optional positionals wait for values that may come later
            for k, a in enumerate(use):
                later = sum([self._least(b) for b in use[k + 1:]])
                if a.nargs in (REMAINDER, PARSER):
                    first = avail[at] if at < n else j
                    vals = args[first:]
                    if a.nargs == PARSER and "--" in vals[:1]: vals = vals[1:]
                    pos.remove(a)
                    take(a, vals)
                    return len(args)
                c = self._count(a, n - at - later)
                if c == 0 and not final and j < len(args): break
                take(a, [args[x] for x in avail[at:at + c]])
                pos.remove(a)
                at += c
            if at < n:
                extra.extend([args[x] for x in avail[at:]])
            return j
        i = 0
        while i < len(args):
            k = kinds[i]
            if k is None or k == "--":
                i = positionals(i)
                continue
            a, name, value = k
            if a is None:
                extra.append(args[i])
                i += 1
                continue
            i += 1
            while value is not None and a.nargs == 0 and name[1:2] not in self.prefix_chars and value:      # -abc = -a -b -c
                take(a, [], name)
                nxt = name[0] + value[0]
                if nxt not in self._option_string_actions: raise ArgumentError(a, f"ignored explicit argument {value!r}")
                a, name, value = self._option_string_actions[nxt], nxt, value[1:] or None
                if value and value[0] == "=": value = value[1:]
            if value is not None:
                if self._count(a, 1) != 1: raise ArgumentError(a, f"ignored explicit argument {value!r}")
                take(a, [value], name)
                continue
            j = i
            while j < len(args) and kinds[j] is None: j += 1
            if a.nargs == REMAINDER: j = len(args)
            c = self._count(a, j - i)
            if c < 0:
                need = {None: "expected one argument", "?": "expected at most one argument", "+": "expected at least one argument"}.get(a.nargs) or f"expected {a.nargs} argument{'s' if a.nargs != 1 else ''}"
                raise ArgumentError(a, need)
            take(a, args[i:i + c], name)
            i += c
        positionals(len(args), True)
        missing = []
        for a in self._actions:
            if id(a) in seen: continue
            if a.required: missing.append(ArgumentError(a, "").argument_name)
            elif isinstance(a.default, str) and a.dest is not SUPPRESS and hasattr(ns, a.dest) and a.default is getattr(ns, a.dest): setattr(ns, a.dest, self._get_value(a, a.default))
        if missing: raise ArgumentError(None, "the following arguments are required: " + ", ".join(missing))
        for g in self._mutually_exclusive_groups:
            if g.required and not any([id(a) in given for a in g._group_actions]): raise ArgumentError(None, "one of the arguments " + " ".join([ArgumentError(a, "").argument_name for a in g._group_actions if a.help is not SUPPRESS]) + " is required")
        return ns, extra
    def _get_values(self, a, vals):
        n = a.nargs
        if not vals and n == "?":
            v = a.const if a.option_strings else a.default
            if isinstance(v, str) and v is not SUPPRESS: v = self._get_value(a, v)
        elif not vals and n == "*" and not a.option_strings: v = a.default if a.default is not None else []
        elif len(vals) == 1 and n in (None, "?"):
            v = self._get_value(a, vals[0])
            self._check_value(a, v)
        elif n == REMAINDER: v = [self._get_value(a, x) for x in vals]
        elif n == PARSER:
            v = [self._get_value(a, x) for x in vals]
            self._check_value(a, v[0])
        elif n == SUPPRESS: v = SUPPRESS
        else:
            v = [self._get_value(a, x) for x in vals]
            for x in v: self._check_value(a, x)
        return v
    def _get_value(self, a, s):
        f = self._lookup("type", a.type, a.type) or (lambda x: x)
        try: return f(s)
        except ArgumentTypeError as e: raise ArgumentError(a, str(e))
        except (TypeError, ValueError): raise ArgumentError(a, f"invalid {getattr(a.type, '__name__', repr(a.type))} value: {s!r}")
    def _check_value(self, a, v):
        if a.choices is not None and v not in (iter(a.choices) if isinstance(a.choices, str) else a.choices): raise ArgumentError(a, f"invalid choice: {v!r} (choose from {', '.join([repr(x) if _QUOTE else str(x) for x in a.choices])})")
_QUOTE = False
)VX", nullptr};
const char* const M11[] = {R"VX(import struct as _s
typecodes = "bBuwhHiIlLqQfd"
class array:
    """Numbers of one type: array("i", [1, 2])."""
    def __init__(self, typecode, initializer=()):
        if typecode not in typecodes or len(typecode) != 1: raise ValueError("bad typecode (must be b, B, u, w, h, H, i, I, l, L, q, Q, f or d)")
        self.typecode, self._v = typecode, []
        self.itemsize = 4 if typecode in "uw" else _s.calcsize(typecode)
        if isinstance(initializer, (bytes, bytearray)): self.frombytes(initializer)
        else: self.extend(initializer)
    def _check(self, x):
        t = self.typecode
        if t in "uw":
            if not isinstance(x, str) or len(x) != 1: raise TypeError("array item must be a unicode character")
            return x
        if t in "fd":
            if not isinstance(x, (int, float)): raise TypeError("must be real number, not " + type(x).__name__)
            return _s.unpack("f", _s.pack("f", x))[0] if t == "f" else float(x)
        if not isinstance(x, int): raise TypeError(f"'{type(x).__name__}' object cannot be interpreted as an integer")
        bits = self.itemsize * 8
        lo, hi = (0, 2 ** bits - 1) if t.isupper() else (-2 ** (bits - 1), 2 ** (bits - 1) - 1)
        if not lo <= x <= hi: raise OverflowError(("unsigned " if t.isupper() else "signed ") + {"b": "char", "B": "byte", "h": "short", "H": "short"}.get(t, "integer") + (" is less than minimum" if x < lo else " is greater than maximum"))
        return int(x)
    def append(self, x): self._v.append(self._check(x))
    def extend(self, it):
        if isinstance(it, array):
            if it.typecode != self.typecode: raise TypeError("can only extend with array of same kind")
            self._v += it._v
        else: self._v += [self._check(x) for x in it]
    fromlist = extend
    def insert(self, i, x): self._v.insert(i, self._check(x))
    def pop(self, i=-1): return self._v.pop(i)
    def remove(self, x): self._v.remove(x)
    def index(self, x, *a): return self._v.index(x, *a)
    def count(self, x): return self._v.count(x)
    def reverse(self): self._v.reverse()
    def clear(self): self._v.clear()
    def tolist(self): return self._v[:]
    def tounicode(self): return "".join(self._v)
    def fromunicode(self, s): self.extend(s)
    def tobytes(self): return "".join(self._v).encode("utf-32-le") if self.typecode in "uw" else _s.pack(f"={len(self._v)}{self._code()}", *self._v)
    def _code(self): return {"l": "q", "L": "Q"}.get(self.typecode, self.typecode) if self.itemsize == 8 else self.typecode
    def frombytes(self, b):
        b = bytes(b)
        if len(b) % self.itemsize: raise ValueError("bytes length not a multiple of item size")
        self._v += list(b.decode("utf-32-le")) if self.typecode in "uw" else _s.unpack(f"={len(b) // self.itemsize}{self._code()}", b)
    def tofile(self, f): f.write(self.tobytes())
    def fromfile(self, f, n):
        b = f.read(n * self.itemsize)
        self.frombytes(b)
        if len(b) < n * self.itemsize: raise EOFError("read() didn't return enough bytes")
    def byteswap(self):
        n, b = self.itemsize, self.tobytes()
        self._v = []
        self.frombytes(b"".join([b[i:i + n][::-1] for i in range(0, len(b), n)]))
    def buffer_info(self): return (0, len(self._v))
    def _new(self, v):
        a = type(self)(self.typecode)
        a._v = v
        return a
    def __copy__(self): return self._new(self._v[:])
    def __deepcopy__(self, memo): return self._new(self._v[:])
    def __bytes__(self): return self.tobytes()
    def __len__(self): return len(self._v)
    def __iter__(self): return iter(self._v)
    def __contains__(self, x): return x in self._v
    def __getitem__(self, i): return self._new(self._v[i]) if isinstance(i, slice) else self._v[i]
    def __setitem__(self, i, x):
        if isinstance(i, slice):
            if not isinstance(x, array): raise TypeError(f"can only assign array (not \"{type(x).__name__}\") to array slice")
            self._v[i] = x._v
        else: self._v[i] = self._check(x)
    def __delitem__(self, i): del self._v[i]
    def __add__(self, o): return self._new(self._v + o._v) if isinstance(o, array) and o.typecode == self.typecode else NotImplemented
    def __iadd__(self, o):
        self.extend(o)
        return self
    def __mul__(self, n): return self._new(self._v * n)
    __rmul__ = __mul__
    def __eq__(self, o): return self._v == o._v if isinstance(o, array) else NotImplemented
    def __lt__(self, o): return self._v < o._v
    def __le__(self, o): return self._v <= o._v
    __hash__ = None
    def __repr__(self): return f"array({self.typecode!r})" if not self._v else f"array({self.typecode!r}, {self.tounicode() if self.typecode in 'uw' else self._v!r})"
ArrayType = array
)VX", nullptr};
const char* const M12[] = {R"VX(class CancelledError(BaseException): pass
TimeoutError = TimeoutError
class InvalidStateError(Exception): pass
class QueueEmpty(Exception): pass
class QueueFull(Exception): pass
class QueueShutDown(Exception): pass
class BrokenBarrierError(RuntimeError): pass
class SendfileNotAvailableError(RuntimeError): pass
class IncompleteReadError(EOFError):
    def __init__(self, partial, expected):
        super().__init__(f"{len(partial)} bytes read on a total of {'undefined' if expected is None else repr(expected)} expected bytes")
        self.partial, self.expected = partial, expected
class LimitOverrunError(Exception):
    def __init__(self, message, consumed):
        super().__init__(message)
        self.consumed = consumed
)VX", nullptr};
const char* const M13[] = {R"VX(# Event loop, tasks and streams, written in VX. One loop runs coroutines in one thread; sockets are watched with poll.
import heapq, contextvars as _cv
from collections import deque
import asyncio.exceptions as exceptions
from asyncio.exceptions import CancelledError, InvalidStateError, TimeoutError, QueueEmpty, QueueFull, QueueShutDown, IncompleteReadError, LimitOverrunError, BrokenBarrierError
FIRST_COMPLETED, FIRST_EXCEPTION, ALL_COMPLETED = "FIRST_COMPLETED", "FIRST_EXCEPTION", "ALL_COMPLETED"
_PENDING, _CANCELLED, _FINISHED = "PENDING", "CANCELLED", "FINISHED"
_loop = None                # the running loop

def _clock():
    import time
    return getattr(time, "monotonic", time.time)()

class Handle:
    def __init__(self, fn, args, loop, context=None):
        self._fn, self._args, self._cancelled, self._ctx = fn, args, False, context or _cv.copy_context()
    def cancel(self): self._cancelled, self._fn, self._args = True, None, ()
    def cancelled(self): return self._cancelled
    def _run(self):
        try: self._ctx.run(self._fn, *self._args)
        except (SystemExit, KeyboardInterrupt): raise
        except BaseException as e:
            get_event_loop().call_exception_handler({"message": f"Exception in callback {self._fn}", "exception": e})
class TimerHandle(Handle):
    def __init__(self, when, n, fn, args, loop, context=None):
        super().__init__(fn, args, loop, context)
        self._when, self._n = when, n
    def when(self): return self._when
    def __lt__(self, o): return (self._when, self._n) < (o._when, o._n)

class Future:
    _asyncio_future_blocking = False
    def __init__(self, *, loop=None):
        self._loop = loop or get_event_loop()
        self._state, self._result, self._exception, self._callbacks, self._cancel_message, self._logged = _PENDING, None, None, [], None, True
    def __class_getitem__(cls, i): return cls
    def get_loop(self): return self._loop
    def done(self): return self._state != _PENDING
    def cancelled(self): return self._state == _CANCELLED
    def result(self):
        if self._state == _CANCELLED: raise self._cancelled_error()
        if self._state != _FINISHED: raise InvalidStateError("Result is not ready.")
        self._logged = True
        if self._exception is not None: raise self._exception
        return self._result
    def exception(self):
        if self._state == _CANCELLED: raise self._cancelled_error()
        if self._state != _FINISHED: raise InvalidStateError("Exception is not set.")
        self._logged = True
        return self._exception
    def _cancelled_error(self): return CancelledError() if self._cancel_message is None else CancelledError(self._cancel_message)
    def cancel(self, msg=None):
        if self._state != _PENDING: return False
        self._state, self._cancel_message = _CANCELLED, msg
        self._schedule()
        return True
    def set_result(self, r):
        if self._state != _PENDING: raise InvalidStateError(f"{self._state}: {self!r}")
        self._result, self._state = r, _FINISHED
        self._schedule()
    def set_exception(self, e):
        if self._state != _PENDING: raise InvalidStateError(f"{self._state}: {self!r}")
        if isinstance(e, type): e = e()
        if isinstance(e, StopIteration): e = RuntimeError("StopIteration interacts badly with generators and cannot be raised into a Future")
        self._exception, self._state, self._logged = e, _FINISHED, False
        self._schedule()
        self._loop._check_later(self)
    def _schedule(self):
        cbs, self._callbacks = self._callbacks, []
        for fn, ctx in cbs: self._loop.call_soon(fn, self, context=ctx)
    def add_done_callback(self, fn, *, context=None):
        if self._state != _PENDING: self._loop.call_soon(fn, self, context=context)
        else: self._callbacks.append((fn, context or _cv.copy_context()))
    def remove_done_callback(self, fn):
        n = len(self._callbacks)
        self._callbacks = [c for c in self._callbacks if c[0] != fn]
        return n - len(self._callbacks)
    def __await__(self):
        if self._state == _PENDING:
            yield self
            if self._state == _PENDING: raise RuntimeError("await wasn't used with future")
        return self.result()
    __iter__ = __await__
    def __repr__(self): return f"<{type(self).__name__} {self._state.lower()}" + (f" result={self._result!r}" if self._state == _FINISHED and self._exception is None else f" exception={self._exception!r}" if self._exception else "") + ">"

_tasks = {}
_task_names = [0]
class Task(Future):
    def __init__(self, coro, *, loop=None, name=None, context=None, eager_start=False):
        if not iscoroutine(coro): raise TypeError(f"a coroutine was expected, got {coro!r}")
        super().__init__(loop=loop)
        _task_names[0] += 1
        self._name = f"Task-{_task_names[0]}" if name is None else str(name)
        self._coro, self._waiter, self._must_cancel, self._ncancel, self._ctx = coro, None, False, 0, context or _cv.copy_context()
        _tasks[self] = True
        self._loop.call_soon(self._step, context=self._ctx)
    __hash__ = object.__hash__
    def get_name(self): return self._name
    def set_name(self, n): self._name = str(n)
    def get_coro(self): return self._coro
    def get_context(self): return self._ctx
    def set_result(self, r): raise RuntimeError("Task does not support set_result operation")
    def set_exception(self, e): raise RuntimeError("Task does not support set_exception operation")
    def cancelling(self): return self._ncancel
    def uncancel(self):
        if self._ncancel: self._ncancel -= 1
        return self._ncancel
    def cancel(self, msg=None):
        if self.done(): return False
        self._ncancel += 1
        if self._waiter is not None and self._waiter.cancel(msg): return True
        self._must_cancel, self._cancel_message = True, msg
        return True
    def _step(self, exc=None):
        if self.done(): return
        if self._must_cancel:
            if not isinstance(exc, CancelledError): exc = self._cancelled_error()
            self._must_cancel = False
        self._waiter = None
        prev, self._loop._current = self._loop._current, self
        try:
            r = self._coro.send(None) if exc is None else self._coro.throw(exc)
        except StopIteration as e:
            if self._must_cancel:
                self._must_cancel = False
                super().cancel(self._cancel_message)
            else: super().set_result(e.value)
        except CancelledError as e:
            self._cancel_message = e.args[0] if e.args else None
            super().cancel(self._cancel_message)
        except (KeyboardInterrupt, SystemExit) as e:
            super().set_exception(e)
            raise
        except BaseException as e:
            super().set_exception(e)
        else:
            if isinstance(r, Future):
                if r is self: self._loop.call_soon(self._step, RuntimeError(f"Task cannot await on itself: {self!r}"), context=self._ctx)
                else:
                    r.add_done_callback(self._wakeup, context=self._ctx)
                    self._waiter = r
                    if self._must_cancel and r.cancel(self._cancel_message): self._must_cancel = False
            elif r is None: self._loop.call_soon(self._step, context=self._ctx)
            else: self._loop.call_soon(self._step, RuntimeError(f"Task got bad yield: {r!r}"), context=self._ctx)
        finally:
            self._loop._current = prev
            if self.done(): _tasks.pop(self, None)
    def _wakeup(self, fut):
        if fut._exception is not None: fut._logged = True
        self._step(None if fut._state == _FINISHED and fut._exception is None else fut._exception or fut._cancelled_error())
    def print_stack(self, **kw): pass
    def get_stack(self, **kw): return []
    def __repr__(self): return f"<Task {self._state.lower()} name={self._name!r}>"

class AbstractEventLoop: pass
class BaseEventLoop(AbstractEventLoop):
    def __init__(self):
        self._ready, self._timers, self._n, self._stopping, self._closed, self._running, self._current = deque(), [], 0, False, False, False, None
        self._readers, self._writers, self._handler, self._debug, self._jobs, self._unretrieved, self._agens = {}, {}, None, False, 0, [], []
        self._executor = None
    def time(self): return _clock()
    def call_soon(self, fn, *args, context=None):
        if self._closed: raise RuntimeError("Event loop is closed")
        h = Handle(fn, args, self, context)
        self._ready.append(h)
        return h
    call_soon_threadsafe = call_soon
    def call_at(self, when, fn, *args, context=None):
        self._n += 1
        h = TimerHandle(when, self._n, fn, args, self, context)
        heapq.heappush(self._timers, h)
        return h
    def call_later(self, delay, fn, *args, context=None): return self.call_at(self.time() + delay, fn, *args, context=context)
    def create_future(self): return Future(loop=self)
    def create_task(self, coro, *, name=None, context=None, **kw): return Task(coro, loop=self, name=name, context=context)
    def is_running(self): return self._running
    def is_closed(self): return self._closed
    def stop(self): self._stopping = True
    def get_debug(self): return self._debug
    def set_debug(self, on): self._debug = on
    def set_exception_handler(self, h): self._handler = h
    def get_exception_handler(self): return self._handler
    def call_exception_handler(self, ctx):
        if self._handler is not None: self._handler(self, ctx)
        else: self.default_exception_handler(ctx)
    def default_exception_handler(self, ctx):
        import sys, traceback
        print(ctx.get("message"), file=sys.stderr)
        if ctx.get("exception") is not None: traceback.print_exception(ctx["exception"])
    def _check_later(self, fut): self._unretrieved.append(fut)
    def _report(self, final=False):
        if not self._unretrieved: return
        rest = []
        for f in self._unretrieved:
            if f._logged: continue
            if final: self.call_exception_handler({"message": f"{type(f).__name__} exception was never retrieved", "exception": f._exception, "future": f})
            else: rest.append(f)
        self._unretrieved = rest
    def _once(self):
        timers = self._timers
        while timers and timers[0]._cancelled: heapq.heappop(timers)
        if self._ready or self._stopping: wait = 0
        elif timers: wait = max(0, timers[0]._when - self.time())
        elif self._readers or self._writers or self._jobs: wait = None
        else: raise RuntimeError("deadlock: every task waits and nothing can wake them")
        if self._jobs: wait = 0.005 if wait is None else min(wait, 0.005)           # threads report without waking the loop
        if self._readers or self._writers:
            import _socket
            want = {}
            for fd in self._readers: want[fd] = 1
            for fd in self._writers: want[fd] = want.get(fd, 0) | 2
            for fd, ev in _socket.poll(list(want.items()), wait):
                if ev & 1 and fd in self._readers: self._ready.append(self._readers[fd])
                if ev & 2 and fd in self._writers: self._ready.append(self._writers[fd])
        elif wait:
            import time
            if hasattr(time, "sleep"): time.sleep(wait)
        now = self.time() + 1e-9
        while timers and timers[0]._when <= now:
            h = heapq.heappop(timers)
            if not h._cancelled: self._ready.append(h)
        for _ in range(len(self._ready)):
            h = self._ready.popleft()
            if not h._cancelled: h._run()
        if len(self._unretrieved) > 100: self._report()
    def run_forever(self):
        global _loop
        if self._closed: raise RuntimeError("Event loop is closed")
        if _loop is not None: raise RuntimeError("Cannot run the event loop while another loop is running")
)VX", R"VX(        _loop, self._running = self, True
        try:
            while True:
                self._once()
                if self._stopping: break
        finally: _loop, self._running, self._stopping = None, False, False
    def run_until_complete(self, fut):
        global _loop
        if self._closed: raise RuntimeError("Event loop is closed")
        if _loop is not None: raise RuntimeError("This event loop is already running")
        fut = fut if isinstance(fut, Future) else self.create_task(_wrap(fut))
        saved, _loop, self._running = _loop, self, True
        try:
            while not fut.done():
                self._once()
                if self._stopping and not fut.done(): raise RuntimeError("Event loop stopped before Future completed.")
        finally: _loop, self._running, self._stopping = saved, False, False
        return fut.result()
    async def shutdown_asyncgens(self): pass
    async def shutdown_default_executor(self, timeout=None):
        if self._executor is not None: self._executor.shutdown(wait=True)
    def close(self):
        if self._running: raise RuntimeError("Cannot close a running event loop")
        if not self._closed:
            self._report(True)
            self._closed = True
            self._ready.clear()
            self._timers.clear()
    def run_in_executor(self, executor, fn, *args):
        if executor is None:
            if self._executor is None:
                from concurrent.futures import ThreadPoolExecutor
                self._executor = ThreadPoolExecutor()
            executor = self._executor
        return wrap_future(executor.submit(fn, *args), loop=self)
    def set_default_executor(self, e): self._executor = e
    def add_signal_handler(self, *a): raise NotImplementedError("signal handlers are not supported")
    # ---- sockets
    def add_reader(self, fd, fn, *args): self._readers[_fd(fd)] = Handle(fn, args, self)
    def remove_reader(self, fd): return self._readers.pop(_fd(fd), None) is not None
    def add_writer(self, fd, fn, *args): self._writers[_fd(fd)] = Handle(fn, args, self)
    def remove_writer(self, fd): return self._writers.pop(_fd(fd), None) is not None
    async def _ready_for(self, sock, write):
        fut, fd = self.create_future(), _fd(sock)
        (self.add_writer if write else self.add_reader)(fd, lambda: fut.done() or fut.set_result(None))
        try: await fut
        finally: (self.remove_writer if write else self.remove_reader)(fd)
    async def _retry(self, sock, write, fn, *args):
        while True:
            try: return fn(*args)
            except BlockingIOError: await self._ready_for(sock, write)
    async def sock_recv(self, sock, n): return await self._retry(sock, False, sock.recv, n)
    async def sock_accept(self, sock): return await self._retry(sock, False, sock.accept)
    async def sock_sendall(self, sock, data):
        data = bytes(data)
        while data:
            n = await self._retry(sock, True, sock.send, data)
            data = data[n:]
    async def sock_connect(self, sock, address):
        try: sock.connect(address)
        except OSError as e:
            import errno
            if e.errno not in (errno.EINPROGRESS, errno.EAGAIN): raise
            await self._ready_for(sock, True)
            sock.getpeername()
    async def getaddrinfo(self, host, port, **kw):
        import socket
        return socket.getaddrinfo(host, port, **kw)
SelectorEventLoop = ProactorEventLoop = EventLoop = BaseEventLoop
def _fd(x): return x if isinstance(x, int) else x.fileno()

class DefaultEventLoopPolicy:
    def get_event_loop(self): return get_event_loop()
    def new_event_loop(self): return new_event_loop()
    def set_event_loop(self, l): set_event_loop(l)
WindowsSelectorEventLoopPolicy = WindowsProactorEventLoopPolicy = AbstractEventLoopPolicy = DefaultEventLoopPolicy
def get_event_loop_policy(): return DefaultEventLoopPolicy()
def set_event_loop_policy(p): pass
_set_loop = None
def get_running_loop():
    if _loop is None: raise RuntimeError("no running event loop")
    return _loop
def _get_running_loop(): return _loop
def get_event_loop():
    global _set_loop
    if _loop is not None: return _loop
    if _set_loop is None or _set_loop._closed: _set_loop = BaseEventLoop()
    return _set_loop
def set_event_loop(l):
    global _set_loop
    _set_loop = l
def new_event_loop(): return BaseEventLoop()

def iscoroutine(x): return type(x).__name__ == "coroutine"
def iscoroutinefunction(f): return bool(getattr(getattr(f, "__code__", None), "co_flags", 0) & 128) or getattr(f, "_is_coroutine_marker", False)
def isfuture(x): return isinstance(x, Future)
async def _await(x): return await x
def _wrap(x):
    if iscoroutine(x): return x
    if hasattr(type(x), "__await__"): return _await(x)
    raise TypeError(f"An asyncio.Future, a coroutine or an awaitable is required, got {type(x).__name__}")
def ensure_future(x, *, loop=None): return x if isinstance(x, Future) else (loop or get_event_loop()).create_task(_wrap(x))
def create_task(coro, *, name=None, context=None): return get_running_loop().create_task(coro, name=name, context=context)
def current_task(loop=None): return (loop or get_running_loop())._current
def all_tasks(loop=None):
    loop = loop or get_running_loop()
    return {t for t in _tasks if t._loop is loop and not t.done()}

class Runner:
    def __init__(self, *, debug=None, loop_factory=None): self._debug, self._factory, self._l = debug, loop_factory, None
    def __enter__(self):
        self.get_loop()
        return self
    def __exit__(self, *a): self.close()
    def get_loop(self):
        if self._l is None: self._l = (self._factory or new_event_loop)()
        return self._l
    def run(self, coro, *, context=None):
        if not iscoroutine(coro) and not hasattr(type(coro), "__await__"): raise ValueError(f"a coroutine was expected, got {coro!r}")
        if _loop is not None: raise RuntimeError("Runner.run() cannot be called from a running event loop")
        l = self.get_loop()
        t = l.create_task(_wrap(coro), context=context)
        try: return l.run_until_complete(t)
        except (KeyboardInterrupt, SystemExit): raise
    def close(self):
        l = self._l
        if l is None or l._closed: return
        try:
            left = all_tasks(l)
            for t in left: t.cancel()
            if left: l.run_until_complete(gather(*left, return_exceptions=True, _loop_=l))
            l.run_until_complete(l.shutdown_default_executor())
        finally: l.close()
def run(main, *, debug=None, loop_factory=None):
    if _loop is not None: raise RuntimeError("asyncio.run() cannot be called from a running event loop")
    with Runner(debug=debug, loop_factory=loop_factory) as r: return r.run(main)

async def sleep(delay, result=None):
    if delay <= 0:
        await _Yield()
        return result
    loop = get_running_loop()
    fut = loop.create_future()
    h = loop.call_later(delay, lambda: fut.done() or fut.set_result(result))
    try: return await fut
    finally: h.cancel()
class _Yield:
    def __await__(self): yield

def gather(*aws, return_exceptions=False, _loop_=None):
    loop = _loop_ or get_event_loop()
    seen, futs = {}, []
    for a in aws:
        k = id(a)
        if k not in seen: seen[k] = ensure_future(a, loop=loop)
        futs.append(seen[k])
    outer = _Gather(futs, loop=loop)
    if not futs:
        outer.set_result([])
        return outer
    left = [len(seen)]
    def done(f):
        left[0] -= 1
        if outer.done():
            if not f.cancelled(): f.exception()
            return
        if not return_exceptions:
            if f.cancelled(): return outer.set_exception(f._cancelled_error())
            if f.exception() is not None: return outer.set_exception(f.exception())
        if left[0] == 0:
            r = [x._cancelled_error() if x.cancelled() else x.exception() or x._result for x in futs]
            if outer._asked: outer.set_exception(CancelledError())
            else: outer.set_result(r)
    for f in seen.values(): f.add_done_callback(done)
    return outer
class _Gather(Future):
    def __init__(self, children, *, loop=None):
        super().__init__(loop=loop)
        self._children, self._asked = children, False
    def cancel(self, msg=None):
        if self.done(): return False
        r = False
        for c in self._children: r = c.cancel(msg) or r
        self._asked = self._asked or r
        return r
    def set_exception(self, e):
        super().set_exception(e)
        if isinstance(e, CancelledError): self._logged = True

async def wait(fs, *, timeout=None, return_when=ALL_COMPLETED):
    fs = set(fs)
    if not fs: raise ValueError("Set of Tasks/Futures is empty.")
    if any(iscoroutine(f) for f in fs): raise TypeError("Passing coroutines is forbidden, use tasks explicitly.")
    loop = get_running_loop()
    waiter = loop.create_future()
    def check(f=None):
        if waiter.done(): return
        n = sum([1 for x in fs if not x.done()])
        if n == 0 or return_when == FIRST_COMPLETED and n < len(fs) or return_when == FIRST_EXCEPTION and any(x.done() and not x.cancelled() and x._exception is not None for x in fs): waiter.set_result(None)
    h = loop.call_later(timeout, lambda: waiter.done() or waiter.set_result(None)) if timeout is not None else None
    for f in fs: f.add_done_callback(check)
    check()
    try: await waiter
    finally:
        if h: h.cancel()
        for f in fs: f.remove_done_callback(check)
    return {f for f in fs if f.done()}, {f for f in fs if not f.done()}

class Timeout:
    def __init__(self, when): self._when, self._h, self._expired, self._task = when, None, False, None
    def when(self): return self._when
    def expired(self): return self._expired
    def reschedule(self, when):
        self._when = when
        if self._h: self._h.cancel()
        self._h = None if when is None else get_running_loop().call_at(when, self._fire)
    def _fire(self):
        self._expired = True
        self._task.cancel()
    async def __aenter__(self):
        self._task = current_task()
        if self._task is None: raise RuntimeError("Timeout should be used inside a task")
        self._base = self._task.cancelling()
        self.reschedule(self._when)
        return self
    async def __aexit__(self, t, v, tb):
        if self._h: self._h.cancel()
        if self._expired and self._task.uncancel() <= self._base and t is not None and issubclass(t, CancelledError): raise TimeoutError from v
        return False
def timeout(delay): return Timeout(None if delay is None else get_running_loop().time() + delay)
def timeout_at(when): return Timeout(when)
async def wait_for(aw, timeout):
    if timeout is None: return await aw
    if timeout <= 0:
        f = ensure_future(aw)
        if f.done(): return f.result()
        f.cancel()
        try: await f
        except CancelledError: raise TimeoutError from None
        return f.result()
    async with globals()["timeout"](timeout): return await aw
def shield(aw):
    inner = ensure_future(aw)
    if inner.done(): return inner
    outer = inner._loop.create_future()
    def done(f):
        if outer.cancelled():
            if not f.cancelled(): f.exception()
        elif f.cancelled(): outer.cancel()
        elif f.exception() is not None: outer.set_exception(f.exception())
        else: outer.set_result(f._result)
    inner.add_done_callback(done)
    return outer
class _AsCompleted:
    def __init__(self, fs, timeout):
        self._todo = {ensure_future(f) for f in fs}
        self._n, self._q = len(self._todo), Queue()
        for f in self._todo: f.add_done_callback(self._q.put_nowait)
        self._end = None if timeout is None else get_event_loop().time() + timeout
    async def _one(self):
        f = await wait_for(self._q.get(), None if self._end is None else self._end - get_running_loop().time())
        return f.result()
    def __iter__(self):
)VX", R"VX(        for _ in range(self._n): yield self._one()
    async def __aiter__(self):
        for _ in range(self._n): yield await wait_for(self._q.get(), None if self._end is None else self._end - get_running_loop().time())
def as_completed(fs, *, timeout=None): return _AsCompleted(fs, timeout)
def run_coroutine_threadsafe(coro, loop):
    from concurrent.futures import Future as CF
    out = CF()
    def start():
        def done(t):
            if t.cancelled(): out.cancel()
            elif t.exception() is not None: out.set_exception(t.exception())
            else: out.set_result(t._result)
        ensure_future(coro, loop=loop).add_done_callback(done)
    loop.call_soon_threadsafe(start)
    return out
def wrap_future(f, *, loop=None):
    if isinstance(f, Future): return f
    loop = loop or get_event_loop()
    out = loop.create_future()
    loop._jobs += 1
    def finish():
        loop._jobs -= 1
        if out.done(): return
        if f.cancelled(): out.cancel()
        elif f.exception() is not None: out.set_exception(f.exception())
        else: out.set_result(f.result())
    f.add_done_callback(lambda _: loop.call_soon_threadsafe(finish))
    return out
async def to_thread(fn, /, *a, **kw):
    ctx = _cv.copy_context()
    return await get_running_loop().run_in_executor(None, lambda: ctx.run(fn, *a, **kw))

class TaskGroup:
    def __init__(self): self._tasks, self._errors, self._aborting, self._parent, self._waiter, self._entered = set(), [], False, None, None, False
    async def __aenter__(self):
        if self._entered: raise RuntimeError("TaskGroup has already been entered")
        self._entered, self._parent = True, current_task()
        self._base = self._parent.cancelling()
        return self
    def create_task(self, coro, *, name=None, context=None):
        if not self._entered or self._aborting and not self._tasks: raise RuntimeError("TaskGroup is not active")
        t = get_running_loop().create_task(coro, name=name, context=context)
        self._tasks.add(t)
        t.add_done_callback(self._done)
        return t
    def _abort(self):
        self._aborting = True
        for t in self._tasks:
            if not t.done(): t.cancel()
    def _done(self, t):
        self._tasks.discard(t)
        if self._waiter is not None and not self._tasks and not self._waiter.done(): self._waiter.set_result(True)
        if t.cancelled() or t.exception() is None: return
        self._errors.append(t.exception())
        if not self._aborting:
            self._abort()
            if self._waiter is None or not self._waiter.done(): self._cancelled_parent = self._parent.cancel()
    _cancelled_parent = False
    async def __aexit__(self, et, exc, tb):
        cancelled = exc if et is not None and issubclass(et, CancelledError) else None
        if et is not None and not self._aborting: self._abort()
        while self._tasks:
            self._waiter = get_running_loop().create_future()
            try: await self._waiter
            except CancelledError as e:
                if not self._aborting:
                    cancelled = e
                    self._abort()
            self._waiter = None
        self._aborting = True
        if self._cancelled_parent and self._parent.uncancel() <= self._base and cancelled is not None: cancelled = None
        if cancelled is not None and not self._errors: raise cancelled
        if et is not None and not issubclass(et, CancelledError): self._errors.append(exc)
        if self._errors:
            e = BaseExceptionGroup("unhandled errors in a TaskGroup", self._errors)
            raise e from None
        return et is not None and issubclass(et, CancelledError)

# ---- synchronisation
class _Waiters:
    def _init(self): self._waiters = deque()
    async def _block(self):
        f = get_running_loop().create_future()
        self._waiters.append(f)
        try: await f
        finally:
            if f in self._waiters: self._waiters.remove(f)
    def _wake(self, n=1):
        for f in list(self._waiters):
            if n == 0: break
            if not f.done():
                f.set_result(True)
                n -= 1
class Lock(_Waiters):
    def __init__(self):
        self._init()
        self._locked = False
    def locked(self): return self._locked
    async def acquire(self):
        if not self._locked and all(f.cancelled() for f in self._waiters):
            self._locked = True
            return True
        try: await self._block()
        except CancelledError:
            if not self._locked: self._wake()
            raise
        self._locked = True
        return True
    def release(self):
        if not self._locked: raise RuntimeError("Lock is not acquired.")
        self._locked = False
        self._wake()
    async def __aenter__(self): await self.acquire()
    async def __aexit__(self, *a): self.release()
class Event(_Waiters):
    def __init__(self):
        self._init()
        self._value = False
    def is_set(self): return self._value
    def set(self):
        if not self._value:
            self._value = True
            self._wake(-1)
    def clear(self): self._value = False
    async def wait(self):
        if not self._value: await self._block()
        return True
class Condition(_Waiters):
    def __init__(self, lock=None):
        self._init()
        self._lock = lock or Lock()
        self.locked, self.acquire, self.release = self._lock.locked, self._lock.acquire, self._lock.release
    async def __aenter__(self): await self.acquire()
    async def __aexit__(self, *a): self.release()
    async def wait(self):
        if not self.locked(): raise RuntimeError("cannot wait on un-acquired lock")
        self.release()
        try:
            await self._block()
            return True
        finally: await self.acquire()
    async def wait_for(self, pred):
        while not (r := pred()): await self.wait()
        return r
    def notify(self, n=1):
        if not self.locked(): raise RuntimeError("cannot notify on un-acquired lock")
        self._wake(n)
    def notify_all(self): self.notify(-1)
class Semaphore(_Waiters):
    def __init__(self, value=1):
        if value < 0: raise ValueError("Semaphore initial value must be >= 0")
        self._init()
        self._value = value
    def locked(self): return self._value == 0
    async def acquire(self):
        while self._value <= 0: await self._block()
        self._value -= 1
        return True
    def release(self):
        self._value += 1
        self._wake()
    async def __aenter__(self): await self.acquire()
    async def __aexit__(self, *a): self.release()
class BoundedSemaphore(Semaphore):
    def __init__(self, value=1):
        self._bound = value
        super().__init__(value)
    def release(self):
        if self._value >= self._bound: raise ValueError("BoundedSemaphore released too many times")
        super().release()
class Barrier:
    def __init__(self, parties): self.parties, self.n_waiting, self.broken, self._ev = parties, 0, False, Event()
    async def __aenter__(self): return await self.wait()
    async def __aexit__(self, *a): pass
    async def wait(self):
        if self.broken: raise BrokenBarrierError
        i, ev = self.n_waiting, self._ev
        self.n_waiting += 1
        if self.n_waiting == self.parties:
            self.n_waiting, self._ev = 0, Event()
            ev.set()
        else: await ev.wait()
        if self.broken: raise BrokenBarrierError
        return i
    async def abort(self):
        self.broken = True
        self._ev.set()
class Queue:
    def __init__(self, maxsize=0):
        self._maxsize, self._g, self._p, self._unfinished, self._idle, self._down = maxsize, Event(), Event(), 0, Event(), False
        self._idle.set()
        self._init(maxsize)
    def __class_getitem__(cls, i): return cls
    def _init(self, n): self._queue = deque()
    def _get(self): return self._queue.popleft()
    def _put(self, x): self._queue.append(x)
    @property
    def maxsize(self): return self._maxsize
    def qsize(self): return len(self._queue)
    def empty(self): return not self._queue
    def full(self): return 0 < self._maxsize <= len(self._queue)
    def put_nowait(self, x):
        if self._down: raise QueueShutDown
        if self.full(): raise QueueFull
        self._put(x)
        self._unfinished += 1
        self._idle.clear()
        self._g._wake()
    def get_nowait(self):
        if not self._queue:
            if self._down: raise QueueShutDown
            raise QueueEmpty
        x = self._get()
        self._p._wake()
        return x
    async def put(self, x):
        while self.full():
            if self._down: raise QueueShutDown
            await self._p._block()
        self.put_nowait(x)
    async def get(self):
        while not self._queue:
            if self._down: raise QueueShutDown
            await self._g._block()
        return self.get_nowait()
    def task_done(self):
        if self._unfinished <= 0: raise ValueError("task_done() called too many times")
        self._unfinished -= 1
        if self._unfinished == 0: self._idle.set()
    async def join(self):
        if self._unfinished: await self._idle.wait()
    def shutdown(self, immediate=False):
        self._down = True
        if immediate:
            while self._queue:
                self._get()
                if self._unfinished: self.task_done()
        self._g._wake(-1)
        self._p._wake(-1)
class PriorityQueue(Queue):
    def _init(self, n): self._queue = []
    def _put(self, x): heapq.heappush(self._queue, x)
    def _get(self): return heapq.heappop(self._queue)
class LifoQueue(Queue):
    def _init(self, n): self._queue = []
    def _get(self): return self._queue.pop()

# ---- streams
class StreamReader:
    def __init__(self, sock=None, loop=None, limit=65536): self._sock, self._loop, self._limit, self._buf, self._eof = sock, loop or get_event_loop(), limit, bytearray(), False
    async def _more(self):
        d = b"" if self._eof or self._sock is None else await self._loop.sock_recv(self._sock, 65536)
        if d: self._buf += d
        else: self._eof = True
        return bool(d)
    def feed_data(self, d): self._buf += d
    def feed_eof(self): self._eof = True
    def at_eof(self): return self._eof and not self._buf
    def _take(self, n):
        d = bytes(self._buf[:n])
        del self._buf[:n]
        return d
    async def read(self, n=-1):
        if n == 0: return b""
        if n < 0:
            while await self._more(): pass
            return self._take(len(self._buf))
        if not self._buf and not self._eof: await self._more()
        return self._take(n)
    async def readexactly(self, n):
        while len(self._buf) < n:
            if not await self._more(): raise IncompleteReadError(self._take(len(self._buf)), n)
        return self._take(n)
    async def readuntil(self, sep=b"\n"):
        at = 0
        while (i := self._buf.find(sep, max(0, at - len(sep)))) < 0:
            at = len(self._buf)
            if at > self._limit: raise LimitOverrunError("Separator is not found, and chunk exceed the limit", at)
            if not await self._more(): raise IncompleteReadError(self._take(len(self._buf)), None)
        return self._take(i + len(sep))
    async def readline(self):
        try: return await self.readuntil(b"\n")
        except IncompleteReadError as e: return e.partial
        except LimitOverrunError as e: raise ValueError(e.args[0])
    async def __aiter__(self):
        while line := await self.readline(): yield line
class StreamWriter:
    def __init__(self, sock, reader, loop): self._sock, self._reader, self._loop, self._out, self._closing = sock, reader, loop, bytearray(), False
    @property
    def transport(self): return self
    def write(self, d): self._out += d
    def writelines(self, ds):
        for d in ds: self.write(d)
    async def drain(self):
        while self._out:
            d = bytes(self._out)
)VX", R"VX(            self._out.clear()
            await self._loop.sock_sendall(self._sock, d)
    def can_write_eof(self): return True
    def write_eof(self):
        import socket
        self._loop.create_task(self._finish(lambda: self._sock.shutdown(socket.SHUT_WR)))
    async def _finish(self, then):
        try: await self.drain()
        except OSError: pass
        then()
    def close(self):
        if not self._closing:
            self._closing = True
            self._done = self._loop.create_task(self._finish(self._sock.close))
    def is_closing(self): return self._closing
    async def wait_closed(self):
        if self._closing: await self._done
    def get_extra_info(self, name, default=None):
        if name == "peername": return self._sock.getpeername()
        if name == "sockname": return self._sock.getsockname()
        return self._sock if name == "socket" else default
def _streams(sock, limit=65536):
    sock.setblocking(False)
    loop = get_running_loop()
    r = StreamReader(sock, loop, limit)
    return r, StreamWriter(sock, r, loop)
async def open_connection(host=None, port=None, *, ssl=None, server_hostname=None, sock=None, limit=65536, **kw):
    import socket
    if sock is None:
        def dial():
            s = socket.create_connection((host, port))
            if ssl:
                import ssl as _ssl
                s = (ssl if isinstance(ssl, _ssl.SSLContext) else _ssl.create_default_context()).wrap_socket(s, server_hostname=server_hostname or host)
            return s
        try: sock = await to_thread(dial)
        except ImportError: sock = dial()
    return _streams(sock, limit)
class Server:
    def __init__(self, socks, cb, loop, limit): self.sockets, self._cb, self._loop, self._limit, self._tasks, self._conns = socks, cb, loop, limit, [], set()
    def _start(self): self._tasks = [self._loop.create_task(self._serve(s)) for s in self.sockets]
    async def _serve(self, s):
        while True:
            try: c, addr = await self._loop.sock_accept(s)
            except OSError: return
            r = self._cb(*_streams(c, self._limit))
            if iscoroutine(r):
                t = self._loop.create_task(r)
                self._conns.add(t)
                t.add_done_callback(self._conns.discard)
    def is_serving(self): return bool(self._tasks)
    async def start_serving(self):
        if not self._tasks: self._start()
    async def serve_forever(self):
        await self.start_serving()
        try: await gather(*self._tasks)
        finally: self.close()
    def close(self):
        for t in self._tasks: t.cancel()
        self._tasks = []
        for s in self.sockets: s.close()
    async def wait_closed(self): await sleep(0)
    async def __aenter__(self): return self
    async def __aexit__(self, *a): self.close()
async def start_server(cb, host=None, port=None, *, limit=65536, start_serving=True, sock=None, backlog=100, **kw):
    import socket
    if sock is None:
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind((host or "0.0.0.0", port or 0))
        sock.listen(backlog)
    sock.setblocking(False)
    s = Server([sock], cb, get_running_loop(), limit)
    if start_serving: s._start()
    return s
class _Process:
    def __init__(self, p): self._p, self.pid = p, p.pid
    @property
    def returncode(self): return self._p.returncode
    async def wait(self): return await to_thread(self._p.wait)
    async def communicate(self, input=None): return await to_thread(self._p.communicate, input)
    def kill(self): self._p.kill()
    def terminate(self): self._p.terminate()
    def send_signal(self, s): self._p.send_signal(s)
async def create_subprocess_exec(program, *args, stdin=None, stdout=None, stderr=None, **kw):
    import subprocess as sp
    return _Process(sp.Popen([program, *args], stdin=stdin, stdout=stdout, stderr=stderr, **kw))
async def create_subprocess_shell(cmd, stdin=None, stdout=None, stderr=None, **kw):
    import subprocess as sp
    return _Process(sp.Popen(cmd, shell=True, stdin=stdin, stdout=stdout, stderr=stderr, **kw))
class _Sub: PIPE, STDOUT, DEVNULL = -1, -2, -3
subprocess = _Sub
)VX", nullptr};
const char* const M14[] = {R"VX(_fns = []
def register(fn, *a, **kw):
    _fns.append((fn, a, kw))
    return fn
def unregister(fn): _fns[:] = [x for x in _fns if x[0] != fn]
def _run_exitfuncs():
    while _fns:
        fn, a, kw = _fns.pop()
        try: fn(*a, **kw)
        except Exception as e:
            import sys, traceback
            print("Exception ignored in atexit callback:", file=sys.stderr)
            traceback.print_exception(e)
_at_end = _run_exitfuncs
)VX", nullptr};
const char* const M15[] = {R"VX(# Base 16, 32, 64, 85 encodings of bytes.
__all__ = ["encode", "decode", "encodebytes", "decodebytes", "b64encode", "b64decode", "b32encode", "b32decode", "b32hexencode", "b32hexdecode", "b16encode", "b16decode",
           "b85encode", "b85decode", "a85encode", "a85decode", "z85encode", "z85decode", "standard_b64encode", "standard_b64decode", "urlsafe_b64encode", "urlsafe_b64decode"]
MAXLINESIZE = 76
MAXBINSIZE = MAXLINESIZE // 4 * 3

def _data(s):
    if isinstance(s, (bytes, bytearray)): return s
    if isinstance(s, str): raise TypeError("a bytes-like object is required, not 'str'")
    try: return memoryview(s).tobytes()
    except TypeError: raise TypeError(f"a bytes-like object is required, not '{type(s).__name__}'") from None
def _text(s):
    if isinstance(s, str):
        try: return s.encode("ascii")
        except UnicodeEncodeError: raise ValueError("string argument should contain only ASCII characters") from None
    return bytes(_data(s))
def _alt(chars, name):
    chars = _text(chars)
    if len(chars) != 2: raise ValueError(f"invalid {name}: {chars!r}")
    return chars

def b64encode(s, altchars=None):
    r = __base64(0, _data(s))
    return r if altchars is None else r.translate(bytes.maketrans(b"+/", _alt(altchars, "altchars")))
def b64decode(s, altchars=None, validate=False):
    s = _text(s)
    if altchars is not None: s = s.translate(bytes.maketrans(_alt(altchars, "altchars"), b"+/"))
    r = __base64(2 if validate else 1, s)
    if isinstance(r, str):
        from binascii import Error
        raise Error(r)
    return r
def standard_b64encode(s): return b64encode(s)
def standard_b64decode(s): return b64decode(s)
def urlsafe_b64encode(s): return b64encode(s, b"-_")
def urlsafe_b64decode(s): return b64decode(s, b"-_")

def b16encode(s): return bytes(_data(s)).hex().upper().encode()
def b16decode(s, casefold=False):
    import binascii
    s = _text(s)
    if casefold: s = s.upper()
    if s.translate(None, delete=b"0123456789ABCDEF"): raise binascii.Error("Non-base16 digit found")
    return binascii.unhexlify(s)

_B32, _B32HEX = b"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567", b"0123456789ABCDEFGHIJKLMNOPQRSTUV"
def _b32encode(table, s):
    s = bytes(_data(s))
    out = bytearray()
    for i in range(0, len(s), 5):
        part = s[i:i + 5]
        n = int.from_bytes(part.ljust(5, b"\0"), "big")
        keep = (len(part) * 8 + 4) // 5
        out += bytes([table[n >> 35 - 5 * k & 31] if k < keep else 61 for k in range(8)])
    return bytes(out)
def _b32decode(table, s, casefold=False, map01=None):
    import binascii
    s = _text(s)
    if len(s) % 8: raise binascii.Error("Incorrect padding")
    if map01 is not None: s = s.translate(bytes.maketrans(b"01", b"O" + _text(map01)))
    if casefold: s = s.upper()
    n = len(s)
    s = s.rstrip(b"=")
    pad = n - len(s)
    if pad not in (0, 1, 3, 4, 6): raise binascii.Error("Incorrect padding")
    index = {c: i for i, c in enumerate(table)}
    out = bytearray()
    for i in range(0, len(s), 8):
        part = s[i:i + 8]
        v = 0
        for c in part:
            if c not in index: raise binascii.Error("Non-base32 digit found")
            v = v << 5 | index[c]
        out += (v << 5 * (8 - len(part))).to_bytes(5, "big")[:len(part) * 5 // 8]
    return bytes(out)
def b32encode(s): return _b32encode(_B32, s)
def b32decode(s, casefold=False, map01=None): return _b32decode(_B32, s, casefold, map01)
def b32hexencode(s): return _b32encode(_B32HEX, s)
def b32hexdecode(s, casefold=False): return _b32decode(_B32HEX, s, casefold)

def _85encode(s, table, pad=False, zero=None, spaces=None):
    s = bytes(_data(s))
    out = bytearray()
    for i in range(0, len(s), 4):
        part = s[i:i + 4]
        n = int.from_bytes(part.ljust(4, b"\0"), "big")
        if zero is not None and not n and (len(part) == 4 or pad): out += zero; continue
        if spaces and n == 0x20202020: out += b"y"; continue
        five = bytes([table[n // 85 ** k % 85] for k in (4, 3, 2, 1, 0)])
        out += five if pad else five[:len(part) + 1]
    return bytes(out)
_A85 = bytes(range(33, 118))
_B85 = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+-;<=>?@^_`{|}~"
_Z85 = b"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-:+=^!/*?&<>()[]{}@%$#"
def a85encode(b, *, foldspaces=False, wrapcol=0, pad=False, adobe=False):
    r = _85encode(b, _A85, pad, b"z", foldspaces)
    if adobe: r = b"<~" + r
    if wrapcol:
        wrapcol = max(2 if adobe else 1, wrapcol)
        lines = [r[i:i + wrapcol] for i in range(0, len(r), wrapcol)]
        if adobe and len(lines[-1]) + 2 > wrapcol: lines.append(b"")
        r = b"\n".join(lines)
    return r + b"~>" if adobe else r
def a85decode(b, *, foldspaces=False, adobe=False, ignorechars=b" \t\n\r\v"):
    b = _text(b)
    if adobe:
        if not b.endswith(b"~>"): raise ValueError("Ascii85 encoded byte sequences must end with b'~>'")
        b = b[2:-2] if b.startswith(b"<~") else b[:-2]
    out, cur = bytearray(), []
    for x in b + b"u" * 4:
        if 33 <= x <= 117:
            cur.append(x)
            if len(cur) == 5:
                n = 0
                for c in cur: n = n * 85 + c - 33
                if n >= 1 << 32: raise ValueError("Ascii85 overflow")
                out += n.to_bytes(4, "big")
                cur = []
        elif x == 122:
            if cur: raise ValueError("z inside Ascii85 5-tuple")
            out += b"\0\0\0\0"
        elif foldspaces and x == 121:
            if cur: raise ValueError("y inside Ascii85 5-tuple")
            out += b"    "
        elif x not in ignorechars: raise ValueError(f"Non-Ascii85 digit found: {chr(x)}")
    drop = 4 - len(cur)
    return bytes(out[:-drop] if drop else out)
def b85encode(b, pad=False): return _85encode(b, _B85, pad)
def _85decode(b, table, name):
    b = _text(b)
    pad = -len(b) % 5
    b += table[-1:] * pad
    index = {c: i for i, c in enumerate(table)}
    out = bytearray()
    for i in range(0, len(b), 5):
        n = 0
        for k, c in enumerate(b[i:i + 5]):
            if c not in index: raise ValueError(f"bad {name} character at position {i + k}")
            n = n * 85 + index[c]
        if n >= 1 << 32: raise ValueError(f"{name} overflow in hunk starting at byte {i}")
        out += n.to_bytes(4, "big")
    return bytes(out[:-pad] if pad else out)
def b85decode(b): return _85decode(b, _B85, "base85")
def z85encode(s): return _85encode(s, _Z85)
def z85decode(s): return _85decode(s, _Z85, "z85")

def encodebytes(s):
    s = bytes(_data(s))
    return b"".join([b64encode(s[i:i + MAXBINSIZE]) + b"\n" for i in range(0, len(s), MAXBINSIZE)])
def decodebytes(s): return b64decode(bytes(_data(s)))
def encode(input, output):
    while s := input.read(MAXBINSIZE):
        while len(s) < MAXBINSIZE and (more := input.read(MAXBINSIZE - len(s))): s += more
        output.write(b64encode(s) + b"\n")
def decode(input, output):
    while line := input.readline(): output.write(b64decode(line))
)VX", nullptr};
const char* const M16[] = {R"VX(import base64 as _b, _deflate as _d
class Error(ValueError): pass
class Incomplete(Exception): pass
def _bytes(b): return b.encode("ascii") if isinstance(b, str) else bytes(b)
def hexlify(data, sep=None, bytes_per_sep=1): return (bytes(data).hex() if sep is None else bytes(data).hex(sep if isinstance(sep, str) else sep.decode(), bytes_per_sep)).encode()
b2a_hex = hexlify
def unhexlify(s):
    t = _bytes(s).decode("latin-1")
    if len(t) % 2: raise Error("Odd-length string")
    try: return bytes.fromhex(t) if not any([c.isspace() for c in t]) else bytes.fromhex("x")
    except ValueError: raise Error("Non-hexadecimal digit found") from None
a2b_hex = unhexlify
def b2a_base64(data, *, newline=True): return _b.b64encode(bytes(data)) + (b"\n" if newline else b"")
def a2b_base64(s, *, strict_mode=False): return _b.b64decode(_bytes(s), validate=strict_mode)
def crc32(data, value=0): return _d.crc32(bytes(data), value)
def crc_hqx(data, crc):
    for b in bytes(data):
        crc ^= b << 8
        for _ in range(8): crc = (crc << 1 ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc
)VX", nullptr};
const char* const M17[] = {R"VX(def bisect_right(a, x, lo=0, hi=None, *, key=None):
    if lo < 0:
        raise ValueError("lo must be non-negative")
    hi = len(a) if hi is None else hi
    while lo < hi:
        mid = (lo + hi) // 2
        if x < (a[mid] if key is None else key(a[mid])):
            hi = mid
        else:
            lo = mid + 1
    return lo

def bisect_left(a, x, lo=0, hi=None, *, key=None):
    if lo < 0:
        raise ValueError("lo must be non-negative")
    hi = len(a) if hi is None else hi
    while lo < hi:
        mid = (lo + hi) // 2
        if (a[mid] if key is None else key(a[mid])) < x:
            lo = mid + 1
        else:
            hi = mid
    return lo

def insort_right(a, x, lo=0, hi=None, *, key=None):
    a.insert(bisect_right(a, x if key is None else key(x), lo, hi, key=key), x)
def insort_left(a, x, lo=0, hi=None, *, key=None):
    a.insert(bisect_left(a, x if key is None else key(x), lo, hi, key=key), x)
bisect = bisect_right
insort = insort_right
)VX", nullptr};
const char* const M18[] = {R"VX(import math as _m
pi, e, tau, inf, nan, infj, nanj = _m.pi, _m.e, _m.tau, _m.inf, _m.nan, complex(0, _m.inf), complex(0, _m.nan)
def _c(z): return z if isinstance(z, complex) else complex(z)
def phase(z): return _m.atan2(_c(z).imag, _c(z).real)
def polar(z): return abs(_c(z)), phase(z)
def rect(r, phi): return complex(r * _m.cos(phi), r * _m.sin(phi))
def exp(z):
    z = _c(z)
    r = _m.exp(z.real)
    return complex(r * _m.cos(z.imag), r * _m.sin(z.imag))
def log(z, base=None):
    z = _c(z)
    if z == 0: raise ValueError("math domain error")
    r = complex(_m.log(abs(z)), phase(z))
    return r if base is None else r / log(base)
def log10(z):
    r = log(z)
    return complex(r.real / _m.log(10), r.imag / _m.log(10))
def sqrt(z):
    z = _c(z)
    if z == 0: return complex(0, z.imag)
    m = abs(z)
    if z.real >= 0:
        t = _m.sqrt((m + z.real) / 2)
        return complex(t, z.imag / (2 * t))
    t = _m.sqrt((m - z.real) / 2)
    return complex(abs(z.imag) / (2 * t), _m.copysign(t, z.imag))
def sin(z): z = _c(z); return complex(_m.sin(z.real) * _m.cosh(z.imag), _m.cos(z.real) * _m.sinh(z.imag))
def cos(z): z = _c(z); return complex(_m.cos(z.real) * _m.cosh(z.imag), -_m.sin(z.real) * _m.sinh(z.imag))
def tan(z): return sin(z) / cos(z)
def sinh(z): z = _c(z); return complex(_m.sinh(z.real) * _m.cos(z.imag), _m.cosh(z.real) * _m.sin(z.imag))
def cosh(z): z = _c(z); return complex(_m.cosh(z.real) * _m.cos(z.imag), _m.sinh(z.real) * _m.sin(z.imag))
def tanh(z): return sinh(z) / cosh(z)
def asinh(z): z = _c(z); return log(z + sqrt(z * z + 1))
def acosh(z): z = _c(z); return log(z + sqrt(z + 1) * sqrt(z - 1))
def atanh(z): z = _c(z); return (log(1 + z) - log(1 - z)) / 2
def asin(z): w = asinh(1j * _c(z)); return complex(w.imag, -w.real)
def acos(z): w = asin(z); return complex(pi / 2 - w.real, -w.imag)
def atan(z): w = atanh(1j * _c(z)); return complex(w.imag, -w.real)
def isfinite(z): return _m.isfinite(_c(z).real) and _m.isfinite(_c(z).imag)
def isinf(z): return _m.isinf(_c(z).real) or _m.isinf(_c(z).imag)
def isnan(z): return _m.isnan(_c(z).real) or _m.isnan(_c(z).imag)
def isclose(a, b, *, rel_tol=1e-09, abs_tol=0.0): return a == b or abs(a - b) <= max(rel_tol * max(abs(a), abs(b)), abs_tol)
)VX", nullptr};
const char* const M19[] = {R"VX(# Text and byte encodings. The usual ones are native (codecs.cpp); here are the registry, streams, and the rarer encodings.
import sys as _sys
__all__ = ["register", "lookup", "open", "EncodedFile", "BOM", "BOM_BE", "BOM_LE", "BOM32_BE", "BOM32_LE", "BOM64_BE", "BOM64_LE", "BOM_UTF8", "BOM_UTF16", "BOM_UTF16_LE", "BOM_UTF16_BE", "BOM_UTF32", "BOM_UTF32_LE", "BOM_UTF32_BE",
           "CodecInfo", "Codec", "IncrementalEncoder", "IncrementalDecoder", "StreamReader", "StreamWriter", "StreamReaderWriter", "StreamRecoder", "getencoder", "getdecoder", "getincrementalencoder", "getincrementaldecoder", "getreader", "getwriter",
           "encode", "decode", "iterencode", "iterdecode", "strict_errors", "ignore_errors", "replace_errors", "xmlcharrefreplace_errors", "backslashreplace_errors", "namereplace_errors", "register_error", "lookup_error"]
BOM_UTF8 = b"\xef\xbb\xbf"
BOM_LE = BOM_UTF16_LE = BOM32_LE = b"\xff\xfe"
BOM_BE = BOM_UTF16_BE = BOM32_BE = b"\xfe\xff"
BOM_UTF32_LE = BOM64_LE = b"\xff\xfe\0\0"
BOM_UTF32_BE = BOM64_BE = b"\0\0\xfe\xff"
BOM = BOM_UTF16 = BOM_UTF16_LE
BOM_UTF32 = BOM_UTF32_LE

class CodecInfo(tuple):
    _is_text_encoding = True
    def __new__(cls, encode, decode, streamreader=None, streamwriter=None, incrementalencoder=None, incrementaldecoder=None, name=None, *, _is_text_encoding=None):
        self = tuple.__new__(cls, (encode, decode, streamreader, streamwriter))
        self.name, self.encode, self.decode, self.incrementalencoder, self.incrementaldecoder, self.streamwriter, self.streamreader = name, encode, decode, incrementalencoder, incrementaldecoder, streamwriter, streamreader
        if _is_text_encoding is not None: self._is_text_encoding = _is_text_encoding
        return self
    def __repr__(self): return f"<{type(self).__module__}.{type(self).__qualname__} object for encoding {self.name}>"

# ---- error handlers
def _unicode_error(e):
    if not isinstance(e, UnicodeError): raise TypeError("codec must pass exception instance")
    return e
def strict_errors(e): raise (e if isinstance(e, BaseException) else TypeError("codec must pass exception instance"))
def ignore_errors(e): return ("", _unicode_error(e).end)
def replace_errors(e):
    if isinstance(_unicode_error(e), UnicodeEncodeError): return ("?" * (e.end - e.start), e.end)
    return ("\ufffd" * (e.end - e.start if isinstance(e, UnicodeTranslateError) else 1), e.end)
def xmlcharrefreplace_errors(e):
    if not isinstance(e, UnicodeEncodeError): raise TypeError(f"don't know how to handle {type(e).__name__} in error callback")
    return ("".join([f"&#{ord(c)};" for c in e.object[e.start:e.end]]), e.end)
def _escape(c): return f"\\x{c:02x}" if c < 256 else f"\\u{c:04x}" if c < 65536 else f"\\U{c:08x}"
def backslashreplace_errors(e):
    part = _unicode_error(e).object[e.start:e.end]
    return ("".join([_escape(c if isinstance(c, int) else ord(c)) for c in part]), e.end)
def namereplace_errors(e): raise NotImplementedError("namereplace: the names of characters are not part of VX")
def _surrogateescape(e):
    part = _unicode_error(e).object[e.start:e.end]
    if isinstance(e, UnicodeEncodeError):
        if not all([0xDC80 <= ord(c) <= 0xDCFF for c in part]): raise e
        return (bytes([ord(c) - 0xDC00 for c in part]), e.end)
    out = []
    for b in part:
        if b < 128: break
        out.append(chr(0xDC00 + b))
    if not out: raise e
    return ("".join(out), e.start + len(out))
def _surrogatepass(e):
    if isinstance(_unicode_error(e), UnicodeEncodeError): return (e.object[e.start:e.end].encode(e.encoding, "surrogatepass"), e.end)
    n = 3 if e.encoding == "utf-8" else 2 if "16" in e.encoding else 4
    return (e.object[e.start:e.start + n].decode(e.encoding, "surrogatepass"), e.start + n)
_errors = {"strict": strict_errors, "ignore": ignore_errors, "replace": replace_errors, "xmlcharrefreplace": xmlcharrefreplace_errors, "backslashreplace": backslashreplace_errors, "namereplace": namereplace_errors, "surrogateescape": _surrogateescape, "surrogatepass": _surrogatepass}
def register_error(errors, handler, /):
    if not callable(handler): raise TypeError("handler must be callable")
    _errors[errors] = handler
def lookup_error(name, /):
    try: return _errors[name]
    except KeyError: raise LookupError(f"unknown error handler name '{name}'") from None
def _handle(errors, e):
    r = lookup_error(errors)(e)
    if not isinstance(r, tuple) or len(r) != 2: raise TypeError(f"{'encoding' if isinstance(e, UnicodeEncodeError) else 'decoding'} error handler must return ({'str/bytes' if isinstance(e, UnicodeEncodeError) else 'str'}, int) tuple")
    return r

# ---- the registry
_search, _cache = [], {}
def register(search_function, /):
    if not callable(search_function): raise TypeError("argument must be callable")
    _search.append(search_function)
def unregister(search_function, /):
    if search_function in _search:
        _search.remove(search_function)
        _cache.clear()
_TITLES = {"utf8": "utf-8", "u8": "utf-8", "utf": "utf-8", "cp65001": "utf-8", "utf8sig": "utf-8-sig", "ascii": "ascii", "usascii": "ascii", "646": "ascii", "us": "ascii", "latin1": "iso8859-1", "iso88591": "iso8859-1", "l1": "iso8859-1", "latin": "iso8859-1", "88591": "iso8859-1", "cp819": "iso8859-1",
           "utf16": "utf-16", "u16": "utf-16", "utf16le": "utf-16-le", "utf16be": "utf-16-be", "utf32": "utf-32", "u32": "utf-32", "utf32le": "utf-32-le", "utf32be": "utf-32-be"}
def _key(name): return "".join([c for c in name.lower() if c.isalnum()])
def lookup(encoding, /):
    if not isinstance(encoding, str): raise TypeError(f"lookup() argument must be str, not {type(encoding).__name__}")
    if "\0" in encoding: raise ValueError("embedded null character")
    info = _cache.get(encoding)
    if info is not None: return info
    key = _key(encoding)
    if __known_encoding(encoding): info = _native_info(encoding, _TITLES.get(key) or _title(encoding))
    elif key in _RARE: info = _RARE[key]()
    else:
        name = encoding.lower().replace(" ", "_").replace("-", "_") if encoding.isascii() else encoding
        for f in _search:
            info = f(name)
            if info is not None:
                if not isinstance(info, tuple) or len(info) != 4: raise TypeError("codec search functions must return 4-tuples")
                break
        else: raise LookupError(f"unknown encoding: {encoding}")
    _cache[encoding] = info
    return info
def _title(name):
    n = name.lower().replace("_", "-").replace(" ", "-")
    if n[:9] == "iso-8859-": n = "iso8859-" + n[9:]
    elif n[:8] == "windows-": n = "cp" + n[8:]
    return n
def _native_info(name, title):
    def encode(input, errors="strict"): return input.encode(name, errors), len(input)
    def decode(input, errors="strict"): input = bytes(input); return input.decode(name, errors), len(input)
    return _make_info(title, encode, decode, name)
def _make_info(title, enc, dec, name=None, text=True):
    class _Encoder(IncrementalEncoder):
        def encode(self, input, final=False):
            data = enc(input, self.errors)[0]
            if self._started and title in ("utf-16", "utf-32", "utf-8-sig"): data = data[{"utf-16": 2, "utf-32": 4, "utf-8-sig": 3}[title]:]
            self._started = self._started or bool(input)
            return data
        def reset(self): self._started = False
        def getstate(self): return int(self._started)
        def setstate(self, state): self._started = bool(state)
    class _Decoder(BufferedIncrementalDecoder):
        def _buffer_decode(self, input, errors, final):
            return dec(input, errors) if final or not text else _partial(self, title, input, errors, dec)
    class Writer(StreamWriter): encode = staticmethod(enc)
    class Reader(StreamReader): decode = staticmethod(lambda input, errors="strict": _partial(None, title, input, errors, dec) if text else dec(input, errors))
    return CodecInfo(enc, dec, Reader, Writer, _Encoder, _Decoder, title, _is_text_encoding=text)
def _partial(state, title, data, errors, dec):
    """Decodes as much as is complete; the rest waits for more input."""
    n = len(data)
    if title in ("utf-8", "utf-8-sig"):
        if title == "utf-8-sig" and n < 3 and BOM_UTF8.startswith(data): return "", 0
        for back in range(1, min(4, n + 1)):
            c = data[n - back]
            if c >= 0xC0:
                if (2 if c < 0xE0 else 3 if c < 0xF0 else 4) > back: n -= back
                break
            if c < 0x80: break
    elif title[:6] == "utf-16":
        n -= n % 2
        if n >= 2 and data[n - (1 if title != "utf-16-be" else 2)] & 0xFC == 0xD8: n -= 2
    elif title[:6] == "utf-32": n -= n % 4
    if title in ("utf-16", "utf-32") and state is not None:
        w = 2 if title == "utf-16" else 4
        if n < w: return "", 0
        if state.order is None:
            be = data[:w] == (BOM_UTF16_BE if w == 2 else BOM_UTF32_BE)
            state.order = title + ("-be" if be else "-le")
            skip = w if be or data[:w] == (BOM_UTF16_LE if w == 2 else BOM_UTF32_LE) else 0
            return data[skip:n].decode(state.order, errors), n
        return data[:n].decode(state.order, errors), n
    return dec(data[:n], errors)[0], n

def encode(obj, encoding="utf-8", errors="strict"): return lookup(encoding).encode(obj, errors)[0]
def decode(obj, encoding="utf-8", errors="strict"): return lookup(encoding).decode(obj, errors)[0]
def _encode_text(s, encoding, errors):
    info = lookup(encoding)
    if not info._is_text_encoding if isinstance(info, CodecInfo) else False: raise LookupError(f"'{encoding}' is not a text encoding; use codecs.encode() to handle arbitrary codecs")
    return info[0](s, errors)[0]
def _decode_text(b, encoding, errors):
    info = lookup(encoding)
    if not info._is_text_encoding if isinstance(info, CodecInfo) else False: raise LookupError(f"'{encoding}' is not a text encoding; use codecs.decode() to handle arbitrary codecs")
    return info[1](b, errors)[0]
encode.__module__ = decode.__module__ = "_codecs"
def getencoder(encoding): return lookup(encoding).encode
def getdecoder(encoding): return lookup(encoding).decode
def getincrementalencoder(encoding):
    f = lookup(encoding).incrementalencoder
    if f is None: raise LookupError(encoding)
    return f
def getincrementaldecoder(encoding):
    f = lookup(encoding).incrementaldecoder
    if f is None: raise LookupError(encoding)
    return f
def getreader(encoding): return lookup(encoding).streamreader
def getwriter(encoding): return lookup(encoding).streamwriter

# ---- classes to derive from
class Codec:
    def encode(self, input, errors="strict"): raise NotImplementedError
    def decode(self, input, errors="strict"): raise NotImplementedError
class IncrementalEncoder:
    _started = False
    def __init__(self, errors="strict"): self.errors, self.buffer = errors, ""
    def encode(self, input, final=False): raise NotImplementedError
    def reset(self): pass
    def getstate(self): return 0
    def setstate(self, state): pass
class BufferedIncrementalEncoder(IncrementalEncoder):
    def _buffer_encode(self, input, errors, final): raise NotImplementedError
    def encode(self, input, final=False):
        data = self.buffer + input
        result, used = self._buffer_encode(data, self.errors, final)
        self.buffer = data[used:]
        return result
    def reset(self): self.buffer = ""
    def getstate(self): return self.buffer or 0
    def setstate(self, state): self.buffer = state or ""
class IncrementalDecoder:
    def __init__(self, errors="strict"): self.errors = errors
    def decode(self, input, final=False): raise NotImplementedError
    def reset(self): pass
    def getstate(self): return (b"", 0)
    def setstate(self, state): pass
class BufferedIncrementalDecoder(IncrementalDecoder):
    order = None
    def __init__(self, errors="strict"):
        IncrementalDecoder.__init__(self, errors)
        self.buffer = b""
)VX", R"VX(    def _buffer_decode(self, input, errors, final): raise NotImplementedError
    def decode(self, input, final=False):
        data = self.buffer + bytes(input)
        result, used = self._buffer_decode(data, self.errors, final)
        self.buffer = data[used:]
        return result
    def reset(self): self.buffer, self.order = b"", None
    def getstate(self): return (self.buffer, 0)
    def setstate(self, state): self.buffer = state[0]
class StreamWriter(Codec):
    def __init__(self, stream, errors="strict"): self.stream, self.errors = stream, errors
    def write(self, object): self.stream.write(self.encode(object, self.errors)[0])
    def writelines(self, list): self.write("".join(list))
    def reset(self): pass
    def seek(self, offset, whence=0):
        self.stream.seek(offset, whence)
        if whence == 0 and offset == 0: self.reset()
    def __getattr__(self, name): return getattr(self.stream, name)
    def __enter__(self): return self
    def __exit__(self, *a): self.stream.close()
class StreamReader(Codec):
    def __init__(self, stream, errors="strict"):
        self.stream, self.errors = stream, errors
        self.bytebuffer, self.charbuffer, self.linebuffer = b"", "", None
    def read(self, size=-1, chars=-1, firstline=False):
        while True:
            if chars >= 0 and len(self.charbuffer) >= chars: break
            new = self.stream.read() if size < 0 else self.stream.read(size)
            data = self.bytebuffer + new
            if not data: break
            text, used = self.decode(data, self.errors)
            self.bytebuffer = data[used:]
            self.charbuffer += text
            if not new or size < 0 or chars < 0: break
        if chars < 0: r, self.charbuffer = self.charbuffer, ""
        else: r, self.charbuffer = self.charbuffer[:chars], self.charbuffer[chars:]
        return r
    def readline(self, size=None, keepends=True):
        line = self.charbuffer
        self.charbuffer = ""
        while True:
            parts = line.splitlines(True)
            if len(parts) > 1 or parts and parts[0].splitlines()[0] != parts[0] and not parts[0].endswith("\r"):
                self.charbuffer = line[len(parts[0]):] + self.charbuffer
                line = parts[0]
                break
            more = self.read(size or 72)
            if not more: break
            line += more
        return line if keepends else line.splitlines()[0] if line else ""
    def readlines(self, sizehint=None, keepends=True): return self.read().splitlines(keepends)
    def reset(self): self.bytebuffer, self.charbuffer, self.linebuffer = b"", "", None
    def seek(self, offset, whence=0): self.stream.seek(offset, whence); self.reset()
    def __next__(self):
        line = self.readline()
        if line: return line
        raise StopIteration
    def __iter__(self): return self
    def __getattr__(self, name): return getattr(self.stream, name)
    def __enter__(self): return self
    def __exit__(self, *a): self.stream.close()
class StreamReaderWriter:
    encoding = "unknown"
    def __init__(self, stream, Reader, Writer, errors="strict"): self.stream, self.reader, self.writer, self.errors = stream, Reader(stream, errors), Writer(stream, errors), errors
    def read(self, size=-1): return self.reader.read(size)
    def readline(self, size=None, keepends=True): return self.reader.readline(size, keepends)
    def readlines(self, sizehint=None): return self.reader.readlines(sizehint)
    def __next__(self): return next(self.reader)
    def __iter__(self): return self
    def write(self, data): return self.writer.write(data)
    def writelines(self, list): return self.writer.writelines(list)
    def reset(self): self.reader.reset(); self.writer.reset()
    def seek(self, offset, whence=0):
        self.stream.seek(offset, whence)
        self.reader.reset()
        if whence == 0 and offset == 0: self.writer.reset()
    def __getattr__(self, name): return getattr(self.stream, name)
    def __enter__(self): return self
    def __exit__(self, *a): self.stream.close()
class StreamRecoder:
    data_encoding = file_encoding = "unknown"
    def __init__(self, stream, encode, decode, Reader, Writer, errors="strict"): self.stream, self.encode, self.decode, self.reader, self.writer, self.errors = stream, encode, decode, Reader(stream, errors), Writer(stream, errors), errors
    def read(self, size=-1): return self.encode(self.reader.read(size), self.errors)[0]
    def readline(self, size=None): return self.encode(self.reader.readline(size), self.errors)[0]
    def readlines(self, sizehint=None): return self.encode(self.reader.read(), self.errors)[0].splitlines(keepends=True)
    def __next__(self): return self.encode(next(self.reader), self.errors)[0]
    def __iter__(self): return self
    def write(self, data): return self.writer.write(self.decode(data, self.errors)[0])
    def writelines(self, list): return self.write(b"".join(list))
    def __getattr__(self, name): return getattr(self.stream, name)
    def __enter__(self): return self
    def __exit__(self, *a): self.stream.close()
def open(filename, mode="r", encoding=None, errors="strict", buffering=-1):
    import builtins
    if encoding is not None and "b" not in mode: mode += "b"
    f = builtins.open(filename, mode, buffering)
    if encoding is None: return f
    info = lookup(encoding)
    s = StreamReaderWriter(f, info.streamreader, info.streamwriter, errors)
    s.encoding = encoding
    return s
def EncodedFile(file, data_encoding, file_encoding=None, errors="strict"):
    d, f = lookup(data_encoding), lookup(file_encoding or data_encoding)
    r = StreamRecoder(file, d.encode, d.decode, f.streamreader, f.streamwriter, errors)
    r.data_encoding, r.file_encoding = data_encoding, file_encoding or data_encoding
    return r
def iterencode(iterator, encoding, errors="strict", **kwargs):
    e = getincrementalencoder(encoding)(errors, **kwargs)
    for x in iterator:
        if out := e.encode(x): yield out
    if out := e.encode("", True): yield out
def iterdecode(iterator, encoding, errors="strict", **kwargs):
    d = getincrementaldecoder(encoding)(errors, **kwargs)
    for x in iterator:
        if out := d.decode(x): yield out
    if out := d.decode(b"", True): yield out

# ---- escapes
_SHORT = {"\\": "\\", "'": "'", '"': '"', "a": "\a", "b": "\b", "f": "\f", "n": "\n", "r": "\r", "t": "\t", "v": "\v"}
def escape_encode(data, errors="strict"): return repr(bytes(data))[2:-1].replace('"', '"').encode(), len(data)
def escape_decode(data, errors="strict"):
    s = data.decode("latin1") if not isinstance(data, str) else data
    return _unescape(s, errors, False).encode("latin1"), len(data)
def _unescape(s, errors, wide):
    out, i, n = [], 0, len(s)
    while i < n:
        j = s.find("\\", i)
        if j < 0: out.append(s[i:]); break
        out.append(s[i:j])
        c = s[j + 1:j + 2]
        i = j + 2
        if not c:
            if errors != "strict": break
            raise ValueError("Trailing \\ in string") if not wide else UnicodeDecodeError("unicodeescape", s.encode("latin1", "replace"), j, n, "\\ at end of string")
        if c == "\n": continue
        if c in _SHORT: out.append(_SHORT[c]); continue
        if c in "01234567":
            k = i
            while k < n and k < j + 4 and s[k] in "01234567": k += 1
            out.append(chr(int(s[j + 1:k], 8) & (0x1FF if wide else 0xFF)))
            i = k
            continue
        size = {"x": 2, "u": 4, "U": 8}.get(c, 0) if wide or c == "x" else 0
        if size:
            h = s[i:i + size]
            good = 0
            while good < len(h) and h[good] in "0123456789abcdefABCDEF": good += 1
            if good == size and int(h, 16) <= 0x10FFFF:
                v = int(h, 16)
                out.append(chr(v))
                i += size
                continue
            if errors == "strict":
                if not wide: raise ValueError(f"invalid \\x escape at position {j}")
                raise UnicodeDecodeError("unicodeescape", s.encode("latin1", "replace"), j, i + good, "illegal Unicode character" if good == size else f"truncated \\{c}{'X' * size} escape")
            if errors == "replace": out.append("\ufffd" if wide else "?")
            i += good
            continue
        out.append("\\" + c)
    return "".join(out)
def _unicode_escape_encode(s, errors="strict"):
    out = []
    for c in s:
        o = ord(c)
        out.append({"\\": "\\\\", "\n": "\\n", "\r": "\\r", "\t": "\\t"}.get(c) or (c if 32 <= o < 127 else _escape(o)))
    return "".join(out).encode("ascii"), len(s)
def _unicode_escape_decode(b, errors="strict"):
    b = b.encode() if isinstance(b, str) else bytes(b)
    return _unescape(b.decode("latin1"), errors, True), len(b)
def _raw_unicode_escape_encode(s, errors="strict"): return "".join([c if ord(c) < 256 else _escape(ord(c)) for c in s]).encode("latin1"), len(s)
def _raw_unicode_escape_decode(b, errors="strict"):
    import re
    s = bytes(b).decode("latin1")
    def one(m):
        if len(m[1]) % 2 == 0: return m[0]
        size = 4 if m[2][0] == "u" else 8
        h = m[2][1:]
        if len(h) < size:
            if errors == "strict": raise UnicodeDecodeError("rawunicodeescape", bytes(b), m.start(), m.end(), f"truncated \\{m[2][0]}{'X' * size}")
            return m[1][:-1] + ("\ufffd" if errors == "replace" else "")
        return m[1][:-1] + chr(int(h[:size], 16)) + h[size:]
    return re.sub(r"(\\+)(u[0-9a-fA-F]{0,4}|U[0-9a-fA-F]{0,8})", one, s), len(b)

# ---- punycode (RFC 3492) and host names
def _adapt(delta, count, first):
    delta = delta // 700 if first else delta // 2
    delta += delta // count
    k = 0
    while delta > 455: delta //= 35; k += 36
    return k + 36 * delta // (delta + 38)
def _punycode(s):
    base = [c for c in s if ord(c) < 128]
    out = base + ["-"] if base else []
    h = b = len(base)
    n, delta, bias = 128, 0, 72
    while h < len(s):
        m = min([ord(c) for c in s if ord(c) >= n])
        delta += (m - n) * (h + 1)
        n = m
        for c in s:
            o = ord(c)
            if o < n: delta += 1
            elif o == n:
                q, k = delta, 36
                while True:
                    t = min(max(k - bias, 1), 26)
                    if q < t: break
                    d = t + (q - t) % (36 - t)
                    out.append("abcdefghijklmnopqrstuvwxyz0123456789"[d])
                    q = (q - t) // (36 - t)
                    k += 36
                out.append("abcdefghijklmnopqrstuvwxyz0123456789"[q])
                bias = _adapt(delta, h + 1, h == b)
                delta = 0
                h += 1
        delta += 1
        n += 1
    return "".join(out)
def _unpunycode(s, errors="strict"):
    i = s.rfind("-")
    out = list(s[:i]) if i >= 0 else []
    s = s[i + 1:].lower()
    n, pos, bias, at = 128, 0, 72, 0
    while at < len(s):
        old, w, k = pos, 1, 36
        while True:
            if at >= len(s):
                if errors == "strict": raise UnicodeDecodeError("punycode", s.encode("latin1", "replace"), at, at + 1, "incomplete punycode string")
                return "".join(out)
            c = s[at]
            at += 1
            d = ord(c) - 97 if "a" <= c <= "z" else ord(c) - 22 if "0" <= c <= "9" else 99
            if d == 99:
                if errors == "strict": raise UnicodeDecodeError("punycode", s.encode("latin1", "replace"), at - 1, at, f"Invalid extended code point '{c}'")
                return "".join(out)
            pos += d * w
            t = min(max(k - bias, 1), 26)
            if d < t: break
            w *= 36 - t
            k += 36
        bias = _adapt(pos - old, len(out) + 1, old == 0)
        n += pos // (len(out) + 1)
        pos %= len(out) + 1
        if n > 0x10FFFF: raise UnicodeError(f"Invalid character U+{n:x}")
        out.insert(pos, chr(n))
        pos += 1
    return "".join(out)
def _to_ascii(label):
    if label.isascii(): r = label
    else:
)VX", R"VX(        import unicodedata
        label = unicodedata.normalize("NFKC", unicodedata.normalize("NFKC", label).casefold())
        r = label if label.isascii() else "xn--" + _punycode(label)
    if not 0 < len(r) < 64: raise UnicodeError("label empty or too long" if r == "" or len(r) >= 64 else "label invalid")
    return r
def _idna_encode(s, errors="strict"):
    if not s: return b"", 0
    labels = "".join(["." if c in "\u3002\uff0e\uff61" else c for c in s]).split(".")
    tail = "." if labels[-1] == "" else ""
    if tail: labels.pop()
    return (".".join([_to_ascii(l) for l in labels]) + tail).encode("ascii"), len(s)
def _idna_decode(b, errors="strict"):
    b = bytes(b)
    return ".".join([_unpunycode(l[4:]) if l[:4].lower() == "xn--" else l for l in b.decode("ascii").split(".")]), len(b)

# ---- bytes to bytes
def _bytes_codec(name, enc, dec): return lambda: _make_info(name, lambda b, errors="strict": (enc(bytes(b)), len(b)), lambda b, errors="strict": (dec(bytes(b)), len(b)), text=False)
def _rot13(s, errors="strict"): return s.translate({c: (c - b + 13) % 26 + b for b in (65, 97) for c in range(b, b + 26)}), len(s)
def _hex_dec(b): import binascii; return binascii.a2b_hex(b)
def _b64_enc(b): import base64; return base64.encodebytes(b)
def _b64_dec(b): import base64; return base64.decodebytes(b)
def _z_enc(b): import zlib; return zlib.compress(b)
def _z_dec(b): import zlib; return zlib.decompress(b)
def _q_enc(b): import quopri; return quopri.encodestring(b, quotetabs=True)
def _q_dec(b): import quopri; return quopri.decodestring(b)
_hex = _bytes_codec("hex", lambda b: b.hex().encode(), _hex_dec)
_b64, _zlib, _quopri = _bytes_codec("base64", _b64_enc, _b64_dec), _bytes_codec("zlib", _z_enc, _z_dec), _bytes_codec("quopri", _q_enc, _q_dec)
_RARE = {"unicodeescape": lambda: _make_info("unicode-escape", _unicode_escape_encode, _unicode_escape_decode), "rawunicodeescape": lambda: _make_info("raw-unicode-escape", _raw_unicode_escape_encode, _raw_unicode_escape_decode),
         "punycode": lambda: _make_info("punycode", lambda s, errors="strict": (_punycode(s).encode("ascii"), len(s)), lambda b, errors="strict": (_unpunycode(bytes(b).decode("ascii", errors), errors), len(b))), "idna": lambda: _make_info("idna", _idna_encode, _idna_decode),
         "rot13": lambda: _make_info("rot13", _rot13, _rot13, text=False), "hex": _hex, "hexcodec": _hex, "base64": _b64, "base64codec": _b64, "zlib": _zlib, "zlibcodec": _zlib, "zip": _zlib, "quopri": _quopri, "quopricodec": _quopri, "quotedprintable": _quopri}
utf_8_encode = lambda s, errors="strict": (s.encode("utf-8", errors), len(s))
def utf_8_decode(b, errors="strict", final=False): return (bytes(b).decode("utf-8", errors), len(b)) if final else _partial(None, "utf-8", bytes(b), errors, lambda d, e: (d.decode("utf-8", e), len(d)))
def latin_1_encode(s, errors="strict"): return s.encode("latin1", errors), len(s)
def latin_1_decode(b, errors="strict"): return bytes(b).decode("latin1", errors), len(b)
def ascii_encode(s, errors="strict"): return s.encode("ascii", errors), len(s)
def ascii_decode(b, errors="strict"): return bytes(b).decode("ascii", errors), len(b)
def make_identity_dict(rng): return {i: i for i in rng}
def make_encoding_map(decoding_map):
    m = {}
    for k, v in decoding_map.items(): m[v] = None if v in m else k
    return m
def charmap_build(decoding_table): return {ord(c): i for i, c in enumerate(decoding_table) if c != "\ufffe"}
def charmap_decode(data, errors="strict", mapping=None):
    if mapping is None: return bytes(data).decode("latin1"), len(data)
    out = []
    for i, b in enumerate(data):
        try: c = mapping[b]
        except LookupError: c = None
        if c is None or c == "\ufffe" or c == 0xFFFE:
            if errors == "ignore": continue
            if errors == "replace": out.append("\ufffd"); continue
            raise UnicodeDecodeError("charmap", bytes(data), i, i + 1, "character maps to <undefined>")
        out.append(chr(c) if isinstance(c, int) else c)
    return "".join(out), len(data)
def charmap_encode(s, errors="strict", mapping=None):
    if mapping is None: return s.encode("latin1", errors), len(s)
    out = bytearray()
    for i, ch in enumerate(s):
        try: b = mapping[ord(ch)]
        except LookupError: b = None
        if b is None:
            if errors == "ignore": continue
            if errors == "replace": out += b"?"; continue
            raise UnicodeEncodeError("charmap", s, i, i + 1, "character maps to <undefined>")
        out += bytes([b]) if isinstance(b, int) else b
    return bytes(out), len(s)
)VX", nullptr};
const char* const M20[] = {R"VX(from _collections_abc import *
from _collections_abc import __all__
)VX", nullptr};
const char* const M21[] = {R"VX(from _collections_abc import *

class deque:
    """List with a gap at the front: both ends in constant time."""
    __slots__ = ("_l", "_h", "maxlen", "__weakref__")
    __hash__ = None
    def __reduce__(self): return type(self), ((),) if self.maxlen is None else ((), self.maxlen), self.__dict__ or None if hasattr(self, "__dict__") else None, iter(list(self))
    def __init__(self, items=(), maxlen=None):
        if maxlen is not None and maxlen < 0: raise ValueError("maxlen must be non-negative")
        self._l, self._h, self.maxlen = list(items), 0, maxlen
        if maxlen is not None and len(self._l) > maxlen: del self._l[:len(self._l) - maxlen]
    def append(self, x):
        self._l.append(x)
        if self.maxlen is not None and len(self._l) - self._h > self.maxlen: self.popleft()
    def appendleft(self, x):
        if self.maxlen == 0: return
        if self._h == 0:
            k = len(self._l) + 8
            self._l[:0] = [None] * k
            self._h = k
        self._h -= 1
        self._l[self._h] = x
        if self.maxlen is not None and len(self._l) - self._h > self.maxlen: self._l.pop()
    def pop(self):
        if len(self._l) == self._h: raise IndexError("pop from an empty deque")
        return self._l.pop()
    def popleft(self):
        l, h = self._l, self._h
        if len(l) == h: raise IndexError("pop from an empty deque")
        x = l[h]
        l[h] = None
        h += 1
        if h > 64 and h * 2 > len(l):
            del l[:h]
            h = 0
        self._h = h
        return x
    def _norm(self):
        if self._h:
            del self._l[:self._h]
            self._h = 0
        return self._l
    def extend(self, items):
        for x in list(items): self.append(x)
    def extendleft(self, items):
        for x in list(items): self.appendleft(x)
    def rotate(self, n=1):
        l = self._norm()
        if l:
            n %= len(l)
            if n: self._l = l[-n:] + l[:-n]
    def clear(self): self._l, self._h = [], 0
    def copy(self): return type(self)(self, self.maxlen)
    __copy__ = copy
    def count(self, x): return self._norm().count(x)
    def index(self, x, *a):
        try: return self._norm().index(x, *a)
        except ValueError: raise ValueError(f"{x!r} is not in deque") from None
    def insert(self, i, x):
        if self.maxlen is not None and len(self) >= self.maxlen: raise IndexError("deque already at its maximum size")
        self._norm().insert(i, x)
    def remove(self, x):
        try: self._norm().remove(x)
        except ValueError: raise ValueError("deque.remove(x): x not in deque") from None
    def reverse(self): self._norm().reverse()
    def __len__(self): return len(self._l) - self._h
    def __bool__(self): return len(self._l) > self._h
    def __getitem__(self, i):
        if isinstance(i, slice): raise TypeError("sequence index must be integer, not 'slice'")
        n = len(self._l) - self._h
        if i < 0: i += n
        if not 0 <= i < n: raise IndexError("deque index out of range")
        return self._l[self._h + i]
    def __setitem__(self, i, v):
        n = len(self._l) - self._h
        if i < 0: i += n
        if not 0 <= i < n: raise IndexError("deque index out of range")
        self._l[self._h + i] = v
    def __delitem__(self, i): del self._norm()[i]
    def __iter__(self):
        n, i = len(self), 0
        while i < len(self):
            yield self._l[self._h + i]
            i += 1
            if len(self) != n: raise RuntimeError("deque mutated during iteration")
    def __reversed__(self): return reversed(self._norm()[:])
    def __contains__(self, x): return x in self._norm()
    def __eq__(self, o): return self._norm() == o._norm() if isinstance(o, deque) else NotImplemented
    def __lt__(self, o): return self._norm() < o._norm() if isinstance(o, deque) else NotImplemented
    def __le__(self, o): return self._norm() <= o._norm() if isinstance(o, deque) else NotImplemented
    def __gt__(self, o): return self._norm() > o._norm() if isinstance(o, deque) else NotImplemented
    def __ge__(self, o): return self._norm() >= o._norm() if isinstance(o, deque) else NotImplemented
    def __add__(self, o):
        if not isinstance(o, deque): raise TypeError(f"can only concatenate deque (not \"{type(o).__name__}\") to deque")
        r = self.copy()
        r.extend(o)
        return r
    def __iadd__(self, o):
        self.extend(o)
        return self
    def __mul__(self, n): return type(self)(self._norm() * n, self.maxlen)
    __rmul__ = __mul__
    def __repr__(self): return f"deque({self._norm()!r}" + (")" if self.maxlen is None else f", maxlen={self.maxlen})")

class defaultdict(dict):
    __slots__ = ("default_factory",)
    def __init__(self, default_factory=None, *a, **kw):
        if default_factory is not None and not callable(default_factory): raise TypeError("first argument must be callable or None")
        super().__init__(*a, **kw)
        self.default_factory = default_factory
    def __missing__(self, k):
        if self.default_factory is None: raise KeyError(k)
        v = self[k] = self.default_factory()
        return v
    def copy(self): return type(self)(self.default_factory, self)
    __copy__ = copy
    def __repr__(self): return f"defaultdict({self.default_factory!r}, {dict.__repr__(self)})"
    def __or__(self, o):
        if not isinstance(o, dict): return NotImplemented
        r = self.copy()
        r.update(o)
        return r

class OrderedDict(dict):
    def move_to_end(self, k, last=True):
        v = self.pop(k)
        if last: self[k] = v
        else:
            rest = list(self.items())
            self.clear()
            self[k] = v
            self.update(rest)
    def popitem(self, last=True):
        if not self: raise KeyError("dictionary is empty")
        if last: return dict.popitem(self)
        k = next(iter(self))
        return k, self.pop(k)
    def copy(self): return type(self)(self)
    __copy__ = copy
    def __eq__(self, o):
        if isinstance(o, OrderedDict): return dict.__eq__(self, o) and list(self) == list(o)
        return dict.__eq__(self, o)
    def __repr__(self): return f"{type(self).__name__}({dict.__repr__(self) if self else ''})"
    @classmethod
    def fromkeys(cls, keys, value=None): return cls([(k, value) for k in keys])

class Counter(dict):
    def __init__(self, iterable=None, /, **kw):
        super().__init__()
        self.update(iterable, **kw)
    def __missing__(self, k): return 0
    def update(self, iterable=None, /, **kw):
        if iterable is not None:
            if hasattr(iterable, "items"):
                for k, n in iterable.items(): self[k] = self.get(k, 0) + n
            else:
                get = self.get
                for k in iterable: self[k] = get(k, 0) + 1
        if kw: self.update(kw)
    def subtract(self, iterable=None, /, **kw):
        if iterable is not None:
            for k, n in (iterable.items() if hasattr(iterable, "items") else ((k, 1) for k in iterable)): self[k] = self.get(k, 0) - n
        if kw: self.subtract(kw)
    def total(self): return sum(self.values())
    def most_common(self, n=None):
        if n is not None and n < len(self) // 4:
            import heapq
            return heapq.nlargest(n, self.items(), key=lambda kv: kv[1])
        r = sorted(self.items(), key=lambda kv: kv[1], reverse=True)
        return r if n is None else r[:n]
    def elements(self):
        for k, n in list(self.items()):
            for _ in range(n): yield k
    @classmethod
    def fromkeys(cls, *a): raise NotImplementedError("Counter.fromkeys() is undefined.  Use Counter(iterable) instead.")
    def copy(self): return type(self)(self)
    __copy__ = copy
    def __delitem__(self, k):
        if k in self: super().__delitem__(k)
    def _merge(self, o, f):
        if not isinstance(o, Counter): return NotImplemented
        r = Counter()
        for k in {**self, **o}:
            n = f(self[k], o[k])
            if n > 0: r[k] = n
        return r
    def __add__(self, o): return self._merge(o, lambda a, b: a + b)
    def __sub__(self, o): return self._merge(o, lambda a, b: a - b)
    def __or__(self, o): return self._merge(o, max)
    def __and__(self, o): return self._merge(o, min)
    def __pos__(self): return self + Counter()
    def __neg__(self): return Counter() - self
    def _set(self, r):
        self.clear()
        dict.update(self, r)
        return self
    def __iadd__(self, o): return self._set(self + o)
    def __isub__(self, o): return self._set(self - o)
    def __ior__(self, o): return self._set(self | o)
    def __iand__(self, o): return self._set(self & o)
    def __eq__(self, o): return all(self[k] == o[k] for c in (self, o) for k in c) if isinstance(o, Counter) else NotImplemented
    def __ne__(self, o): return not self == o
    def __le__(self, o): return all(self[k] <= o[k] for c in (self, o) for k in c) if isinstance(o, Counter) else NotImplemented
    def __lt__(self, o): return self <= o and self != o
    def __ge__(self, o): return all(self[k] >= o[k] for c in (self, o) for k in c) if isinstance(o, Counter) else NotImplemented
    def __gt__(self, o): return self >= o and self != o
    def __repr__(self): return f"{type(self).__name__}({{" + ", ".join([f"{k!r}: {n!r}" for k, n in self.most_common()]) + "})" if self else f"{type(self).__name__}()"

class ChainMap(MutableMapping):
    def __init__(self, *maps): self.maps = list(maps) or [{}]
    def __missing__(self, k): raise KeyError(k)
    def __getitem__(self, k):
        for m in self.maps:
            if k in m: return m[k]
        return self.__missing__(k)
    def get(self, k, default=None): return self[k] if k in self else default
    def _all(self):
        d = {}
        for m in reversed(self.maps): d.update(dict.fromkeys(m))
        return d
    def __len__(self): return len(self._all())
    def __iter__(self): return iter(self._all())
    def __contains__(self, k): return any(k in m for m in self.maps)
    def __bool__(self): return any(self.maps)
    def __repr__(self): return f"ChainMap({', '.join(map(repr, self.maps))})"
    def copy(self): return type(self)(self.maps[0].copy(), *self.maps[1:])
    __copy__ = copy
    def new_child(self, m=None, **kw): return type(self)({**(m or {}), **kw} if m is None or kw else m, *self.maps)
    @property
    def parents(self): return type(self)(*self.maps[1:])
    def __setitem__(self, k, v): self.maps[0][k] = v
    def __delitem__(self, k):
        try: del self.maps[0][k]
        except KeyError: raise KeyError(f"Key not found in the first mapping: {k!r}") from None
    def pop(self, k, *d): return self.maps[0].pop(k, *d)
    def popitem(self): return self.maps[0].popitem()
    def clear(self): self.maps[0].clear()

class UserDict(MutableMapping):
    def __init__(self, d=None, /, **kw):
        self.data = {}
        if d is not None: self.update(d)
        if kw: self.update(kw)
    def __len__(self): return len(self.data)
    def __getitem__(self, k):
        if k in self.data: return self.data[k]
        if hasattr(type(self), "__missing__"): return type(self).__missing__(self, k)
        raise KeyError(k)
    def __setitem__(self, k, v): self.data[k] = v
    def __delitem__(self, k): del self.data[k]
    def __iter__(self): return iter(self.data)
    def __contains__(self, k): return k in self.data
    def __repr__(self): return repr(self.data)
    def __or__(self, o): return type(self)(self.data | (o.data if isinstance(o, UserDict) else o))
    def copy(self): return type(self)(self.data)
class UserList(MutableSequence):
    def __init__(self, l=None): self.data = list(l.data if isinstance(l, UserList) else l or ())
    def __len__(self): return len(self.data)
    def __getitem__(self, i): return type(self)(self.data[i]) if isinstance(i, slice) else self.data[i]
    def __setitem__(self, i, v): self.data[i] = v
    def __delitem__(self, i): del self.data[i]
)VX", R"VX(    def insert(self, i, v): self.data.insert(i, v)
    def __eq__(self, o): return self.data == (o.data if isinstance(o, UserList) else o)
    def __add__(self, o): return type(self)(self.data + list(o))
    def __mul__(self, n): return type(self)(self.data * n)
    def __repr__(self): return repr(self.data)
    def sort(self, **kw): self.data.sort(**kw)
    def copy(self): return type(self)(self)
class UserString(Sequence):
    def __init__(self, s): self.data = str(s)
    def __str__(self): return self.data
    def __repr__(self): return repr(self.data)
    def __len__(self): return len(self.data)
    def __getitem__(self, i): return type(self)(self.data[i])
    def __hash__(self): return hash(self.data)
    def __eq__(self, o): return self.data == (o.data if isinstance(o, UserString) else o)
    def __lt__(self, o): return self.data < (o.data if isinstance(o, UserString) else o)
    def __contains__(self, x): return str(x) in self.data
    def __add__(self, o): return type(self)(self.data + str(o))
    def __radd__(self, o): return type(self)(str(o) + self.data)
    def __getattr__(self, n):
        if n == "data": raise AttributeError(n)
        f = getattr(self.data, n)
        def call(*a, **kw):
            r = f(*a, **kw)
            return type(self)(r) if type(r) is str else r
        return call

def namedtuple(typename, field_names, *, rename=False, defaults=(), module=None):
    if isinstance(field_names, str):
        field_names = field_names.replace(",", " ").split()
    if rename:
        seen = set()
        out = []
        for i, f in enumerate(field_names):
            out.append(f"_{i}" if not f.isidentifier() or f.startswith("_") or f in seen else f)
            seen.add(f)
        field_names = out
    fields = tuple(field_names)
    optional = dict(zip(fields[len(fields) - len(defaults):], defaults))
    names = {f: i for i, f in enumerate(fields)}
    if len(names) != len(fields):
        raise ValueError("Encountered duplicate field name")
    size = len(fields)
    make = tuple.__new__
    class _NT(tuple):
        __slots__ = ()
        __match_args__ = fields
        def __new__(cls, *args, **kw):
            if kw or len(args) != size:
                if len(args) > size:
                    raise TypeError(f"{typename}.__new__() takes {size + 1} positional arguments but {len(args) + 1} were given")
                vals = list(args)
                for f in fields[len(args):]:
                    if f in kw:
                        vals.append(kw.pop(f))
                    elif f in optional:
                        vals.append(optional[f])
                    else:
                        raise TypeError(f"{typename}.__new__() missing 1 required positional argument: '{f}'")
                if kw:
                    raise TypeError(f"{typename}.__new__() got an unexpected keyword argument '{next(iter(kw))}'")
                args = vals
            return make(cls, args)
        def _replace(self, /, **kw):
            d = dict(zip(fields, self))
            for k in kw:
                if k not in d:
                    raise TypeError(f"Got unexpected field names: {[k]!r}")
            d.update(kw)
            return make(type(self), d.values())
        __replace__ = _replace
        def __getnewargs__(self): return tuple(self)
        @classmethod
        def _make(cls, items):
            t = make(cls, items)
            if len(t) != size:
                raise TypeError(f"Expected {size} arguments, got {len(t)}")
            return t
        def _asdict(self): return dict(zip(fields, self))
        def __repr__(self): return typename + "(" + ", ".join([f + "=" + repr(v) for f, v in zip(fields, self)]) + ")"
    for i, f in enumerate(fields):
        if not f.isidentifier() or f.startswith("_"):
            raise ValueError(f"Field names must be valid identifiers and cannot start with an underscore: {f!r}")
        setattr(_NT, f, __tuple_field(i))
    _NT._field_defaults = optional
    _NT._fields = fields
    _NT.__name__ = _NT.__qualname__ = typename
    if module is None:
        import sys
        try: module = sys._getframe(1).f_globals.get("__name__", "__main__")
        except (AttributeError, ValueError): pass
    if module is not None: _NT.__module__ = module
    return _NT
def __getattr__(name):
    if name == "abc":
        import collections.abc as m
        return m
    raise AttributeError(f"module 'collections' has no attribute '{name}'")
)VX", nullptr};
const char* const M22[] = {R"VX(# profile: standard
import threading, queue as _q, time as _time
FIRST_COMPLETED, FIRST_EXCEPTION, ALL_COMPLETED = "FIRST_COMPLETED", "FIRST_EXCEPTION", "ALL_COMPLETED"
class Error(Exception): pass
class CancelledError(Error): pass
class InvalidStateError(Error): pass
class BrokenExecutor(RuntimeError): pass
TimeoutError = TimeoutError
class Future:
    def __init__(self): self._c, self._state, self._r, self._e, self._cb = threading.Condition(threading.Lock()), "PENDING", None, None, []
    def __class_getitem__(cls, i): return cls
    def cancel(self):
        with self._c:
            if self._state in ("RUNNING", "FINISHED"): return False
            self._state = "CANCELLED"
            self._c.notify_all()
        self._call()
        return True
    def cancelled(self): return self._state == "CANCELLED"
    def running(self): return self._state == "RUNNING"
    def done(self): return self._state in ("CANCELLED", "FINISHED")
    def _wait(self, timeout):
        with self._c:
            if not self._c.wait_for(self.done, timeout): raise TimeoutError()
        if self._state == "CANCELLED": raise CancelledError()
    def result(self, timeout=None):
        self._wait(timeout)
        if self._e is not None: raise self._e
        return self._r
    def exception(self, timeout=None):
        self._wait(timeout)
        return self._e
    def add_done_callback(self, fn):
        with self._c:
            if not self.done():
                self._cb.append(fn)
                return
        fn(self)
    def _call(self):
        for fn in self._cb:
            try: fn(self)
            except Exception:
                import traceback
                traceback.print_exc()
    def set_running_or_notify_cancel(self):
        with self._c:
            if self._state == "CANCELLED": return False
            self._state = "RUNNING"
            return True
    def _set(self, r, e):
        with self._c:
            if self.done(): raise InvalidStateError(f"{self._state}: {self!r}")
            self._r, self._e, self._state = r, e, "FINISHED"
            self._c.notify_all()
        self._call()
    def set_result(self, r): self._set(r, None)
    def set_exception(self, e): self._set(None, e)
    def __repr__(self): return f"<Future at {id(self):#x} state={self._state.lower()}>"
class Executor:
    def map(self, fn, *its, timeout=None, chunksize=1, buffersize=None):
        end = None if timeout is None else _time.monotonic() + timeout
        fs = [self.submit(fn, *a) for a in zip(*its)]
        def results():
            for f in fs: yield f.result(None if end is None else end - _time.monotonic())
        return results()
    def __enter__(self): return self
    def __exit__(self, *a): self.shutdown(wait=True)
class ThreadPoolExecutor(Executor):
    _n = 0
    def __init__(self, max_workers=None, thread_name_prefix="", initializer=None, initargs=()):
        if max_workers is None:
            import os
            max_workers = min(32, os.cpu_count() + 4)
        if max_workers <= 0: raise ValueError("max_workers must be greater than 0")
        ThreadPoolExecutor._n += 1
        self._max_workers, self._prefix, self._init = max_workers, thread_name_prefix or f"ThreadPoolExecutor-{ThreadPoolExecutor._n}", (initializer, initargs)
        self._work, self._threads, self._idle, self._shut = _q.SimpleQueue(), [], 0, False
    def _run(self):
        fn, args = self._init
        if fn: fn(*args)
        while True:
            self._idle += 1
            job = self._work.get()
            self._idle -= 1
            if job is None: return
            f, fn, a, kw = job
            if not f.set_running_or_notify_cancel(): continue
            try: r = fn(*a, **kw)
            except BaseException as e: f.set_exception(e)
            else: f.set_result(r)
            job = f = r = None
    def submit(self, fn, /, *a, **kw):
        if self._shut: raise RuntimeError("cannot schedule new futures after shutdown")
        f = Future()
        self._work.put((f, fn, a, kw))
        if self._idle < self._work.qsize() and len(self._threads) < self._max_workers:
            t = threading.Thread(target=self._run, name=f"{self._prefix}_{len(self._threads)}", daemon=True)
            self._threads.append(t)
            t.start()
        return f
    def shutdown(self, wait=True, *, cancel_futures=False):
        if cancel_futures:
            try:
                while True:
                    job = self._work.get_nowait()
                    if job: job[0].cancel()
            except _q.Empty: pass
        if not self._shut:
            self._shut = True
            for _ in self._threads: self._work.put(None)
        if wait:
            for t in self._threads: t.join()
ProcessPoolExecutor = InterpreterPoolExecutor = ThreadPoolExecutor      # work is not spread over processes: the interface is the same
def wait(fs, timeout=None, return_when=ALL_COMPLETED):
    from collections import namedtuple
    fs = set(fs)
    ev = threading.Event()
    def enough():
        d = [f for f in fs if f.done()]
        return len(d) == len(fs) or return_when == FIRST_COMPLETED and d or return_when == FIRST_EXCEPTION and any(not f.cancelled() and f._e is not None for f in d)
    for f in fs: f.add_done_callback(lambda _: enough() and ev.set())
    if not enough(): ev.wait(timeout)
    done = {f for f in fs if f.done()}
    return namedtuple("DoneAndNotDoneFutures", "done not_done")(done, fs - done)
def as_completed(fs, timeout=None):
    fs = set(fs)
    end = None if timeout is None else _time.monotonic() + timeout
    q = _q.SimpleQueue()
    for f in fs: f.add_done_callback(q.put)
    for _ in range(len(fs)):
        try: yield q.get(timeout=None if end is None else max(0, end - _time.monotonic()))
        except _q.Empty: raise TimeoutError(f"{len(fs)} futures unfinished") from None
)VX", nullptr};
const char* const M23[] = {R"VX(# package
)VX", nullptr};
const char* const M24[] = {R"VX(import re as _re, collections as _c
DEFAULTSECT, MAX_INTERPOLATION_DEPTH = "DEFAULT", 10
class Error(Exception):
    def __init__(self, msg=""):
        self.message = msg
        Exception.__init__(self, msg)
    def __str__(self): return self.message
class NoSectionError(Error):
    def __init__(self, section):
        Error.__init__(self, f"No section: {section!r}")
        self.section, self.args = section, (section,)
class DuplicateSectionError(Error):
    def __init__(self, section, source=None, lineno=None):
        Error.__init__(self, (f"While reading from {source!r}" + (f" [line {lineno:2d}]" if lineno is not None else "") + f": section {section!r} already exists") if source is not None else f"Section {section!r} already exists")
        self.section, self.source, self.lineno = section, source, lineno
class DuplicateOptionError(Error):
    def __init__(self, section, option, source=None, lineno=None):
        Error.__init__(self, (f"While reading from {source!r}" + (f" [line {lineno:2d}]" if lineno is not None else "") + f": option {option!r} in section {section!r} already exists") if source is not None else f"Option {option!r} in section {section!r} already exists")
        self.section, self.option, self.source, self.lineno = section, option, source, lineno
class NoOptionError(Error):
    def __init__(self, option, section):
        Error.__init__(self, f"No option {option!r} in section: {section!r}")
        self.option, self.section = option, section
class InterpolationError(Error):
    def __init__(self, option, section, msg):
        Error.__init__(self, msg)
        self.option, self.section = option, section
class InterpolationMissingOptionError(InterpolationError):
    def __init__(self, option, section, rawval, reference):
        super().__init__(option, section, f"Bad value substitution: option {option!r} in section {section!r} contains an interpolation key {reference!r} which is not a valid option name. Raw value: {rawval!r}")
        self.reference = reference
class InterpolationSyntaxError(InterpolationError): pass
class InterpolationDepthError(InterpolationError):
    def __init__(self, option, section, rawval): super().__init__(option, section, f"Recursion limit exceeded in value substitution: option {option!r} in section {section!r} contains an interpolation key which cannot be substituted in {MAX_INTERPOLATION_DEPTH} steps. Raw value: {rawval!r}")
class ParsingError(Error):
    def __init__(self, source, *args):
        super().__init__(f"Source contains parsing errors: {source!r}")
        self.source, self.errors = source, []
    def append(self, lineno, line):
        self.errors.append((lineno, line))
        self.message += f"\n\t[line {lineno:2d}]: {line!r}"
class MissingSectionHeaderError(ParsingError):
    def __init__(self, filename, lineno, line):
        Error.__init__(self, f"File contains no section headers.\nfile: {filename!r}, line: {lineno}\n{line!r}")
        self.source, self.lineno, self.line = filename, lineno, line
class Interpolation:
    def before_get(self, parser, section, option, value, defaults): return value
    def before_set(self, parser, section, option, value): return value
    def before_read(self, parser, section, option, value): return value
    def before_write(self, parser, section, option, value): return value
class BasicInterpolation(Interpolation):
    def before_get(self, parser, section, option, value, defaults): return self._run(parser, option, section, value, defaults, 1)
    def before_set(self, parser, section, option, value):
        t = _re.sub(r"%\([^)]+\)s", "", value.replace("%%", ""))
        if "%" in t: raise ValueError(f"invalid interpolation syntax in {value!r} at position {value.find('%')}")
        return value
    def _run(self, parser, option, section, s, m, depth):
        raw = parser.get(section, option, raw=True, fallback=s)
        if depth > MAX_INTERPOLATION_DEPTH: raise InterpolationDepthError(option, section, raw)
        out = []
        while s:
            k = s.find("%")
            if k < 0: return "".join(out) + s
            out.append(s[:k])
            s = s[k:]
            if s[1:2] == "%": out, s = out + ["%"], s[2:]
            elif s[1:2] == "(":
                x = _re.match(r"%\(([^)]+)\)s", s)
                if not x: raise InterpolationSyntaxError(option, section, f"bad interpolation variable reference {s!r}")
                n, s = parser.optionxform(x.group(1)), s[x.end():]
                if n not in m: raise InterpolationMissingOptionError(option, section, raw, n)
                v = m[n]
                out.append(self._run(parser, option, section, v, m, depth + 1) if "%" in v else v)
            else: raise InterpolationSyntaxError(option, section, f"'%' must be followed by '%' or '(', found: {s!r}")
        return "".join(out)
class ExtendedInterpolation(Interpolation):
    def before_get(self, parser, section, option, value, defaults): return self._run(parser, option, section, value, defaults, 1)
    def before_set(self, parser, section, option, value):
        t = _re.sub(r"\$\{[^}]+\}", "", value.replace("$$", ""))
        if "$" in t: raise ValueError(f"invalid interpolation syntax in {value!r} at position {value.find('$')}")
        return value
    def _run(self, parser, option, section, s, m, depth):
        raw = parser.get(section, option, raw=True, fallback=s)
        if depth > MAX_INTERPOLATION_DEPTH: raise InterpolationDepthError(option, section, raw)
        out = []
        while s:
            k = s.find("$")
            if k < 0: return "".join(out) + s
            out.append(s[:k])
            s = s[k:]
            if s[1:2] == "$": out, s = out + ["$"], s[2:]
            elif s[1:2] == "{":
                x = _re.match(r"\$\{([^}]+)\}", s)
                if not x: raise InterpolationSyntaxError(option, section, f"bad interpolation variable reference {s!r}")
                p, s, sect = x.group(1).split(":"), s[x.end():], section
                try:
                    if len(p) == 1: v = m[parser.optionxform(p[0])]
                    elif len(p) == 2:
                        sect = p[0]
                        v = parser.get(sect, parser.optionxform(p[1]), raw=True)
                    else: raise InterpolationSyntaxError(option, section, "More than one ':' found: " + repr(s))
                except (KeyError, NoSectionError, NoOptionError): raise InterpolationMissingOptionError(option, section, raw, ":".join(p)) from None
                out.append(self._run(parser, option, sect, v, dict(parser.items(sect, raw=True)), depth + 1) if "$" in v else v)
            else: raise InterpolationSyntaxError(option, section, f"'$' must be followed by '$' or '{{', found: {s!r}")
        return "".join(out)
_UNSET = object()
class RawConfigParser(_c.abc.MutableMapping):
    _DEFAULT_INTERPOLATION = Interpolation()
    BOOLEAN_STATES = {"1": True, "yes": True, "true": True, "on": True, "0": False, "no": False, "false": False, "off": False}
    SECTCRE = _re.compile(r"\[(?P<header>.+)\]")
    def __init__(self, defaults=None, dict_type=dict, allow_no_value=False, *, delimiters=("=", ":"), comment_prefixes=("#", ";"), inline_comment_prefixes=None, strict=True, empty_lines_in_values=True, default_section=DEFAULTSECT, interpolation=_UNSET, converters=None, allow_unnamed_section=False):
        self._dict, self._sections, self._defaults, self._no_value = dict_type, dict_type(), dict_type(), allow_no_value
        self._delims, self._comments, self._inline, self._strict, self._empty, self.default_section = tuple(delimiters), tuple(comment_prefixes or ()), tuple(inline_comment_prefixes or ()), strict, empty_lines_in_values, default_section
        self._interp = self._DEFAULT_INTERPOLATION if interpolation is _UNSET else interpolation or Interpolation()
        self.converters = {"int": int, "float": float, "boolean": self._bool, **(converters or {})}
        for n, f in (converters or {}).items(): setattr(self, "get" + n, lambda section, option, *, raw=False, vars=None, fallback=_UNSET, _f=f: self._conv(section, _f, option, raw, vars, fallback))
        if defaults: self.read_dict({default_section: defaults})
    def optionxform(self, s): return s.lower()
    def defaults(self): return self._defaults
    def sections(self): return list(self._sections)
    def add_section(self, s):
        if s == self.default_section: raise ValueError(f"Invalid section name: {s!r}")
        if s in self._sections: raise DuplicateSectionError(s)
        self._sections[s] = self._dict()
    def has_section(self, s): return s in self._sections
    def options(self, s):
        if s not in self._sections: raise NoSectionError(s)
        return list({**self._sections[s], **self._defaults})
    def has_option(self, s, o):
        o = self.optionxform(o)
        if not s or s == self.default_section: return o in self._defaults
        return s in self._sections and (o in self._sections[s] or o in self._defaults)
    def read(self, filenames, encoding=None):
        out = []
        for f in [filenames] if isinstance(filenames, (str, bytes)) or hasattr(filenames, "__fspath__") else filenames:
            try:
                with open(f, encoding=encoding) as fp: self._read(fp, str(f))
            except OSError: continue
            out.append(f)
        return out
    def read_file(self, f, source=None): self._read(f, source or getattr(f, "name", "<???>"))
    def read_string(self, s, source="<string>"): self._read(s.splitlines(True), source)
    def read_dict(self, d, source="<dict>"):
        seen = set()
        for s, kv in d.items():
            s = str(s)
            if s != self.default_section and s not in self._sections: self.add_section(s)
            elif self._strict and s in seen: raise DuplicateSectionError(s)
            seen.add(s)
            for k, v in kv.items(): self.set(s, self.optionxform(str(k)), None if v is None else str(v))
    def _read(self, lines, source):
        cur, name, opt, indent, bad, seen, defaults = None, None, None, 0, None, set(), self._defaults
        delim = "|".join(_re.escape(d) for d in self._delims)
        pat = _re.compile(rf"(?P<k>.*?)\s*(?:(?P<d>{delim})\s*(?P<v>.*))?$" if self._no_value else rf"(?P<k>.*?)\s*(?P<d>{delim})\s*(?P<v>.*)$")
        def text(l):
            s = l.strip()
            if s.startswith(self._comments) and self._comments: return None
            for p in self._inline:
                k = -1
                while (k := l.find(p, k + 1)) >= 0:
                    if k == 0 or l[k - 1].isspace():
                        l = l[:k]
                        break
            return l.strip()
        for n, line in enumerate(lines, 1):
            v = text(line)
            if v is None or not v:
                if v is not None and self._empty and cur is not None and opt and cur.get(opt) is not None and not line.strip(): cur[opt].append("")
                elif not self._empty and v is not None: indent = 10 ** 9
                continue
            ind = len(line) - len(line.lstrip())
            if cur is not None and opt and ind > indent:
                if cur[opt] is None: raise ParsingError(source)
                cur[opt].append(v)
                continue
            indent = ind
            m = self.SECTCRE.match(v)
            if m:
                name = m.group("header")
                if name == self.default_section: cur = self._defaults
                elif name in self._sections:
                    if self._strict and name in seen: raise DuplicateSectionError(name, source, n)
                    cur = self._sections[name]
                else: cur = self._sections[name] = self._dict()
                seen.add(name)
                opt = None
            elif cur is None: raise MissingSectionHeaderError(source, n, line)
            else:
                m = pat.match(v)
                if not m or not m.group("k"):
                    bad = bad or ParsingError(source)
)VX", R"VX(                    bad.append(n, line)
                    continue
                opt = self.optionxform(m.group("k").rstrip())
                if self._strict and (name, opt) in seen: raise DuplicateOptionError(name, opt, source, n)
                seen.add((name, opt))
                cur[opt] = None if m.group("d") is None else [m.group("v").strip()]
        for s, d in [(self.default_section, self._defaults)] + list(self._sections.items()):
            for k, v in d.items():
                if isinstance(v, list): d[k] = self._interp.before_read(self, s, k, "\n".join(v).rstrip())
        if bad: raise bad
    def _values(self, s, vars):
        if s != self.default_section and s not in self._sections: raise NoSectionError(s)
        return _c.ChainMap({self.optionxform(k): None if v is None else str(v) for k, v in (vars or {}).items()}, self._sections.get(s, {}), self._defaults)
    def get(self, section, option, *, raw=False, vars=None, fallback=_UNSET):
        try: d = self._values(section, vars)
        except NoSectionError:
            if fallback is _UNSET: raise
            return fallback
        o = self.optionxform(option)
        if o not in d:
            if fallback is _UNSET: raise NoOptionError(o, section)
            return fallback
        return d[o] if raw or d[o] is None else self._interp.before_get(self, section, o, d[o], d)
    def _conv(self, s, f, o, raw=False, vars=None, fallback=_UNSET):
        try: v = self.get(s, o, raw=raw, vars=vars)
        except (NoSectionError, NoOptionError):
            if fallback is _UNSET: raise
            return fallback
        return f(v)
    def getint(self, s, o, *, raw=False, vars=None, fallback=_UNSET): return self._conv(s, int, o, raw, vars, fallback)
    def getfloat(self, s, o, *, raw=False, vars=None, fallback=_UNSET): return self._conv(s, float, o, raw, vars, fallback)
    def getboolean(self, s, o, *, raw=False, vars=None, fallback=_UNSET): return self._conv(s, self._bool, o, raw, vars, fallback)
    def _bool(self, v):
        if v.lower() not in self.BOOLEAN_STATES: raise ValueError("Not a boolean: %s" % v)
        return self.BOOLEAN_STATES[v.lower()]
    def items(self, section=_UNSET, raw=False, vars=None):
        if section is _UNSET: return [(s, self[s]) for s in self]
        d = self._values(section, vars)
        keys = list({**self._defaults, **self._sections.get(section, {}), **d.maps[0]})
        return [(k, d[k] if raw or d[k] is None else self._interp.before_get(self, section, k, d[k], d)) for k in keys]
    def set(self, section, option, value=None):
        if value: value = self._interp.before_set(self, section, option, value)
        if not section or section == self.default_section: d = self._defaults
        elif section in self._sections: d = self._sections[section]
        else: raise NoSectionError(section)
        d[self.optionxform(option)] = value
    def write(self, f, space_around_delimiters=True):
        d = f" {self._delims[0]} " if space_around_delimiters else self._delims[0]
        for s, kv in ([(self.default_section, self._defaults)] if self._defaults else []) + list(self._sections.items()):
            f.write(f"[{s}]\n")
            for k, v in kv.items():
                v = self._interp.before_write(self, s, k, v)
                f.write(k + (d + str(v).replace("\n", "\n\t") if v is not None or not self._no_value else "") + "\n")
            f.write("\n")
    def remove_option(self, s, o):
        if s == self.default_section: d = self._defaults
        elif s in self._sections: d = self._sections[s]
        else: raise NoSectionError(s)
        return d.pop(self.optionxform(o), _UNSET) is not _UNSET
    def remove_section(self, s): return self._sections.pop(s, None) is not None
    def __getitem__(self, s):
        if s != self.default_section and s not in self._sections: raise KeyError(s)
        return SectionProxy(self, s)
    def __setitem__(self, s, v):
        if s in self and isinstance(v, SectionProxy) and v._parser is self and v._name == s: return
        if s == self.default_section: self._defaults.clear()
        elif s in self._sections: self._sections[s].clear()
        self.read_dict({s: v})
    def __delitem__(self, s):
        if s == self.default_section: raise ValueError("Cannot remove the default section.")
        if not self.remove_section(s): raise KeyError(s)
    def __contains__(self, s): return s == self.default_section or s in self._sections
    def __len__(self): return len(self._sections) + 1
    def __iter__(self): return iter([self.default_section] + list(self._sections))
class ConfigParser(RawConfigParser):
    _DEFAULT_INTERPOLATION = BasicInterpolation()
    def set(self, section, option, value=None):
        if not isinstance(option, str): raise TypeError("option keys must be strings")
        if not isinstance(value, str) and not (value is None and self._no_value): raise TypeError("option values must be strings")
        super().set(section, option, value)
    def add_section(self, s):
        if not isinstance(s, str): raise TypeError("section names must be strings")
        super().add_section(s)
class SectionProxy(_c.abc.MutableMapping):
    def __init__(self, parser, name): self._parser, self._name = parser, name
    name, parser = property(lambda s: s._name), property(lambda s: s._parser)
    def __getitem__(self, k):
        if not self._parser.has_option(self._name, k): raise KeyError(k)
        return self._parser.get(self._name, k)
    def __setitem__(self, k, v):
        if not isinstance(v, str) and not (v is None and self._parser._no_value): raise TypeError("option values must be strings")
        self._parser.set(self._name, k, v)
    def __delitem__(self, k):
        if not self._parser.has_option(self._name, k) or not self._parser.remove_option(self._name, k): raise KeyError(k)
    def __contains__(self, k): return self._parser.has_option(self._name, k)
    def _options(self): return self._parser.options(self._name) if self._name != self._parser.default_section else list(self._parser.defaults())
    def __len__(self): return len(self._options())
    def __iter__(self): return iter(self._options())
    def get(self, option, fallback=None, *, raw=False, vars=None, _impl=None, **kw): return self._parser.get(self._name, option, raw=raw, vars=vars, fallback=fallback)
    def __getattr__(self, n):
        if not n.startswith("get"): raise AttributeError(n)
        f = getattr(self._parser, n)
        return lambda option, fallback=None, **kw: f(self._name, option, fallback=fallback, **kw)
    def __repr__(self): return f"<Section: {self._name}>"
)VX", nullptr};
const char* const M25[] = {R"VX(from functools import wraps

class AbstractContextManager:
    def __enter__(self): return self
    def __exit__(self, t, v, tb): return None

class ContextDecorator:
    def __call__(self, func):
        @wraps(func)
        def inner(*args, **kw):
            with self:
                return func(*args, **kw)
        return inner

class _GeneratorContext(ContextDecorator):
    def __init__(self, func, args, kw):
        self.func, self.args, self.kw = func, args, kw
        self.gen = func(*args, **kw)
    def __call__(self, func):
        @wraps(func)
        def inner(*args, **kw):
            with _GeneratorContext(self.func, self.args, self.kw):
                return func(*args, **kw)
        return inner
    def __enter__(self):
        try:
            return next(self.gen)
        except StopIteration:
            raise RuntimeError("generator didn't yield") from None
    def __exit__(self, kind, value, tb):
        if kind is None:
            try:
                next(self.gen)
            except StopIteration:
                return False
            raise RuntimeError("generator didn't stop")
        if value is None:
            value = kind()
        try:
            self.gen.throw(value)
        except StopIteration as e:
            return e is not value
        except BaseException as e:
            if e is value:
                return False
            raise
        raise RuntimeError("generator didn't stop after throw()")

def contextmanager(func):
    @wraps(func)
    def helper(*args, **kw):
        return _GeneratorContext(func, args, kw)
    return helper

class closing:
    def __init__(self, thing): self.thing = thing
    def __enter__(self): return self.thing
    def __exit__(self, *exc): self.thing.close()

class suppress:
    def __init__(self, *exceptions): self._exceptions = exceptions
    def __enter__(self): return None
    def __exit__(self, kind, value, tb):
        if kind is None: return False
        if issubclass(kind, self._exceptions): return True
        if issubclass(kind, BaseExceptionGroup):
            rest = value.split(self._exceptions)[1]
            if rest is None: return True
            raise rest
        return False

class nullcontext:
    def __init__(self, enter_result=None): self.enter_result = enter_result
    def __enter__(self): return self.enter_result
    def __exit__(self, *exc): return None
    async def __aenter__(self): return self.enter_result
    async def __aexit__(self, *exc): return None

class aclosing:
    def __init__(self, thing): self.thing = thing
    async def __aenter__(self): return self.thing
    async def __aexit__(self, *exc): await self.thing.aclose()

class AbstractAsyncContextManager:
    async def __aenter__(self): return self
    async def __aexit__(self, t, v, tb): return None

class _AsyncGeneratorContext:
    def __init__(self, func, args, kw):
        self.func, self.args, self.kw = func, args, kw
        self.gen = func(*args, **kw)
    def __call__(self, func):
        @wraps(func)
        async def inner(*args, **kw):
            async with _AsyncGeneratorContext(self.func, self.args, self.kw):
                return await func(*args, **kw)
        return inner
    async def __aenter__(self):
        try: return await self.gen.__anext__()
        except StopAsyncIteration: raise RuntimeError("generator didn't yield") from None
    async def __aexit__(self, kind, value, tb):
        if kind is None:
            try: await self.gen.__anext__()
            except StopAsyncIteration: return False
            raise RuntimeError("generator didn't stop")
        try: await self.gen.athrow(kind() if value is None else value)
        except StopAsyncIteration as e: return e is not value
        except BaseException as e:
            if e is value: return False
            raise
        raise RuntimeError("generator didn't stop after athrow()")
def asynccontextmanager(func):
    @wraps(func)
    def helper(*args, **kw): return _AsyncGeneratorContext(func, args, kw)
    return helper

class _Redirect:
    def __init__(self, target): self._target, self._old = target, []
    def __enter__(self):
        import sys
        self._old.append(getattr(sys, self._name))
        setattr(sys, self._name, self._target)
        return self._target
    def __exit__(self, *exc):
        import sys
        setattr(sys, self._name, self._old.pop())
class redirect_stdout(_Redirect): _name = "stdout"
class redirect_stderr(_Redirect): _name = "stderr"
class chdir:
    def __init__(self, path): self.path, self._old = path, []
    def __enter__(self):
        import os
        self._old.append(os.getcwd())
        os.chdir(self.path)
    def __exit__(self, *exc):
        import os
        os.chdir(self._old.pop())

class ExitStack:
    def __init__(self): self._calls = []
    def enter_context(self, cm):
        r = cm.__enter__()
        self._calls.append(cm.__exit__)
        return r
    def push(self, exit):
        self._calls.append(exit.__exit__ if hasattr(exit, "__exit__") else exit)
        return exit
    def callback(self, f, *args, **kw):
        def run(t, v, tb):
            f(*args, **kw)
        self._calls.append(run)
        return f
    def pop_all(self):
        s = ExitStack()
        s._calls, self._calls = self._calls, []
        return s
    def close(self): self.__exit__(None, None, None)
    def __enter__(self): return self
    def __exit__(self, kind, value, tb):
        original = value
        while self._calls:
            f = self._calls.pop()
            try:
                if f(kind, value, tb):
                    kind = value = None
            except BaseException as e:
                kind, value = type(e), e
        if value is not None and value is not original:
            raise value
        return original is not None and value is None

class AsyncExitStack(ExitStack):
    async def enter_async_context(self, cm):
        r = await cm.__aenter__()
        self._calls.append(("async", cm.__aexit__))
        return r
    def push_async_exit(self, exit):
        self._calls.append(("async", exit.__aexit__ if hasattr(exit, "__aexit__") else exit))
        return exit
    def push_async_callback(self, f, *args, **kw):
        async def run(t, v, tb): await f(*args, **kw)
        self._calls.append(("async", run))
        return f
    async def aclose(self): await self.__aexit__(None, None, None)
    async def __aenter__(self): return self
    async def __aexit__(self, kind, value, tb):
        original = value
        while self._calls:
            f = self._calls.pop()
            try:
                if (await f[1](kind, value, tb) if isinstance(f, tuple) else f(kind, value, tb)): kind = value = None
            except BaseException as e: kind, value = type(e), e
        if value is not None and value is not original: raise value
        return original is not None and value is None
)VX", nullptr};
const char* const M26[] = {R"VX(_current = [{}]
_missing = object()
class Token:
    MISSING = _missing
    def __init__(self, var, old): self.var, self.old_value = var, old
    def __enter__(self): return self
    def __exit__(self, *a): self.var.reset(self)
class ContextVar:
    def __init__(self, name, *, default=_missing): self.name, self._default = name, default
    def get(self, default=_missing):
        v = _current[0].get(self, _missing)
        if v is not _missing: return v
        if default is not _missing: return default
        if self._default is not _missing: return self._default
        raise LookupError(self)
    def set(self, value):
        old = _current[0].get(self, _missing)
        _current[0] = {**_current[0], self: value}
        return Token(self, old)
    def reset(self, token):
        d = dict(_current[0])
        if token.old_value is _missing: d.pop(self, None)
        else: d[self] = token.old_value
        _current[0] = d
    def __repr__(self): return f"<ContextVar name={self.name!r}>"
    @classmethod
    def __class_getitem__(cls, i): return cls
class Context:
    def __init__(self): self._d = {}
    def run(self, fn, *a, **kw):
        saved = _current[0]
        _current[0] = self._d
        try: return fn(*a, **kw)
        finally:
            self._d = _current[0]
            _current[0] = saved
    def copy(self):
        c = Context()
        c._d = self._d
        return c
    def __getitem__(self, v): return self._d[v]
    def __contains__(self, v): return v in self._d
    def __iter__(self): return iter(self._d)
    def __len__(self): return len(self._d)
    def get(self, v, default=None): return self._d.get(v, default)
    def items(self): return self._d.items()
    def keys(self): return self._d.keys()
    def values(self): return self._d.values()
def copy_context():
    c = Context()
    c._d = _current[0]
    return c
)VX", nullptr};
const char* const M27[] = {R"VX(# Shallow and deep copies.
from copyreg import _object__reduce_ex__ as _reduce_any, dispatch_table, _restore, __newobj__
__all__ = ["Error", "copy", "deepcopy", "replace"]
class Error(Exception): pass
error = Error

_ATOMS = {type(None), int, float, bool, str, bytes, range, type, type(Ellipsis), type(NotImplemented), type(len), type(lambda: 0)}
_CONTAINERS = {list, dict, set, bytearray}
def copy(x):
    cls = type(x)
    if cls in _ATOMS or cls is tuple or cls is frozenset or isinstance(x, type): return x
    if cls in _CONTAINERS: return x.copy()
    f = getattr(cls, "__copy__", None)
    if f is not None: return x.__copy__()
    return _rebuild(x, _reduced(x, cls), None, None)

def _reduced(x, cls):
    f = dispatch_table.get(cls)
    if f is not None: return f(x)
    if cls.__name__ in ("complex", "slice", "property", "Pattern", "ref", "module") and cls.__module__ in ("builtins", "re", "weakref") and cls.__name__ not in ("module",): return ""
    f = getattr(x, "__reduce_ex__", None)
    return f(4) if f is not None else _reduce_any(x, 4)

def deepcopy(x, memo=None, _nil=[]):
    cls = type(x)
    if cls in _ATOMS: return x
    if memo is None: memo = {}
    key = id(x)
    y = memo.get(key, _nil)
    if y is not _nil: return y
    if cls is list:
        y = memo[key] = []
        for v in x: y.append(deepcopy(v, memo))
    elif cls is dict:
        y = memo[key] = {}
        for k, v in x.items(): y[deepcopy(k, memo)] = deepcopy(v, memo)
    elif cls is tuple:
        y = [deepcopy(v, memo) for v in x]
        if key in memo: return memo[key]                # the tuple contains itself through a list
        for a, b in zip(x, y):
            if a is not b: y = tuple(y); break
        else: y = x
    elif isinstance(x, type): return x
    else:
        f = getattr(cls, "__deepcopy__", None)
        y = x.__deepcopy__(memo) if f is not None else _rebuild(x, _reduced(x, cls), memo, deepcopy)
    if y is not x:
        memo[key] = y
        memo.setdefault(id(memo), []).append(x)         # x lives as long as the memo: its id stays unique
    return y

def _rebuild(x, r, memo, deep):
    if isinstance(r, str): return x
    func, args, state, items, pairs, setter = (tuple(r) + (None,) * 4)[:6]
    if deep: args = [deep(a, memo) for a in args]
    y = func(*args)
    if deep: memo[id(x)] = y
    if state is not None:
        if deep: state = deep(state, memo)
        if setter is not None: setter(y, state)
        else: _restore(y, state)
    if items is not None:
        for v in items: y.append(deep(v, memo) if deep else v)
    if pairs is not None:
        for k, v in pairs:
            if deep: y[deep(k, memo)] = deep(v, memo)
            else: y[k] = v
    return y

def replace(obj, /, **changes):
    f = getattr(type(obj), "__replace__", None)
    if f is None: raise TypeError(f"replace() does not support {type(obj).__name__} objects")
    return f(obj, **changes)
)VX", nullptr};
const char* const M28[] = {R"VX(# How objects are taken apart and put together again: used by copy and pickle.
__all__ = ["pickle", "constructor", "add_extension", "remove_extension", "clear_extension_cache"]
dispatch_table = {}

def pickle(ob_type, pickle_function, constructor_ob=None):
    if not callable(pickle_function): raise TypeError("reduction functions must be callable")
    dispatch_table[ob_type] = pickle_function
    if constructor_ob is not None: constructor(constructor_ob)
def constructor(object):
    if not callable(object): raise TypeError("constructors must be callable")

def __newobj__(cls, *args): return cls.__new__(cls, *args)
def __newobj_ex__(cls, args, kwargs): return cls.__new__(cls, *args, **kwargs)
def _reconstructor(cls, base, state):
    if base is object: return object.__new__(cls)
    obj = base.__new__(cls, state)
    if base.__init__ != object.__init__: base.__init__(obj, state)
    return obj

_PLAIN = (int, float, bool, str, bytes, bytearray, tuple, list, dict, set, frozenset)
def _slotnames(cls):
    names = []
    for c in cls.__mro__:
        slots = c.__dict__.get("__slots__", ()) if c not in _PLAIN and c is not object else ()
        for n in (slots,) if isinstance(slots, str) else slots:
            if n in ("__dict__", "__weakref__"): continue
            if n.startswith("__") and not n.endswith("__"):
                stripped = c.__name__.lstrip("_")
                if stripped: n = f"_{stripped}{n}"
            if n not in names: names.append(n)
    return names
def _own_dict(obj):
    try: return dict(obj.__dict__)
    except AttributeError: return None
def _object__getstate__(obj):
    state = _own_dict(obj) or None
    cls = type(obj)
    if cls in _PLAIN or obj is None: return None
    slots = {n: getattr(obj, n) for n in _slotnames(cls) if hasattr(obj, n)}
    if slots and state: state = {k: v for k, v in state.items() if k not in slots} or None
    return (state, slots) if slots else state

def _cannot(obj): raise TypeError(f"cannot pickle '{type(obj).__name__}' object")
def _object__reduce__(obj): return _object__reduce_ex__(obj, 0)
def _object__reduce_ex__(obj, protocol):
    cls = type(obj)
    own = getattr(cls, "__reduce__", None)
    if own is not None and cls not in _PLAIN and own is not object.__reduce__ and getattr(own, "__name__", "") == "__reduce__" and any(["__reduce__" in c.__dict__ for c in cls.__mro__ if c is not object and c not in _PLAIN]):
        return obj.__reduce__()
    if isinstance(obj, BaseException):
        return (cls, obj.args, state) if (state := _own_dict(obj)) else (cls, obj.args)
    if isinstance(obj, (set, frozenset)): return cls, (list(obj),), obj.__getstate__()
    if cls is range: return range, (obj.start, obj.stop, obj.step)
    if cls is slice: return slice, (obj.start, obj.stop, obj.step)
    if cls is complex: return complex, (obj.real, obj.imag)
    if obj is None or obj is NotImplemented or obj is Ellipsis: _cannot(obj)
    if isinstance(obj, bytearray): return bytearray, (bytes(obj),) if obj else (), obj.__getstate__()
    kind = cls.__name__
    if kind == "method" and cls.__module__ == "builtins": return getattr, (obj.__self__, obj.__func__.__name__)
    if cls.__module__ == "builtins" and cls not in _PLAIN:
        if kind in ("list_iterator", "tuple_iterator", "str_iterator", "iterator", "map", "filter", "zip", "enumerate", "generator", "function", "module", "type", "builtin_function_or_method", "dict_keys", "dict_values", "dict_items", "property", "staticmethod", "classmethod", "code", "frame", "traceback", "mappingproxy", "memoryview", "coroutine", "super"): _cannot(obj)
    if protocol < 2:
        for base in cls.__mro__:
            if base in _PLAIN: break
        else: base = object
        if base is cls: _cannot(obj)
        if _slotnames(cls) and type(obj).__getstate__ is object.__getstate__: raise TypeError(f"a class that defines __slots__ without defining __getstate__ cannot be pickled with protocol {protocol}")
        state = obj.__getstate__()
        args = (cls, base, None if base is object else base(obj))
        return (_reconstructor, args, state) if state else (_reconstructor, args)
    args, kwargs = (), None
    if hasattr(cls, "__getnewargs_ex__"):
        new = obj.__getnewargs_ex__()
        if not isinstance(new, tuple) or len(new) != 2: raise TypeError(f"__getnewargs_ex__ should return a tuple, not '{type(new).__name__}'" if not isinstance(new, tuple) else f"__getnewargs_ex__ should return a tuple of length 2, not {len(new)}")
        args, kwargs = new
        if not isinstance(args, tuple): raise TypeError(f"first item of the tuple returned by __getnewargs_ex__ must be a tuple, not '{type(args).__name__}'")
        if not isinstance(kwargs, dict): raise TypeError(f"second item of the tuple returned by __getnewargs_ex__ must be a dict, not '{type(kwargs).__name__}'")
    elif hasattr(cls, "__getnewargs__"):
        args = obj.__getnewargs__()
        if not isinstance(args, tuple): raise TypeError(f"__getnewargs__ should return a tuple, not '{type(args).__name__}'")
    else:
        for base in (int, float, str, bytes, tuple):
            if isinstance(obj, base): args = (base(obj),); break
    state = obj.__getstate__()
    items = iter(list(obj)) if isinstance(obj, list) else None
    pairs = iter(list(obj.items())) if isinstance(obj, dict) else None
    if kwargs: return __newobj_ex__, (cls, args, kwargs), state, items, pairs
    return __newobj__, (cls,) + args, state, items, pairs

_extension_registry, _inverted_registry, _extension_cache = {}, {}, {}
def add_extension(module, name, code):
    code = int(code)
    if not 1 <= code <= 0x7FFFFFFF: raise ValueError("code out of range")
    key = module, name
    if _extension_registry.get(key) == code and _inverted_registry.get(code) == key: return
    if key in _extension_registry: raise ValueError(f"key {key} is already registered with code {_extension_registry[key]}")
    if code in _inverted_registry: raise ValueError(f"code {code} is already in use for key {_inverted_registry[code]}")
    _extension_registry[key], _inverted_registry[code] = code, key
def remove_extension(module, name, code):
    key = module, name
    if _extension_registry.get(key) != code or _inverted_registry.get(code) != key: raise ValueError(f"key {key} is not registered with code {code}")
    del _extension_registry[key], _inverted_registry[code]
    _extension_cache.pop(code, None)
def clear_extension_cache(): _extension_cache.clear()

def _restore(obj, state):
    """Gives a new object the state that __getstate__ returned."""
    f = getattr(obj, "__setstate__", None)
    if f is not None: f(state); return
    slots = None
    if isinstance(state, tuple) and len(state) == 2: state, slots = state
    for d in (state, slots):
        for k, v in (d or {}).items(): object.__setattr__(obj, k, v)
)VX", nullptr};
const char* const M29[] = {R"VX(QUOTE_MINIMAL, QUOTE_ALL, QUOTE_NONNUMERIC, QUOTE_NONE = 0, 1, 2, 3
class Error(Exception): pass

def reader(lines, dialect="excel", *, delimiter=",", quotechar='"', skipinitialspace=False, **kw):
    row = []
    field = []
    quoted = started = False            # inside quotes / the record has begun
    for line in lines:
        i = 0
        n = len(line)
        begin = not started
        started = True
        while i < n:
            c = line[i]
            if quoted:
                if c == quotechar:
                    if i + 1 < n and line[i + 1] == quotechar:
                        field.append(c)
                        i += 1
                    else:
                        quoted = False
                else:
                    field.append(c)
            elif c == quotechar and not field:
                quoted = True
            elif c == delimiter:
                row.append("".join(field))
                field = []
            elif c == "\n" or c == "\r":
                break
            elif not (skipinitialspace and c == " " and not field):
                field.append(c)
            i += 1
        if quoted:
            continue
        if line.strip("\r\n") == "" and begin:
            yield []
        else:
            row.append("".join(field))
            yield row
        row = []
        field = []
        started = False
    if quoted:
        row.append("".join(field))
        yield row

class writer:
    def __init__(self, f, dialect="excel", *, delimiter=",", quotechar='"', lineterminator="\r\n", quoting=0, **kw):
        self._f, self._d, self._q, self._t, self._quoting = f, delimiter, quotechar, lineterminator, quoting
    def _cell(self, v, only):
        s = "" if v is None else str(v)
        number = isinstance(v, (int, float))
        need = self._quoting == 1 or self._quoting == 2 and not number
        if self._quoting != 3 and (need or self._d in s or self._q in s or "\n" in s or "\r" in s or only and s == ""):
            return self._q + s.replace(self._q, self._q * 2) + self._q
        return s
    def writerow(self, row):
        row = list(row)
        return self._f.write(self._d.join([self._cell(v, len(row) == 1) for v in row]) + self._t)
    def writerows(self, rows):
        for r in rows:
            self.writerow(r)

class DictReader:
    def __init__(self, f, fieldnames=None, restkey=None, restval=None, **kw):
        self._r = reader(f, **kw)
        self._names = fieldnames
        self.restkey, self.restval = restkey, restval
    @property
    def fieldnames(self):
        if self._names is None:
            self._names = next(self._r, None)
        return self._names
    def __iter__(self):
        names = self.fieldnames
        for row in self._r:
            if not row:
                continue
            d = dict(zip(names, row))
            if len(row) > len(names):
                d[self.restkey] = row[len(names):]
            for k in names[len(row):]:
                d[k] = self.restval
            yield d

class DictWriter:
    def __init__(self, f, fieldnames, restval="", extrasaction="raise", **kw):
        self.fieldnames, self.restval, self.extrasaction = fieldnames, restval, extrasaction
        self._w = writer(f, **kw)
    def writeheader(self): return self._w.writerow(self.fieldnames)
    def writerow(self, d):
        extra = [k for k in d if k not in self.fieldnames]
        if extra and self.extrasaction == "raise":
            raise ValueError("dict contains fields not in fieldnames: " + ", ".join([repr(k) for k in extra]))
        return self._w.writerow([d.get(k, self.restval) for k in self.fieldnames])
    def writerows(self, rows):
        for r in rows:
            self.writerow(r)
)VX", nullptr};
const char* const M30[] = {R"VX(# Classes that mostly hold data. The methods are generated as source and compiled once, so they run as fast as hand-written ones.
class _Missing:
    def __repr__(self): return "<dataclasses._MISSING_TYPE object>"
MISSING = _Missing()
class _KwOnly:
    def __repr__(self): return "<dataclasses._KW_ONLY_TYPE object>"
KW_ONLY = _KwOnly()
KW_ONLY.__name__ = "KW_ONLY"
class InitVar:
    def __init__(self, type): self.type = type
    def __class_getitem__(cls, item): return InitVar(item)
    def __repr__(self): return f"dataclasses.InitVar[{getattr(self.type, '__name__', None) or repr(self.type)}]"
class FrozenInstanceError(AttributeError): pass
class _Factory:
    def __repr__(self): return "<factory>"
_FACTORY = _Factory()

class Field:
    def __init__(self, default, default_factory, init, repr, hash, compare, metadata, kw_only, doc=None):
        self.name = self.type = None
        self.default, self.default_factory, self.init, self.repr, self.hash, self.compare, self.metadata, self.kw_only, self.doc = default, default_factory, init, repr, hash, compare, metadata, kw_only, doc
        self._initvar, self._field_type = False, "_FIELD"
    def __repr__(self): return f"Field(name={self.name!r},type={self.type!r},default={self.default!r},default_factory={self.default_factory!r},init={self.init!r},repr={self.repr!r},hash={self.hash!r},compare={self.compare!r},metadata=mappingproxy({self.metadata!r}),kw_only={self.kw_only!r},_field_type={self._field_type})"
class _Params:
    def __init__(self, **kw): self.__dict__.update(kw)
    def __repr__(self): return "_DataclassParams(" + ",".join([f"{k}={v!r}" for k, v in self.__dict__.items()]) + ")"

def field(*, default=MISSING, default_factory=MISSING, init=True, repr=True, hash=None, compare=True, metadata=None, kw_only=MISSING, doc=None):
    if default is not MISSING and default_factory is not MISSING:
        raise ValueError("cannot specify both default and default_factory")
    return Field(default, default_factory, init, repr, hash, compare, metadata or {}, kw_only, doc)

def _kind(t):
    """Name of a type: ClassVar, InitVar and KW_ONLY are special."""
    if isinstance(t, str): return t.strip("'\" ").split("[")[0].split(".")[-1]
    if isinstance(t, InitVar): return "InitVar"
    form = getattr(t, "_form", None) or t
    return getattr(form, "_name", None) or getattr(form, "__name__", "") or ""
def _collect(cls, kw_only):
    out = {}
    for base in reversed(cls.__mro__[1:]):
        for f in base.__dict__.get("__dataclass_fields__", {}).values(): out[f.name] = f
    ns, kw = cls.__dict__, kw_only
    ann = ns.get("__annotations__", {})
    for name, t in ann.items():
        kind = _kind(t)
        if kind == "ClassVar": continue
        if kind == "KW_ONLY":
            kw = True
            continue
        default = ns.get(name, MISSING)
        if isinstance(default, Field):
            f = default
            if f.default is MISSING: delattr(cls, name)
            else: setattr(cls, name, f.default)
        else:
            if isinstance(default, (list, dict, set)): raise ValueError(f"mutable default {type(default)} for field {name} is not allowed: use default_factory")
            f = field(default=default)
        f.name, f.type, f._initvar = name, t, kind == "InitVar"
        if f._initvar: f._field_type = "_FIELD_INITVAR"
        if f.kw_only is MISSING: f.kw_only = kw
        out[name] = f
    for name, v in ns.items():
        if isinstance(v, Field) and name not in ann: raise TypeError(f"{name!r} is a field but has no type annotation")
    return out

def _compile(cls, name, params, body, env, returns=None):
    """A method made from source; `env` holds the objects it refers to."""
    src = f"def __make({', '.join(env)}):\n def {name}({params}):\n" + "".join(["  " + l + "\n" for l in body or ["pass"]]) + f" return {name}"
    ns = {}
    exec(src, {}, ns)
    f = ns["__make"](**env)
    f.__qualname__ = f"{cls.__qualname__}.{name}"
    f.__module__ = cls.__module__
    return f

def _init(cls, fs, frozen, slots):
    positional, keyword = [f for f in fs if f.init and not f.kw_only], [f for f in fs if f.init and f.kw_only]
    optional = None
    for f in positional:
        if f.default is not MISSING or f.default_factory is not MISSING: optional = f.name
        elif optional is not None: raise TypeError(f"non-default argument {f.name!r} follows default argument {optional!r}")
    env, params, body = {"_FACTORY": _FACTORY, "_put": object.__setattr__}, ["self"], []
    me = "self" if not any([f.name == "self" for f in fs]) else "_self"
    params[0] = me
    for f in positional + (["*"] if keyword else []) + keyword:
        if f == "*": params.append("*")
        elif f.default is not MISSING:
            env["_d_" + f.name] = f.default
            params.append(f"{f.name}=_d_{f.name}")
        elif f.default_factory is not MISSING: params.append(f"{f.name}=_FACTORY")
        else: params.append(f.name)
    for f in fs:
        if f._initvar: continue
        v = f.name
        if f.default_factory is not MISSING:
            env["_f_" + f.name] = f.default_factory
            v = f"_f_{f.name}() if {f.name} is _FACTORY else {f.name}" if f.init else f"_f_{f.name}()"
        elif not f.init:
            if f.default is MISSING or not slots: continue
            env["_d_" + f.name] = f.default
            v = "_d_" + f.name
        body.append(f"_put({me}, {f.name!r}, {v})" if frozen else f"{me}.{f.name} = {v}")
    if hasattr(cls, "__post_init__"): body.append(f"{me}.__post_init__({', '.join([f.name for f in fs if f._initvar])})")
    r = _compile(cls, "__init__", ", ".join(params), body, env)
    r.__annotations__ = {**{f.name: f.type for f in positional + keyword}, "return": None}
    return r

def dataclass(cls=None, /, *, init=True, repr=True, eq=True, order=False, unsafe_hash=False, frozen=False, match_args=True, kw_only=False, slots=False, weakref_slot=False):
    def wrap(c): return _process(c, init, repr, eq, order, unsafe_hash, frozen, match_args, kw_only, slots, weakref_slot)
    return wrap if cls is None else wrap(cls)

def _process(cls, init, want_repr, eq, order, unsafe_hash, frozen, match_args, kw_only, slots=False, weakref_slot=False):
    for b in cls.__mro__[1:]:
        p = b.__dict__.get("__dataclass_params__")
        if p is not None and p.frozen != frozen: raise TypeError("cannot inherit non-frozen dataclass from a frozen one" if p.frozen else "cannot inherit frozen dataclass from a non-frozen one")
    all_fields = _collect(cls, kw_only)
    ns = cls.__dict__
    fs = list(all_fields.values())
    real = [f for f in fs if not f._initvar]
    cls.__dataclass_fields__ = all_fields
    cls.__dataclass_params__ = _Params(init=init, repr=want_repr, eq=eq, order=order, unsafe_hash=unsafe_hash, frozen=frozen, match_args=match_args, kw_only=kw_only, slots=slots, weakref_slot=weakref_slot)
    if order and not eq: raise ValueError("eq must be true if order is true")
    if init and "__init__" not in ns: cls.__init__ = _init(cls, fs, frozen, slots)
    if want_repr and "__repr__" not in ns:
        r = _compile(cls, "__repr__", "self", ["return self.__class__.__qualname__ + f\"(" + ", ".join([f"{f.name}={{self.{f.name}!r}}" for f in real if f.repr]) + ")\""], {})
        r.__dataclass_repr__ = True
        cls.__repr__ = _guard(r) if any([_recursive(f) for f in real]) else r
    key = lambda who, l: "(" + "".join([f"{who}.{f.name}," for f in l]) + ")"
    compared = [f for f in real if f.compare]
    if eq and "__eq__" not in ns:
        same = " and ".join([f"(self.{f.name} is other.{f.name} or self.{f.name} == other.{f.name})" for f in compared]) or "True"
        cls.__eq__ = _compile(cls, "__eq__", "self, other", ["if self is other: return True", "if other.__class__ is self.__class__: return " + same, "return NotImplemented"], {})
    if order:
        for name, op in (("__lt__", "<"), ("__le__", "<="), ("__gt__", ">"), ("__ge__", ">=")):
            if name in ns: raise TypeError(f"Cannot overwrite attribute {name} in class {cls.__name__}. Consider using functools.total_ordering")
            setattr(cls, name, _compile(cls, name, "self, other", [f"if other.__class__ is self.__class__: return {key('self', compared)} {op} {key('other', compared)}", "return NotImplemented"], {}))
    own_hash = "__hash__" in ns and not (ns["__hash__"] is None and "__eq__" in ns)
    if unsafe_hash and own_hash: raise TypeError(f"Cannot overwrite attribute __hash__ in class {cls.__name__}")
    if unsafe_hash or eq and frozen and not own_hash: cls.__hash__ = _compile(cls, "__hash__", "self", [f"return hash({key('self', [f for f in real if (f.compare if f.hash is None else f.hash)])})"], {})
    elif eq and not frozen and not own_hash: cls.__hash__ = None
    if frozen:
        for n in ("__setattr__", "__delattr__"):
            if n in ns: raise TypeError(f"Cannot overwrite attribute {n} in class {cls.__name__}")
        names = tuple([f.name for f in real])
        def __setattr__(self, name, value):
            if type(self) is cls or name in names: raise FrozenInstanceError(f"cannot assign to field {name!r}")
            super(cls, self).__setattr__(name, value)
        def __delattr__(self, name):
            if type(self) is cls or name in names: raise FrozenInstanceError(f"cannot delete field {name!r}")
            super(cls, self).__delattr__(name)
        cls.__setattr__, cls.__delattr__ = __setattr__, __delattr__
    if match_args and "__match_args__" not in ns: cls.__match_args__ = tuple([f.name for f in fs if f.init and not f.kw_only])
    if "__replace__" not in ns: cls.__replace__ = _replace
    if cls.__doc__ is None:
        try:
            import inspect
            cls.__doc__ = cls.__name__ + str(inspect.signature(cls)).replace(" -> None", "")
        except (ImportError, ValueError, TypeError): pass
    return _with_slots(cls, real, frozen, weakref_slot) if slots else cls
def _recursive(f): return not (isinstance(f.type, type) and f.type in (int, float, str, bool, bytes)) and f.type not in ("int", "float", "str", "bool", "bytes")
def _guard(r):
    busy = set()
    def __repr__(self):
        k = id(self)
        if k in busy: return "..."
        busy.add(k)
        try: return r(self)
        finally: busy.discard(k)
    __repr__.__dataclass_repr__ = True
    __repr__.__qualname__ = r.__qualname__
    return __repr__
def _with_slots(cls, real, frozen, weakref_slot):
    if "__slots__" in cls.__dict__: raise TypeError(f"{cls.__name__} already specifies __slots__")
    inherited = set()
    for b in cls.__mro__[1:-1]: inherited |= set(b.__dict__.get("__slots__", ()))
    ns = {k: v for k, v in cls.__dict__.items() if k not in ("__dict__", "__weakref__")}
    for f in real: ns.pop(f.name, None)
    ns["__slots__"] = tuple([f.name for f in real if f.name not in inherited] + (["__weakref__"] if weakref_slot else []))
    new = type(cls)(cls.__name__, cls.__bases__, ns)
    new.__qualname__ = cls.__qualname__
    if frozen:
        names = tuple([f.name for f in real])
        def __setattr__(self, name, value): raise FrozenInstanceError(f"cannot assign to field {name!r}")
        def __delattr__(self, name): raise FrozenInstanceError(f"cannot delete field {name!r}")
        new.__setattr__, new.__delattr__ = __setattr__, __delattr__
    return new

def is_dataclass(obj): return hasattr(obj if isinstance(obj, type) else type(obj), "__dataclass_fields__")
def fields(obj):
    d = getattr(obj, "__dataclass_fields__", None)
    if d is None: raise TypeError("must be called with a dataclass type or instance")
    return tuple([f for f in d.values() if not f._initvar])

def _convert(v, make):
    t = type(v)
    if t in (int, str, float, bool): return v
    if is_dataclass(v) and not isinstance(v, type): return make(v)
    if isinstance(v, (list, tuple)):
        items = [_convert(x, make) for x in v]
        return items if t is list else t(*items) if hasattr(t, "_fields") else t(items)
)VX", R"VX(    if isinstance(v, dict):
        pairs = [(_convert(k, make), _convert(x, make)) for k, x in v.items()]
        return t(v.default_factory, pairs) if hasattr(v, "default_factory") else t(pairs)
    import copy
    return copy.deepcopy(v)
def asdict(obj, *, dict_factory=dict):
    if isinstance(obj, type) or not is_dataclass(obj): raise TypeError("asdict() should be called on dataclass instances")
    make = lambda v: dict_factory([(f.name, _convert(getattr(v, f.name), make)) for f in fields(v)])
    return make(obj)
def astuple(obj, *, tuple_factory=tuple):
    if isinstance(obj, type) or not is_dataclass(obj): raise TypeError("astuple() should be called on dataclass instances")
    make = lambda v: tuple_factory([_convert(getattr(v, f.name), make) for f in fields(v)])
    return make(obj)

def _replace(self, /, **changes):
    for f in self.__dataclass_fields__.values():
        if not f.init:
            if f.name in changes: raise TypeError(f"field {f.name} is declared with init=False, it cannot be specified with replace()")
        elif f.name not in changes:
            if f._initvar and f.default is MISSING: raise TypeError(f"InitVar {f.name!r} must be specified with replace()")
            changes[f.name] = getattr(self, f.name)
    return self.__class__(**changes)
def replace(obj, /, **changes):
    if isinstance(obj, type) or not is_dataclass(obj): raise TypeError("replace() should be called on dataclass instances")
    return _replace(obj, **changes)

def make_dataclass(cls_name, fields, *, bases=(), namespace=None, init=True, repr=True, eq=True, order=False, unsafe_hash=False, frozen=False, match_args=True, kw_only=False, slots=False, weakref_slot=False, module=None):
    ns, ann = dict(namespace or {}), {}
    for f in fields:
        if isinstance(f, str): f = (f, "typing.Any")
        if not f[0].isidentifier(): raise TypeError(f"Field names must be valid identifiers: {f[0]!r}")
        if f[0] in ann: raise TypeError(f"Field name duplicated: {f[0]!r}")
        ann[f[0]] = f[1]
        if len(f) > 2: ns[f[0]] = f[2]
    ns["__annotations__"] = ann
    return dataclass(type(cls_name, bases, ns), init=init, repr=repr, eq=eq, order=order, unsafe_hash=unsafe_hash, frozen=frozen, match_args=match_args, kw_only=kw_only, slots=slots, weakref_slot=weakref_slot)
)VX", nullptr};
const char* const M31[] = {R"VX(MINYEAR = 1
MAXYEAR = 9999

_DIM = [0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
_DBM = [0, 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334]
_DAYNAMES = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
_MONTHNAMES = ["", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"]

def _tn(o):
    t = type(o)
    return t if isinstance(t, str) else t.__name__

def _is_leap(y):
    return y % 4 == 0 and (y % 100 != 0 or y % 400 == 0)

def _days_in_month(y, m):
    return 29 if m == 2 and _is_leap(y) else _DIM[m]

def _days_before_year(y):
    y -= 1
    return y * 365 + y // 4 - y // 100 + y // 400

def _ymd2ord(y, m, d):
    return _days_before_year(y) + _DBM[m] + (1 if m > 2 and _is_leap(y) else 0) + d

def _ord2ymd(n):
    n -= 1
    n400, n = divmod(n, 146097)
    year = n400 * 400 + 1
    n100, n = divmod(n, 36524)
    n4, n = divmod(n, 1461)
    n1, n = divmod(n, 365)
    year += n100 * 100 + n4 * 4 + n1
    if n1 == 4 or n100 == 4:
        return year - 1, 12, 31
    leap = n1 == 3 and (n4 != 24 or n100 == 3)
    month = (n + 50) >> 5
    preceding = _DBM[month] + (1 if month > 2 and leap else 0)
    if preceding > n:
        month -= 1
        preceding -= _DIM[month] + (1 if month == 2 and leap else 0)
    return year, month, n - preceding + 1

def _check_date(y, m, d):
    for v, n in ((y, "year"), (m, "month"), (d, "day")):
        if not isinstance(v, int):
            raise TypeError("'" + _tn(v) + "' object cannot be interpreted as an integer")
    if y < MINYEAR or y > MAXYEAR:
        raise ValueError("year " + str(y) + " is out of range")
    if m < 1 or m > 12:
        raise ValueError("month must be in 1..12")
    if d < 1 or d > _days_in_month(y, m):
        raise ValueError("day is out of range for month")

def _check_time(h, mi, s, us):
    if h < 0 or h > 23:
        raise ValueError("hour must be in 0..23")
    if mi < 0 or mi > 59:
        raise ValueError("minute must be in 0..59")
    if s < 0 or s > 59:
        raise ValueError("second must be in 0..59")
    if us < 0 or us > 999999:
        raise ValueError("microsecond must be in 0..999999")

def _cmp(a, b):
    return 0 if a == b else (1 if a > b else -1)

def _p2(n):
    return ("0" if n < 10 else "") + str(n)

def _pad(n, w):
    s = str(n)
    return "0" * (w - len(s)) + s

class timedelta:
    def __init__(self, days=0, seconds=0, microseconds=0, milliseconds=0, minutes=0, hours=0, weeks=0):
        total = days * 86400000000 + seconds * 1000000 + microseconds + milliseconds * 1000 + minutes * 60000000 + hours * 3600000000 + weeks * 604800000000
        total = round(total)
        d, rest = divmod(total, 86400000000)
        s, us = divmod(rest, 1000000)
        if abs(d) > 999999999:
            raise OverflowError("days=" + str(d) + "; must have magnitude <= 999999999")
        self.days = int(d)
        self.seconds = int(s)
        self.microseconds = int(us)
    def _us(self):
        return (self.days * 86400 + self.seconds) * 1000000 + self.microseconds
    def total_seconds(self):
        return self._us() / 1000000
    def __add__(self, o):
        if isinstance(o, timedelta):
            return timedelta(microseconds=self._us() + o._us())
        return NotImplemented
    def __radd__(self, o):
        return self.__add__(o)
    def __sub__(self, o):
        if isinstance(o, timedelta):
            return timedelta(microseconds=self._us() - o._us())
        return NotImplemented
    def __neg__(self):
        return timedelta(microseconds=-self._us())
    def __pos__(self):
        return self
    def __abs__(self):
        return -self if self.days < 0 else self
    def __mul__(self, k):
        if isinstance(k, int) or isinstance(k, float):
            return timedelta(microseconds=self._us() * k)
        return NotImplemented
    def __rmul__(self, k):
        return self.__mul__(k)
    def __truediv__(self, o):
        if isinstance(o, timedelta):
            return self._us() / o._us()
        return timedelta(microseconds=self._us() / o)
    def __floordiv__(self, o):
        if isinstance(o, timedelta):
            return self._us() // o._us()
        return timedelta(microseconds=self._us() // o)
    def __mod__(self, o):
        return timedelta(microseconds=self._us() % o._us())
    def __eq__(self, o):
        return isinstance(o, timedelta) and self._us() == o._us()
    def __lt__(self, o):
        if not isinstance(o, timedelta):
            raise TypeError("'<' not supported between instances of 'timedelta' and '" + _tn(o) + "'")
        return self._us() < o._us()
    def __hash__(self):
        return hash(self._us())
    def __bool__(self):
        return self._us() != 0
    def __str__(self):
        mm, ss = divmod(self.seconds, 60)
        hh, mm = divmod(mm, 60)
        s = str(hh) + ":" + _p2(mm) + ":" + _p2(ss)
        if self.days:
            s = str(self.days) + (" days, " if abs(self.days) != 1 else " day, ") + s
        if self.microseconds:
            s += "." + _pad(self.microseconds, 6)
        return s
    def __repr__(self):
        parts = []
        if self.days:
            parts.append("days=" + str(self.days))
        if self.seconds:
            parts.append("seconds=" + str(self.seconds))
        if self.microseconds:
            parts.append("microseconds=" + str(self.microseconds))
        return "datetime.timedelta(" + (", ".join(parts) if parts else "0") + ")"

timedelta.min = timedelta(-999999999)
timedelta.max = timedelta(days=999999999, hours=23, minutes=59, seconds=59, microseconds=999999)
timedelta.resolution = timedelta(microseconds=1)

class IsoCalendarDate(tuple):
    year, week, weekday = property(lambda s: s[0]), property(lambda s: s[1]), property(lambda s: s[2])
    def __repr__(self): return "datetime.IsoCalendarDate(year=%d, week=%d, weekday=%d)" % tuple(self)
def _struct(t):
    from _time import struct_time
    return struct_time(t)
def _utcoff(t):
    """Offset of the local time zone from UTC at a moment, in seconds."""
    import time as _t
    f = getattr(_t, "_local", None)
    return f(int(t // 1))[0] if f else 0

def _offset_text(td, sep=":"):
    if td is None: return ""
    us = td._us()
    sign = "-" if us < 0 else "+"
    s, us = divmod(abs(us), 1000000)
    r = f"{sign}{s // 3600:02}{sep}{s // 60 % 60:02}"
    if s % 60 or us: r += f"{sep}{s % 60:02}"
    return r + f".{us:06}" if us else r
def _strftime(fmt, y, m, d, hh, mi, ss, us, wd, yday, obj=None):
    out, i, n = [], 0, len(fmt)
    while i < n:
        j = fmt.find("%", i)
        if j < 0 or j + 1 >= n:
            out.append(fmt[i:])
            break
        out.append(fmt[i:j])
        k, flag = fmt[j + 1], ""
        i = j + 2
        if k in "-_0^#" and i < n:          # glibc: no padding, spaces, zeros, upper case
            flag, k = k, fmt[i]
            i += 1
        if k == "Y": r = _pad(y, 4) if flag != "-" else str(y)
        elif k == "C": r = _p2(y // 100)
        elif k == "y": r = _p2(y % 100)
        elif k == "m": r = _p2(m)
        elif k == "d": r = _p2(d)
        elif k == "H": r = _p2(hh)
        elif k == "I": r = _p2(hh % 12 or 12)
        elif k == "p": r = "AM" if hh < 12 else "PM"
        elif k == "M": r = _p2(mi)
        elif k == "S": r = _p2(ss)
        elif k == "f": r = _pad(us, 6)
        elif k == "j": r = _pad(yday, 3)
        elif k == "a": r = _DAYNAMES[wd][:3]
        elif k == "A": r = _DAYNAMES[wd]
        elif k in "bh": r = _MONTHNAMES[m][:3]
        elif k == "B": r = _MONTHNAMES[m]
        elif k == "w": r = str((wd + 1) % 7)
        elif k == "u": r = str(wd + 1)
        elif k == "e": r = f"{d:2}"
        elif k == "k": r = f"{hh:2}"
        elif k == "l": r = f"{hh % 12 or 12:2}"
        elif k == "n": r = "\n"
        elif k == "t": r = "\t"
        elif k == "U": r = _p2((yday + 6 - (wd + 1) % 7) // 7)
        elif k == "W": r = _p2((yday + 6 - wd) // 7)
        elif k in "GVg":
            iso = date(y, m, d).isocalendar()
            r = _pad(iso[0], 4) if k == "G" else _p2(iso[1]) if k == "V" else _p2(iso[0] % 100)
        elif k == "F": r = _pad(y, 4) + "-" + _p2(m) + "-" + _p2(d)
        elif k in "TX": r = _p2(hh) + ":" + _p2(mi) + ":" + _p2(ss)
        elif k == "R": r = _p2(hh) + ":" + _p2(mi)
        elif k == "r": r = _p2(hh % 12 or 12) + ":" + _p2(mi) + ":" + _p2(ss) + (" AM" if hh < 12 else " PM")
        elif k in "Dx": r = _p2(m) + "/" + _p2(d) + "/" + _p2(y % 100)
        elif k == "c": r = f"{_DAYNAMES[wd][:3]} {_MONTHNAMES[m][:3]} {d:2} {hh:02}:{mi:02}:{ss:02} {_pad(y, 4)}"
        elif k == "s": r = str(int(obj.timestamp())) if hasattr(obj, "timestamp") else "%s"
        elif k == "z": r = _offset_text(obj.utcoffset(), "") if hasattr(obj, "utcoffset") else ""
        elif k == ":" and fmt[i:i + 1] == "z":
            i += 1
            r = _offset_text(obj.utcoffset()) if hasattr(obj, "utcoffset") else ""
        elif k == "Z": r = (obj.tzname() or "") if hasattr(obj, "tzname") else ""
        elif k == "%": r = "%"
        else: r = "%" + flag + k
        if flag == "-" and r[:1] in "0 ": r = r.lstrip("0 ") or "0"
        elif flag == "_": r = " " * (len(r) - len(r.lstrip("0") or "0")) + (r.lstrip("0") or "0")
        elif flag in ("^", "#"): r = r.upper()
        out.append(r)
    return "".join(out)

class tzinfo:
    def tzname(self, dt): raise NotImplementedError("tzinfo subclass must override tzname()")
    def utcoffset(self, dt): raise NotImplementedError("tzinfo subclass must override utcoffset()")
    def dst(self, dt): raise NotImplementedError("tzinfo subclass must override dst()")
    def fromutc(self, dt):
        if not isinstance(dt, datetime): raise TypeError("fromutc() requires a datetime argument")
        if dt.tzinfo is not self: raise ValueError("dt.tzinfo is not self")
        off, dst = dt.utcoffset(), dt.dst()
        if off is None: raise ValueError("fromutc() requires a non-None utcoffset() result")
        if dst is None: raise ValueError("fromutc() requires a non-None dst() result")
        if off - dst:
            dt = dt + (off - dst)
            dst = dt.dst()
        return dt + dst
class timezone(tzinfo):
    __slots__ = ("_off", "_name")
    def __new__(cls, offset, name=None):
        return timezone.utc if name is None and cls is timezone and isinstance(offset, timedelta) and not offset and hasattr(timezone, "utc") else object.__new__(cls)
    def __init__(self, offset, name=None):
        if not isinstance(offset, timedelta): raise TypeError("offset must be a timedelta")
        if not timedelta(-1) < offset < timedelta(1): raise ValueError("offset must be a timedelta strictly between -timedelta(hours=24) and timedelta(hours=24), not " + repr(offset) + ".")
        self._off, self._name = offset, name
    def utcoffset(self, dt): return self._off
    def dst(self, dt): return None
    def tzname(self, dt): return self._name if self._name is not None else "UTC" + (_offset_text(self._off) if self._off else "")
    def fromutc(self, dt): return dt + self._off
    def __eq__(self, o): return isinstance(o, timezone) and self._off == o._off if isinstance(o, timezone) else NotImplemented
    def __hash__(self): return hash(self._off)
    def __str__(self): return self.tzname(None)
    def __reduce__(self): return timezone, (self._off,) if self._name is None else (self._off, self._name)
    def __repr__(self): return "datetime.timezone.utc" if self is timezone.utc else f"datetime.timezone({self._off!r}" + (")" if self._name is None else f", {self._name!r})")
UTC = timezone.utc = timezone(timedelta(0))
timezone.min, timezone.max = timezone(timedelta(minutes=-1439)), timezone(timedelta(minutes=1439))

class date:
    def __init__(self, year, month, day):
        _check_date(year, month, day)
        self.year = year
        self.month = month
        self.day = day
    @classmethod
    def fromordinal(cls, n):
        y, m, d = _ord2ymd(n)
)VX", R"VX(        return cls(y, m, d)
    @classmethod
    def today(cls):
        return cls.fromtimestamp(_now())
    @classmethod
    def fromtimestamp(cls, t):
        y, m, d = _ord2ymd(int((t + _utcoff(t)) // 86400) + 719163)
        return cls(y, m, d)
    @classmethod
    def fromisoformat(cls, s):
        if not isinstance(s, str):
            raise TypeError("fromisoformat: argument must be str")
        if len(s) == 10 and s[4] == "-" and s[7] == "-":
            return cls(_int(s[0:4], s), _int(s[5:7], s), _int(s[8:10], s))
        if len(s) == 8 and s.isdigit():
            return cls(int(s[0:4]), int(s[4:6]), int(s[6:8]))
        if s[4:6] == "-W" and len(s) in (8, 10) or s[4:5] == "W" and len(s) in (7, 8):      # 2024-W05-3
            t = s.replace("-", "")
            return cls.fromisocalendar(_int(t[:4], s), _int(t[5:7], s), _int(t[7:8] or "1", s))
        raise ValueError("Invalid isoformat string: " + repr(s))
    @classmethod
    def fromisocalendar(cls, year, week, day):
        first = _iso_week1_monday(year)
        if not 1 <= week <= (_iso_week1_monday(year + 1) - first) // 7: raise ValueError(f"Invalid week: {week}")
        if not 1 <= day <= 7: raise ValueError(f"Invalid weekday: {day} (range is [1, 7])")
        return cls.fromordinal(first + (week - 1) * 7 + day - 1)
    def toordinal(self):
        return _ymd2ord(self.year, self.month, self.day)
    def weekday(self):
        return (self.toordinal() + 6) % 7
    def isoweekday(self):
        return self.toordinal() % 7 or 7
    def isocalendar(self):
        year = self.year
        week1 = _iso_week1_monday(year)
        today = self.toordinal()
        week, day = divmod(today - week1, 7)
        if week < 0:
            year -= 1
            week1 = _iso_week1_monday(year)
            week, day = divmod(today - week1, 7)
        elif week >= 52:
            if today >= _iso_week1_monday(year + 1):
                year += 1
                week = 0
        return IsoCalendarDate((year, week + 1, day + 1))
    def replace(self, year=None, month=None, day=None):
        return type(self)(self.year if year is None else year, self.month if month is None else month, self.day if day is None else day)
    def timetuple(self):
        return _struct((self.year, self.month, self.day, 0, 0, 0, self.weekday(), self._yday(), -1))
    def _yday(self):
        return self.toordinal() - _ymd2ord(self.year, 1, 1) + 1
    def isoformat(self):
        return _pad(self.year, 4) + "-" + _p2(self.month) + "-" + _p2(self.day)
    def strftime(self, fmt):
        return _strftime(fmt, self.year, self.month, self.day, 0, 0, 0, 0, self.weekday(), self._yday())
    def __format__(self, spec):
        return self.strftime(spec) if spec else str(self)
    def ctime(self):
        return self.strftime("%c")
    def __str__(self):
        return self.isoformat()
    __replace__ = replace
    def __reduce__(self): return type(self), (self.year, self.month, self.day)
    def __repr__(self):
        return "datetime.date(" + str(self.year) + ", " + str(self.month) + ", " + str(self.day) + ")"
    def _key(self):
        return self.toordinal()
    def __eq__(self, o):
        return isinstance(o, date) and not isinstance(o, datetime) and self._key() == o._key()
    def _order(self, o, f):
        if not isinstance(o, date) or isinstance(o, datetime): return NotImplemented
        return f(self._key(), o._key())
    def __lt__(self, o): return self._order(o, lambda a, b: a < b)
    def __le__(self, o): return self._order(o, lambda a, b: a <= b)
    def __gt__(self, o): return self._order(o, lambda a, b: a > b)
    def __ge__(self, o): return self._order(o, lambda a, b: a >= b)
    def __hash__(self):
        return hash(self._key())
    def __add__(self, o):
        if isinstance(o, timedelta):
            n = self.toordinal() + o.days
            if n < 1 or n > 3652059:
                raise OverflowError("date value out of range")
            return type(self).fromordinal(n)
        return NotImplemented
    def __radd__(self, o):
        return self.__add__(o)
    def __sub__(self, o):
        if isinstance(o, timedelta):
            return self + timedelta(-o.days)
        if isinstance(o, date):
            return timedelta(self.toordinal() - o.toordinal())
        return NotImplemented

date.min = date(1, 1, 1)
date.max = date(9999, 12, 31)
date.resolution = timedelta(1)

def _iso_week1_monday(year):
    first = _ymd2ord(year, 1, 1)
    wd = (first + 6) % 7
    return first - wd + (7 if wd > 3 else 0)

def _int(t, s):
    if not t.isdigit() or not t.isascii(): raise ValueError("Invalid isoformat string: " + repr(s))
    return int(t)
def _check_tz(tz):
    if tz is not None and not isinstance(tz, tzinfo): raise TypeError(f"tzinfo argument must be None or of a tzinfo subclass, not type '{type(tz).__name__}'")

class time:
    def __init__(self, hour=0, minute=0, second=0, microsecond=0, tzinfo=None, *, fold=0):
        _check_time(hour, minute, second, microsecond)
        _check_tz(tzinfo)
        self.hour, self.minute, self.second, self.microsecond, self.tzinfo, self.fold = hour, minute, second, microsecond, tzinfo, fold
    @classmethod
    def fromisoformat(cls, s): return cls(*_parse_time(s[1:] if s[:1] == "T" else s, s))
    def replace(self, hour=None, minute=None, second=None, microsecond=None, tzinfo=True, *, fold=None):
        return type(self)(self.hour if hour is None else hour, self.minute if minute is None else minute, self.second if second is None else second, self.microsecond if microsecond is None else microsecond, self.tzinfo if tzinfo is True else tzinfo, fold=self.fold if fold is None else fold)
    __replace__ = replace
    def utcoffset(self): return None if self.tzinfo is None else self.tzinfo.utcoffset(None)
    def dst(self): return None if self.tzinfo is None else self.tzinfo.dst(None)
    def tzname(self): return None if self.tzinfo is None else self.tzinfo.tzname(None)
    def isoformat(self, timespec="auto"): return _fmt_time(self.hour, self.minute, self.second, self.microsecond, timespec) + _offset_text(self.utcoffset())
    def strftime(self, fmt): return _strftime(fmt, 1900, 1, 1, self.hour, self.minute, self.second, self.microsecond, 0, 1, self)
    def __format__(self, spec): return self.strftime(spec) if spec else str(self)
    def __str__(self): return self.isoformat()
    def __repr__(self):
        args = [str(self.hour), str(self.minute)]
        if self.second or self.microsecond: args.append(str(self.second))
        if self.microsecond: args.append(str(self.microsecond))
        if self.tzinfo is not None: args.append("tzinfo=" + repr(self.tzinfo))
        if self.fold: args.append("fold=1")
        return "datetime.time(" + ", ".join(args) + ")"
    def __reduce__(self): return type(self), (self.hour, self.minute, self.second, self.microsecond, self.tzinfo)
    def _key(self):
        off = self.utcoffset()
        return ((self.hour * 60 + self.minute) * 60 + self.second) * 1000000 + self.microsecond - (off._us() if off else 0)
    def __eq__(self, o): return (self.utcoffset() is None) == (o.utcoffset() is None) and self._key() == o._key() if isinstance(o, time) else NotImplemented
    def _order(self, o, f):
        if not isinstance(o, time): return NotImplemented
        if (self.utcoffset() is None) != (o.utcoffset() is None): raise TypeError("can't compare offset-naive and offset-aware times")
        return f(self._key(), o._key())
    def __lt__(self, o): return self._order(o, lambda a, b: a < b)
    def __le__(self, o): return self._order(o, lambda a, b: a <= b)
    def __gt__(self, o): return self._order(o, lambda a, b: a > b)
    def __ge__(self, o): return self._order(o, lambda a, b: a >= b)
    def __hash__(self): return hash(self._key())

time.min = time(0, 0, 0)
time.max = time(23, 59, 59, 999999)
time.resolution = timedelta(microseconds=1)

def _fmt_time(h, m, s, us, timespec):
    if timespec == "auto": timespec = "microseconds" if us else "seconds"
    if timespec == "hours": return _p2(h)
    if timespec == "minutes": return _p2(h) + ":" + _p2(m)
    base = _p2(h) + ":" + _p2(m) + ":" + _p2(s)
    if timespec == "seconds": return base
    if timespec == "milliseconds": return base + "." + _pad(us // 1000, 3)
    if timespec == "microseconds": return base + "." + _pad(us, 6)
    raise ValueError("Unknown timespec value")

def _hms(t, s):
    """hh[[:]mm[[:]ss[.ffffff]]] → numbers"""
    if len(t) < 2: raise ValueError("Invalid isoformat string: " + repr(s))
    h, rest = _int(t[0:2], s), t[2:]
    colon, out = rest[:1] == ":", [h, 0, 0, 0]
    for i in (1, 2):
        if not rest or rest[0] in ".,": break
        if colon:
            if rest[0] != ":": raise ValueError("Invalid isoformat string: " + repr(s))
            rest = rest[1:]
        if len(rest) < 2: raise ValueError("Invalid isoformat string: " + repr(s))
        out[i], rest = _int(rest[0:2], s), rest[2:]
    if rest:
        if rest[0] not in ".," or not rest[1:]: raise ValueError("Invalid isoformat string: " + repr(s))
        _int(rest[1:], s)
        out[3] = int((rest[1:] + "000000")[:6])
    return out
def _parse_time(t, s):
    tz = None
    k = max(t.find("+"), t.find("-"))
    if t[-1:] in ("Z", "z"): t, tz = t[:-1], UTC
    elif k >= 0:
        h, m, sec, us = _hms(t[k + 1:], s)
        td = timedelta(hours=h, minutes=m, seconds=sec, microseconds=us)
        tz = (timezone(-td if t[k] == "-" else td) if td else UTC)
        t = t[:k]
    return *_hms(t, s), tz

def _bad(text, fmt): raise ValueError(f"time data {text!r} does not match format {fmt!r}")
def _strptime(text, fmt):
    """→ year, month, day, hour, minute, second, microsecond, weekday or None, day of the year or None, offset or None, zone name"""
    v = {"Y": None, "m": 1, "d": 1, "H": 0, "M": 0, "S": 0, "f": 0}
    pm = tz = zone = wd = yday = week = iso = None
    for a, b in (("%c", "%a %b %d %H:%M:%S %Y"), ("%x", "%m/%d/%y"), ("%X", "%H:%M:%S"), ("%T", "%H:%M:%S"), ("%D", "%m/%d/%y"), ("%F", "%Y-%m-%d"), ("%R", "%H:%M")): fmt2 = (fmt if a == "%c" else fmt2).replace(a, b)
    i, j, full = 0, 0, fmt
    fmt = fmt2
    width = {"Y": 4, "y": 2, "m": 2, "d": 2, "H": 2, "I": 2, "M": 2, "S": 2, "f": 6, "j": 3, "U": 2, "W": 2, "V": 2, "G": 4, "u": 1, "w": 1, "e": 2}
    def word(names):
        for n, name in enumerate(names):
            if name and text[j:j + len(name)].lower() == name.lower(): return n, len(name)
        _bad(text, full)
    while i < len(fmt):
        c = fmt[i]
        i += 1
        if c.isspace():
            while j < len(text) and text[j].isspace(): j += 1
            continue
        if c != "%" or i >= len(fmt):
            if text[j:j + 1].lower() != c.lower(): _bad(text, full)
            j += 1
            continue
        k = fmt[i]
        i += 1
        if k == "-": k, i = fmt[i], i + 1
        if k == "%":
            if text[j:j + 1] != "%": _bad(text, full)
            j += 1
        elif k in "bBh":
            n, l = word(_MONTHNAMES if k == "B" else [x[:3] for x in _MONTHNAMES])
            v["m"], j = n, j + l
        elif k in "aA":
            wd, l = word(_DAYNAMES if k == "A" else [x[:3] for x in _DAYNAMES])
            j += l
        elif k == "p":
            pm, l = word(["AM", "PM"])
            j += l
        elif k == "z":
            if text[j:j + 1] in ("Z", "z"): tz, j = timedelta(0), j + 1
            else:
                e = j + 1
                while e < len(text) and text[e] in "0123456789:.": e += 1
                if text[j:j + 1] not in ("+", "-") or not text[j:j + 1]: _bad(text, full)
                h, m, sec, us = _hms(text[j + 1:e], text)
                tz = timedelta(hours=h, minutes=m, seconds=sec, microseconds=us)
                if text[j] == "-": tz = -tz
                j = e
        elif k == "Z":
            n, l = word(["UTC", "GMT"] + [x for x in _local_names() if x])
            zone, j = text[j:j + l], j + l
        else:
)VX", R"VX(            if k not in width: raise ValueError(f"'{k}' is a bad directive in format {full!r}")
            st = j
            while j < len(text) and j - st < width[k] and text[j] in "0123456789": j += 1
            if j == st or k == "Y" and j - st != 4: _bad(text, full)
            n = int(text[st:j])
            limits = {"m": (1, 12), "d": (1, 31), "e": (1, 31), "H": (0, 23), "I": (1, 12), "M": (0, 59), "S": (0, 61), "j": (1, 366), "U": (0, 53), "W": (0, 53), "V": (1, 53), "u": (1, 7), "w": (0, 6)}
            if k in limits and not limits[k][0] <= n <= limits[k][1]: _bad(text, full)
            if k == "y": v["Y"] = 2000 + n if n < 69 else 1900 + n
            elif k == "I": v["H"], pm = n, pm if pm is not None else -1
            elif k == "f": v["f"] = int((text[st:j] + "000000")[:6])
            elif k == "j": yday = n
            elif k in "UW": week = (k, n)
            elif k in "GV": iso = {**(iso or {}), k: n}
            elif k == "u": wd = n - 1
            elif k == "w": wd = (n + 6) % 7
            else: v["d" if k == "e" else k] = n
    if j != len(text): raise ValueError("unconverted data remains: " + text[j:])
    h = v["H"]
    if pm is not None: h = h % 12 + (12 if pm == 1 else 0)
    y = v["Y"]
    if iso is not None:
        if "G" not in iso or "V" not in iso or wd is None: raise ValueError("ISO year directive '%G' must be used with the ISO week directive '%V' and a weekday directive ('%A', '%a', '%w', or '%u').")
        dd = date.fromisocalendar(iso["G"], iso["V"], wd + 1)
        y, v["m"], v["d"] = dd.year, dd.month, dd.day
    y = 1900 if y is None else y
    if week is not None and wd is not None and yday is None:
        first = (_ymd2ord(y, 1, 1) + 6) % 7
        if week[0] == "U": yday = (week[1] - 1) * 7 + (wd + 1) % 7 + (6 - first) % 7 + 1 if first != 6 else (week[1] - 1) * 7 + (wd + 1) % 7 + 1
        else: yday = (week[1] - 1) * 7 + wd + (7 - first) % 7 + 1
    if yday is not None: y, v["m"], v["d"] = _ord2ymd(_ymd2ord(y, 1, 1) + yday - 1)
    return y, v["m"], v["d"], h, v["M"], v["S"], v["f"], wd, yday, tz, zone
def _local_names():
    from _time import tzname
    return tzname
def _split(us):
    """microseconds since 0001-01-01 (day 1) → fields"""
    days, rest = divmod(us, 86400000000)
    if days < 1 or days > 3652059: raise OverflowError("date value out of range")
    y, m, d = _ord2ymd(days)
    s, micro = divmod(rest, 1000000)
    return y, m, d, s // 3600, s // 60 % 60, s % 60, micro

class datetime(date):
    def __init__(self, year, month=None, day=None, hour=0, minute=0, second=0, microsecond=0, tzinfo=None, *, fold=0):
        _check_date(year, month, day)
        _check_time(hour, minute, second, microsecond)
        _check_tz(tzinfo)
        self.year, self.month, self.day, self.hour, self.minute, self.second, self.microsecond, self.tzinfo, self.fold = year, month, day, hour, minute, second, microsecond, tzinfo, fold
    @classmethod
    def combine(cls, d, t, tzinfo=True): return cls(d.year, d.month, d.day, t.hour, t.minute, t.second, t.microsecond, t.tzinfo if tzinfo is True else tzinfo, fold=t.fold)
    @classmethod
    def fromtimestamp(cls, t, tz=None):
        _check_tz(tz)
        us = round(t * 1000000)
        if tz is not None: return tz.fromutc(cls(*_split(us + 719163 * 86400000000), tz))
        off = _utcoff(us // 1000000)
        before = _utcoff(us // 1000000 - 86400)
        fold = int(before > off and _utcoff(us // 1000000 - (before - off)) == before)
        return cls(*_split(us + (719163 * 86400 + off) * 1000000), fold=fold)
    @classmethod
    def utcfromtimestamp(cls, t): return cls(*_split(round(t * 1000000) + 719163 * 86400000000))
    @classmethod
    def now(cls, tz=None): return cls.fromtimestamp(_now(), tz)
    @classmethod
    def utcnow(cls): return cls.utcfromtimestamp(_now())
    @classmethod
    def today(cls): return cls.fromtimestamp(_now())
    @classmethod
    def fromordinal(cls, n): return cls(*_ord2ymd(n))
    @classmethod
    def fromisoformat(cls, s):
        if not isinstance(s, str): raise TypeError("fromisoformat: argument must be str")
        k = 10 if s[4:5] == "-" else 8
        if s[4:6] == "-W": k = 10 if s[8:9] == "-" else 8
        elif s[4:5] == "W": k = 8 if s[7:8].isdigit() else 7
        try: d = date.fromisoformat(s[:k])
        except ValueError as e: raise ValueError("Invalid isoformat string: " + repr(s)) if "isoformat" in str(e) else e from None
        if len(s) == k: return cls(d.year, d.month, d.day)
        return cls(d.year, d.month, d.day, *_parse_time(s[k + 1:], s))
    @classmethod
    def strptime(cls, text, fmt):
        y, m, d, h, mi, s, us, wd, yday, tz, zone = _strptime(text, fmt)
        return cls(y, m, d, h, mi, s, us, None if tz is None else timezone(tz, zone) if zone or tz else UTC)
    def date(self): return date(self.year, self.month, self.day)
    def time(self): return time(self.hour, self.minute, self.second, self.microsecond, fold=self.fold)
    def timetz(self): return time(self.hour, self.minute, self.second, self.microsecond, self.tzinfo, fold=self.fold)
    def replace(self, year=None, month=None, day=None, hour=None, minute=None, second=None, microsecond=None, tzinfo=True, *, fold=None):
        return type(self)(self.year if year is None else year, self.month if month is None else month, self.day if day is None else day,
                          self.hour if hour is None else hour, self.minute if minute is None else minute,
                          self.second if second is None else second, self.microsecond if microsecond is None else microsecond, self.tzinfo if tzinfo is True else tzinfo, fold=self.fold if fold is None else fold)
    __replace__ = replace
    def utcoffset(self): return None if self.tzinfo is None else self.tzinfo.utcoffset(self)
    def dst(self): return None if self.tzinfo is None else self.tzinfo.dst(self)
    def tzname(self): return None if self.tzinfo is None else self.tzinfo.tzname(self)
    def _localoff(self):
        """Offset of the local zone for a naive time; `fold` picks the second one when the clock goes back."""
        t = self._us() // 1000000 - 719163 * 86400
        a, b = _utcoff(t - 86400), _utcoff(t + 86400)
        ok = [x for x in ((a, b) if not self.fold else (b, a)) if _utcoff(t - x) == x]
        return ok[0] if ok else (b if self.fold else a)
    def astimezone(self, tz=None):
        if self.tzinfo is None or self.utcoffset() is None:
            off = timedelta(seconds=self._localoff())
            utc = self.replace(tzinfo=None) - off
        else: utc = (self - self.utcoffset()).replace(tzinfo=None)
        if tz is None:
            import time as _t
            f = getattr(_t, "_local", None)
            off, _, name = f((utc._us() - 719163 * 86400000000) // 1000000) if f else (0, 0, "UTC")
            tz = timezone(timedelta(seconds=off), name)
        return tz.fromutc(utc.replace(tzinfo=tz))
    def timestamp(self):
        off = self.utcoffset()
        return (self._us() - 719163 * 86400000000 - (self._localoff() * 1000000 if off is None else off._us())) / 1000000
    def timetuple(self):
        dst = self.dst()
        return _struct((self.year, self.month, self.day, self.hour, self.minute, self.second, self.weekday(), self._yday(), -1 if dst is None else 1 if dst else 0))
    def utctimetuple(self):
        u = self - self.utcoffset() if self.utcoffset() else self
        return _struct((u.year, u.month, u.day, u.hour, u.minute, u.second, u.weekday(), u._yday(), 0))
    def _us(self): return (self.toordinal() * 86400 + self.hour * 3600 + self.minute * 60 + self.second) * 1000000 + self.microsecond
    def isoformat(self, sep="T", timespec="auto"): return date.isoformat(self) + sep + _fmt_time(self.hour, self.minute, self.second, self.microsecond, timespec) + _offset_text(self.utcoffset())
    def strftime(self, fmt): return _strftime(fmt, self.year, self.month, self.day, self.hour, self.minute, self.second, self.microsecond, self.weekday(), self._yday(), self)
    def __str__(self): return self.isoformat(" ")
    def __repr__(self):
        args = [str(x) for x in (self.year, self.month, self.day, self.hour, self.minute)]
        if self.second or self.microsecond: args.append(str(self.second))
        if self.microsecond: args.append(str(self.microsecond))
        if self.tzinfo is not None: args.append("tzinfo=" + repr(self.tzinfo))
        if self.fold: args.append("fold=1")
        return "datetime.datetime(" + ", ".join(args) + ")"
    def __reduce__(self): return type(self), (self.year, self.month, self.day, self.hour, self.minute, self.second, self.microsecond, self.tzinfo)
    def _key(self):
        off = self.utcoffset()
        return self._us() - (off._us() if off else 0)
    def __eq__(self, o): return (self.tzinfo is o.tzinfo or (self.utcoffset() is None) == (o.utcoffset() is None)) and self._key() == o._key() if isinstance(o, datetime) else NotImplemented
    def _order(self, o, f):
        if not isinstance(o, datetime): return NotImplemented
        if self.tzinfo is o.tzinfo: return f(self._us(), o._us())
        if (self.utcoffset() is None) != (o.utcoffset() is None): raise TypeError("can't compare offset-naive and offset-aware datetimes")
        return f(self._key(), o._key())
    def __hash__(self): return hash(self._key())
    def __add__(self, o):
        if not isinstance(o, timedelta): return NotImplemented
        return type(self)(*_split(self._us() + o._us()), self.tzinfo)
    __radd__ = __add__
    def __sub__(self, o):
        if isinstance(o, timedelta): return self + (-o)
        if isinstance(o, datetime):
            if self.tzinfo is o.tzinfo: return timedelta(microseconds=self._us() - o._us())
            if (self.utcoffset() is None) != (o.utcoffset() is None): raise TypeError("can't subtract offset-naive and offset-aware datetimes")
            return timedelta(microseconds=self._key() - o._key())
        return NotImplemented

datetime.min = datetime(1, 1, 1)
datetime.max = datetime(9999, 12, 31, 23, 59, 59, 999999)
datetime.resolution = timedelta(microseconds=1)

def _now():
    import time as _t
    return _t.time()
)VX", nullptr};
const char* const M32[] = {R"VX(# Decimal arithmetic: exact coefficient (int of any size) and exponent, rounded to the precision of the context.
import math as _m, contextvars as _cv
ROUND_CEILING, ROUND_DOWN, ROUND_FLOOR, ROUND_HALF_DOWN, ROUND_HALF_EVEN, ROUND_HALF_UP, ROUND_UP, ROUND_05UP = "ROUND_CEILING", "ROUND_DOWN", "ROUND_FLOOR", "ROUND_HALF_DOWN", "ROUND_HALF_EVEN", "ROUND_HALF_UP", "ROUND_UP", "ROUND_05UP"
MAX_PREC = MAX_EMAX = 999999999999999999
MIN_EMIN, MIN_ETINY = -999999999999999999, -1999999999999999997
HAVE_THREADS = HAVE_CONTEXTVAR = True
class DecimalException(ArithmeticError): pass
class Clamped(DecimalException): pass
class InvalidOperation(DecimalException): pass
class ConversionSyntax(InvalidOperation): pass
class DivisionByZero(DecimalException, ZeroDivisionError): pass
class DivisionImpossible(InvalidOperation): pass
class DivisionUndefined(InvalidOperation, ZeroDivisionError): pass
class Inexact(DecimalException): pass
class Rounded(DecimalException): pass
class Subnormal(DecimalException): pass
class Overflow(Inexact, Rounded): pass
class Underflow(Inexact, Rounded, Subnormal): pass
class FloatOperation(DecimalException, TypeError): pass
_signals = [Clamped, DivisionByZero, Inexact, Overflow, Rounded, Underflow, InvalidOperation, Subnormal, FloatOperation]

class Context:
    def __init__(self, prec=None, rounding=None, Emin=None, Emax=None, capitals=None, clamp=None, flags=None, traps=None):
        d = DefaultContext if "DefaultContext" in globals() else None
        self.prec = prec if prec is not None else d.prec if d else 28
        self.rounding = rounding or (d.rounding if d else ROUND_HALF_EVEN)
        self.Emin, self.Emax = -999999 if Emin is None else Emin, 999999 if Emax is None else Emax
        self.capitals, self.clamp = 1 if capitals is None else capitals, clamp or 0
        self.flags = self._map(flags or [])
        self.traps = self._map([InvalidOperation, DivisionByZero, Overflow] if traps is None and not d else d.traps if traps is None else traps)
    def _map(self, x): return dict(x) if isinstance(x, dict) else {s: s in x for s in _signals}
    def _raise(self, sig, msg="", result=None):
        base = InvalidOperation if issubclass(sig, InvalidOperation) else sig
        self.flags[base] = True
        if self.traps.get(base): raise base([sig])
        return NaN if result is None else result
    def Etiny(self): return self.Emin - self.prec + 1
    def Etop(self): return self.Emax - self.prec + 1
    def copy(self): return Context(self.prec, self.rounding, self.Emin, self.Emax, self.capitals, self.clamp, dict(self.flags), dict(self.traps))
    __copy__ = copy
    def clear_flags(self): self.flags = self._map([])
    def clear_traps(self): self.traps = self._map([])
    def create_decimal(self, x="0"): return Decimal(x)._fix(self)
    def create_decimal_from_float(self, f): return Decimal.from_float(f)._fix(self)
    def __repr__(self): return f"Context(prec={self.prec}, rounding={self.rounding}, Emin={self.Emin}, Emax={self.Emax}, capitals={self.capitals}, clamp={self.clamp}, flags=[{', '.join([s.__name__ for s, v in self.flags.items() if v])}], traps=[{', '.join([s.__name__ for s, v in self.traps.items() if v])}])"
def _two(name):
    def f(self, a, b):
        with localcontext(self) as c:
            r = getattr(Decimal(a), name)(Decimal(b))
            self.flags = c.flags
            return r
    return f
def _one(name):
    def f(self, a): return getattr(Decimal(a), name)(context=self)
    return f
for _n, _d in (("add", "__add__"), ("subtract", "__sub__"), ("multiply", "__mul__"), ("divide", "__truediv__"), ("divide_int", "__floordiv__"), ("remainder", "__mod__"), ("power", "__pow__"), ("divmod", "__divmod__"), ("compare", "compare"), ("max", "max"), ("min", "min"), ("quantize", "quantize")): setattr(Context, _n, _two(_d))
for _n in ("sqrt", "exp", "ln", "log10"): setattr(Context, _n, _one(_n))
Context.plus = lambda self, a: Decimal(a)._fix(self)
Context.minus = lambda self, a: (-Decimal(a))._fix(self)
Context.abs = lambda self, a: abs(Decimal(a))._fix(self)
Context.to_sci_string = lambda self, a: str(Decimal(a))
_ctx = _cv.ContextVar("decimal_context")
def getcontext():
    c = _ctx.get(None)
    if c is None:
        c = DefaultContext.copy()
        _ctx.set(c)
    return c
def setcontext(c): _ctx.set(c.copy() if c in (DefaultContext, BasicContext, ExtendedContext) else c)
class _Local:
    def __init__(self, c): self._new = c
    def __enter__(self):
        self._old = getcontext()
        _ctx.set(self._new)
        return self._new
    def __exit__(self, *a): _ctx.set(self._old)
def localcontext(ctx=None, **kw):
    c = (ctx or getcontext()).copy()
    for k, v in kw.items(): setattr(c, k, v)
    return _Local(c)

def _digits(n): return len(str(n)) if n else 1
def _p10(n): return 10 ** n
def _shift(c, drop, sign, rounding):
    """c / 10**drop rounded to an integer."""
    q, r = divmod(c, _p10(drop))
    if not r: return q
    half = r * 2 - _p10(drop)
    if rounding == ROUND_HALF_EVEN: up = half > 0 or half == 0 and q % 2 == 1
    elif rounding == ROUND_HALF_UP: up = half >= 0
    elif rounding == ROUND_HALF_DOWN: up = half > 0
    elif rounding == ROUND_DOWN: up = False
    elif rounding == ROUND_UP: up = True
    elif rounding == ROUND_CEILING: up = not sign
    elif rounding == ROUND_FLOOR: up = bool(sign)
    elif rounding == ROUND_05UP: up = q % 10 in (0, 5)
    else: raise TypeError("valid values for rounding are: [ROUND_CEILING, ROUND_FLOOR, ROUND_UP, ROUND_DOWN, ROUND_HALF_UP, ROUND_HALF_DOWN, ROUND_HALF_EVEN, ROUND_05UP]")
    return q + 1 if up else q

class DecimalTuple(tuple):
    sign, digits, exponent = property(lambda s: s[0]), property(lambda s: s[1]), property(lambda s: s[2])
    def __new__(cls, sign, digits, exponent): return tuple.__new__(cls, (sign, digits, exponent))
    def __repr__(self): return f"DecimalTuple(sign={self[0]}, digits={self[1]}, exponent={self[2]!r})"

class Decimal:
    __slots__ = ("_s", "_c", "_e", "_k")            # sign, coefficient, exponent, kind: "" finite, "F" infinity, "n" / "N" NaN
    def __new__(cls, value="0", context=None):
        self = object.__new__(cls)
        self._k = ""
        if isinstance(value, Decimal): self._s, self._c, self._e, self._k = value._s, value._c, value._e, value._k
        elif isinstance(value, int): self._s, self._c, self._e = int(value < 0), abs(int(value)), 0
        elif isinstance(value, str): return cls._parse(self, value)
        elif isinstance(value, float):
            c = context or getcontext()
            c.flags[FloatOperation] = True
            if c.traps.get(FloatOperation): raise FloatOperation("strict semantics for mixing floats and Decimals are enabled")
            return cls(cls.from_float(value)) if cls is not Decimal else cls.from_float(value)
        elif isinstance(value, (tuple, list)):
            if len(value) != 3: raise ValueError("Invalid tuple size in creation of Decimal from list or tuple.  The list or tuple should have exactly three elements.")
            self._s, digits, e = value
            self._c = int("".join(map(str, digits)) or "0")
            self._e, self._k = (0, e) if isinstance(e, str) else (e, "")
        else: raise TypeError(f"conversion from {type(value).__name__} to Decimal is not supported")
        return self
    @staticmethod
    def _parse(self, text):
        t = text.strip().replace("_", "").lower()
        self._s = int(t.startswith("-"))
        if t[:1] in "+-": t = t[1:]
        self._c = self._e = 0
        if t in ("inf", "infinity"): self._k = "F"
        elif t.startswith(("nan", "snan")) and (t.partition("nan")[2].isdigit() or t in ("nan", "snan")):
            self._k = "N" if t[0] == "s" else "n"
            self._c = int(t.partition("nan")[2] or 0)
        else:
            mant, _, exp = t.partition("e")
            whole, _, frac = mant.partition(".")
            if not (whole + frac).isdecimal() or not (whole + frac).isascii() or mant.count(".") > 1 or "e" in t and not exp.lstrip("+-").isdigit() or exp[:1] in "+-" and exp[1:2] in "+-" and len(exp) > 1:
                return getcontext()._raise(ConversionSyntax)
            self._c, self._e = int(whole + frac), int(exp or 0) - len(frac)
        return self
    @classmethod
    def _new(cls, s, c, e, k=""):
        self = object.__new__(Decimal)
        self._s, self._c, self._e, self._k = s, c, e, k
        return self
    @classmethod
    def from_float(cls, f):
        if isinstance(f, int): return cls(f)
        if not isinstance(f, float): raise TypeError("argument must be int or float")
        if _m.isnan(f) or _m.isinf(f): return cls(repr(f))
        n, d = abs(f).as_integer_ratio()
        k = d.bit_length() - 1
        return Decimal._new(int(_m.copysign(1, f) < 0), n * 5 ** k, -k)
    @classmethod
    def from_number(cls, x): return cls(x)
    def _fix(self, c):
        if self._k: return self
        if not self._c:
            top = c.Emax if not c.clamp else c.Etop()
            e = min(max(self._e, c.Etiny()), top)
            return self if e == self._e else Decimal._new(self._s, 0, e)
        n = _digits(self._c)
        lo = max(n + self._e - c.prec, c.Etiny())
        if n + self._e - 1 > c.Emax:
            c.flags[Inexact] = c.flags[Rounded] = True
            big = c.rounding in (ROUND_HALF_EVEN, ROUND_HALF_UP, ROUND_HALF_DOWN, ROUND_UP) or c.rounding == (ROUND_FLOOR if self._s else ROUND_CEILING)
            return c._raise(Overflow, "above Emax", Decimal._new(self._s, 0, 0, "F") if big else Decimal._new(self._s, _p10(c.prec) - 1, c.Etop()))
        if self._e >= lo: return self
        q = _shift(self._c, lo - self._e, self._s, c.rounding)
        c.flags[Rounded] = True
        inexact = q * _p10(lo - self._e) != self._c
        if _digits(q) > c.prec: q, lo = q // 10, lo + 1
        r = Decimal._new(self._s, q, lo)
        if inexact:
            c._raise(Inexact, "", r)
            if lo == c.Etiny() and _digits(q) < c.prec: c._raise(Underflow, "", r)
            if _digits(q) + lo - 1 > c.Emax: return r._fix(c)
        return r
    def _nan(self, o, c):
        for x in (self, o):
            if x is not None and x._k == "N":
                c._raise(InvalidOperation, "sNaN")
                return Decimal._new(x._s, x._c, 0, "n")
        for x in (self, o):
            if x is not None and x._k == "n": return x
        return None
    # ---- text
    def __str__(self): return self._text(False)
    def to_eng_string(self, context=None): return self._text(True)
    def _text(self, eng):
        s = "-" if self._s else ""
        if self._k: return s + ("Infinity" if self._k == "F" else ("sNaN" if self._k == "N" else "NaN") + (str(self._c) if self._c else ""))
        d = str(self._c)
        left = self._e + len(d)
        if self._e <= 0 and left > -6: dot = left
        elif not eng: dot = 1
        elif d == "0": dot = (left + 1) % 3 - 1
        else: dot = (left - 1) % 3 + 1
        if dot <= 0: whole, frac = "0", "." + "0" * -dot + d
        elif dot >= len(d): whole, frac = d + "0" * (dot - len(d)), ""
        else: whole, frac = d[:dot], "." + d[dot:]
        return s + whole + frac + ("" if left == dot else ("E" if getcontext().capitals else "e") + "%+d" % (left - dot))
    def __repr__(self): return f"Decimal('{self}')"
    def __format__(self, spec):
        import re
        m = re.match(r"(?:(.)?([<>=^]))?([-+ ])?(z)?(#)?(0)?(\d+)?([,_])?(?:\.(\d+))?([eEfFgGn%])?\Z", spec)
        if m is None: raise ValueError("invalid format string")
        fill, align, sign, z, alt, zero, width, group, prec, kind = m.groups()
        if zero and not align: fill, align = "0", "="
        x, pct = self, ""
        if kind == "%":
            if not x._k: x = Decimal._new(x._s, x._c, x._e + 2)
            kind, pct = "f", "%"
        if x._k: body = str(x).lstrip("-")
        else:
            rnd = getcontext().rounding
            p = None if prec is None else int(prec)
)VX", R"VX(            if kind in ("f", "F") and p is not None: x = x._rescale(-p, rnd)
            elif kind in ("e", "E") and p is not None and _digits(x._c) != p + 1:
                drop = _digits(x._c) - p - 1
                x = x._rescale(x._e + drop, rnd) if x._c else Decimal._new(x._s, 0, -p)
                if _digits(x._c) > p + 1: x = Decimal._new(x._s, x._c // 10, x._e + 1)
            elif kind in ("g", "G", "n", None) and p is not None and _digits(x._c) > (p or 1):
                drop = _digits(x._c) - (p or 1)
                x = x._rescale(x._e + drop, rnd)
                if _digits(x._c) > (p or 1): x = Decimal._new(x._s, x._c // 10, x._e + 1)
            d = str(x._c)
            left = x._e + len(d)
            if kind in ("e", "E"): dot = 1 if x._c or p is None else 1 - (p or 0) * 0
            elif kind in ("f", "F"): dot = left
            else: dot = left if x._e <= 0 and left > -6 else 1
            if kind in ("e", "E") and not x._c: d, left = "0" * (1 + (p or 0)), 1 if p is not None else left
            if dot <= 0: whole, frac = "0", "0" * -dot + d
            elif dot >= len(d): whole, frac = d + "0" * (dot - len(d)), ""
            else: whole, frac = d[:dot], d[dot:]
            if group: whole = format(int(whole), group)
            body = whole + ("." + frac if frac or alt else "")
            if left != dot or kind in ("e", "E"): body += ("E" if kind in ("E", "G", None) else "e") + "%+d" % (left - dot)
        s = "-" if x._s and not (z and not x._c) else sign if sign in ("+", " ") else ""
        body += pct
        n = int(width or 0) - len(s) - len(body)
        if n <= 0: return s + body
        f = fill or " "
        a = align or ">"
        return s + f * n + body if a == "=" else f * n + s + body if a == ">" else s + body + f * n if a == "<" else f * (n // 2) + s + body + f * (n - n // 2)
    # ---- arithmetic
    def __neg__(self, context=None):
        if self._k in ("n", "N"): return self
        c = context or getcontext()
        return Decimal._new(0 if not self._c and not self._k and c.rounding != ROUND_FLOOR else 1 - self._s, self._c, self._e, self._k)._fix(c)
    def __pos__(self, context=None):
        c = context or getcontext()
        return (Decimal._new(0, 0, self._e) if not self._c and not self._k and c.rounding != ROUND_FLOOR else self)._fix(c)
    def __abs__(self): return Decimal._new(0, self._c, self._e, self._k)._fix(getcontext())
    def _add(self, o, c):
        if self._k or o._k:
            n = self._nan(o, c)
            if n is not None: return n
            if self._k and o._k and self._s != o._s: return c._raise(InvalidOperation, "-INF + INF")
            return self if self._k else o
        e = min(self._e, o._e)
        a, b = self._c, o._c
        far = max(self._e, o._e) - e
        if far > c.prec * 2 + 50:           # one number is far smaller: only its sign matters for rounding
            big, small = (self, o) if self._e > o._e else (o, self)
            if big._c and small._c and _digits(big._c) + big._e > _digits(small._c) + small._e + c.prec + 3:
                k = c.prec + 3
                small = Decimal._new(small._s, 1, big._e - k)
                return big._add(small, c)
        a, b = a * _p10(self._e - e), b * _p10(o._e - e)
        r = (-a if self._s else a) + (-b if o._s else b)
        s = int(r < 0) if r else (self._s & o._s if c.rounding != ROUND_FLOOR else self._s | o._s)
        return Decimal._new(s, abs(r), e)._fix(c)
    def __add__(self, o): return NotImplemented if (o := _conv(o)) is None else self._add(o, getcontext())
    __radd__ = __add__
    def _flip(self): return Decimal._new(1 - self._s, self._c, self._e, self._k) if self._k not in ("n", "N") else self
    def __sub__(self, o): return NotImplemented if (o := _conv(o)) is None else self._add(o._flip(), getcontext())
    def __rsub__(self, o): return NotImplemented if (o := _conv(o)) is None else o - self
    def __mul__(self, o):
        if (o := _conv(o)) is None: return NotImplemented
        c, s = getcontext(), self._s ^ o._s
        if self._k or o._k:
            n = self._nan(o, c)
            if n is not None: return n
            if not self._k and not self._c or not o._k and not o._c: return c._raise(InvalidOperation, "0 * INF")
            return Decimal._new(s, 0, 0, "F")
        return Decimal._new(s, self._c * o._c, self._e + o._e)._fix(c)
    __rmul__ = __mul__
    def __truediv__(self, o):
        if (o := _conv(o)) is None: return NotImplemented
        c, s = getcontext(), self._s ^ o._s
        if self._k or o._k:
            n = self._nan(o, c)
            if n is not None: return n
            if self._k and o._k: return c._raise(InvalidOperation, "(+-)INF/(+-)INF")
            return Decimal._new(s, 0, 0, "F") if self._k else Decimal._new(s, 0, c.Etiny())
        if not o._c:
            if not self._c: return c._raise(DivisionUndefined)
            return c._raise(DivisionByZero, "", Decimal._new(s, 0, 0, "F"))
        if not self._c: return Decimal._new(s, 0, self._e - o._e)._fix(c)
        k = _digits(o._c) - _digits(self._c) + c.prec + 1
        e = self._e - o._e - k
        q, r = divmod(self._c * _p10(k), o._c) if k >= 0 else divmod(self._c, o._c * _p10(-k))
        if r: q += q % 5 == 0                # keeps the last digit honest for rounding
        else:
            ideal = self._e - o._e
            while e < ideal and q % 10 == 0: q, e = q // 10, e + 1
        return Decimal._new(s, q, e)._fix(c)
    def __rtruediv__(self, o): return NotImplemented if (o := _conv(o)) is None else o / self
    def _divide(self, o, c):
        """Quotient towards zero and remainder."""
        if self._k or o._k:
            n = self._nan(o, c)
            if n is not None: return n, n
            if self._k: return (c._raise(InvalidOperation, "INF // INF") if o._k else Decimal._new(self._s ^ o._s, 0, 0, "F")), c._raise(InvalidOperation, "INF % x")
            return Decimal._new(self._s ^ o._s, 0, 0), self._fix(c)
        if not o._c:
            if not self._c: return c._raise(DivisionUndefined), c._raise(DivisionUndefined)
            return c._raise(DivisionByZero, "", Decimal._new(self._s ^ o._s, 0, 0, "F")), c._raise(InvalidOperation, "x % 0")
        e = min(self._e, o._e)
        if _digits(self._c) + self._e - _digits(o._c) - o._e > c.prec + 1: return c._raise(DivisionImpossible), c._raise(DivisionImpossible)
        q, r = divmod(self._c * _p10(self._e - e), o._c * _p10(o._e - e))
        if q >= _p10(c.prec): return c._raise(DivisionImpossible), c._raise(DivisionImpossible)
        return Decimal._new(self._s ^ o._s, q, 0), Decimal._new(self._s, r, e)._fix(c)
    def __floordiv__(self, o): return NotImplemented if (o := _conv(o)) is None else self._quotient(o)
    def _quotient(self, o):
        c = getcontext()
        if not o._k and not o._c and not self._k and self._c: return c._raise(DivisionByZero, "", Decimal._new(self._s ^ o._s, 0, 0, "F"))
        return self._divide(o, c)[0]
    def __rfloordiv__(self, o): return NotImplemented if (o := _conv(o)) is None else o // self
    def __mod__(self, o):
        if (o := _conv(o)) is None: return NotImplemented
        c = getcontext()
        if not self._k and not o._k and not o._c: return c._raise(InvalidOperation if self._c else DivisionUndefined, "" if not self._c else "x % 0")
        if self._k == "F" and o._k not in ("n", "N"): return c._raise(InvalidOperation, "INF % x")
        return self._divide(o, c)[1]
    def __rmod__(self, o): return NotImplemented if (o := _conv(o)) is None else o % self
    def __divmod__(self, o): return NotImplemented if (o := _conv(o)) is None else self._divide(o, getcontext())
    def __rdivmod__(self, o): return NotImplemented if (o := _conv(o)) is None else o._divide(self, getcontext())
    def fma(self, b, c, context=None):
        b, c, ctx = Decimal(b), Decimal(c), context or getcontext()
        return Decimal._new(self._s ^ b._s, self._c * b._c, self._e + b._e)._add(c, ctx)
    def __pow__(self, o, mod=None):
        if (o := _conv(o)) is None: return NotImplemented
        c = getcontext()
        n = self._nan(o, c)
        if n is not None: return n
        if mod is not None: return Decimal(pow(int(self), int(o), int(mod)))
        if not o._k and not o._c: return c._raise(InvalidOperation, "0 ** 0") if not self._c and not self._k else Decimal(1)
        whole = not o._k and o == o.to_integral_value()
        neg = self._s and whole and int(o) % 2 == 1
        if self._s and self._c and not whole and not self._k: return c._raise(InvalidOperation, "x ** y with x negative and y not an integer")
        if not self._c and not self._k: return Decimal._new(int(neg), 0, 0) if not o._s else c._raise(DivisionByZero, "", Decimal._new(int(neg), 0, 0, "F"))
        if self._k: return Decimal._new(int(neg), 0, 0, "F") if not o._s else Decimal._new(int(neg), 0, 0)
        if o._k: return Decimal._new(0, 0, 0, "F") if (abs(self) > 1) != bool(o._s) else Decimal(1) if abs(self) == 1 else Decimal(0)
        if whole and abs(int(o)) < 100000 and _digits(self._c) * abs(int(o)) < 30000:
            k = int(o)
            r = Decimal._new(int(neg), self._c ** abs(k), self._e * abs(k))
            return r._fix(c) if k > 0 else Decimal(1) / r
        with localcontext(c) as w:
            w.prec = c.prec + 10 + max(0, o.adjusted())
            r = (o * abs(self).ln()).exp()
        r = Decimal._new(int(neg), r._c, r._e, r._k)
        return r._fix(c)
    def __rpow__(self, o): return NotImplemented if (o := _conv(o)) is None else o ** self
    def sqrt(self, context=None):
        c = context or getcontext()
        n = self._nan(None, c)
        if n is not None: return n
        if self._k: return self if not self._s else c._raise(InvalidOperation, "sqrt(-Infinity)")
        if not self._c: return Decimal._new(self._s, 0, self._e // 2)._fix(c)
        if self._s: return c._raise(InvalidOperation, "sqrt(-quantity), quantity > 0")
        e = self._e
        co = self._c * 10 if e % 2 else self._c
        e = (e - e % 2) // 2
        k = max(0, c.prec + 2 - (_digits(co) + 1) // 2)
        r = _m.isqrt(co * _p10(2 * k))
        exact = r * r == co * _p10(2 * k)
        ideal = self._e // 2
        if exact:
            while k and r % 10 == 0 and e - k < ideal: r, k = r // 10, k - 1
        elif r % 5 == 0: r += 1
        with localcontext(c) as w:
            w.rounding = ROUND_HALF_EVEN
            return Decimal._new(0, r, e - k)._fix(w)
    def exp(self, context=None):
        c = context or getcontext()
        n = self._nan(None, c)
        if n is not None: return n
        if self._k: return Decimal(0) if self._s else self
        if not self._c: return Decimal(1)
        p = c.prec + 8 + max(0, self.adjusted() + 1)
        if self.adjusted() > 7: return c._raise(Overflow, "above Emax", Decimal._new(0, 0, 0, "F")) if not self._s else Decimal._new(0, 0, c.Etiny())
        x = _fixed(self, p)
        k, one = 0, _p10(p)
        while abs(x) > one // 8 + 1: x, k = x // 2, k + 1
        p2 = _p10(k)
        x, one = x * p2, one * p2
        s = t = one
        i = 1
        while t:
            t = t * x // (one * i)
            if t == -1: break
            s, i = s + t, i + 1
        for _ in range(k): s = s * s // one
        with localcontext(c) as w:
            w.rounding = ROUND_HALF_EVEN
            return Decimal._new(0, s, -(p + k))._fix(w)
    def ln(self, context=None):
        c = context or getcontext()
        n = self._nan(None, c)
        if n is not None: return n
        if self._k: return self if not self._s else c._raise(InvalidOperation, "ln of a negative value")
        if not self._c: return Decimal._new(1, 0, 0, "F")
        if self._s: return c._raise(InvalidOperation, "ln of a negative value")
        if self == 1: return Decimal(0)
        p = c.prec + 12 + max(0, -(self - 1).adjusted() if self.adjusted() in (0, -1) else 0) + _digits(abs(self._e))
)VX", R"VX(        k = _digits(self._c) + self._e
        x = self._c * _p10(p - _digits(self._c)) if p >= _digits(self._c) else self._c // _p10(_digits(self._c) - p)      # in [0.1, 1)
        r = _ln(x, p) + k * _ln10(p)
        with localcontext(c) as w:
            w.rounding = ROUND_HALF_EVEN
            return Decimal._new(int(r < 0), abs(r), -p)._fix(w)
    def log10(self, context=None):
        c = context or getcontext()
        n = self._nan(None, c)
        if n is not None: return n
        if self._k: return self if not self._s else c._raise(InvalidOperation, "log10 of a negative value")
        if not self._c: return Decimal._new(1, 0, 0, "F")
        if self._s: return c._raise(InvalidOperation, "log10 of a negative value")
        d = str(self._c)
        if d[0] == "1" and not d[1:].strip("0"): return Decimal(self._e + len(d) - 1)._fix(c)
        with localcontext(c) as w:
            w.prec = c.prec + 10
            r = self.ln() / Decimal(10).ln()
        return r._fix(c)
    # ---- comparing
    def _cmp(self, o):
        if self._k or o._k:
            a, b = [(0 if not x._k else -1 if x._s else 1) for x in (self, o)]
            return (a > b) - (a < b)
        if not self._c and not o._c: return 0
        if not self._c: return 1 if o._s else -1
        if not o._c or self._s != o._s: return -1 if self._s else 1
        x, y = self.adjusted(), o.adjusted()
        if x != y: r = (x > y) - (x < y)
        else:
            e = min(self._e, o._e)
            a, b = self._c * _p10(self._e - e), o._c * _p10(o._e - e)
            r = (a > b) - (a < b)
        return -r if self._s else r
    def __eq__(self, o):
        if (o := _conv(o, True)) is None: return NotImplemented
        return False if "n" in (self._k + o._k).lower() else self._cmp(o) == 0
    def _order(self, o, f):
        if (o := _conv(o, True)) is None: return NotImplemented
        if "n" in (self._k + o._k).lower(): return getcontext()._raise(InvalidOperation, "comparison involving NaN", False)
        return f(self._cmp(o))
    def __lt__(self, o): return self._order(o, lambda r: r < 0)
    def __le__(self, o): return self._order(o, lambda r: r <= 0)
    def __gt__(self, o): return self._order(o, lambda r: r > 0)
    def __ge__(self, o): return self._order(o, lambda r: r >= 0)
    def compare(self, o, context=None):
        o = Decimal(o)
        n = self._nan(o, context or getcontext())
        return n if n is not None else Decimal(self._cmp(o))
    def compare_total(self, o, context=None):
        o = Decimal(o)
        r = self._cmp(o) or ((self._e > o._e) - (self._e < o._e)) * (-1 if self._s else 1)
        return Decimal(r)
    def __hash__(self):
        if self._k == "N": raise TypeError("Cannot hash a signaling NaN value.")
        if self._k: return object.__hash__(self) if self._k == "n" else hash(float(str(self)))
        if self == self.to_integral_value() and self.adjusted() < 400: return hash(int(self))
        f = float(self)
        return hash(f) if _m.isfinite(f) and Decimal.from_float(f) == self else hash(str(self.normalize()))
    def __bool__(self): return bool(self._k or self._c)
    # ---- conversion
    def __float__(self):
        if self._k == "N": raise ValueError("Cannot convert signaling NaN to float")
        return float(("-" if self._s else "") + ("nan" if self._k == "n" else "inf")) if self._k else float(str(self))
    def __int__(self):
        if self._k: raise (OverflowError if self._k == "F" else ValueError)("cannot convert " + ("Infinity" if self._k == "F" else "NaN") + " to integer")
        n = self._c * _p10(self._e) if self._e >= 0 else self._c // _p10(-self._e)
        return -n if self._s else n
    __trunc__ = __int__
    def __complex__(self): return complex(float(self), 0)
    def __floor__(self): return int(self.to_integral_value(ROUND_FLOOR))
    def __ceil__(self): return int(self.to_integral_value(ROUND_CEILING))
    def __round__(self, n=None):
        if n is None:
            if self._k: int(self)
            return int(self.to_integral_value(ROUND_HALF_EVEN))
        return self.quantize(Decimal._new(0, 1, -n))
    real, imag = property(lambda s: s), property(lambda s: Decimal(0))
    def conjugate(self): return self
    def as_tuple(self): return DecimalTuple(self._s, tuple([int(x) for x in str(self._c)]) if self._k != "F" else (0,), self._e if not self._k else self._k)
    def as_integer_ratio(self):
        if self._k: raise (OverflowError if self._k == "F" else ValueError)("cannot convert " + ("Infinity" if self._k == "F" else "NaN") + " to integer ratio")
        n, d = (self._c * _p10(self._e), 1) if self._e >= 0 else (self._c, _p10(-self._e))
        g = _m.gcd(n, d)
        return (-n if self._s else n) // g, d // g
    def adjusted(self): return 0 if self._k else self._e + _digits(self._c) - 1
    def canonical(self): return self
    def copy_abs(self): return Decimal._new(0, self._c, self._e, self._k)
    def copy_negate(self): return Decimal._new(1 - self._s, self._c, self._e, self._k)
    def copy_sign(self, o, context=None): return Decimal._new(Decimal(o)._s, self._c, self._e, self._k)
    def is_nan(self): return self._k in ("n", "N")
    def is_qnan(self): return self._k == "n"
    def is_snan(self): return self._k == "N"
    def is_infinite(self): return self._k == "F"
    def is_finite(self): return not self._k
    def is_signed(self): return bool(self._s)
    def is_zero(self): return not self._k and not self._c
    def is_normal(self, context=None): return not self._k and bool(self._c) and self.adjusted() >= (context or getcontext()).Emin
    def is_subnormal(self, context=None): return not self._k and bool(self._c) and self.adjusted() < (context or getcontext()).Emin
    def _rescale(self, e, rounding):
        if self._k: return self
        if self._e >= e: return Decimal._new(self._s, self._c * _p10(self._e - e), e)
        if not self._c: return Decimal._new(self._s, 0, e)
        return Decimal._new(self._s, _shift(self._c, e - self._e, self._s, rounding), e)
    def quantize(self, exp, rounding=None, context=None):
        c, exp = context or getcontext(), Decimal(exp)
        n = self._nan(exp, c)
        if n is not None: return n
        if self._k or exp._k: return self if self._k and exp._k else c._raise(InvalidOperation, "quantize with one INF")
        r = self._rescale(exp._e, rounding or c.rounding)
        if _digits(r._c) > c.prec or r._c and r.adjusted() > c.Emax or not c.Etiny() <= exp._e <= c.Emax: return c._raise(InvalidOperation, "quantize result has too many digits for current context")
        if r._e > self._e and self._c:
            c.flags[Rounded] = True
            if r._cmp(self): c.flags[Inexact] = True
        return r
    def same_quantum(self, o, context=None): return self._e == Decimal(o)._e
    def to_integral_value(self, rounding=None, context=None): return self if self._k or self._e >= 0 else self._rescale(0, rounding or (context or getcontext()).rounding)
    to_integral = to_integral_value
    def to_integral_exact(self, rounding=None, context=None):
        r = self.to_integral_value(rounding, context)
        if r != self: (context or getcontext()).flags[Inexact] = True
        return r
    def normalize(self, context=None):
        c = context or getcontext()
        r = self._fix(c)
        if r._k: return r
        if not r._c: return Decimal._new(r._s, 0, 0)
        d = str(r._c)
        z = len(d) - len(d.rstrip("0"))
        return Decimal._new(r._s, r._c // _p10(z), r._e + z)
    def scaleb(self, o, context=None): return Decimal._new(self._s, self._c, self._e + int(o), self._k)._fix(context or getcontext())
    def logb(self, context=None): return Decimal(self.adjusted())
    def remainder_near(self, o, context=None):
        o = Decimal(o)
        q = (self / o).to_integral_value(ROUND_HALF_EVEN)
        return self - o * q
    def _pick(self, o, sign, mag=False):
        o = Decimal(o)
        if self._k == "n" and o._k != "n": return o
        if o._k == "n": return self
        a, b = (abs(self), abs(o)) if mag else (self, o)
        r = a._cmp(b) or self._cmp(o) or self.compare_total(o)
        return (self if r * sign >= 0 else o)._fix(getcontext())
    def max(self, o, context=None): return self._pick(o, 1)
    def min(self, o, context=None): return self._pick(o, -1)
    def max_mag(self, o, context=None): return self._pick(o, 1, True)
    def min_mag(self, o, context=None): return self._pick(o, -1, True)
    def number_class(self, context=None):
        if self._k: return "NaN" if self._k == "n" else "sNaN" if self._k == "N" else ("-" if self._s else "+") + "Infinity"
        return ("-" if self._s else "+") + ("Zero" if not self._c else "Normal")
    def next_plus(self, context=None):
        c = (context or getcontext()).copy()
        c.rounding = ROUND_CEILING
        return self._add(Decimal._new(0, 1, c.Etiny() - 1), c)
    def next_minus(self, context=None):
        c = (context or getcontext()).copy()
        c.rounding = ROUND_FLOOR
        return self._add(Decimal._new(1, 1, c.Etiny() - 1), c)
    def __copy__(self): return self
    def __deepcopy__(self, memo): return self
    def __reduce__(self): return type(self), (str(self),)

def _conv(x, comparing=False):
    if isinstance(x, Decimal): return x
    if isinstance(x, int): return Decimal(x)
    if comparing:
        if isinstance(x, float):
            getcontext().flags[FloatOperation] = True
            return Decimal.from_float(x)
        if type(x).__name__ == "Fraction": return None
    return None
def _fixed(d, p):
    """d as an integer number of 10**-p."""
    e = d._e + p
    r = d._c * _p10(e) if e >= 0 else d._c // _p10(-e)
    return -r if d._s else r
def _ln(x, p):
    """ln(x / 10**p) * 10**p for x in [0.1, 1): Newton steps from the float value, each doubles the digits."""
    y = int(_m.log(x / _p10(p)) * 2 ** 50) * _p10(p) // 2 ** 50
    one = _p10(p)
    good = 14
    while True:
        e = _exp(y, p)
        y += 2 * one * (x - e) // (x + e)
        good *= 3
        if good > p + 5: return y
def _exp(y, p):
    k, one = 12, _p10(p + 6)
    y = y * _p10(6) // 2 ** k
    s = t = one
    i = 1
    while abs(t) > 1:
        t = t * y // (one * i)
        s, i = s + t, i + 1
    for _ in range(k): s = s * s // one
    return s // _p10(6)
_ln10_cache = {}
def _ln10(p):
    if p not in _ln10_cache:
        if len(_ln10_cache) > 50: _ln10_cache.clear()
        _ln10_cache[p] = -_ln(_p10(p + 6) // 10, p + 6) // _p10(6)
    return _ln10_cache[p]
DefaultContext = Context(28, ROUND_HALF_EVEN, traps=[InvalidOperation, DivisionByZero, Overflow], flags=[])
BasicContext = Context(9, ROUND_HALF_UP, traps=[DivisionByZero, Overflow, InvalidOperation, Clamped, Underflow], flags=[])
ExtendedContext = Context(9, ROUND_HALF_EVEN, traps=[], flags=[])
NaN = Decimal._new(0, 0, 0, "n")
)VX", nullptr};
const char* const M33[] = {R"VX(import re as _re
from heapq import nlargest as _nlargest
from collections import namedtuple as _nt
Match = _nt("Match", "a b size")
def _ratio(m, n): return 2.0 * m / n if n else 1.0
class SequenceMatcher:
    """Longest matching blocks of two sequences (Ratcliff / Obershelp)."""
    def __init__(self, isjunk=None, a="", b="", autojunk=True):
        self.isjunk, self.autojunk = isjunk, autojunk
        self.a = self.b = None
        self.set_seqs(a, b)
    def set_seqs(self, a, b):
        self.set_seq1(a)
        self.set_seq2(b)
    def set_seq1(self, a):
        self.a = a
        self.matching_blocks = self.opcodes = None
    def set_seq2(self, b):
        self.b = b
        self.matching_blocks = self.opcodes = self.fullbcount = None
        self.b2j = b2j = {}
        for i, x in enumerate(b): b2j.setdefault(x, []).append(i)
        self.bjunk, self.bpopular = set(), set()
        if self.isjunk: self.bjunk = {x for x in b2j if self.isjunk(x)}
        for x in self.bjunk: del b2j[x]
        if self.autojunk and len(b) >= 200:
            most = len(b) // 100 + 1
            self.bpopular = {x for x, l in b2j.items() if len(l) > most}
            for x in self.bpopular: del b2j[x]
    def find_longest_match(self, alo=0, ahi=None, blo=0, bhi=None):
        a, b, b2j, junk = self.a, self.b, self.b2j, self.bjunk
        ahi, bhi = len(a) if ahi is None else ahi, len(b) if bhi is None else bhi
        bi, bj, size, lens, none = alo, blo, 0, {}, []
        for i in range(alo, ahi):
            new = {}
            for j in b2j.get(a[i], none):
                if j < blo: continue
                if j >= bhi: break
                k = new[j] = lens.get(j - 1, 0) + 1
                if k > size: bi, bj, size = i - k + 1, j - k + 1, k
            lens = new
        for wanted in (False, True):
            while bi > alo and bj > blo and (b[bj - 1] in junk) == wanted and a[bi - 1] == b[bj - 1]: bi, bj, size = bi - 1, bj - 1, size + 1
            while bi + size < ahi and bj + size < bhi and (b[bj + size] in junk) == wanted and a[bi + size] == b[bj + size]: size += 1
        return Match(bi, bj, size)
    def get_matching_blocks(self):
        if self.matching_blocks is not None: return self.matching_blocks
        todo, found = [(0, len(self.a), 0, len(self.b))], []
        while todo:
            alo, ahi, blo, bhi = todo.pop()
            i, j, k = self.find_longest_match(alo, ahi, blo, bhi)
            if k:
                found.append((i, j, k))
                if alo < i and blo < j: todo.append((alo, i, blo, j))
                if i + k < ahi and j + k < bhi: todo.append((i + k, ahi, j + k, bhi))
        found.sort()
        out, i1, j1, k1 = [], 0, 0, 0
        for i2, j2, k2 in found:
            if i1 + k1 == i2 and j1 + k1 == j2: k1 += k2
            else:
                if k1: out.append(Match(i1, j1, k1))
                i1, j1, k1 = i2, j2, k2
        if k1: out.append(Match(i1, j1, k1))
        out.append(Match(len(self.a), len(self.b), 0))
        self.matching_blocks = out
        return out
    def get_opcodes(self):
        if self.opcodes is None:
            i = j = 0
            self.opcodes = out = []
            for ai, bj, size in self.get_matching_blocks():
                tag = "replace" if i < ai and j < bj else "delete" if i < ai else "insert" if j < bj else ""
                if tag: out.append((tag, i, ai, j, bj))
                i, j = ai + size, bj + size
                if size: out.append(("equal", ai, i, bj, j))
        return self.opcodes
    def get_grouped_opcodes(self, n=3):
        codes = self.get_opcodes()[:] or [("equal", 0, 1, 0, 1)]
        if codes[0][0] == "equal":
            t, i1, i2, j1, j2 = codes[0]
            codes[0] = t, max(i1, i2 - n), i2, max(j1, j2 - n), j2
        if codes[-1][0] == "equal":
            t, i1, i2, j1, j2 = codes[-1]
            codes[-1] = t, i1, min(i2, i1 + n), j1, min(j2, j1 + n)
        group = []
        for t, i1, i2, j1, j2 in codes:
            if t == "equal" and i2 - i1 > n + n:
                group.append((t, i1, min(i2, i1 + n), j1, min(j2, j1 + n)))
                yield group
                group = []
                i1, j1 = max(i1, i2 - n), max(j1, j2 - n)
            group.append((t, i1, i2, j1, j2))
        if group and not (len(group) == 1 and group[0][0] == "equal"): yield group
    def ratio(self): return _ratio(sum([m[2] for m in self.get_matching_blocks()]), len(self.a) + len(self.b))
    def quick_ratio(self):
        have = {}
        for x in self.b: have[x] = have.get(x, 0) + 1
        n = 0
        for x in self.a:
            if have.get(x, 0) > 0:
                have[x] -= 1
                n += 1
        return _ratio(n, len(self.a) + len(self.b))
    def real_quick_ratio(self): return _ratio(min(len(self.a), len(self.b)), len(self.a) + len(self.b))
def get_close_matches(word, possibilities, n=3, cutoff=0.6):
    if not n > 0: raise ValueError(f"n must be > 0: {n!r}")
    if not 0.0 <= cutoff <= 1.0: raise ValueError(f"cutoff must be in [0.0, 1.0]: {cutoff!r}")
    s, out = SequenceMatcher(), []
    s.set_seq2(word)
    for x in possibilities:
        s.set_seq1(x)
        if s.real_quick_ratio() >= cutoff and s.quick_ratio() >= cutoff and s.ratio() >= cutoff: out.append((s.ratio(), x))
    return [x for _, x in _nlargest(n, out)]
def _range(a, b, unified):
    n = b - a
    if unified: return str(a + 1) if n == 1 else f"{a + 1 if n else a},{n}"
    return str(a + 1 if n else a) if n <= 1 else f"{a + 1},{b}"
def unified_diff(a, b, fromfile="", tofile="", fromfiledate="", tofiledate="", n=3, lineterm="\n"):
    started = False
    for g in SequenceMatcher(None, a, b).get_grouped_opcodes(n):
        if not started:
            started = True
            yield "--- " + fromfile + ("\t" + fromfiledate if fromfiledate else "") + lineterm
            yield "+++ " + tofile + ("\t" + tofiledate if tofiledate else "") + lineterm
        yield f"@@ -{_range(g[0][1], g[-1][2], True)} +{_range(g[0][3], g[-1][4], True)} @@{lineterm}"
        for t, i1, i2, j1, j2 in g:
            if t == "equal":
                for l in a[i1:i2]: yield " " + l
                continue
            if t in ("replace", "delete"):
                for l in a[i1:i2]: yield "-" + l
            if t in ("replace", "insert"):
                for l in b[j1:j2]: yield "+" + l
def context_diff(a, b, fromfile="", tofile="", fromfiledate="", tofiledate="", n=3, lineterm="\n"):
    started = False
    for g in SequenceMatcher(None, a, b).get_grouped_opcodes(n):
        if not started:
            started = True
            yield "*** " + fromfile + ("\t" + fromfiledate if fromfiledate else "") + lineterm
            yield "--- " + tofile + ("\t" + tofiledate if tofiledate else "") + lineterm
        yield "***************" + lineterm
        yield f"*** {_range(g[0][1], g[-1][2], False)} ****{lineterm}"
        if any([t in ("replace", "delete") for t, *_ in g]):
            for t, i1, i2, _, _ in g:
                if t != "insert":
                    for l in a[i1:i2]: yield {"replace": "! ", "delete": "- ", "equal": "  "}[t] + l
        yield f"--- {_range(g[0][3], g[-1][4], False)} ----{lineterm}"
        if any([t in ("replace", "insert") for t, *_ in g]):
            for t, _, _, j1, j2 in g:
                if t != "delete":
                    for l in b[j1:j2]: yield {"replace": "! ", "insert": "+ ", "equal": "  "}[t] + l
def IS_LINE_JUNK(line, pat=None): return line.strip() in ("", "#")
def IS_CHARACTER_JUNK(ch, ws=" \t"): return ch in ws
class Differ:
    def __init__(self, linejunk=None, charjunk=None): self.linejunk, self.charjunk = linejunk, charjunk
    def compare(self, a, b):
        for t, i1, i2, j1, j2 in SequenceMatcher(self.linejunk, a, b).get_opcodes():
            if t == "equal":
                for l in a[i1:i2]: yield "  " + l
            elif t == "delete":
                for l in a[i1:i2]: yield "- " + l
            elif t == "insert":
                for l in b[j1:j2]: yield "+ " + l
            else:
                for l in self._replace(a, i1, i2, b, j1, j2): yield l
    def _plain(self, a, i1, i2, b, j1, j2):
        first, second = [("- ", x) for x in a[i1:i2]], [("+ ", x) for x in b[j1:j2]]
        if j2 - j1 < i2 - i1: first, second = second, first
        for p, l in first + second: yield p + l
    def _some(self, a, i1, i2, b, j1, j2):
        if i1 < i2:
            if j1 < j2:
                for l in self._replace(a, i1, i2, b, j1, j2): yield l
            else:
                for l in a[i1:i2]: yield "- " + l
        else:
            for l in b[j1:j2]: yield "+ " + l
    def _replace(self, a, i1, i2, b, j1, j2):
        best, cutoff, s, ei = 0.74, 0.75, SequenceMatcher(self.charjunk), None
        bi = bj = None
        for j in range(j1, j2):
            s.set_seq2(b[j])
            for i in range(i1, i2):
                if a[i] == b[j]:
                    if ei is None: ei, ej = i, j
                    continue
                s.set_seq1(a[i])
                if s.real_quick_ratio() > best and s.quick_ratio() > best and s.ratio() > best: best, bi, bj = s.ratio(), i, j
        if best < cutoff:
            if ei is None:
                for l in self._plain(a, i1, i2, b, j1, j2): yield l
                return
            bi, bj, best = ei, ej, 1.0
        else: ei = None
        for l in self._some(a, i1, bi, b, j1, bj): yield l
        x, y = a[bi], b[bj]
        if ei is None:
            p = q = ""
            s.set_seqs(x, y)
            for t, k1, k2, m1, m2 in s.get_opcodes():
                n, m = k2 - k1, m2 - m1
                if t == "replace": p, q = p + "^" * n, q + "^" * m
                elif t == "delete": p += "-" * n
                elif t == "insert": q += "+" * m
                else: p, q = p + " " * n, q + " " * m
            keep = lambda line, tags: "".join([c if t == " " and c.isspace() else t for c, t in zip(line, tags)]).rstrip()
            p, q = keep(x, p), keep(y, q)
            yield "- " + x
            if p: yield f"? {p}\n"
            yield "+ " + y
            if q: yield f"? {q}\n"
        else: yield "  " + x
        for l in self._some(a, bi + 1, i2, b, bj + 1, j2): yield l
def ndiff(a, b, linejunk=None, charjunk=IS_CHARACTER_JUNK): return Differ(linejunk, charjunk).compare(a, b)
def restore(delta, which):
    for l in delta:
        if l[:2] in ("  ", {1: "- ", 2: "+ "}[int(which)]): yield l[2:]
)VX", nullptr};
const char* const M34[] = {R"VX(# Messages with headers: e-mail, HTTP, package metadata.
class Message:
    def __init__(self, policy=None): self._h, self._payload, self.preamble, self.epilogue, self.defects = [], None, None, None, []
    def __len__(self): return len(self._h)
    def __contains__(self, n): return any([k.lower() == n.lower() for k, _ in self._h])
    def __getitem__(self, n): return self.get(n)
    def __setitem__(self, n, v): self._h.append((n, str(v)))
    def __delitem__(self, n): self._h = [(k, v) for k, v in self._h if k.lower() != n.lower()]
    def __iter__(self): return iter(self.keys())
    def get(self, n, default=None):
        for k, v in self._h:
            if k.lower() == n.lower(): return v
        return default
    def get_all(self, n, default=None): return [v for k, v in self._h if k.lower() == n.lower()] or default
    getheader = get
    def keys(self): return [k for k, _ in self._h]
    def values(self): return [v for _, v in self._h]
    def items(self): return list(self._h)
    raw_items = items
    def add_header(self, n, v, **params): self._h.append((n, "; ".join(([v] if v is not None else []) + [k.replace("_", "-") if x is None else f'{k.replace("_", "-")}="{x}"' for k, x in params.items()])))
    def replace_header(self, n, v):
        for i, (k, _) in enumerate(self._h):
            if k.lower() == n.lower():
                self._h[i] = (k, v)
                return
        raise KeyError(n)
    def get_payload(self, i=None, decode=False):
        p = self._payload
        if isinstance(p, list) and i is not None: return p[i]
        if not decode or p is None: return p
        enc = (self.get("content-transfer-encoding") or "").lower()
        if enc == "base64":
            import base64
            return base64.b64decode(p)
        if enc == "quoted-printable":
            import quopri
            return quopri.decodestring(p.encode())
        return p.encode("utf-8", "surrogateescape") if isinstance(p, str) else p
    def set_payload(self, p, charset=None): self._payload = p
    def is_multipart(self): return isinstance(self._payload, list)
    def attach(self, part): self._payload = (self._payload or []) + [part]
    def walk(self):
        yield self
        for p in self._payload if self.is_multipart() else ():
            for x in p.walk(): yield x
    def _params(self, header):
        import re
        v = self.get(header)
        if v is None: return None, {}
        first, _, rest = v.partition(";")
        return first.strip(), {k.lower(): (q if q else p).replace('\\"', '"') for k, q, p in re.findall(r';?\s*([\w*!#$&+.^`|~-]+)\s*=\s*(?:"((?:[^"\\]|\\.)*)"|([^;]*))', rest)}
    def get_content_type(self):
        t = (self._params("content-type")[0] or "").lower()
        return t if t.count("/") == 1 else "text/plain"
    def get_content_maintype(self): return self.get_content_type().split("/")[0]
    def get_content_subtype(self): return self.get_content_type().split("/")[1]
    def get_param(self, name, failobj=None, header="content-type"): return self._params(header)[1].get(name.lower(), failobj)
    def get_params(self, failobj=None, header="content-type"):
        f, p = self._params(header)
        return failobj if f is None else [(f, "")] + list(p.items())
    def get_content_charset(self, failobj=None):
        c = self.get_param("charset")
        return c.lower().strip() if c else failobj
    def get_filename(self, failobj=None): return self.get_param("filename", None, "content-disposition") or self.get_param("name", failobj)
    def get_boundary(self, failobj=None): return self.get_param("boundary", failobj)
    def get_content_disposition(self): return (self._params("content-disposition")[0] or "").lower() or None
    def as_string(self, unixfrom=False, maxheaderlen=0):
        head = "".join([f"{k}: {v}\n" for k, v in self._h])
        if not self.is_multipart(): return head + "\n" + (self._payload or "")
        b = self.get_boundary()
        if not b:
            b = "===============" + str(id(self)) + "=="
            if "content-type" in self: self.replace_header("content-type", self["content-type"] + f'; boundary="{b}"')
            else: self["Content-Type"] = f'multipart/mixed; boundary="{b}"'
            return self.as_string()
        return head + "\n" + "".join([f"--{b}\n{p.as_string()}\n" for p in self._payload]) + f"--{b}--\n"
    __str__ = as_string
    def as_bytes(self, *a): return self.as_string().encode("utf-8", "surrogateescape")
    __bytes__ = as_bytes
class EmailMessage(Message):
    def set_content(self, text, subtype="plain", charset="utf-8", **kw):
        if isinstance(text, bytes):
            import base64
            del self["Content-Type"]
            self["Content-Type"], self["Content-Transfer-Encoding"] = f"{subtype}/{charset}" if "/" not in subtype else subtype, "base64"
            self._payload = base64.encodebytes(text).decode()
        else:
            self["Content-Type"] = f'text/{subtype}; charset="{charset}"'
            self._payload = text if text.endswith("\n") else text + "\n"
    def get_content(self):
        p = self.get_payload(decode=True)
        return p.decode(self.get_content_charset("utf-8"), "replace") if self.get_content_maintype() == "text" else p
    def get_body(self, preferencelist=("related", "html", "plain")):
        for want in preferencelist:
            for p in self.walk():
                if p.get_content_type() == "text/" + want and p.get_content_disposition() != "attachment": return p
    def iter_attachments(self): return (p for p in self.walk() if p.get_content_disposition() == "attachment")
    def add_attachment(self, data, maintype="application", subtype="octet-stream", filename=None, **kw):
        if not self.is_multipart():
            body = EmailMessage()
            body._payload = self._payload
            for n in ("Content-Type", "Content-Transfer-Encoding"):
                if n in self:
                    body[n] = self[n]
                    del self[n]
            self["Content-Type"] = "multipart/mixed"
            self._payload = [body] if body._payload is not None else []
        import base64
        p = EmailMessage()
        p["Content-Type"], p["Content-Transfer-Encoding"] = f"{maintype}/{subtype}", "base64"
        p.add_header("Content-Disposition", "attachment", **({"filename": filename} if filename else {}))
        p._payload = base64.encodebytes(data.encode() if isinstance(data, str) else data).decode()
        self._payload.append(p)
)VX", nullptr};
const char* const M35[] = {R"VX(from email.message import Message
class MIMEBase(Message):
    def __init__(self, _maintype, _subtype, **params):
        super().__init__()
        self.add_header("Content-Type", f"{_maintype}/{_subtype}", **params)
        self["MIME-Version"] = "1.0"
)VX", nullptr};
const char* const M36[] = {R"VX(from email.mime.base import MIMEBase
class MIMEMultipart(MIMEBase):
    def __init__(self, _subtype="mixed", boundary=None, _subparts=None, **params):
        super().__init__("multipart", _subtype, **({"boundary": boundary} if boundary else {}), **params)
        self._payload = list(_subparts or [])
)VX", nullptr};
const char* const M37[] = {R"VX(from email.mime.base import MIMEBase
class MIMEText(MIMEBase):
    def __init__(self, _text, _subtype="plain", _charset=None):
        super().__init__("text", _subtype, charset=_charset or ("us-ascii" if _text.isascii() else "utf-8"))
        self.set_payload(_text)
)VX", nullptr};
const char* const M38[] = {R"VX()VX", nullptr};
const char* const M39[] = {R"VX(import re
from email.message import Message
class Parser:
    def __init__(self, _class=None, *, policy=None): self._c = _class or Message
    def parse(self, fp, headersonly=False): return self.parsestr(fp.read(), headersonly)
    def parsestr(self, text, headersonly=False):
        m, lines, i = self._c(), re.split(r"(?<=\n)|(?<=\r)(?!\n)", text) if "\r" in text else text.splitlines(True), 0
        name = value = None
        while i < len(lines):
            l = lines[i].rstrip("\r\n")
            if l[:1] in (" ", "\t") and name is not None and l: value += "\n" + l
            else:
                if name is not None: m._h.append((name, value))
                name = None
                k = l.find(":")
                if k <= 0 or " " in l[:k].strip() and not l.startswith("From "): break
                name, value = l[:k], l[k + 1:].lstrip(" \t")
            i += 1
        if name is not None: m._h.append((name, value))
        if i < len(lines) and not lines[i].strip("\r\n"): i += 1
        body = "".join(lines[i:])
        b = m.get_boundary() if m.get_content_maintype() == "multipart" else None
        if b and not headersonly:
            parts = re.split(r"(?:^|\r?\n)--" + re.escape(b) + r"(--)?[ \t]*(?:\r?\n|$)", body)
            m.preamble, m._payload = parts[0] or None, []
            for k in range(1, len(parts) - 1, 2):
                if parts[k] == "--": break
                m._payload.append(self.parsestr(parts[k + 1]))
        else: m._payload = body
        return m
HeaderParser = Parser
class BytesParser(Parser):
    def parse(self, fp, headersonly=False): return self.parsebytes(fp.read(), headersonly)
    def parsebytes(self, b, headersonly=False): return self.parsestr(b.decode("utf-8", "surrogateescape"), headersonly)
BytesHeaderParser = BytesParser
class FeedParser:
    def __init__(self, _factory=None, *, policy=None): self._c, self._t = _factory, []
    def feed(self, s): self._t.append(s)
    def close(self): return Parser(self._c).parsestr("".join(self._t))
)VX", nullptr};
const char* const M40[] = {R"VX(class Policy:
    def clone(self, **kw): return self
default = compat32 = SMTP = HTTP = strict = Policy()
)VX", nullptr};
const char* const M41[] = {R"VX(import re
from datetime import datetime, timezone, timedelta
_D, _M = ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"], ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
def format_datetime(dt, usegmt=False):
    z = "GMT" if usegmt else "-0000" if dt.tzinfo is None else dt.strftime("%z")
    return f"{_D[dt.weekday()]}, {dt.day:02} {_M[dt.month - 1]} {dt.year:04} {dt.hour:02}:{dt.minute:02}:{dt.second:02} {z}"
def formatdate(timeval=None, localtime=False, usegmt=False):
    import time
    t = time.time() if timeval is None else timeval
    dt = datetime.fromtimestamp(t, timezone.utc)
    return format_datetime(dt.astimezone() if localtime else dt.replace(tzinfo=None) if not usegmt else dt, usegmt)
_ZONES = {"GMT": 0, "UT": 0, "UTC": 0, "Z": 0, "EST": -300, "EDT": -240, "CST": -360, "CDT": -300, "MST": -420, "MDT": -360, "PST": -480, "PDT": -420}
def parsedate_tz(s):
    m = re.match(r"\s*(?:[A-Za-z]+,?\s+)?(\d{1,2})[\s-]+([A-Za-z]{3})[a-z]*[\s-]+(\d{2,4})\s+(\d{1,2}):(\d\d)(?::(\d\d))?(?:\s+([+-]\d{4}|[A-Za-z]+))?", s or "")
    if not m: return None
    d, mo, y, h, mi, sec, z = m.groups()
    if mo.title() not in _M: return None
    y = int(y) + (0 if len(y) > 2 else 2000 if int(y) < 69 else 1900)
    off = None if z is None or z == "-0000" else (int(z[1:3]) * 60 + int(z[3:])) * (-1 if z[0] == "-" else 1) * 60 if z[0] in "+-" else _ZONES.get(z.upper(), 0) * 60
    return y, _M.index(mo.title()) + 1, int(d), int(h), int(mi), int(sec or 0), 0, 1, -1, off
def parsedate(s):
    t = parsedate_tz(s)
    return t and t[:9]
def parsedate_to_datetime(s):
    t = parsedate_tz(s)
    if t is None: raise ValueError(f"Invalid date value or format {str(s)!r}")
    return datetime(*t[:6], tzinfo=None if t[9] is None else timezone(timedelta(seconds=t[9])) if t[9] else timezone.utc)
def mktime_tz(t): return datetime(*t[:6], tzinfo=timezone(timedelta(seconds=t[9] or 0))).timestamp()
def parseaddr(a, *, strict=True):
    m = re.match(r'\s*(?:"?((?:[^"<\\]|\\.)*?)"?\s*<([^>]*)>|(\S+@\S+))\s*$', a or "")
    return ("", "") if not m else ("", m.group(3)) if m.group(3) else (m.group(1).replace('\\"', '"').strip(), m.group(2).strip())
def getaddresses(l, *, strict=True): return [parseaddr(p) for x in l for p in re.split(r",(?=(?:[^\"]*\"[^\"]*\")*[^\"]*$)", x) if p.strip()]
def formataddr(p, charset="utf-8"): return (f'"{p[0]}" <{p[1]}>' if re.search(r'[][\\()<>@,:;".]', p[0]) else f"{p[0]} <{p[1]}>") if p[0] else p[1]
def make_msgid(idstring=None, domain="localhost"):
    import uuid
    return f"<{uuid.uuid4().hex}@{domain}>"
def quote(s): return s.replace("\\", "\\\\").replace('"', '\\"')
def unquote(s): return s[1:-1].replace('\\"', '"').replace("\\\\", "\\") if len(s) > 1 and s[0] == s[-1] == '"' else s
)VX", nullptr};
const char* const M42[] = {R"VX(from email.message import Message, EmailMessage
def message_from_string(s, _class=None, *, policy=None):
    from email.parser import Parser
    return Parser(_class).parsestr(s)
def message_from_bytes(b, _class=None, *, policy=None): return message_from_string(b.decode("utf-8", "surrogateescape"), _class)
def message_from_file(f, *a, **kw): return message_from_string(f.read(), *a, **kw)
def message_from_binary_file(f, *a, **kw): return message_from_bytes(f.read(), *a, **kw)
)VX", nullptr};
const char* const M43[] = {R"VX(class auto:
    def __init__(self): self.value = None
    def _get(self): return self.value
    def __or__(self, o): return _Later(self, o, lambda a, b: a | b)         # RW = R | W before R and W have values
    def __and__(self, o): return _Later(self, o, lambda a, b: a & b)
    def __xor__(self, o): return _Later(self, o, lambda a, b: a ^ b)
    __ror__, __rand__, __rxor__ = __or__, __and__, __xor__
class _Later(auto):
    def __init__(self, a, b, f): self._a, self._b, self._f = a, b, f
    def _get(self): return self._f(*[x._get() if isinstance(x, auto) else x for x in (self._a, self._b)])

def _is_member(name, value):
    if name.startswith("__") and name.endswith("__") or name.startswith("_") and name.endswith("_"):
        return False
    if type(value).__name__ in ("function", "staticmethod", "classmethod", "property", "type"):
        return False
    return not hasattr(type(value), "__get__")

_NATIVE = (int, str, float, bytes, tuple)
class EnumMeta(type):
    def __init__(cls, name, bases, ns, **kw):
        native = None                       # class Color(str, Enum), class N(int, Enum): members are real str / int objects
        for c in cls.__mro__:
            if c in _NATIVE:
                native = c
        cls._member_type_ = native
        if native is not None:
            if "__hash__" not in ns:
                cls.__hash__ = native.__hash__
            if "__eq__" not in ns:
                cls.__eq__ = native.__eq__
        make = ns.get("__new__")
        init = None
        for c in cls.__mro__:
            if "__init__" in c.__dict__:
                init = c.__dict__["__init__"]
                break
        cls._member_map_ = {}               # name → member, aliases included
        cls._member_names_ = []
        cls._value_list_ = []
        previous = []
        for k, v in ns.items():
            if not _is_member(k, v):
                continue
            if isinstance(v, _Later):
                v = v._get()
            elif isinstance(v, auto):
                v.value = v = cls._generate_next_value_(k, 1, len(previous), previous)
            elif isinstance(v, tuple) and any(isinstance(x, auto) for x in v):
                v = tuple([cls._generate_next_value_(k, 1, len(previous), previous) if isinstance(x, auto) else x for x in v])
            m = None
            if init is None and make is None:
                for other in cls._value_list_:
                    if other._value_ == v:
                        m = other
            if m is None:
                args = v if isinstance(v, tuple) else (v,)
                if make is not None:
                    m = make(cls, *args)
                elif native is not None:
                    m = native.__new__(cls, *args)
                    v = native(*args)
                else:
                    m = object.__new__(cls)
                object.__setattr__(m, "_name_", k)
                if "_value_" not in m.__dict__:
                    object.__setattr__(m, "_value_", v)
                v = m._value_
                if init is not None:
                    if isinstance(v, tuple): init(m, *v)
                    else: init(m, v)
                for other in cls._value_list_:
                    if other._value_ == m._value_:
                        m = other
                        break
                else:
                    cls._member_names_.append(k)
                    cls._value_list_.append(m)
            previous.append(m._value_)
            cls._member_map_[k] = m
            setattr(cls, k, m)
        cls._value_map_ = {}
        for m in cls._value_list_:
            try:
                cls._value_map_[m._value_] = m
            except TypeError:
                pass
        cls.__members__ = cls._member_map_
    def __call__(cls, value, names=None):
        if names is not None:
            return _functional(cls, value, names)
        if type(value) is cls:
            return value
        try:
            m = cls._value_map_.get(value)
        except TypeError:
            m = None
        if m is None:
            for x in cls._value_list_:
                if x._value_ == value:
                    return x
            m = cls._missing_(value)
        if m is None:
            raise ValueError(f"{value!r} is not a valid {cls.__name__}")
        return m
    def __iter__(cls): return iter(list(cls._value_list_))
    def __reversed__(cls): return reversed(cls._value_list_)
    def __len__(cls): return len(cls._value_list_)
    def __bool__(cls): return True
    def __getitem__(cls, name): return cls._member_map_[name]
    def __contains__(cls, x):
        return x in cls._value_list_ if isinstance(x, Enum) else any(m._value_ == x for m in cls._value_list_)
    def __repr__(cls): return f"<enum '{cls.__name__}'>" if not issubclass(cls, Flag) else f"<flag '{cls.__name__}'>"

def _functional(base, name, names):
    if isinstance(names, str):
        names = names.replace(",", " ").split()
    items = names.items() if isinstance(names, dict) else [(n, auto()) if isinstance(n, str) else n for n in names]
    return type(name, (base,), dict(items))

class Flag: pass
class Enum(metaclass=EnumMeta):
    def _generate_next_value_(name, start, count, last_values):
        return max(last_values) + 1 if last_values else start
    @classmethod
    def _missing_(cls, value): return None
    @property
    def name(self): return self._name_
    @property
    def value(self): return self._value_
    def __setattr__(self, k, v):
        if k in ("name", "value"):
            raise AttributeError(f"<enum '{type(self).__name__}'> cannot set attribute '{k}'")
        object.__setattr__(self, k, v)
    def __repr__(self): return f"<{type(self).__name__}.{self._name_}: {self._value_!r}>"
    def __str__(self): return f"{type(self).__name__}.{self._name_}"
    def __format__(self, spec): return format(str(self), spec)
    def __hash__(self): return hash(self._name_)
    def __eq__(self, o): return self is o

class IntEnum(int, Enum):
    def __str__(self): return str(self._value_)

class StrEnum(str, Enum):
    def _generate_next_value_(name, start, count, last_values): return name.lower()
    def __str__(self): return self._value_

class Flag(Enum):
    def _generate_next_value_(name, start, count, last_values):
        return 1 << max(last_values).bit_length() if last_values else start
    @classmethod
    def _missing_(cls, value):
        if not isinstance(value, int):
            return None
        known = 0
        for m in cls._value_list_:
            known |= m._value_
        if value < 0:
            value = known & value
        if value & ~known:
            raise ValueError(f"{value!r} is not a valid {cls.__name__}")
        for m in cls._value_list_:
            if m._value_ == value:
                return m
        m = object.__new__(cls) if cls._member_type_ is None else cls._member_type_.__new__(cls, value)
        object.__setattr__(m, "_value_", value)
        names = [x._name_ for x in cls._value_list_ if x._value_ & value == x._value_ and x._value_ and x._value_ & (x._value_ - 1) == 0]
        object.__setattr__(m, "_name_", "|".join(names) if names else None)
        cls._value_map_[value] = m
        return m
    def _bits(self, o):
        return o._value_ if type(o) is type(self) else o if isinstance(self, IntFlag) and isinstance(o, int) else None
    def __or__(self, o):
        b = self._bits(o)
        return NotImplemented if b is None else type(self)(self._value_ | b)
    def __and__(self, o):
        b = self._bits(o)
        return NotImplemented if b is None else type(self)(self._value_ & b)
    def __xor__(self, o):
        b = self._bits(o)
        return NotImplemented if b is None else type(self)(self._value_ ^ b)
    __ror__ = __or__
    __rand__ = __and__
    __rxor__ = __xor__
    def __invert__(self): return type(self)(~self._value_)
    def __contains__(self, o): return o._value_ & self._value_ == o._value_
    def __bool__(self): return self._value_ != 0
    def __iter__(self): return iter([m for m in type(self)._value_list_ if m._value_ & self._value_ and m._value_ & (m._value_ - 1) == 0])
    def __len__(self): return len(list(iter(self)))
    def __repr__(self):
        return f"<{type(self).__name__}: {self._value_}>" if self._name_ is None else f"<{type(self).__name__}.{self._name_}: {self._value_}>"
    def __str__(self): return f"{type(self).__name__}({self._value_})" if self._name_ is None else f"{type(self).__name__}.{self._name_}"

class IntFlag(int, Flag):
    def __str__(self): return str(self._value_)
    def __iter__(self): return iter([m for m in type(self)._value_list_ if m._value_ & self._value_ and m._value_ & (m._value_ - 1) == 0])

EnumType = EnumMeta

def unique(cls):
    dup = [f"{k} -> {m._name_}" for k, m in cls._member_map_.items() if k != m._name_]
    if dup:
        raise ValueError(f"duplicate values found in {cls!r}: " + ", ".join(dup))
    return cls
)VX", nullptr};
const char* const M44[] = {R"VX(EPERM, ENOENT, ESRCH, EINTR, EIO, ENXIO, E2BIG, ENOEXEC, EBADF, ECHILD, EAGAIN, ENOMEM, EACCES, EFAULT = range(1, 15)
EBUSY, EEXIST, EXDEV, ENODEV, ENOTDIR, EISDIR, EINVAL, ENFILE, EMFILE, ENOTTY = range(16, 26)
EFBIG, ENOSPC, ESPIPE, EROFS, EMLINK, EPIPE, EDOM, ERANGE = range(27, 35)
import sys as _s
EWOULDBLOCK = EAGAIN
if _s.platform == "win32":
    EADDRINUSE, ECONNABORTED, ECONNREFUSED, ECONNRESET, EHOSTUNREACH, EINPROGRESS, EISCONN, ENETUNREACH, ENOTCONN, ENOTEMPTY, ETIMEDOUT, ENAMETOOLONG, ELOOP, ENOSYS = 100, 106, 107, 108, 110, 112, 113, 118, 126, 41, 138, 38, 114, 40
elif _s.platform == "darwin":
    EAGAIN = EWOULDBLOCK = 35
    EADDRINUSE, ECONNABORTED, ECONNREFUSED, ECONNRESET, EHOSTUNREACH, EINPROGRESS, EISCONN, ENETUNREACH, ENOTCONN, ENOTEMPTY, ETIMEDOUT, ENAMETOOLONG, ELOOP, ENOSYS = 48, 53, 61, 54, 65, 36, 56, 51, 57, 66, 60, 63, 62, 78
else:
    EADDRINUSE, ECONNABORTED, ECONNREFUSED, ECONNRESET, EHOSTUNREACH, EINPROGRESS, EISCONN, ENETUNREACH, ENOTCONN, ENOTEMPTY, ETIMEDOUT, ENAMETOOLONG, ELOOP, ENOSYS = 98, 103, 111, 104, 113, 115, 106, 101, 107, 39, 110, 36, 40, 38
errorcode = {v: k for k, v in list(globals().items()) if k[:1] == "E" and isinstance(v, int) and k != "EWOULDBLOCK"}
)VX", nullptr};
const char* const M45[] = {R"VX(import re
_cache = {}
def translate(pat):
    out, i = "", 0
    while i < len(pat):
        c = pat[i]
        i += 1
        if c == "*":
            if not out.endswith(".*"):
                out += ".*"
        elif c == "?":
            out += "."
        elif c == "[":
            j = i + (pat[i:i + 1] == "!")
            j += pat[j:j + 1] == "]"
            while j < len(pat) and pat[j] != "]":
                j += 1
            if j >= len(pat):
                out += "\\["
            else:
                body = pat[i:j].replace("\\", "\\\\").replace("[", "\\[")
                i = j + 1
                out += "[" + ("^" + body[1:] if body[0] == "!" else "\\" + body if body[0] == "^" else body) + "]"
        else:
            out += re.escape(c)
    return "(?s:" + out + ")\\Z"
def _rx(pat):
    r = _cache.get(pat)
    if r is None:
        if len(_cache) > 500:
            _cache.clear()
        r = _cache[pat] = re.compile(translate(pat))
    return r
def fnmatchcase(name, pat): return _rx(pat).match(name) is not None
def fnmatch(name, pat):
    from os.path import normcase
    return fnmatchcase(normcase(name), normcase(pat))
def filter(names, pat):
    from os.path import normcase
    r = _rx(normcase(pat))
    return [n for n in names if r.match(normcase(n))]
def filterfalse(names, pat):
    keep = set(filter(names, pat))
    return [n for n in names if n not in keep]
)VX", nullptr};
const char* const M46[] = {R"VX(import math, re
_FORMAT = re.compile(r"\s*([-+]?)(?=\d|\.\d)(\d*(?:_\d+)*)(?:(?:/(\d+(?:_\d+)*))?|(?:\.(\d*(?:_\d+)*))?(?:[eE]([-+]?\d+))?)\s*\Z")
def _pair(x):
    """(numerator, denominator) of an exact number, or None."""
    if isinstance(x, Fraction): return x._n, x._d
    if isinstance(x, int): return int(x), 1
    return None
class Fraction:
    __slots__ = ("_n", "_d")
    def __reduce__(self): return type(self), (self._n, self._d)
    def __new__(cls, numerator=0, denominator=None):
        self = object.__new__(cls)
        if denominator is None:
            if isinstance(numerator, int): self._n, self._d = int(numerator), 1
            elif isinstance(numerator, Fraction): self._n, self._d = numerator._n, numerator._d
            elif isinstance(numerator, str):
                m = _FORMAT.match(numerator)
                if m is None: raise ValueError(f"Invalid literal for Fraction: {numerator!r}")
                sign, n, d, dec, exp = m.groups()
                n = int(n or "0")
                if d: d = int(d)
                else:
                    d = 1
                    if dec:
                        dec = dec.replace("_", "")
                        d = 10 ** len(dec)
                        n = n * d + int(dec)
                    if exp:
                        e = int(exp)
                        if e >= 0: n *= 10 ** e
                        else: d *= 10 ** -e
                if d == 0: raise ZeroDivisionError(f"Fraction({n}, 0)")
                g = math.gcd(n, d)
                self._n, self._d = (-n if sign == "-" else n) // g, d // g
            elif hasattr(numerator, "as_integer_ratio"):
                n, d = numerator.as_integer_ratio()
                self._n, self._d = int(n), int(d)
            else: raise TypeError("argument should be a string or a Rational instance or have the as_integer_ratio() method")
            return self
        a, b = _pair(numerator), _pair(denominator)
        if a is None or b is None: raise TypeError("both arguments should be Rational instances")
        n, d = a[0] * b[1], a[1] * b[0]
        if d == 0: raise ZeroDivisionError(f"Fraction({n}, 0)")
        g = math.gcd(n, d)
        if d < 0: g = -g
        self._n, self._d = n // g, d // g
        return self
    @classmethod
    def _make(cls, n, d):
        g = math.gcd(n, d)
        self = object.__new__(Fraction)
        self._n, self._d = (n // g, d // g) if d > 0 else (-n // g, -d // g)
        return self
    @classmethod
    def from_float(cls, f): return cls(f)
    @classmethod
    def from_decimal(cls, d): return cls(d)
    numerator, denominator = property(lambda s: s._n), property(lambda s: s._d)
    real, imag = property(lambda s: s), property(lambda s: 0)
    def conjugate(self): return self
    def is_integer(self): return self._d == 1
    def as_integer_ratio(self): return self._n, self._d
    def limit_denominator(self, max_denominator=1000000):
        if max_denominator < 1: raise ValueError("max_denominator should be at least 1")
        if self._d <= max_denominator: return Fraction(self)
        p0, q0, p1, q1, n, d = 0, 1, 1, 0, self._n, self._d
        while True:
            a = n // d
            q2 = q0 + a * q1
            if q2 > max_denominator: break
            p0, q0, p1, q1 = p1, q1, p0 + a * p1, q2
            n, d = d, n - a * d
        k = (max_denominator - q0) // q1
        return Fraction._make(p1, q1) if 2 * d * (q0 + k * q1) <= self._d else Fraction._make(p0 + k * p1, q0 + k * q1)
    def __repr__(self): return f"{type(self).__name__}({self._n}, {self._d})"
    def __str__(self): return str(self._n) if self._d == 1 else f"{self._n}/{self._d}"
    def __format__(self, spec):
        if not spec: return str(self)
        if spec[-1] in "fFeEgG%":
            import decimal
            with decimal.localcontext() as c:
                c.prec = 60 + len(str(abs(self._n)))
                return format(decimal.Decimal(self._n) / decimal.Decimal(self._d), spec)
        return format(str(self), spec)
    def _op(self, o, exact, inexact, swap=False):
        p = _pair(o)
        if p is not None: return exact(*(p if swap else (self._n, self._d)), *((self._n, self._d) if swap else p))
        if isinstance(o, float): return inexact(o, float(self)) if swap else inexact(float(self), o)
        if isinstance(o, complex): return inexact(o, complex(float(self), 0)) if swap else inexact(complex(float(self), 0), o)
        return NotImplemented
    def __add__(self, o): return self._op(o, lambda a, b, c, d: Fraction._make(a * d + c * b, b * d), lambda x, y: x + y)
    __radd__ = __add__
    def __sub__(self, o): return self._op(o, lambda a, b, c, d: Fraction._make(a * d - c * b, b * d), lambda x, y: x - y)
    def __rsub__(self, o): return self._op(o, lambda a, b, c, d: Fraction._make(a * d - c * b, b * d), lambda x, y: x - y, True)
    def __mul__(self, o): return self._op(o, lambda a, b, c, d: Fraction._make(a * c, b * d), lambda x, y: x * y)
    __rmul__ = __mul__
    @staticmethod
    def _div(a, b, c, d):
        if c == 0: raise ZeroDivisionError(f"Fraction({a * d}, 0)")
        return Fraction._make(a * d, b * c)
    def __truediv__(self, o): return self._op(o, self._div, lambda x, y: x / y)
    def __rtruediv__(self, o): return self._op(o, self._div, lambda x, y: x / y, True)
    def __floordiv__(self, o): return self._op(o, lambda a, b, c, d: (a * d) // (b * c), lambda x, y: x // y)
    def __rfloordiv__(self, o): return self._op(o, lambda a, b, c, d: (a * d) // (b * c), lambda x, y: x // y, True)
    def __mod__(self, o): return self._op(o, lambda a, b, c, d: Fraction._make((a * d) % (c * b), b * d), lambda x, y: x % y)
    def __rmod__(self, o): return self._op(o, lambda a, b, c, d: Fraction._make((a * d) % (c * b), b * d), lambda x, y: x % y, True)
    def __divmod__(self, o): return self // o, self % o
    def __rdivmod__(self, o): return o // self, o % self
    def __pow__(self, o):
        if isinstance(o, Fraction):
            if o._d != 1: return float(self) ** float(o)
            o = o._n
        if isinstance(o, int):
            if o >= 0: return Fraction._make(self._n ** o, self._d ** o)
            if self._n == 0: raise ZeroDivisionError(f"Fraction({self._d ** -o}, 0)")
            return Fraction._make(self._d ** -o, self._n ** -o)
        return float(self) ** o if isinstance(o, (float, complex)) else NotImplemented
    def __rpow__(self, o):
        if self._d == 1 and self._n >= 0: return o ** self._n
        if isinstance(o, int): return Fraction(o) ** self
        return o ** float(self)
    def __neg__(self): return Fraction._make(-self._n, self._d)
    def __pos__(self): return Fraction._make(self._n, self._d)
    def __abs__(self): return Fraction._make(abs(self._n), self._d)
    def __int__(self): return self.__trunc__()
    def __float__(self): return self._n / self._d
    def __trunc__(self): return -(-self._n // self._d) if self._n < 0 else self._n // self._d
    def __floor__(self): return self._n // self._d
    def __ceil__(self): return -(-self._n // self._d)
    def __round__(self, ndigits=None):
        if ndigits is None:
            f, r = divmod(self._n, self._d)
            return f if r * 2 < self._d else f + 1 if r * 2 > self._d else f + f % 2
        k = 10 ** abs(ndigits)
        return Fraction(round(self * k), k) if ndigits > 0 else Fraction(round(self / k) * k)
    def __hash__(self): return hash(self._n) if self._d == 1 else hash(float(self)) if Fraction(float(self)) == self else hash((self._n, self._d))
    def __bool__(self): return self._n != 0
    def __eq__(self, o):
        p = _pair(o)
        if p is not None: return (self._n, self._d) == p
        if isinstance(o, float): return math.isfinite(o) and self == Fraction(o)
        if isinstance(o, complex): return o.imag == 0 and self == o.real
        return NotImplemented
    def _cmp(self, o, f):
        if isinstance(o, float): return f(0.0, o) if not math.isfinite(o) else self._cmp(Fraction(o), f)
        p = _pair(o)
        return NotImplemented if p is None else f(self._n * p[1], p[0] * self._d)
    def __lt__(self, o): return self._cmp(o, lambda a, b: a < b)
    def __le__(self, o): return self._cmp(o, lambda a, b: a <= b)
    def __gt__(self, o): return self._cmp(o, lambda a, b: a > b)
    def __ge__(self, o): return self._cmp(o, lambda a, b: a >= b)
    def __copy__(self): return self
    def __deepcopy__(self, memo): return self
)VX", nullptr};
const char* const M47[] = {R"VX(from reprlib import recursive_repr
WRAPPER_ASSIGNMENTS = ("__module__", "__name__", "__qualname__", "__doc__", "__annotations__", "__type_params__")
WRAPPER_UPDATES = ("__dict__",)

def update_wrapper(wrapper, wrapped, assigned=WRAPPER_ASSIGNMENTS, updated=WRAPPER_UPDATES):
    for name in assigned:
        if hasattr(wrapped, name):
            try: setattr(wrapper, name, getattr(wrapped, name))
            except AttributeError: pass
    for name in updated:
        for k, v in getattr(wrapped, name, {}).items():
            if k != "__wrapped__": setattr(wrapper, k, v)
    wrapper.__wrapped__ = wrapped
    return wrapper

def wraps(wrapped, assigned=WRAPPER_ASSIGNMENTS, updated=WRAPPER_UPDATES):
    return lambda wrapper: update_wrapper(wrapper, wrapped, assigned, updated)

_MISSING = object()

def reduce(function, iterable, initial=_MISSING):
    it = iter(iterable)
    if initial is _MISSING:
        acc = next(it, _MISSING)
        if acc is _MISSING:
            raise TypeError("reduce() of empty iterable with no initial value")
    else:
        acc = initial
    for x in it:
        acc = function(acc, x)
    return acc

class partial:
    def __init__(self, func, /, *args, **keywords):
        if not callable(func):
            raise TypeError("the first argument must be callable")
        if isinstance(func, partial):
            args = func.args + args
            keywords = {**func.keywords, **keywords}
            func = func.func
        self.func = func
        self.args = args
        self.keywords = keywords
    def __call__(self, *args, **keywords):
        return self.func(*self.args, *args, **{**self.keywords, **keywords})
    def __get__(self, instance, owner=None): return self        # Python: a partial in a class does not bind self
    def __reduce__(self): return type(self), (self.func,), (self.func, self.args, self.keywords, None)
    def __setstate__(self, state): self.func, self.args, self.keywords = state[:3]
    @recursive_repr()
    def __repr__(self):
        parts = [repr(self.func)] + [repr(a) for a in self.args] + [f"{k}={v!r}" for k, v in self.keywords.items()]
        return "functools.partial(" + ", ".join(parts) + ")"

class _CacheInfo:
    def __init__(self, hits, misses, maxsize, currsize):
        self.hits, self.misses, self.maxsize, self.currsize = hits, misses, maxsize, currsize
    def __iter__(self):
        return iter((self.hits, self.misses, self.maxsize, self.currsize))
    def __getitem__(self, i):
        return (self.hits, self.misses, self.maxsize, self.currsize)[i]
    def __eq__(self, other):
        return tuple(self) == tuple(other)
    def __repr__(self):
        return f"CacheInfo(hits={self.hits}, misses={self.misses}, maxsize={self.maxsize}, currsize={self.currsize})"

def _cached(user, maxsize, typed):
    store = {}
    hits = misses = 0
    def wrapper(*args, **kwargs):
        nonlocal hits, misses
        if len(args) == 1 and not kwargs and not typed and type(args[0]) in (int, str):
            key = args[0]
        else:
            key = (args, tuple(kwargs.items()), tuple([type(a) for a in args]) if typed else None)
        hit = store.get(key, _MISSING)
        if hit is not _MISSING:
            hits += 1
            if maxsize is not None:         # most recently used entries stay at the end
                del store[key]
                store[key] = hit
            return hit
        misses += 1
        result = user(*args, **kwargs)
        if maxsize == 0:
            return result
        if maxsize is not None and len(store) >= maxsize and key not in store:
            for oldest in store:
                break
            del store[oldest]
        store[key] = result
        return result
    def cache_info():
        return _CacheInfo(hits, misses, maxsize, len(store))
    def cache_clear():
        nonlocal hits, misses
        store.clear()
        hits = misses = 0
    wrapper.cache_info = cache_info
    wrapper.cache_clear = cache_clear
    wrapper.cache_parameters = lambda: {"maxsize": maxsize, "typed": typed}
    return update_wrapper(wrapper, user)

def lru_cache(maxsize=128, typed=False):
    if callable(maxsize):
        return _cached(maxsize, 128, False)
    if maxsize is not None and maxsize < 0:
        maxsize = 0
    return lambda user: _cached(user, maxsize, typed)

def cache(user):
    return _cached(user, None, False)

class cached_property:
    def __init__(self, func):
        self.func = func
        self.name = None
    def __set_name__(self, owner, name):
        self.name = name
    def __get__(self, instance, owner=None):
        if instance is None:
            return self
        value = self.func(instance)
        object.__setattr__(instance, self.name, value)      # later reads find the instance attribute first
        return value

def total_ordering(cls):
    names = cls.__dict__
    have = [n for n in ("__lt__", "__le__", "__gt__", "__ge__") if n in names]
    if not have:
        raise ValueError("must define at least one ordering operation: < > <= >=")
    base = have[0]
    op = getattr(cls, base)
    def less(a, b):
        r = op(a, b) if base in ("__lt__", "__le__") else op(b, a) if type(a) is type(b) else NotImplemented
        if r is NotImplemented:
            return r
        if base in ("__le__", "__ge__"):
            return r and not a == b
        return r
    def make(name):
        def method(self, other):
            if name in ("__lt__", "__le__"):
                r = less(self, other)
                return r if r is NotImplemented or name == "__lt__" else r or self == other
            r = less(self, other)
            if r is NotImplemented:
                return r
            return not r and not self == other if name == "__gt__" else not r
        method.__name__ = name
        return method
    for n in ("__lt__", "__le__", "__gt__", "__ge__"):
        if n not in have:
            setattr(cls, n, make(n))
    return cls

def cmp_to_key(mycmp):
    class K:
        def __init__(self, obj):
            self.obj = obj
        def __lt__(self, other): return mycmp(self.obj, other.obj) < 0
        def __gt__(self, other): return mycmp(self.obj, other.obj) > 0
        def __le__(self, other): return mycmp(self.obj, other.obj) <= 0
        def __ge__(self, other): return mycmp(self.obj, other.obj) >= 0
        def __eq__(self, other): return mycmp(self.obj, other.obj) == 0
        __hash__ = None
    return K

def _mro_with_abcs(cls, registry):
    """The classes of cls, most specific first; registered abstract classes that only recognise cls come where they fit best."""
    mro = list(cls.__mro__)
    extra = [t for t in registry if t not in mro and isinstance(t, type) and issubclass(cls, t)]
    extra = [t for t in extra if not any([o is not t and t in o.__mro__ for o in extra])] + [t for t in extra if any([o is not t and t in o.__mro__ for o in extra])]
    at = len(mro) - 1
    for i, c in enumerate(mro):
        if c is object: at = i; break
    return mro[:at] + extra + mro[at:], extra

def singledispatch(func):
    import types
    registry, seen = {object: func}, {}
    def dispatch(cls):
        if cls in seen: return seen[cls]
        found = registry.get(cls)
        if found is None:
            order, extra = _mro_with_abcs(cls, registry)
            hits = [c for c in order if c in registry]
            if len(hits) > 1 and hits[0] in extra and hits[1] in extra and hits[0] not in hits[1].__mro__ and hits[1] not in hits[0].__mro__:
                raise RuntimeError(f"Ambiguous dispatch: {hits[0]} or {hits[1]}")
            found = registry[hits[0]] if hits else func
        seen[cls] = found
        return found
    def is_union(t): return isinstance(t, types.UnionType) or getattr(t, "__origin__", None) is __import__("typing").Union
    def valid(t): return isinstance(t, type) and not isinstance(t, types.GenericAlias) or is_union(t) and all([isinstance(a, type) for a in t.__args__])
    def register(cls, func=None):
        if func is None:
            if valid(cls): return lambda f: register(cls, f)
            hints = getattr(cls, "__annotations__", {})
            if not hints: raise TypeError(f"Invalid first argument to `register()`: {cls!r}. Use either `@register(some_class)` or plain `@register` on an annotated function.")
            func = cls
            from typing import get_type_hints
            name, cls = next(iter(get_type_hints(func).items()))
            if not valid(cls):
                raise TypeError(f"Invalid annotation for {name!r}. {cls!r} " + ("not all arguments are classes." if is_union(cls) else "is not a class."))
        elif not valid(cls): raise TypeError(f"Invalid first argument to `register()`. {cls!r} is not a class or union type.")
        for t in cls.__args__ if is_union(cls) else (cls,): registry[t] = func
        seen.clear()
        return func
    name = getattr(func, "__name__", "singledispatch function")
    def wrapper(*args, **kw):
        if not args: raise TypeError(f"{name} requires at least 1 positional argument")
        return dispatch(args[0].__class__)(*args, **kw)
    wrapper.register, wrapper.dispatch, wrapper.registry = register, dispatch, types.MappingProxyType(registry)
    wrapper._clear_cache = seen.clear
    return update_wrapper(wrapper, func)

class partialmethod:
    """partial() for a method: self comes first, then the stored arguments."""
    def __init__(self, func, /, *args, **keywords):
        if not callable(func) and not hasattr(func, "__get__"): raise TypeError(f"{func!r} is not callable or a descriptor")
        if isinstance(func, partialmethod):
            args, keywords, func = func.args + args, {**func.keywords, **keywords}, func.func
        self.func, self.args, self.keywords = func, args, keywords
    def __get__(self, obj, cls=None):
        get = getattr(type(self.func), "__get__", None)
        if isinstance(self.func, (staticmethod, classmethod)) or get is not None and not callable(self.func):
            return partial(self.func.__get__(obj, cls), *self.args, **self.keywords)
        func, args, keywords = self.func, self.args, self.keywords
        if obj is None:
            def method(self, /, *more, **kw): return func(self, *args, *more, **{**keywords, **kw})
        else:
            def method(*more, **kw): return func(obj, *args, *more, **{**keywords, **kw})
        method.__isabstractmethod__ = getattr(func, "__isabstractmethod__", False)
        return method
    def __repr__(self):
        parts = [repr(self.func)] + [repr(a) for a in self.args] + [f"{k}={v!r}" for k, v in self.keywords.items()]
        return "functools.partialmethod(" + ", ".join(parts) + ")"

class singledispatchmethod:
    def __init__(self, func):
        if not callable(func) and not hasattr(func, "__get__"): raise TypeError(f"{func!r} is not callable or a descriptor")
        self.dispatcher, self.func = singledispatch(func), func
    def register(self, cls, method=None): return self.dispatcher.register(cls, func=method)
    def __get__(self, obj, cls=None):
        dispatch = self.dispatcher.dispatch
        name = getattr(self.func, "__name__", "singledispatchmethod method")
        def method(*args, **kw):
            if not args: raise TypeError(f"{name} requires at least 1 positional argument")
            f = dispatch(args[0].__class__)
            return (f.__get__(obj, cls) if hasattr(f, "__get__") else f)(*args, **kw)
        method.__isabstractmethod__ = getattr(self.func, "__isabstractmethod__", False)
        method.register = self.register
        return update_wrapper(method, self.func) if hasattr(self.func, "__name__") else method
)VX", nullptr};
const char* const M48[] = {R"VX(DEBUG_LEAK, DEBUG_STATS = 38, 1
callbacks, garbage = [], []
_on = True
def collect(generation=2): return __gc_collect()
def enable():
    global _on
    _on = True
def disable():
    global _on
    _on = False             # memory must still be bounded, so the collector keeps running
def isenabled(): return _on
def freeze(): pass
def unfreeze(): pass
def get_threshold(): return (2000, 10, 10)
def set_threshold(*a): pass
def get_count(): return (0, 0, 0)
def get_objects(generation=None): return []
def get_referrers(*a): return []
def get_referents(*a): return []
def is_tracked(x): return not isinstance(x, (int, float, str, bytes))
)VX", nullptr};
const char* const M49[] = {R"VX(# profile: standard
import os, re, fnmatch as _f
def has_magic(s): return any(c in s for c in "*?[")
def escape(p): return re.sub(r"([*?[])", r"[\1]", p)
def _expand(base, parts, hidden, only_dirs):
    if not parts:
        yield base
        return
    p, rest = parts[0], parts[1:]
    if p == "**":
        yield from _expand(base, rest, hidden, only_dirs)
        try: entries = list(os.scandir(base or "."))
        except OSError: return
        for e in entries:
            if e.name[0] == "." and not hidden: continue
            here = os.path.join(base, e.name)
            if e.is_dir(follow_symlinks=False):
                yield from _expand(here, parts, hidden, only_dirs)
            elif not rest and not only_dirs:
                yield here
        return
    if not has_magic(p):
        here = os.path.join(base, p)
        if (os.path.isdir(here) if rest else os.path.lexists(here)):
            yield from _expand(here, rest, hidden, only_dirs)
        return
    try: names = os.listdir(base or ".")
    except OSError: return
    for n in _f.filter(names, p):
        if n[0] == "." and p[0] != "." and not hidden: continue
        here = os.path.join(base, n)
        if not rest or os.path.isdir(here):
            yield from _expand(here, rest, hidden, only_dirs)
def iglob(pathname, *, root_dir=None, dir_fd=None, recursive=False, include_hidden=False):
    pathname = os.fspath(pathname)
    norm = pathname.replace("\\", "/") if os.name == "nt" else pathname
    drive, root, tail = os.path.splitroot(norm)
    dirs = tail.endswith("/")
    parts = [p for p in tail.split("/") if p]
    if not recursive:
        parts = ["*" if p == "**" else p for p in parts]
    base = drive + root
    if root_dir is not None and not base:
        base = os.path.join(root_dir, "")
    seen = set()
    for r in _expand(base, parts, include_hidden, dirs):
        if r in seen or not r: continue
        seen.add(r)
        if dirs and not os.path.isdir(r): continue
        if root_dir is not None and not drive + root:
            r = r[len(base):]
        yield r + "/" if dirs else r
def glob(pathname, **kw): return list(iglob(pathname, **kw))
)VX", nullptr};
const char* const M50[] = {R"VX(class CycleError(ValueError): pass
class TopologicalSorter:
    def __init__(self, graph=None):
        self._pre, self._ready, self._out, self._done, self._started = {}, [], set(), set(), False
        for n, p in (graph or {}).items(): self.add(n, *p)
    def add(self, node, *predecessors):
        if self._started: raise ValueError("Nodes cannot be added after a call to prepare()")
        s = self._pre.setdefault(node, {})
        for p in predecessors:
            self._pre.setdefault(p, {})
            s[p] = True
    def prepare(self):
        if self._started: raise ValueError("cannot prepare() more than once")
        self._started = True
        c = self._cycle()
        if c: raise CycleError("nodes are in a cycle", c)
        self._left = {n: len(p) for n, p in self._pre.items()}
        self._next = {n: [] for n in self._pre}
        for n, p in self._pre.items():
            for x in p: self._next[x].append(n)
        self._ready = [n for n, k in self._left.items() if k == 0]
    def _cycle(self):
        state = {}
        for start in self._pre:
            if start in state: continue
            path, stack = [], [(start, iter(self._pre[start]))]
            state[start] = 1
            path.append(start)
            while stack:
                n, it = stack[-1]
                for m in it:
                    if state.get(m) == 1: return [m] + path[path.index(m):][::-1]
                    if m not in state:
                        state[m] = 1
                        path.append(m)
                        stack.append((m, iter(self._pre[m])))
                        break
                else:
                    state[n] = 2
                    path.pop()
                    stack.pop()
    def _check(self):
        if not self._started: raise ValueError("prepare() must be called first")
    def get_ready(self):
        self._check()
        r, self._ready = tuple(self._ready), []
        self._out.update(r)
        return r
    def is_active(self):
        self._check()
        return len(self._done) < len(self._pre) and (bool(self._ready) or bool(self._out - self._done))
    __bool__ = is_active
    def done(self, *nodes):
        self._check()
        for n in nodes:
            if n not in self._pre: raise ValueError(f"node {n!r} was not added using add()")
            if n in self._done: raise ValueError(f"node {n!r} was already marked done")
            if n not in self._out: raise ValueError(f"node {n!r} was not passed out (still not ready)")
            self._done.add(n)
            for m in self._next[n]:
                self._left[m] -= 1
                if self._left[m] == 0: self._ready.append(m)
    def static_order(self):
        self.prepare()
        while self.is_active():
            r = self.get_ready()
            for n in r: yield n
            self.done(*r)
)VX", nullptr};
const char* const M51[] = {R"VX(import zlib, io, time as _time
class BadGzipFile(OSError): pass
READ, WRITE = "rb", "wb"
def compress(data, compresslevel=9, *, mtime=None):
    t = int(_time.time() if mtime is None else mtime) & 0xFFFFFFFF
    b = zlib.compress(data, compresslevel, 31)
    return b[:4] + t.to_bytes(4, "little") + b[8:]
def decompress(data):
    out, data = [], bytes(data)
    while data:
        if data[:2] != b"\x1f\x8b": raise BadGzipFile(f"Not a gzipped file ({data[:2]!r})")
        d = zlib.decompressobj(31)
        try: out.append(d.decompress(data) + d.flush())
        except zlib.error as e: raise BadGzipFile(str(e)) from None
        if not d.eof: raise EOFError("Compressed file ended before the end-of-stream marker was reached")
        data = d.unused_data.lstrip(b"\0")
    return b"".join(out)
class GzipFile(io.BytesIO):
    def __init__(self, filename=None, mode=None, compresslevel=9, fileobj=None, mtime=None):
        self._own = fileobj is None
        self._writing = "r" not in (mode or "rb")
        self.fileobj = _file(filename, ((mode or "rb").replace("b", "")) + "b") if self._own else fileobj
        self.name, self._level, self._mtime, self.mode = filename or getattr(fileobj, "name", ""), compresslevel, mtime, "wb" if self._writing else "rb"
        super().__init__(b"" if self._writing else decompress(self.fileobj.read()))
    def readable(self): return not self._writing
    def writable(self): return self._writing
    def close(self):
        if self.closed: return
        if self._writing: self.fileobj.write(compress(self.getvalue(), self._level, mtime=self._mtime))
        super().close()
        if self._own: self.fileobj.close()
_file = open
def open(filename, mode="rb", compresslevel=9, encoding=None, errors=None, newline=None):
    f = GzipFile(filename if isinstance(filename, str) or hasattr(filename, "__fspath__") else None, mode.replace("t", ""), compresslevel, None if isinstance(filename, str) or hasattr(filename, "__fspath__") else filename)
    return io.TextIOWrapper(f, encoding, errors, newline) if "t" in mode else f

)VX", nullptr};
const char* const M52[] = {R"VX(# Hash objects over the native functions of hashing.cpp.
_SIZES = {"md5": (16, 64), "sha1": (20, 64), "sha224": (28, 64), "sha256": (32, 64), "sha384": (48, 128), "sha512": (64, 128),
          "sha3_224": (28, 144), "sha3_256": (32, 136), "sha3_384": (48, 104), "sha3_512": (64, 72), "shake_128": (0, 168), "shake_256": (0, 136), "blake2b": (64, 128), "blake2s": (32, 64)}
algorithms_guaranteed = set(_SIZES)
algorithms_available = set(_SIZES)
def _bytes(data):
    if isinstance(data, bytes): return data
    if isinstance(data, str): raise TypeError("Strings must be encoded before hashing")
    try: return memoryview(data).tobytes()
    except TypeError: raise TypeError("object supporting the buffer API required") from None
class _Hash:
    def __init__(self, name, data=b""):
        self.name, self._parts = name, []
        self.digest_size, self.block_size = _SIZES[name]
        self.update(data)
    def update(self, data, /):
        data = _bytes(data)
        if data: self._parts.append(data)
    def _all(self):
        if len(self._parts) != 1: self._parts = [b"".join(self._parts)]
        return self._parts[0]
    def digest(self):
        if self.name[:5] == "sha3_": return __hash_more("sha3", self._all(), self.digest_size, b"", False)
        return __hash_bytes(self.name, self._all())
    def hexdigest(self): return self.digest().hex()
    def copy(self):
        h = object.__new__(type(self))
        h.__dict__.update(self.__dict__)
        h._parts = self._parts[:]
        return h
    def __repr__(self): return f"<{self.name} _hashlib.HASH object>"
class _Shake(_Hash):
    def digest(self, length, /): return __hash_more(self.name, self._all(), length, b"", False)
    def hexdigest(self, length, /): return self.digest(length).hex()
class _Blake(_Hash):
    _wide = True
    def __init__(self, data=b"", /, *, digest_size=None, key=b"", salt=b"", person=b"", fanout=1, depth=1, leaf_size=0, node_offset=0, node_depth=0, inner_size=0, last_node=False, usedforsecurity=True):
        w = 8 if self._wide else 4
        most, name = 8 * w, "blake2b" if self._wide else "blake2s"
        if digest_size is None: digest_size = most
        if not 1 <= digest_size <= most: raise ValueError(f"digest_size for {'Blake2b' if self._wide else 'Blake2s'} must be between 1 and {most} bytes, here it is {digest_size}")
        for n, v, limit in (("salt", salt, 2 * w), ("person", person, 2 * w), ("key", key, most)):
            if len(v) > limit: raise ValueError(f"maximum {n} length is {limit} bytes")
        if not 0 <= fanout <= 255: raise ValueError("fanout must be between 0 and 255")
        if not 1 <= depth <= 255: raise ValueError("depth must be between 1 and 255")
        if not 0 <= leaf_size < 1 << 32: raise OverflowError("leaf_size is too large")
        if not 0 <= node_offset < 1 << (64 if self._wide else 48): raise OverflowError("node_offset is too large")
        if not 0 <= node_depth <= 255: raise ValueError("node_depth must be between 0 and 255")
        if not 0 <= inner_size <= most: raise ValueError(f"inner_size must be between 0 and is {most}")
        self._param = (bytes([digest_size, len(key), fanout, depth]) + leaf_size.to_bytes(4, "little") + node_offset.to_bytes(8 if self._wide else 6, "little") + bytes([node_depth, inner_size])
                       + (bytes(14) if self._wide else b"") + bytes(salt).ljust(2 * w, b"\0") + bytes(person).ljust(2 * w, b"\0"))
        self._last = bool(last_node)
        _Hash.__init__(self, name, bytes(key).ljust(16 * w, b"\0") if key else b"")
        self.digest_size = digest_size
        self.update(data)
    def digest(self): return __hash_more(self.name, self._all(), self.digest_size, self._param, self._last)
    def __repr__(self): return f"<_blake2.{self.name} object>"
class blake2b(_Blake): SALT_SIZE, PERSON_SIZE, MAX_KEY_SIZE, MAX_DIGEST_SIZE = 16, 16, 64, 64
class blake2s(_Blake):
    SALT_SIZE, PERSON_SIZE, MAX_KEY_SIZE, MAX_DIGEST_SIZE = 8, 8, 32, 32
    _wide = False
def new(name, data=b"", **kw):
    n = name.lower().replace("-", "_" if name[:4].lower() in ("sha3", "shak") else "")
    if n in ("blake2b", "blake2s"): return (blake2b if n == "blake2b" else blake2s)(data, **kw)
    if n not in _SIZES: raise ValueError(f"unsupported hash type {name}")
    return (_Shake if n[:5] == "shake" else _Hash)(n, data)
def _make(n):
    def f(string=b"", *, usedforsecurity=True): return new(n, string)
    f.__name__ = f.__qualname__ = n if n[0:4] in ("sha3", "shak") else "openssl_" + n
    return f
md5, sha1, sha224, sha256, sha384, sha512, sha3_224, sha3_256, sha3_384, sha3_512, shake_128, shake_256 = [_make(n) for n in list(_SIZES)[:12]]
def file_digest(fileobj, digest, /, *, _bufsize=262144):
    h = new(digest) if isinstance(digest, str) else digest()
    if hasattr(fileobj, "getbuffer"):
        h.update(fileobj.getbuffer())
        return h
    while b := fileobj.read(_bufsize): h.update(b)
    return h
def pbkdf2_hmac(hash_name, password, salt, iterations, dklen=None):
    name = hash_name.lower().replace("-", "")
    if name not in _SIZES or "_" in name or "blake" in name: raise ValueError(f"unsupported hash type {hash_name}")
    return __pbkdf2(name, _bytes(password), _bytes(salt), iterations, _SIZES[name][0] if dklen is None else dklen)
def scrypt(password, *, salt, n, r, p, maxmem=0, dklen=64):
    if n < 2 or n & n - 1: raise ValueError("n must be a power of 2.")
    if 128 * r * (n + p + 2) > (maxmem or 32 << 20): raise ValueError("Invalid parameter combination for n, r, p, maxmem.")
    mixed = __hash_more("scrypt", __pbkdf2("sha256", _bytes(password), _bytes(salt), 1, p * 128 * r), n, str(r).encode(), False)
    return __pbkdf2("sha256", _bytes(password), mixed, 1, dklen)
)VX", nullptr};
const char* const M53[] = {R"VX(def _up(heap, pos, stop=0):
    item = heap[pos]
    while pos > stop:
        parent = (pos - 1) >> 1
        p = heap[parent]
        if not item < p:
            break
        heap[pos] = p
        pos = parent
    heap[pos] = item

def _down(heap, pos):
    end = len(heap)
    start = pos
    item = heap[pos]
    child = 2 * pos + 1
    while child < end:                  # move the smaller child up until a leaf, then let the item rise
        right = child + 1
        if right < end and not heap[child] < heap[right]:
            child = right
        heap[pos] = heap[child]
        pos = child
        child = 2 * pos + 1
    heap[pos] = item
    _up(heap, pos, start)

def heappush(heap, item):
    heap.append(item)
    _up(heap, len(heap) - 1)

def heappop(heap):
    last = heap.pop()
    if not heap:
        return last
    top = heap[0]
    heap[0] = last
    _down(heap, 0)
    return top

def heapreplace(heap, item):
    top = heap[0]
    heap[0] = item
    _down(heap, 0)
    return top

def heappushpop(heap, item):
    if heap and heap[0] < item:
        item, heap[0] = heap[0], item
        _down(heap, 0)
    return item

def heapify(x):
    for i in range(len(x) // 2 - 1, -1, -1):
        _down(x, i)

def nsmallest(n, iterable, key=None):
    return sorted(iterable, key=key)[:max(0, n)]

def nlargest(n, iterable, key=None):
    return sorted(iterable, key=key, reverse=True)[:max(0, n)]

def merge(*iterables, key=None, reverse=False):
    heads = []
    for it in iterables:
        it = iter(it)
        for x in it:
            heads.append([x if key is None else key(x), x, it])
            break
    while heads:
        best = 0
        for i in range(1, len(heads)):
            if (heads[best][0] < heads[i][0]) if reverse else (heads[i][0] < heads[best][0]):
                best = i
        h = heads[best]
        yield h[1]
        for x in h[2]:
            h[0] = x if key is None else key(x)
            h[1] = x
            break
        else:
            heads.pop(best)
)VX", nullptr};
const char* const M54[] = {R"VX(import hashlib as _h
trans_5C, trans_36 = bytes([x ^ 0x5C for x in range(256)]), bytes([x ^ 0x36 for x in range(256)])
class HMAC:
    blocksize = 64
    def __init__(self, key, msg=None, digestmod=""):
        if not digestmod: raise TypeError("Missing required argument 'digestmod'.")
        if not isinstance(key, (bytes, bytearray)): raise TypeError(f"key: expected bytes or bytearray, but got {type(key).__name__!r}")
        self._make = (lambda d=b"": _h.new(digestmod, d)) if isinstance(digestmod, str) else digestmod if callable(digestmod) else digestmod.new
        self._in = self._make()
        self.digest_size, self.block_size = self._in.digest_size, self._in.block_size
        self.name = "hmac-" + self._in.name
        key = bytes(key)
        if len(key) > self.block_size: key = self._make(key).digest()
        key = key.ljust(self.block_size, b"\0")
        self._pad = key.translate(trans_5C)
        self._in.update(key.translate(trans_36))
        if msg is not None: self.update(msg)
    def update(self, msg): self._in.update(msg)
    def digest(self): return self._make(self._pad + self._in.digest()).digest()
    def hexdigest(self): return self.digest().hex()
    def copy(self):
        h = object.__new__(type(self))
        h.__dict__.update(self.__dict__)
        h._in = self._in.copy()
        return h
def new(key, msg=None, digestmod=""): return HMAC(key, msg, digestmod)
def digest(key, msg, digest): return HMAC(key, msg, digest).digest()
def compare_digest(a, b):
    """Takes the same time wherever the first difference is."""
    if isinstance(a, str) and isinstance(b, str):
        if not a.isascii() or not b.isascii(): raise TypeError("comparing strings with non-ASCII characters is not supported")
        a, b = a.encode(), b.encode()
    if not isinstance(a, (bytes, bytearray)) or not isinstance(b, (bytes, bytearray)): raise TypeError(f"unsupported operand types(s) or combination of types: '{type(a).__name__}' and '{type(b).__name__}'")
    r = len(a) ^ len(b)
    for x, y in zip(a, b if len(a) == len(b) else a): r |= x ^ y
    return r == 0
)VX", nullptr};
const char* const M55[] = {R"VX(# Names of HTML entities: HTML 4 and the common ones of HTML 5.
name2codepoint = {}
for _p in """AElig 198, Aacute 193, Acirc 194, Agrave 192, Alpha 913, Aring 197, Atilde 195, Auml 196, Beta 914, Ccedil 199, Chi 935, Dagger 8225, Delta 916, ETH 208,
Eacute 201, Ecirc 202, Egrave 200, Epsilon 917, Eta 919, Euml 203, Gamma 915, Iacute 205, Icirc 206, Igrave 204, Iota 921, Iuml 207, Kappa 922,
Lambda 923, Mu 924, Ntilde 209, Nu 925, OElig 338, Oacute 211, Ocirc 212, Ograve 210, Omega 937, Omicron 927, Oslash 216, Otilde 213, Ouml 214, Phi 934,
Pi 928, Prime 8243, Psi 936, Rho 929, Scaron 352, Sigma 931, THORN 222, Tau 932, Theta 920, Uacute 218, Ucirc 219, Ugrave 217, Upsilon 933, Uuml 220,
Xi 926, Yacute 221, Yuml 376, Zeta 918, aacute 225, acirc 226, acute 180, aelig 230, agrave 224, alefsym 8501, alpha 945, amp 38, and 8743, ang 8736,
aring 229, asymp 8776, atilde 227, auml 228, bdquo 8222, beta 946, brvbar 166, bull 8226, cap 8745, ccedil 231, cedil 184, cent 162, chi 967, circ 710,
clubs 9827, cong 8773, copy 169, crarr 8629, cup 8746, curren 164, dArr 8659, dagger 8224, darr 8595, deg 176, delta 948, diams 9830, divide 247,
eacute 233, ecirc 234, egrave 232, empty 8709, emsp 8195, ensp 8194, epsilon 949, equiv 8801, eta 951, eth 240, euml 235, euro 8364, exist 8707,
fnof 402, forall 8704, frac12 189, frac14 188, frac34 190, frasl 8260, gamma 947, ge 8805, gt 62, hArr 8660, harr 8596, hearts 9829, hellip 8230,
iacute 237, icirc 238, iexcl 161, igrave 236, image 8465, infin 8734, int 8747, iota 953, iquest 191, isin 8712, iuml 239, kappa 954, lArr 8656,
lambda 955, lang 9001, laquo 171, larr 8592, lceil 8968, ldquo 8220, le 8804, lfloor 8970, lowast 8727, loz 9674, lrm 8206, lsaquo 8249, lsquo 8216,
lt 60, macr 175, mdash 8212, micro 181, middot 183, minus 8722, mu 956, nabla 8711, nbsp 160, ndash 8211, ne 8800, ni 8715, not 172, notin 8713,
nsub 8836, ntilde 241, nu 957, oacute 243, ocirc 244, oelig 339, ograve 242, oline 8254, omega 969, omicron 959, oplus 8853, or 8744, ordf 170, ordm 186,
oslash 248, otilde 245, otimes 8855, ouml 246, para 182, part 8706, permil 8240, perp 8869, phi 966, pi 960, piv 982, plusmn 177, pound 163, prime 8242,
prod 8719, prop 8733, psi 968, quot 34, rArr 8658, radic 8730, rang 9002, raquo 187, rarr 8594, rceil 8969, rdquo 8221, real 8476, reg 174, rfloor 8971,
rho 961, rlm 8207, rsaquo 8250, rsquo 8217, sbquo 8218, scaron 353, sdot 8901, sect 167, shy 173, sigma 963, sigmaf 962, sim 8764, spades 9824, sub 8834,
sube 8838, sum 8721, sup 8835, sup1 185, sup2 178, sup3 179, supe 8839, szlig 223, tau 964, there4 8756, theta 952, thetasym 977, thinsp 8201, thorn 254,
tilde 732, times 215, trade 8482, uArr 8657, uacute 250, uarr 8593, ucirc 251, ugrave 249, uml 168, upsih 978, upsilon 965, uuml 252, weierp 8472,
xi 958, yacute 253, yen 165, yuml 255, zeta 950, zwj 8205, zwnj 8204""".split(","):
    _k, _v = _p.split()
    name2codepoint[_k] = int(_v)
codepoint2name = {v: k for k, v in name2codepoint.items()}
entitydefs = {k: chr(v) for k, v in name2codepoint.items()}
html5 = {k + ";": chr(v) for k, v in name2codepoint.items()}
for _k in """AElig Aacute Acirc Agrave Aring Atilde Auml Ccedil ETH Eacute Ecirc Egrave Euml Iacute Icirc Igrave Iuml Ntilde Oacute Ocirc Ograve Oslash Otilde Ouml THORN Uacute Ucirc Ugrave Uuml Yacute aacute acirc acute aelig agrave amp aring atilde auml brvbar ccedil cedil cent copy curren deg divide eacute ecirc egrave eth euml frac12 frac14 frac34 gt iacute icirc iexcl igrave iquest iuml laquo lt macr micro middot nbsp not ntilde oacute ocirc ograve ordf ordm oslash otilde ouml para plusmn pound quot raquo reg sect shy sup1 sup2 sup3 szlig thorn times uacute ucirc ugrave uml uuml yacute yen yuml""".split(): html5[_k] = chr(name2codepoint[_k])
html5.update({"AMP;": '&', "apos;": "'", "ast;": '*', "bsol;": '\\', "check;": '\u2713', "colon;": ':', "comma;": ',', "commat;": '@', "COPY;": '\xa9', "cross;": '\u2717', "dash;": '\u2010', "dollar;": '$', "equals;": '=', "excl;": '!', "female;": '\u2640', "grave;": '`', "GT;": '>', "half;": '\xbd', "Hat;": '^', "hyphen;": '\u2010', "lbrace;": '{', "lbrack;": '[', "lcub;": '{', "lowbar;": '_', "lpar;": '(', "lsqb;": '[', "LT;": '<', "male;": '\u2642', "nbsp;": '\xa0', "NewLine;": '\n', "num;": '#', "percnt;": '%', "period;": '.', "phone;": '\u260e', "plus;": '+', "quest;": '?', "QUOT;": '"', "rbrace;": '}', "rbrack;": ']', "rcub;": '}', "REG;": '\xae', "rpar;": ')', "rsqb;": ']', "semi;": ';', "sol;": '/', "star;": '\u2606', "Tab;": '\t', "TRADE;": '\u2122', "verbar;": '|', "vert;": '|'})
)VX", nullptr};
const char* const M56[] = {R"VX(import re, html as _html
_ATTR = re.compile(r"""\s*([^\s/>=][^\s/>=]*)(?:\s*=\s*('[^']*'|"[^"]*"|[^\s>"']*))?""")
class HTMLParser:
    CDATA_CONTENT_ELEMENTS = ("script", "style")
    def __init__(self, *, convert_charrefs=True):
        self.convert_charrefs = convert_charrefs
        self.reset()
    def reset(self): self.rawdata, self.lasttag, self.cdata_elem, self._line, self._col, self.__starttag_text = "", "???", None, 1, 0, None
    def feed(self, data):
        self.rawdata += data
        self._go(False)
    def close(self): self._go(True)
    def getpos(self): return self._line, self._col
    def get_starttag_text(self): return self.__starttag_text
    def _eat(self, n):
        t, self.rawdata = self.rawdata[:n], self.rawdata[n:]
        k = t.count("\n")
        if k: self._line, self._col = self._line + k, len(t) - t.rfind("\n") - 1
        else: self._col += n
        return t
    def _text(self, t):
        if not t: return
        if self.convert_charrefs and not self.cdata_elem: self.handle_data(_html.unescape(t))
        elif self.cdata_elem: self.handle_data(t)
        else:
            for p in re.split(r"(&#[0-9]+;?|&#[xX][0-9a-fA-F]+;?|&[a-zA-Z][a-zA-Z0-9]*;?)", t):
                if p[:2] == "&#": self.handle_charref(p[2:].rstrip(";"))
                elif p[:1] == "&" and len(p) > 1 and p[1].isalpha(): self.handle_entityref(p[1:].rstrip(";"))
                elif p: self.handle_data(p)
    def _go(self, end):
        while self.rawdata:
            d = self.rawdata
            if self.cdata_elem:
                m = re.search(r"</" + self.cdata_elem + r"\s*>", d, re.I)
                if not m:
                    if end: self._text(self._eat(len(d)))
                    return
                self._text(self._eat(m.start()))
                self.cdata_elem = None
                continue
            k = d.find("<")
            if k < 0:
                a = d.rfind("&")
                if not end and self.convert_charrefs and a >= 0 and ";" not in d[a:] and len(d) - a < 34: return
                self._text(self._eat(len(d)))
                return
            if k:
                self._text(self._eat(k))
                continue
            if d.startswith("<!--"):
                e = d.find("-->", 4)
                if e < 0:
                    if not end: return
                    self.handle_comment(self._eat(len(d))[4:])
                    return
                self.handle_comment(d[4:e])
                self._eat(e + 3)
            elif d.startswith("<!") or d.startswith("<?"):
                e = d.find(">")
                if e < 0:
                    if end: self._text(self._eat(len(d)))
                    return
                if d[1] == "?": self.handle_pi(d[2:e])
                elif d[2:9].lower() == "doctype": self.handle_decl(d[2:e])
                elif d.startswith("<!["): self.unknown_decl(d[3:e].rstrip("]"))
                else: self.handle_comment(d[2:e])
                self._eat(e + 1)
            elif d.startswith("</"):
                e = d.find(">")
                if e < 0:
                    if end: self._text(self._eat(len(d)))
                    return
                m = re.match(r"</\s*([a-zA-Z][^\s/>]*)", d)
                if m: self.handle_endtag(m.group(1).lower())
                else: self.handle_comment(d[2:e])
                self._eat(e + 1)
            elif re.match(r"<[a-zA-Z]", d):
                e = self._tag_end(d)
                if e < 0:
                    if end: self._text(self._eat(len(d)))
                    return
                t = self.__starttag_text = d[:e]
                name = re.match(r"<([a-zA-Z][^\s/>]*)", t).group(1)
                attrs, i, stop = [], 1 + len(name), len(t) - 1
                while i < stop:
                    if t[i] in " \t\n\r\f/":
                        i += 1
                        continue
                    m = _ATTR.match(t, i)
                    if not m or m.end() == i: break
                    v = m.group(2)
                    if v is not None:
                        if v[:1] == v[-1:] and v[:1] in "'\"" and v: v = v[1:-1]
                        v = _html.unescape(v)
                    attrs.append((m.group(1).lower(), v))
                    i = m.end()
                self.lasttag = name = name.lower()
                if t.endswith("/>"): self.handle_startendtag(name, attrs)
                else:
                    self.handle_starttag(name, attrs)
                    if name in self.CDATA_CONTENT_ELEMENTS: self.cdata_elem = name
                self._eat(e)
            else: self._text(self._eat(1))
    @staticmethod
    def _tag_end(d):
        q = ""
        for i, c in enumerate(d):
            if q:
                if c == q: q = ""
            elif c in "\"'" and d[:i].rstrip()[-1:] == "=": q = c
            elif c == ">": return i + 1
        return -1
    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        self.handle_endtag(tag)
    def handle_starttag(self, tag, attrs): pass
    def handle_endtag(self, tag): pass
    def handle_data(self, data): pass
    def handle_comment(self, data): pass
    def handle_decl(self, decl): pass
    def handle_pi(self, data): pass
    def handle_charref(self, name): pass
    def handle_entityref(self, name): pass
    def unknown_decl(self, data): pass
)VX", nullptr};
const char* const M57[] = {R"VX(import html.entities as _e, re as _re
def escape(s, quote=True):
    s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    return s.replace('"', "&quot;").replace("'", "&#x27;") if quote else s
def _one(m):
    t = m.group(1)
    if t[0] == "#":
        n = int(t[2:].rstrip(";"), 16) if t[1:2] in "xX" else int(t[1:].rstrip(";"))
        if 0x80 <= n <= 0x9F: return bytes([n]).decode("cp1252", "replace") if n not in (0x81, 0x8D, 0x8F, 0x90, 0x9D) else chr(n)
        if n == 0 or n > 0x10FFFF or 0xD800 <= n <= 0xDFFF: return "\ufffd"
        return "" if n < 32 and n not in (9, 10, 12, 13) or n == 127 else chr(n)
    if t in _e.html5: return _e.html5[t]
    for k in range(len(t) - 1, 1, -1):
        if t[:k] in _e.html5: return _e.html5[t[:k]] + t[k:]
    return "&" + t
def unescape(s): return _re.sub(r"&(#[0-9]+;?|#[xX][0-9a-fA-F]+;?|[^\t\n\f <&#;]{1,32};?)", _one, s) if "&" in s else s
)VX", nullptr};
const char* const M58[] = {R"VX(# profile: standard
import io, socket, sys as _sys
from email.message import Message
from http import HTTPStatus, _phrase as responses
HTTP_PORT, HTTPS_PORT = 80, 443
for _x in HTTPStatus: globals()[_x.name] = _x
class HTTPException(Exception): pass
class NotConnected(HTTPException): pass
class InvalidURL(HTTPException): pass
class UnknownProtocol(HTTPException): pass
class ImproperConnectionState(HTTPException): pass
class CannotSendRequest(ImproperConnectionState): pass
class CannotSendHeader(ImproperConnectionState): pass
class ResponseNotReady(ImproperConnectionState): pass
class LineTooLong(HTTPException): pass
class BadStatusLine(HTTPException):
    def __init__(self, line=""):
        self.line = line
        super().__init__(line or repr(line))
class RemoteDisconnected(ConnectionResetError, BadStatusLine):
    def __init__(self, *a): super().__init__(*a)
class IncompleteRead(HTTPException):
    def __init__(self, partial, expected=None):
        self.partial, self.expected = partial, expected
        super().__init__(partial, expected)
    def __str__(self): return f"IncompleteRead({len(self.partial)} bytes read" + (f", {self.expected} more expected)" if self.expected is not None else ")")
error = HTTPException
class HTTPMessage(Message): pass
def _read_headers(f):
    m, last, n = HTTPMessage(), None, 0
    while True:
        l = f.readline(65537)
        n += 1
        if len(l) > 65536 or n > 200: raise LineTooLong("header line")
        if l in (b"\r\n", b"\n", b""): return m
        t = l.decode("latin-1").rstrip("\r\n")
        if t[:1] in " \t" and m._h: m._h[-1] = (m._h[-1][0], m._h[-1][1] + " " + t.strip())
        else:
            k, _, v = t.partition(":")
            m._h.append((k.strip(), v.strip()))
class HTTPResponse(io.BufferedIOBase):
    def __init__(self, sock, debuglevel=0, method=None, url=None):
        self.fp, self._method, self.url, self.closed, self._owner = sock.makefile("rb"), method, url, False, None
        self.status = self.code = self.reason = self.version = self.headers = None
    def begin(self):
        while True:
            line = self.fp.readline(65537).decode("latin-1")
            if not line: raise RemoteDisconnected("Remote end closed connection without response")
            p = line.strip().split(None, 2)
            if len(p) < 2 or not p[0].startswith("HTTP/") or not p[1].isdigit() or len(p[1]) != 3: raise BadStatusLine(line)
            self.headers = _read_headers(self.fp)
            if p[1] != "100": break
        self.version, self.status, self.reason = 10 if p[0] == "HTTP/1.0" else 11, int(p[1]), p[2] if len(p) > 2 else ""
        self.code, self.msg = self.status, self.headers
        self.chunked = (self.headers.get("transfer-encoding") or "").lower() == "chunked"
        n = self.headers.get("content-length")
        self.length = int(n) if n and n.isdigit() and not self.chunked else None
        if self.status in (204, 304) or 100 <= self.status < 200 or self._method == "HEAD": self.length, self.chunked = 0, False
        self._left = 0                                      # bytes left in this chunk
        c = (self.headers.get("connection") or "").lower()
        self.will_close = "close" in c or self.version == 10 and "keep-alive" not in c or self.length is None and not self.chunked
    def readable(self): return True
    def _part(self, n):
        """At most n bytes of the body; b"" at its end."""
        if self.fp is None or n == 0: return b""
        if self.chunked:
            if self._left == 0:
                l = self.fp.readline(65537)
                if l in (b"\r\n", b"\n"): l = self.fp.readline(65537)
                try: self._left = int(l.split(b";")[0], 16)
                except ValueError: raise IncompleteRead(b"") from None
                if self._left == 0:
                    _read_headers(self.fp)
                    self._end()
                    return b""
            b = self.fp.read(min(n, self._left)) if self.fp._b else self.fp.read(min(n, self._left, 65536))
            self._left -= len(b)
            if not b: raise IncompleteRead(b"", self._left)
            if self._left == 0: self.fp.readline(3)
            return b
        if self.length == 0:
            self._end()
            return b""
        b = self.fp.read(min(n, 65536) if self.length is None else min(n, self.length, 1 << 20))
        if self.length is not None:
            if not b: raise IncompleteRead(b"", self.length)
            self.length -= len(b)
        if not b or self.length == 0: self._end()
        return b
    def _end(self):
        if self.fp is not None and not self.closed: self.fp = None
    def read(self, amt=None):
        out, left = [], float("inf") if amt is None or amt < 0 else amt
        while left > 0:
            try: b = self._part(1 << 20 if left == float("inf") else left)
            except IncompleteRead as e: raise IncompleteRead(b"".join(out), e.expected) from None
            if not b: break
            out.append(b)
            left -= len(b)
        if self.fp is None and self._owner and self.will_close: self._owner.close()
        return b"".join(out)
    def read1(self, n=-1): return self._part(65536 if n < 0 else n)
    def readinto(self, b):
        d = self.read(len(b))
        b[:len(d)] = d
        return len(d)
    def readline(self, size=-1):
        out = b""
        while size < 0 or len(out) < size:
            c = self._part(1)
            out += c
            if not c or c == b"\n": break
        return out
    def getheader(self, n, default=None):
        l = self.headers.get_all(n)
        return ", ".join(l) if l else default
    def getheaders(self): return self.headers.items()
    def info(self): return self.headers
    def geturl(self): return self.url
    def getcode(self): return self.status
    def isclosed(self): return self.fp is None
    def close(self):
        self.closed, self.fp = True, None
        if self._owner: self._owner.close()
class _Local(io.BytesIO):                    # data: and file: addresses
    def __init__(self, data, headers, url):
        super().__init__(data)
        self.headers, self.url, self.status, self.code, self.reason = HTTPMessage(), url, 200, 200, "OK"
        self.headers._h = headers
    def info(self): return self.headers
    def geturl(self): return self.url
    def getcode(self): return 200
class HTTPConnection:
    _http_vsn_str, response_class, default_port, debuglevel = "HTTP/1.1", HTTPResponse, 80, 0
    def __init__(self, host, port=None, timeout=None, source_address=None, blocksize=8192):
        if port is None:
            h, c, p = host.rpartition(":")
            if c and p.isdigit() and not (":" in h and not h.endswith("]")): host, port = h, int(p)
            elif c and not p: host = h
            elif c and "]" not in host and ":" not in h: raise InvalidURL(f"nonnumeric port: '{p}'")
        self.host, self.port, self.timeout, self.sock, self._tunnel, self._buf, self._res = host.strip("[]"), port or self.default_port, timeout, None, None, None, None
        if any([ord(x) < 33 or ord(x) == 127 for x in self.host]): raise InvalidURL(f"URL can't contain control characters. {self.host!r}")
    def set_debuglevel(self, n): pass
    def set_tunnel(self, host, port=None, headers=None): self._tunnel = (host, port or 443, headers or {})
    def connect(self):
        self.sock = socket.create_connection((self.host, self.port), self.timeout)
        if self._tunnel:
            h, p, heads = self._tunnel
            self.sock.sendall(f"CONNECT {h}:{p} HTTP/1.1\r\nHost: {h}:{p}\r\n".encode() + "".join([f"{k}: {v}\r\n" for k, v in heads.items()]).encode("latin-1") + b"\r\n")
            r = HTTPResponse(self.sock, method="CONNECT")
            line = r.fp.readline(65537).decode("latin-1").split(None, 2)
            _read_headers(r.fp)
            if len(line) < 2 or line[1] != "200":
                self.close()
                raise OSError(f"Tunnel connection failed: {' '.join(line[1:]).strip()}")
    def putrequest(self, method, url, skip_host=False, skip_accept_encoding=False):
        import re
        if not re.fullmatch(r"[!#$%&'*+.^_`|~0-9A-Za-z-]+", method): raise ValueError(f"method can't contain control characters. {method!r}")
        if re.search("[\x00-\x20\x7f]", url): raise InvalidURL(f"URL can't contain control characters. {url!r} (found at least {re.search('[' + chr(0) + '-' + chr(32) + chr(127) + ']', url).group()!r})")
        self._method = method
        self._buf = [f"{method} {url or '/'} {self._http_vsn_str}"]
        if not skip_host:
            h, p = (self._tunnel[0], self._tunnel[1]) if self._tunnel else (self.host, self.port)
            h = f"[{h}]" if ":" in h else h
            self.putheader("Host", h if p == self.default_port else f"{h}:{p}")
        if not skip_accept_encoding: self.putheader("Accept-Encoding", "identity")
    def putheader(self, name, *values):
        v = ", ".join([x.decode("latin-1") if isinstance(x, bytes) else str(x) for x in values])
        if "\r" in name + v or "\n" in name + v or not name or ":" in name: raise ValueError(f"Invalid header value {v!r}" if name and ":" not in name else f"Invalid header name {name!r}")
        self._buf.append(f"{name}: {v}")
    def endheaders(self, message_body=None, *, encode_chunked=False):
        b, self._buf = ("\r\n".join(self._buf) + "\r\n\r\n").encode("latin-1"), None
        if isinstance(message_body, bytes) and len(message_body) < 65536: b, message_body = b + message_body, None
        self.send(b)
        if message_body is None: return
        for part in self._parts(message_body): self.send(f"{len(part):X}\r\n".encode() + part + b"\r\n" if encode_chunked else part)
        if encode_chunked: self.send(b"0\r\n\r\n")
    @staticmethod
    def _parts(body):
        if isinstance(body, str): body = body.encode("latin-1")
        if hasattr(body, "read"):
            while d := body.read(65536): yield d.encode("latin-1") if isinstance(d, str) else d
        elif isinstance(body, (bytes, bytearray, memoryview)): yield bytes(body)
        else:
            for d in body:
                if d: yield d
    def send(self, data):
        if self.sock is None: self.connect()
        self.sock.sendall(data if isinstance(data, bytes) else b"".join(self._parts(data)))
    def request(self, method, url, body=None, headers={}, *, encode_chunked=False):
        if isinstance(body, str): body = body.encode("latin-1")
        have = {k.lower() for k in headers}
        self.putrequest(method, url, "host" in have, "accept-encoding" in have)
        chunk = False
        if "content-length" not in have and "transfer-encoding" not in have:
            if isinstance(body, (bytes, bytearray)): self.putheader("Content-Length", str(len(body)))
            elif body is not None:
                chunk = True
                self.putheader("Transfer-Encoding", "chunked")
            elif method in ("PUT", "POST", "PATCH"): self.putheader("Content-Length", "0")
        for k, v in headers.items(): self.putheader(k, v)
        self.endheaders(body, encode_chunked=encode_chunked or chunk)
    def getresponse(self):
        if self.sock is None: raise ResponseNotReady("Idle")
        r = self.response_class(self.sock, method=self._method)
        try: r.begin()
        except BaseException:
            self.close()
            raise
        if r.will_close: self.sock_closing, r._sock, self.sock = True, self.sock, None
        if r.will_close:
            s = r._sock
            class _Owner:
                def close(self): s.close()
            r._owner = _Owner()
        return r
    def close(self):
        s, self.sock = self.sock, None
        if s: s.close()
class HTTPSConnection(HTTPConnection):
    default_port = 443
    def __init__(self, host, port=None, *, timeout=None, source_address=None, context=None, blocksize=8192):
        super().__init__(host, port, timeout)
        self._context = context
)VX", R"VX(    def connect(self):
        import ssl
        HTTPConnection.connect(self)
        name = self._tunnel[0] if self._tunnel else self.host
        self.sock = (self._context or ssl._create_default_https_context()).wrap_socket(self.sock, server_hostname=name)
)VX", nullptr};
const char* const M59[] = {R"VX(import re
class CookieError(Exception): pass
class Morsel(dict):
    _names = {"expires": "expires", "path": "Path", "comment": "Comment", "domain": "Domain", "max-age": "Max-Age", "secure": "Secure", "httponly": "HttpOnly", "version": "Version", "samesite": "SameSite", "partitioned": "Partitioned"}
    def __init__(self):
        super().__init__({k: "" for k in self._names})
        self.key = self.value = self.coded_value = None
    def __setitem__(self, k, v):
        if k.lower() not in self._names: raise CookieError(f"Invalid attribute {k!r}")
        super().__setitem__(k.lower(), v)
    def set(self, key, val, coded): self.key, self.value, self.coded_value = key, val, coded
    def OutputString(self, attrs=None):
        out = [f"{self.key}={self.coded_value}"]
        for k, v in sorted(self.items()):
            if v == "": continue
            if k in ("secure", "httponly", "partitioned"): out += [self._names[k]] if v else []
            else: out.append(f"{self._names[k]}={v}")
        return "; ".join(out)
    def output(self, attrs=None, header="Set-Cookie:"): return f"{header} {self.OutputString(attrs)}"
    __str__ = output
    def __repr__(self): return f"<Morsel: {self.OutputString()}>"
def _quote(s): return s if s == "" or re.fullmatch(r"[\w!#$%&'*+.^`|~:-]*", s) else '"' + "".join(["\\" + c if c in '"\\' else c if 32 <= ord(c) < 127 and c not in ",;" else "\\%03o" % ord(c) for c in s]) + '"'
def _unquote(s): return re.sub(r"\\(?:([0-3][0-7][0-7])|(.))", lambda m: chr(int(m.group(1), 8)) if m.group(1) else m.group(2), s[1:-1]) if len(s) > 1 and s[0] == s[-1] == '"' else s
class BaseCookie(dict):
    def __init__(self, data=None):
        super().__init__()
        if data: self.load(data)
    def value_decode(self, v): return v, v
    def value_encode(self, v): return str(v), str(v)
    def __setitem__(self, k, v):
        if isinstance(v, Morsel): return super().__setitem__(k, v)
        if not re.fullmatch(r"[\w!#$%&'*+.^`|~:-]+", k): raise CookieError(f"Illegal key {k!r}")
        m = self.get(k) or Morsel()
        m.set(k, *self.value_encode(v))
        super().__setitem__(k, m)
    def load(self, raw):
        if not isinstance(raw, str):
            for k, v in raw.items(): self[k] = v
            return
        cur = None
        for m in re.finditer(r'\s*([\w!#$%&\'*+.^`|~:-]+)\s*(?:=\s*("(?:[^\\"]|\\.)*"|[^;]*))?\s*(?:;|$)', raw):
            k, v = m.group(1), m.group(2)
            if k.lower() in Morsel._names and cur is not None: cur[k] = True if v is None else _unquote(v.strip())
            elif v is not None:
                cur = Morsel()
                val, coded = self.value_decode(v.strip())
                cur.set(k, val, coded)
                super().__setitem__(k, cur)
    def output(self, attrs=None, header="Set-Cookie:", sep="\r\n"): return sep.join([m.output(attrs, header) for _, m in sorted(self.items())])
    __str__ = output
    def __repr__(self): return f"<{type(self).__name__}: {' '.join([f'{k}={m.value!r}' for k, m in sorted(self.items())])}>"
class SimpleCookie(BaseCookie):
    def value_decode(self, v): return _unquote(v), v
    def value_encode(self, v): return str(v), _quote(str(v))
)VX", nullptr};
const char* const M60[] = {R"VX(# profile: standard
import html, io, os, sys, time, socket, socketserver, email.utils, http.client
from http import HTTPStatus, _phrase
from urllib.parse import unquote, quote
class HTTPServer(socketserver.TCPServer):
    allow_reuse_address = True
    def server_bind(self):
        super().server_bind()
        self.server_name, self.server_port = self.server_address[0], self.server_address[1]
class ThreadingHTTPServer(socketserver.ThreadingMixIn, HTTPServer): daemon_threads = True
class BaseHTTPRequestHandler(socketserver.StreamRequestHandler):
    server_version, sys_version, protocol_version, default_request_version = "VX-HTTP/1.1", "", "HTTP/1.0", "HTTP/0.9"
    def handle(self):
        self.close_connection = True
        self.handle_one_request()
        while not self.close_connection: self.handle_one_request()
    def handle_one_request(self):
        try: line = self.rfile.readline(65537)
        except (TimeoutError, ConnectionError): line = b""
        if not line:
            self.close_connection = True
            return
        self.requestline = line.decode("latin-1").rstrip("\r\n")
        p = self.requestline.split()
        self.command, self.path, self.request_version, self._head = None, "", "HTTP/1.0", []
        if len(p) != 3 or not p[2].startswith("HTTP/"): return self.send_error(400, f"Bad request syntax ({self.requestline!r})")
        self.command, self.path, self.request_version = p
        if self.path.startswith("//"): self.path = "/" + self.path.lstrip("/")
        self.headers = http.client._read_headers(self.rfile)
        c = (self.headers.get("connection") or "").lower()
        self.close_connection = not (self.protocol_version >= "HTTP/1.1" and p[2] >= "HTTP/1.1" and c != "close" or c == "keep-alive" and self.protocol_version >= "HTTP/1.1")
        f = getattr(self, "do_" + self.command, None)
        if f is None: return self.send_error(501, f"Unsupported method ({self.command!r})")
        f()
    def send_error(self, code, message=None, explain=None):
        message = message or _phrase.get(code, "???")
        self.log_error("code %d, message %s", code, message)
        body = f"<!DOCTYPE HTML>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>Error response</title></head><body><h1>Error response</h1><p>Error code: {int(code)}</p><p>Message: {html.escape(message)}.</p></body></html>\n".encode()
        self.send_response(code, message)
        self.send_header("Connection", "close")
        self.send_header("Content-Type", "text/html;charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.close_connection = True
        if self.command != "HEAD": self.wfile.write(body)
    def send_response(self, code, message=None):
        self.log_request(code)
        self.send_response_only(code, message)
        self.send_header("Server", self.version_string())
        self.send_header("Date", self.date_time_string())
    def send_response_only(self, code, message=None): self._head = [f"{self.protocol_version} {int(code)} {message or _phrase.get(int(code), '')}\r\n"]
    def send_header(self, k, v):
        if "\r" in f"{k}{v}" or "\n" in f"{k}{v}": raise ValueError("line breaks are not allowed in a header")
        self._head.append(f"{k}: {v}\r\n")
        if k.lower() == "connection": self.close_connection = v.lower() == "close"
    def end_headers(self):
        self.wfile.write(("".join(self._head) + "\r\n").encode("latin-1"))
        self._head = []
    def flush_headers(self): pass
    def log_request(self, code="-", size="-"): self.log_message('"%s" %s %s', self.requestline, str(int(code)) if isinstance(code, int) else code, str(size))
    def log_error(self, fmt, *a): self.log_message(fmt, *a)
    def log_message(self, fmt, *a): sys.stderr.write(f"{self.address_string()} - - [{self.log_date_time_string()}] {fmt % a}\n")
    def version_string(self): return self.server_version
    def date_time_string(self, t=None): return email.utils.formatdate(t, usegmt=True)
    def log_date_time_string(self): return time.strftime("%d/%b/%Y %H:%M:%S")
    def address_string(self): return self.client_address[0]
class SimpleHTTPRequestHandler(BaseHTTPRequestHandler):
    extensions_map = {}
    def __init__(self, *a, directory=None, **kw):
        self.directory = os.fspath(directory or os.getcwd())
        super().__init__(*a, **kw)
    def do_GET(self):
        f = self.send_head()
        if f: self.wfile.write(f)
    def do_HEAD(self): self.send_head()
    def translate_path(self, path):
        out = self.directory
        for w in unquote(path.split("?", 1)[0].split("#", 1)[0]).split("/"):
            if w and w not in (".", "..") and not ("\\" in w or ":" in w and os.name == "nt"): out = os.path.join(out, w)
        return out
    def guess_type(self, p):
        import mimetypes
        return mimetypes.guess_type(p)[0] or "application/octet-stream"
    def send_head(self):
        p = self.translate_path(self.path)
        if os.path.isdir(p):
            q = self.path.split("?", 1)[0]
            if not q.endswith("/"):
                self.send_response(301)
                self.send_header("Location", q + "/")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return None
            for n in ("index.html", "index.htm"):
                if os.path.isfile(os.path.join(p, n)):
                    p = os.path.join(p, n)
                    break
            else: return self._send(self.list_directory(p), "text/html; charset=utf-8")
        try:
            with open(p, "rb") as f: data = f.read()
        except OSError: return self.send_error(404, "File not found")
        return self._send(data, self.guess_type(p), os.path.getmtime(p))
    def _send(self, data, kind, mtime=None):
        self.send_response(200)
        self.send_header("Content-type", kind)
        self.send_header("Content-Length", str(len(data)))
        if mtime: self.send_header("Last-Modified", self.date_time_string(mtime))
        self.end_headers()
        return data
    def list_directory(self, p):
        t = html.escape(unquote(self.path))
        items = [n + ("/" if os.path.isdir(os.path.join(p, n)) else "") for n in sorted(os.listdir(p), key=str.lower)]
        return (f"<!DOCTYPE HTML>\n<html><head><meta charset=\"utf-8\"><title>Directory listing for {t}</title></head><body><h1>Directory listing for {t}</h1><hr><ul>\n" + "".join([f'<li><a href="{quote(n)}">{html.escape(n)}</a></li>\n' for n in items]) + "</ul><hr></body></html>\n").encode()
def _cli(args):
    import argparse
    p = argparse.ArgumentParser(prog="vx -m http.server")
    p.add_argument("port", nargs="?", type=int, default=8000)
    p.add_argument("-b", "--bind", default="127.0.0.1")
    p.add_argument("-d", "--directory", default=os.getcwd())
    o = p.parse_args(args)
    import functools
    with ThreadingHTTPServer((o.bind, o.port), functools.partial(SimpleHTTPRequestHandler, directory=o.directory)) as s:
        print(f"Serving HTTP on {o.bind} port {s.server_port} (http://{o.bind}:{s.server_port}/) ...", flush=True)
        try: s.serve_forever()
        except KeyboardInterrupt: print("\nKeyboard interrupt received, exiting.")
)VX", nullptr};
const char* const M61[] = {R"VX(# profile: standard
# Short requests: http.get(url) → {"status", "headers", "body"}, and HTTPStatus / HTTPMethod like in Python.
import enum as _enum
_CODES = """100 Continue|101 Switching Protocols|102 Processing|103 Early Hints|200 OK|201 Created|202 Accepted|203 Non-Authoritative Information|204 No Content|205 Reset Content|206 Partial Content|207 Multi-Status|208 Already Reported|226 IM Used|300 Multiple Choices|301 Moved Permanently|302 Found|303 See Other|304 Not Modified|305 Use Proxy|307 Temporary Redirect|308 Permanent Redirect|400 Bad Request|401 Unauthorized|402 Payment Required|403 Forbidden|404 Not Found|405 Method Not Allowed|406 Not Acceptable|407 Proxy Authentication Required|408 Request Timeout|409 Conflict|410 Gone|411 Length Required|412 Precondition Failed|413 Content Too Large|414 URI Too Long|415 Unsupported Media Type|416 Range Not Satisfiable|417 Expectation Failed|418 I'm a Teapot|421 Misdirected Request|422 Unprocessable Content|423 Locked|424 Failed Dependency|425 Too Early|426 Upgrade Required|428 Precondition Required|429 Too Many Requests|431 Request Header Fields Too Large|451 Unavailable For Legal Reasons|500 Internal Server Error|501 Not Implemented|502 Bad Gateway|503 Service Unavailable|504 Gateway Timeout|505 HTTP Version Not Supported|506 Variant Also Negotiates|507 Insufficient Storage|508 Loop Detected|510 Not Extended|511 Network Authentication Required"""
_phrase = {int(x[:3]): x[4:] for x in _CODES.split("|")}
class _Status(_enum.IntEnum):
    phrase = property(lambda self: _phrase[self.value])
    description = property(lambda self: "")
    is_informational, is_success, is_redirection = property(lambda s: 100 <= s.value <= 199), property(lambda s: 200 <= s.value <= 299), property(lambda s: 300 <= s.value <= 399)
    is_client_error, is_server_error = property(lambda s: 400 <= s.value <= 499), property(lambda s: 500 <= s.value <= 599)
HTTPStatus = _Status("HTTPStatus", {v.upper().replace("'", "").replace("-", "_").replace(" ", "_").replace("IM_A", "IM_A"): k for k, v in _phrase.items()})
class HTTPMethod(_enum.StrEnum): CONNECT, DELETE, GET, HEAD, OPTIONS, PATCH, POST, PUT, TRACE = "CONNECT", "DELETE", "GET", "HEAD", "OPTIONS", "PATCH", "POST", "PUT", "TRACE"
def request(method, url, body="", headers=None, timeout=30):
    import urllib.request, urllib.error
    data = body.encode() if isinstance(body, str) else body
    r = urllib.request.Request(url, data or None, {"User-Agent": "vx", **(headers or {})}, method=method)
    try: a = urllib.request.urlopen(r, timeout=timeout)
    except urllib.error.HTTPError as e: a = e.fp
    with a: return {"status": a.status, "headers": {k.lower(): v for k, v in a.headers.items()}, "body": a.read().decode(a.headers.get_content_charset("utf-8"), "replace")}
def get(url, headers=None): return request("GET", url, "", headers)
def post(url, body, headers=None): return request("POST", url, body, headers)
)VX", nullptr};
const char* const M62[] = {R"VX(import types, enum, functools as _ft, sys, collections as _col
CO_OPTIMIZED, CO_NEWLOCALS, CO_VARARGS, CO_VARKEYWORDS, CO_NESTED, CO_GENERATOR, CO_COROUTINE, CO_ITERABLE_COROUTINE, CO_ASYNC_GENERATOR = 1, 2, 4, 8, 16, 32, 128, 256, 512
def ismodule(o): return isinstance(o, types.ModuleType)
def isclass(o): return isinstance(o, type)
def isfunction(o): return isinstance(o, types.FunctionType)
def ismethod(o): return isinstance(o, types.MethodType) and isinstance(getattr(o, "__func__", None), types.FunctionType)
def isbuiltin(o): return isinstance(o, types.BuiltinFunctionType)
def isroutine(o): return isbuiltin(o) or isfunction(o) or ismethod(o)
def _flags(f):
    while isinstance(f, _ft.partial): f = f.func
    f = getattr(f, "__func__", f)
    return f.__code__.co_flags if isfunction(f) else 0
def isgeneratorfunction(o): return bool(_flags(o) & CO_GENERATOR)
def iscoroutinefunction(o): return bool(_flags(o) & CO_COROUTINE) or getattr(o, "_is_coroutine_mark", False)
def markcoroutinefunction(f):
    f._is_coroutine_mark = True
    return f
def isasyncgenfunction(o): return bool(_flags(o) & CO_ASYNC_GENERATOR)
def isgenerator(o): return isinstance(o, types.GeneratorType)
def iscoroutine(o): return isinstance(o, types.CoroutineType)
def isasyncgen(o): return isinstance(o, types.AsyncGeneratorType)
def isawaitable(o): return iscoroutine(o) or hasattr(type(o), "__await__")
def istraceback(o): return isinstance(o, types.TracebackType)
def isframe(o): return isinstance(o, types.FrameType)
def iscode(o): return hasattr(o, "co_code") or hasattr(o, "co_name")
def isabstract(o): return isinstance(o, type) and bool(getattr(o, "__abstractmethods__", None))
def isdatadescriptor(o): return not isclass(o) and not isfunction(o) and (hasattr(type(o), "__set__") or hasattr(type(o), "__delete__") or isinstance(o, property))
def ismethoddescriptor(o): return not isclass(o) and not isfunction(o) and hasattr(type(o), "__get__") and not isdatadescriptor(o)
def isgetsetdescriptor(o): return False
def ismemberdescriptor(o): return False
def getmembers(o, predicate=None):
    out = []
    for n in dir(o):
        try: v = getattr(o, n)
        except AttributeError: continue
        if predicate is None or predicate(v): out.append((n, v))
    return out
def getmembers_static(o, predicate=None): return [(n, v) for n in dir(o) for v in (getattr_static(o, n, None),) if predicate is None or predicate(v)]
_none = object()
def getattr_static(o, name, default=_none):
    if not isinstance(o, type) and name in getattr(o, "__dict__", ()): return o.__dict__[name]
    for c in (o if isinstance(o, type) else type(o)).__mro__:
        if name in c.__dict__: return c.__dict__[name]
    if default is not _none: return default
    raise AttributeError(name)
Attribute = _col.namedtuple("Attribute", "name kind defining_class object")
def classify_class_attrs(cls):
    out = []
    for n in dir(cls):
        for c in cls.__mro__:
            if n in c.__dict__:
                v = c.__dict__[n]
                out.append(Attribute(n, "static method" if isinstance(v, staticmethod) else "class method" if isinstance(v, classmethod) else "property" if isinstance(v, property) else "method" if isroutine(v) else "data", c, v))
                break
    return out
def getmro(cls): return cls.__mro__
def unwrap(f, *, stop=None):
    seen = {id(f)}
    while hasattr(f, "__wrapped__") and not (stop and stop(f)):
        f = f.__wrapped__
        if id(f) in seen: raise ValueError(f"wrapper loop when unwrapping {f!r}")
        seen.add(id(f))
    return f
def cleandoc(doc):
    lines = doc.expandtabs().split("\n")
    n = min([len(l) - len(l.lstrip()) for l in lines[1:] if l.strip()], default=0)
    lines = [lines[0].lstrip()] + [l[n:].rstrip() if False else l[n:] for l in lines[1:]]
    while lines and not lines[-1].strip(): lines.pop()
    while lines and not lines[0].strip(): lines.pop(0)
    return "\n".join(lines)
def getdoc(o):
    d = getattr(o, "__doc__", None)
    if d is None and isclass(o):
        for c in o.__mro__[1:]:
            if c is not object and (d := c.__dict__.get("__doc__")): break
    if d is None and ismethod(o):
        for c in type(o.__self__).__mro__:
            f = c.__dict__.get(o.__name__)
            if f is not None and (d := getattr(f, "__doc__", None)): break
    return cleandoc(d) if isinstance(d, str) else None
def getmodule(o, _filename=None): return o if ismodule(o) else sys.modules.get(getattr(o, "__module__", None))
def getmodulename(path):
    n = path.replace("\\", "/").split("/")[-1]
    return n.rpartition(".")[0] or None
def _code(o):
    o = getattr(o, "__func__", o)
    if hasattr(o, "__wrapped__"): o = unwrap(o)
    c = getattr(o, "__code__", None)
    if c is None: raise TypeError(f"module, class, method, function, traceback, frame, or code object was expected, got {type(o).__name__}")
    return c
def getfile(o):
    if ismodule(o):
        if getattr(o, "__file__", None): return o.__file__
        raise TypeError(f"{o!r} is a built-in module")
    if isclass(o):
        m = sys.modules.get(o.__module__)
        if getattr(m, "__file__", None): return m.__file__
        raise TypeError(f"{o!r} is a built-in class" if o.__module__ == "builtins" else "source code not available")
    if istraceback(o): o = o.tb_frame
    if isframe(o): o = o.f_code
    return (o if iscode(o) else _code(o)).co_filename
getsourcefile = getfile
def getabsfile(o, _filename=None):
    import os
    return os.path.normcase(os.path.abspath(getfile(o)))
def _lines(file):
    out, n = [], 1
    try:
        with open(file) as f: return f.read().splitlines(keepends=True)
    except (OSError, NameError): pass
    while (l := __source_line(file, n)) or n < 3:
        out.append(l + "\n")
        n += 1
    return out
def findsource(o):
    lines = _lines(getfile(o))
    if not any([l.strip() for l in lines]): raise OSError("could not get source code")
    if ismodule(o): return lines, 0
    if isclass(o):
        import re
        for i, l in enumerate(lines):
            if re.match(rf"\s*class\s+{o.__name__}\b", l): return lines, i
        raise OSError("could not find class definition")
    if istraceback(o): return lines, o.tb_lineno - 1
    n = (o if iscode(o) else _code(o)).co_firstlineno - 1
    name = _code(o).co_name if not iscode(o) else o.co_name
    import re
    while n > 0 and not re.match(rf"\s*(async\s+)?def\s+{re.escape(name)}\b|.*\blambda\b", lines[n]): n -= 1
    while n > 0 and lines[n - 1].lstrip().startswith("@"): n -= 1
    return lines, n
def getblock(lines):
    ind = len(lines[0]) - len(lines[0].lstrip())
    out, body, depth = [], False, 0
    for l in lines:
        s = l.strip()
        if out and s and not s.startswith("#") and depth <= 0:
            n = len(l) - len(l.lstrip())
            if n < ind or n == ind and body and not s.startswith((")", "]", "}")): break
        out.append(l)
        if s and not s.startswith(("@", "#")):
            depth += sum([s.count(c) for c in "([{"]) - sum([s.count(c) for c in ")]}"])
            if depth <= 0: body = True
    while out and not out[-1].strip() or out and out[-1].strip().startswith("#") and len(out[-1]) - len(out[-1].lstrip()) <= ind: out.pop()
    return out
def getsourcelines(o):
    lines, n = findsource(o)
    return (lines, 0) if ismodule(o) else (getblock(lines[n:]), n + 1)
def getsource(o): return "".join(getsourcelines(o)[0])
def getcomments(o): return None

class _ParameterKind(enum.IntEnum):
    POSITIONAL_ONLY, POSITIONAL_OR_KEYWORD, VAR_POSITIONAL, KEYWORD_ONLY, VAR_KEYWORD = 0, 1, 2, 3, 4
    def __str__(self): return self.name
    @property
    def description(self): return {0: "positional-only", 1: "positional or keyword", 2: "variadic positional", 3: "keyword-only", 4: "variadic keyword"}[self.value]
_PO, _PK, _VP, _KO, _VK = _ParameterKind
class _empty: pass
def formatannotation(a, base_module=None):
    from _types import _type_name
    if isinstance(a, type): return a.__qualname__ if a.__module__ in ("builtins", base_module) else a.__module__ + "." + a.__qualname__
    return repr(a).replace("typing.", "") if getattr(a, "__module__", None) == "typing" else repr(a)
class Parameter:
    POSITIONAL_ONLY, POSITIONAL_OR_KEYWORD, VAR_POSITIONAL, KEYWORD_ONLY, VAR_KEYWORD, empty = _PO, _PK, _VP, _KO, _VK, _empty
    def __init__(self, name, kind, *, default=_empty, annotation=_empty):
        if not name.isidentifier() and not name.startswith("."): raise ValueError(f"{name!r} is not a valid parameter name")
        self.name, self.kind, self.default, self.annotation = name, _ParameterKind(kind), default, annotation
        if default is not _empty and kind in (_VP, _VK): raise ValueError(f"{self.kind.description} parameters cannot have default values")
    def replace(self, **kw): return Parameter(kw.get("name", self.name), kw.get("kind", self.kind), default=kw.get("default", self.default), annotation=kw.get("annotation", self.annotation))
    __replace__ = replace
    def __str__(self):
        s = self.name + (f": {formatannotation(self.annotation)}" if self.annotation is not _empty else "")
        if self.default is not _empty: s += (" = " if self.annotation is not _empty else "=") + repr(self.default)
        return {_VP: "*", _VK: "**"}.get(self.kind, "") + s
    def __repr__(self): return f'<Parameter "{self}">'
    def __eq__(self, o): return isinstance(o, Parameter) and (self.name, self.kind, self.default, self.annotation) == (o.name, o.kind, o.default, o.annotation)
    def __hash__(self): return hash((self.name, self.kind))
class BoundArguments:
    def __init__(self, signature, arguments): self.signature, self.arguments = signature, arguments
    @property
    def args(self):
        out = []
        for n, p in self.signature.parameters.items():
            if p.kind in (_KO, _VK) or n not in self.arguments: break
            if p.kind == _VP: out += self.arguments[n]
            else: out.append(self.arguments[n])
        return tuple(out)
    @property
    def kwargs(self):
        out, on = {}, False
        for n, p in self.signature.parameters.items():
            if p.kind in (_KO, _VK): on = True
            elif n not in self.arguments: on = True
            if not on or n not in self.arguments: continue
            if p.kind == _VK: out.update(self.arguments[n])
            else: out[n] = self.arguments[n]
        return out
    def apply_defaults(self):
        out = {}
        for n, p in self.signature.parameters.items():
            if n in self.arguments: out[n] = self.arguments[n]
            elif p.default is not _empty: out[n] = p.default
            elif p.kind == _VP: out[n] = ()
            elif p.kind == _VK: out[n] = {}
        self.arguments = out
    def __eq__(self, o): return isinstance(o, BoundArguments) and self.signature == o.signature and self.arguments == o.arguments
    def __repr__(self): return f"<BoundArguments ({', '.join([f'{k}={v!r}' for k, v in self.arguments.items()])})>"
class Signature:
    empty = _empty
    def __init__(self, parameters=None, *, return_annotation=_empty, __validate_parameters__=True):
        last, seen, ds = -1, {}, False
        for p in parameters or ():
            if p.kind < last: raise ValueError(f"wrong parameter order: {_ParameterKind(last).description} parameter before {p.kind.description} parameter")
            if p.name in seen: raise ValueError(f"duplicate parameter name: {p.name!r}")
            if p.kind in (_PO, _PK):
                if p.default is not _empty: ds = True
                elif ds: raise ValueError("non-default argument follows default argument")
            last = p.kind
            seen[p.name] = p
        self.parameters, self.return_annotation = types.MappingProxyType(seen), return_annotation
    @classmethod
    def from_callable(cls, f, *, follow_wrapped=True, **kw): return signature(f, follow_wrapped=follow_wrapped)
)VX", R"VX(    def replace(self, *, parameters=None, return_annotation=None): return type(self)(list(self.parameters.values()) if parameters is None else parameters, return_annotation=self.return_annotation if return_annotation is None else return_annotation)
    __replace__ = replace
    def _bind(self, args, kw, partial):
        out, args, kw = {}, list(args), dict(kw)
        ps = list(self.parameters.values())
        for p in ps:
            if p.kind == _VP:
                if args: out[p.name] = tuple(args)
                args = []
            elif p.kind in (_PO, _PK):
                if args:
                    if p.kind == _PK and p.name in kw: raise TypeError(f"multiple values for argument {p.name!r}")
                    out[p.name] = args.pop(0)
                elif p.kind == _PK and p.name in kw: out[p.name] = kw.pop(p.name)
                elif p.kind == _PO and p.name in kw and p.default is _empty and not any([q.kind == _VK for q in ps]): raise TypeError(f"{p.name!r} parameter is positional only, but was passed as a keyword")
                elif p.default is _empty and not partial: raise TypeError(f"missing a required argument: {p.name!r}")
            elif p.kind == _KO:
                if p.name in kw: out[p.name] = kw.pop(p.name)
                elif p.default is _empty and not partial: raise TypeError(f"missing a required argument: {p.name!r}")
            elif kw: out[p.name], kw = kw, {}
        if args: raise TypeError("too many positional arguments")
        if kw: raise TypeError(f"got an unexpected keyword argument {next(iter(kw))!r}")
        return BoundArguments(self, out)
    def bind(self, /, *args, **kw): return self._bind(args, kw, False)
    def bind_partial(self, /, *args, **kw): return self._bind(args, kw, True)
    def __eq__(self, o): return isinstance(o, Signature) and list(self.parameters.values()) == list(o.parameters.values()) and self.return_annotation == o.return_annotation
    def __hash__(self): return hash(tuple(self.parameters))
    def __str__(self):
        out, po, star = [], False, True
        for p in self.parameters.values():
            if p.kind == _PO: po = True
            elif po:
                out.append("/")
                po = False
            if p.kind == _VP: star = False
            elif p.kind == _KO and star:
                out.append("*")
                star = False
            out.append(str(p))
        if po: out.append("/")
        return "(" + ", ".join(out) + ")" + (f" -> {formatannotation(self.return_annotation)}" if self.return_annotation is not _empty else "")
    def format(self, *, max_width=None): return str(self)
    def __repr__(self): return f"<Signature {self}>"
def _of_function(f):
    c, ann, defs = f.__code__, f.__annotations__, f.__defaults__ or ()
    names, n, k, po = c.co_varnames, c.co_argcount, c.co_kwonlyargcount, c.co_posonlyargcount
    kd, out = f.__kwdefaults__ or {}, []
    for i in range(n): out.append(Parameter(names[i], _PO if i < po else _PK, default=defs[i - n + len(defs)] if i >= n - len(defs) else _empty, annotation=ann.get(names[i], _empty)))
    at = n + k
    if c.co_flags & 4:
        out.append(Parameter(names[at], _VP, annotation=ann.get(names[at], _empty)))
        at += 1
    for x in names[n:n + k]: out.append(Parameter(x, _KO, default=kd.get(x, _empty), annotation=ann.get(x, _empty)))
    if c.co_flags & 8: out.append(Parameter(names[at], _VK, annotation=ann.get(names[at], _empty)))
    return Signature(out, return_annotation=ann.get("return", _empty))
def _drop_first(s):
    ps = list(s.parameters.values())
    if ps and ps[0].kind in (_PO, _PK): ps = ps[1:]
    elif not ps: raise ValueError("invalid method signature")
    return s.replace(parameters=ps)
def signature(f, *, follow_wrapped=True, globals=None, locals=None, eval_str=False):
    if not callable(f): raise TypeError(f"{f!r} is not a callable object")
    if isinstance(f, types.MethodType) and hasattr(f, "__func__"): return _drop_first(signature(f.__func__))
    if follow_wrapped: f = unwrap(f, stop=lambda x: hasattr(x, "__signature__"))
    s = getattr(f, "__signature__", None)
    if isinstance(s, Signature): return s
    if isinstance(f, types.FunctionType): return _of_function(f)
    if isinstance(f, _ft.partial):
        s = signature(f.func)
        b = s.bind_partial(*f.args, **f.keywords)
        out, kwonly = [], False
        for n, p in s.parameters.items():
            if n in f.keywords:
                out.append(p.replace(kind=_KO if p.kind == _PK else p.kind, default=f.keywords[n]))
                kwonly = True
            elif n in b.arguments and p.kind != _VP and p.kind != _VK: continue
            elif kwonly and p.kind == _PK: out.append(p.replace(kind=_KO))
            elif kwonly and p.kind == _VP: continue
            else: out.append(p)
        return s.replace(parameters=out)
    if isinstance(f, type):
        for c in f.__mro__:
            if c is object: break
            for n in ("__init__", "__new__"):
                g = c.__dict__.get(n)
                if g is not None:
                    g = getattr(g, "__func__", g)
                    if isinstance(g, types.FunctionType): return _drop_first(_of_function(g)).replace(return_annotation=_empty)
        if f.__mro__[-2:-1] == (f,) or all([isinstance(c, type) for c in f.__mro__]) and f.__module__ != "builtins": return Signature()
        raise ValueError(f"no signature found for builtin type {f!r}")
    call = getattr(type(f), "__call__", None)
    if isinstance(call, types.FunctionType): return _drop_first(_of_function(call))
    raise ValueError(f"no signature found for builtin {f!r}")
FullArgSpec = _col.namedtuple("FullArgSpec", "args varargs varkw defaults kwonlyargs kwonlydefaults annotations")
def getfullargspec(f):
    f = getattr(f, "__func__", f)
    s = _of_function(f) if isinstance(f, types.FunctionType) else signature(f)
    ps = list(s.parameters.values())
    one = lambda k: next((p.name for p in ps if p.kind == k), None)
    return FullArgSpec([p.name for p in ps if p.kind in (_PO, _PK)], one(_VP), one(_VK), tuple([p.default for p in ps if p.kind in (_PO, _PK) and p.default is not _empty]) or None, [p.name for p in ps if p.kind == _KO], {p.name: p.default for p in ps if p.kind == _KO and p.default is not _empty} or None, getattr(f, "__annotations__", {}))
def getcallargs(f, /, *a, **kw):
    b = (signature(f) if not ismethod(f) else _of_function(f.__func__)).bind(*((f.__self__,) if ismethod(f) else ()), *a, **kw)
    b.apply_defaults()
    return b.arguments
def get_annotations(o, *, globals=None, locals=None, eval_str=False):
    a = dict((o.__dict__ if isinstance(o, type) else {"__annotations__": getattr(o, "__annotations__", None)}).get("__annotations__") or {})
    if eval_str: a = {k: eval(v, globals or getattr(o, "__globals__", None) or vars(sys.modules[o.__module__]), locals) if isinstance(v, str) else v for k, v in a.items()}
    return a
FrameInfo = _col.namedtuple("FrameInfo", "frame filename lineno function code_context index")
Traceback = _col.namedtuple("Traceback", "filename lineno function code_context index")
def currentframe(): return sys._getframe(1)
def getouterframes(f, context=1):
    out = []
    while f:
        out.append(FrameInfo(f, f.f_code.co_filename, f.f_lineno, f.f_code.co_name, [__source_line(f.f_code.co_filename, f.f_lineno) + "\n"] if context else None, 0 if context else None))
        f = f.f_back
    return out
def stack(context=1): return getouterframes(sys._getframe(1), context)
def getframeinfo(f, context=1): return Traceback(f.f_code.co_filename, f.f_lineno, f.f_code.co_name, [__source_line(f.f_code.co_filename, f.f_lineno) + "\n"], 0)
def getinnerframes(tb, context=1):
    out = []
    while tb:
        out.append(FrameInfo(tb.tb_frame, tb.tb_frame.f_code.co_filename, tb.tb_lineno, tb.tb_frame.f_code.co_name, [__source_line(tb.tb_frame.f_code.co_filename, tb.tb_lineno) + "\n"], 0))
        tb = tb.tb_next
    return out
def trace(context=1): return getinnerframes(sys.exc_info()[2], context)
GEN_CREATED, GEN_RUNNING, GEN_SUSPENDED, GEN_CLOSED = CORO_CREATED, CORO_RUNNING, CORO_SUSPENDED, CORO_CLOSED = "GEN_CREATED", "GEN_RUNNING", "GEN_SUSPENDED", "GEN_CLOSED"
def getgeneratorstate(g): return GEN_RUNNING if g.gi_running else GEN_CLOSED if g.gi_frame is None else GEN_SUSPENDED if __gen_started(g) else GEN_CREATED
def getcoroutinestate(g): return "CORO" + (GEN_RUNNING if g.cr_running else GEN_CLOSED if g.cr_frame is None else GEN_SUSPENDED if __gen_started(g) else GEN_CREATED)[3:]
class BufferFlags(enum.IntFlag): SIMPLE = 0
)VX", nullptr};
const char* const M63[] = {R"VX(SEEK_SET, SEEK_CUR, SEEK_END = 0, 1, 2
class UnsupportedOperation(OSError): pass

class _Memory:
    def __init__(self, initial, empty):
        self._parts = [initial] if len(initial) else []
        self._empty = empty
        self._pos = 0
        self._size = len(initial)
        self.closed = False
    def _check(self):
        if self.closed:
            raise ValueError("I/O operation on closed file.")
    def _all(self):
        if len(self._parts) != 1:
            self._parts = [self._empty.join(self._parts)]
        return self._parts[0]
    def getvalue(self):
        self._check()
        return self._all()
    def write(self, s):
        self._check()
        n = len(s)
        if self._pos == self._size:
            self._parts.append(s)               # the usual case: no copying
        else:
            d = self._all()
            if self._pos > self._size:
                d += (chr(0) if self._empty == "" else bytes(1)) * (self._pos - self._size)
            self._parts = [d[:self._pos] + s + d[self._pos + n:]]
            self._size = len(self._parts[0])
            self._pos += n
            return n
        self._pos += n
        self._size += n
        return n
    def writelines(self, lines):
        for l in lines:
            self.write(l)
    def read(self, n=-1):
        self._check()
        d = self._all()
        end = self._size if n is None or n < 0 else min(self._size, self._pos + n)
        r = d[self._pos:end]
        self._pos = max(self._pos, end)
        return r
    def readline(self, size=-1):
        self._check()
        d = self._all()
        k = d.find("\n" if self._empty == "" else b"\n", self._pos)
        r = d[self._pos:] if k < 0 else d[self._pos:k + 1]
        if size is not None and size >= 0:
            r = r[:size]
        self._pos += len(r)
        return r
    def readlines(self, hint=-1): return list(self)
    def __iter__(self):
        nl = "\n" if self._empty == "" else b"\n"
        parts = self._all()[self._pos:].split(nl)        # one cut instead of a search per line
        for i, l in enumerate(parts):
            if i + 1 < len(parts): l += nl
            if l:
                self._pos += len(l)
                yield l
    def __next__(self):
        l = self.readline()
        if not l:
            raise StopIteration
        return l
    def seek(self, pos, whence=0):
        self._pos = max(0, pos if whence == 0 else self._pos + pos if whence == 1 else self._size + pos)
        return self._pos
    def tell(self): return self._pos
    def truncate(self, size=None):
        size = self._pos if size is None else size
        self._parts = [self._all()[:size]]
        self._size = len(self._parts[0])
        return size
    def readable(self): return True
    def writable(self): return True
    def seekable(self): return True
    def isatty(self): return False
    def flush(self): pass
    def close(self): self.closed = True
    def __enter__(self): return self
    def __exit__(self, *exc): self.close()

class StringIO(_Memory):
    def __init__(self, initial_value="", newline="\n"): super().__init__(initial_value or "", "")
    def write(self, s):
        if not isinstance(s, str):
            raise TypeError(f"string argument expected, got '{type(s).__name__}'")
        return super().write(s)
    encoding, errors, newlines = None, None, None

class BytesIO(_Memory):
    def __init__(self, initial_bytes=b""): super().__init__(initial_bytes, b"")
    def write(self, s):
        if isinstance(s, memoryview): s = s.tobytes()
        if not isinstance(s, (bytes, bytearray)):
            raise TypeError(f"a bytes-like object is required, not '{type(s).__name__}'")
        return super().write(s)
    def getbuffer(self): return memoryview(self.getvalue())
    def read1(self, n=-1): return self.read(n)
    def readinto(self, b):
        d = self.read(len(b))
        b[:len(d)] = d
        return len(d)

DEFAULT_BUFFER_SIZE = 8192
class IOBase:
    closed = False
    def close(self): self.closed = True
    def flush(self): pass
    def readable(self): return False
    def writable(self): return False
    def seekable(self): return False
    def isatty(self): return False
    def fileno(self): raise UnsupportedOperation("fileno")
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
    def __iter__(self): return self
    def __next__(self):
        l = self.readline()
        if not l: raise StopIteration
        return l
    def readlines(self, hint=-1): return list(self)
    def writelines(self, lines):
        for l in lines: self.write(l)
    def readline(self, size=-1):
        out = b""
        while size < 0 or len(out) < size:
            c = self.read(1)
            if not c: break
            out += c
            if c == b"\n": break
        return out
class RawIOBase(IOBase):
    def read(self, n=-1):
        if n < 0: return self.readall()
        b = bytearray(n)
        k = self.readinto(b)
        return None if k is None else bytes(b[:k])
    def readall(self):
        out = b""
        while d := self.read(8192): out += d
        return out
class BufferedIOBase(IOBase): pass
class TextIOBase(IOBase): pass
class BufferedReader(BufferedIOBase):
    def __init__(self, raw, buffer_size=8192): self.raw, self._b, self._eof = raw, b"", False
    def readable(self): return True
    def _fill(self):
        d = b"" if self._eof else self.raw.read(8192)
        self._eof = not d
        self._b += d or b""
        return bool(d)
    def peek(self, n=0):
        if not self._b: self._fill()
        return self._b
    def read(self, n=-1):
        while (n is None or n < 0 or len(self._b) < n) and self._fill(): pass
        k = len(self._b) if n is None or n < 0 else n
        d, self._b = self._b[:k], self._b[k:]
        return d
    read1 = read
    def close(self):
        self.closed = True
        self.raw.close()
class BufferedWriter(BufferedIOBase):
    def __init__(self, raw, buffer_size=8192): self.raw = raw
    def writable(self): return True
    def write(self, d): return self.raw.write(d)
    def flush(self): self.raw.flush()
    def close(self):
        self.closed = True
        self.raw.close()
class BufferedRandom(BufferedReader): pass
class TextIOWrapper(TextIOBase):
    """Text on top of a binary file object."""
    def __init__(self, buffer, encoding=None, errors=None, newline=None, line_buffering=False, write_through=False): self.buffer, self.encoding, self.errors, self._nl, self._text = buffer, encoding or "utf-8", errors or "strict", newline, None
    def readable(self): return True
    def writable(self): return True
    def _t(self):
        if self._text is None:
            t = self.buffer.read().decode(self.encoding, self.errors)
            self._text = StringIO(t.replace("\r\n", "\n").replace("\r", "\n") if self._nl is None else t)
        return self._text
    def read(self, n=-1): return self._t().read(n)
    def readline(self, n=-1): return self._t().readline(n)
    def __iter__(self): return iter(self._t())
    def write(self, s):
        self.buffer.write(s.encode(self.encoding, self.errors))
        return len(s)
    def flush(self): self.buffer.flush()
    def detach(self): return self.buffer
    def reconfigure(self, **kw): pass
    def seek(self, p, w=0):
        self._text = None
        return self.buffer.seek(p, w)
    def tell(self): return self.buffer.tell()
    def close(self):
        if not self.closed:
            self.closed = True
            self.buffer.close()
def __getattr__(name):
    if name in ("open", "open_code"):
        try: return globals().get("open") or open
        except NameError: pass
    if name == "FileIO":
        from _files import BinaryFile
        return BinaryFile
    raise AttributeError(f"module 'io' has no attribute '{name}'")
def text_encoding(e, stacklevel=2): return e or "utf-8"
)VX", nullptr};
const char* const M64[] = {R"VX(import functools as _f
class AddressValueError(ValueError): pass
class NetmaskValueError(ValueError): pass
def _v4(s):
    p = s.split(".")
    if len(p) != 4: raise AddressValueError(f"Expected 4 octets in {s!r}")
    n = 0
    for x in p:
        if not x: raise AddressValueError(f"Empty octet not permitted in {s!r}")
        if not (x.isascii() and x.isdigit()): raise AddressValueError(f"Only decimal digits permitted in {x!r} in {s!r}")
        if len(x) > 3: raise AddressValueError(f"At most 3 characters permitted in {x!r} in {s!r}")
        if x != "0" and x[0] == "0": raise AddressValueError(f"Leading zeros are not permitted in {x!r} in {s!r}")
        if int(x) > 255: raise AddressValueError(f"Octet {int(x)} (> 255) not permitted in {s!r}")
        n = n << 8 | int(x)
    return n
def _v6(s):
    if not s: raise AddressValueError("Address cannot be empty")
    t = s
    if "." in t.rsplit(":", 1)[-1]:
        h, _, l = t.rpartition(":")
        v = _v4(l)
        t = f"{h}:{v >> 16:x}:{v & 0xFFFF:x}"
    if t.count("::") > 1 or ":::" in t: raise AddressValueError(f"At most one '::' permitted in {s!r}")
    if "::" in t:
        a, b = [x.split(":") if x else [] for x in t.split("::")]
        if len(a) + len(b) > 7: raise AddressValueError(f"Expected at most 7 other parts with '::' in {s!r}")
        p = a + ["0"] * (8 - len(a) - len(b)) + b
    else: p = t.split(":")
    if len(p) != 8: raise AddressValueError(f"Exactly 8 parts expected without '::' in {s!r}" if len(p) > 2 else f"At least 3 parts expected in {s!r}")
    n = 0
    for x in p:
        if not x or len(x) > 4 or not all([c in "0123456789abcdefABCDEF" for c in x]): raise AddressValueError(f"Only hex digits permitted in {x!r} in {s!r}" if len(x) <= 4 else f"At most 4 characters permitted in {x!r} in {s!r}")
        n = n << 16 | int(x, 16)
    return n
def _short6(n):
    p = [f"{n >> s & 0xFFFF:x}" for s in range(112, -1, -16)]
    best, at, i = 0, -1, 0
    while i < 8:
        j = i
        while j < 8 and p[j] == "0": j += 1
        if j - i > best and j - i > 1: best, at = j - i, i
        i = max(j, i + 1)
    return ":".join(p) if at < 0 else ":".join(p[:at]) + "::" + ":".join(p[at + best:])
@_f.total_ordering
class _Address:
    __slots__ = ("_ip", "_scope_id")
    def __init__(self, a):
        self._scope_id = None
        if isinstance(a, _Address): a = a._ip
        if isinstance(a, int):
            if not 0 <= a < 1 << self.max_prefixlen: raise AddressValueError(f"{a} ({'<' if a < 0 else '>='} {'0' if a < 0 else f'2**{self.max_prefixlen}'}) is not permitted as an IPv{self.version} address")
            self._ip = a
        elif isinstance(a, bytes):
            if len(a) * 8 != self.max_prefixlen: raise AddressValueError(f"{a!r} (len {len(a)} != {self.max_prefixlen // 8}) is not permitted as an IPv{self.version} address")
            self._ip = int.from_bytes(a, "big")
        else:
            a = str(a)
            if "/" in a: raise AddressValueError(f"Unexpected '/' in {a!r}")
            if self.version == 6 and "%" in a: a, _, self._scope_id = a.partition("%")
            self._ip = _v4(a) if self.version == 4 else _v6(a)
    def __int__(self): return self._ip
    def __eq__(self, o): return isinstance(o, _Address) and self._ip == o._ip and self.version == o.version
    def __lt__(self, o):
        if not isinstance(o, _Address): return NotImplemented
        if self.version != o.version: raise TypeError(f"{self} and {o} are not of the same version")
        return self._ip < o._ip
    def __hash__(self): return hash((self._ip, self.version))
    def __add__(self, n): return type(self)(self._ip + n)
    def __sub__(self, n): return type(self)(self._ip - n)
    def __str__(self): return ".".join([str(self._ip >> s & 255) for s in (24, 16, 8, 0)]) if self.version == 4 else _short6(self._ip) + (f"%{self._scope_id}" if self._scope_id else "")
    def __repr__(self): return f"{type(self).__name__}({str(self)!r})"
    def __format__(self, spec): return format(str(self), spec) if not spec or spec[-1] == "s" else format(self._ip, spec)
    compressed = property(str)
    exploded = property(lambda s: str(s) if s.version == 4 else ":".join([f"{s._ip >> k & 0xFFFF:04x}" for k in range(112, -1, -16)]))
    packed = property(lambda s: s._ip.to_bytes(s.max_prefixlen // 8, "big"))
    @property
    def reverse_pointer(self): return ".".join(reversed(str(self).split("."))) + ".in-addr.arpa" if self.version == 4 else ".".join(reversed(self.exploded.replace(":", ""))) + ".ip6.arpa"
    def _in(self, nets): return any([self in ip_network(n) for n in nets])
    is_loopback = property(lambda s: s._in(["127.0.0.0/8"] if s.version == 4 else ["::1/128"]))
    is_multicast = property(lambda s: s._in(["224.0.0.0/4"] if s.version == 4 else ["ff00::/8"]))
    is_unspecified = property(lambda s: s._ip == 0)
    is_link_local = property(lambda s: s._in(["169.254.0.0/16"] if s.version == 4 else ["fe80::/10"]))
    is_private = property(lambda s: s._in(["0.0.0.0/8", "10.0.0.0/8", "127.0.0.0/8", "169.254.0.0/16", "172.16.0.0/12", "192.0.0.0/29", "192.0.0.170/31", "192.0.2.0/24", "192.168.0.0/16", "198.18.0.0/15", "198.51.100.0/24", "203.0.113.0/24", "240.0.0.0/4", "255.255.255.255/32"] if s.version == 4 else ["::1/128", "::/128", "::ffff:0:0/96", "64:ff9b:1::/48", "100::/64", "2001:db8::/32", "fc00::/7", "fe80::/10"]))
    is_global = property(lambda s: not s.is_private and not s._in(["100.64.0.0/10"] if s.version == 4 else []))
    is_reserved = property(lambda s: s._in(["240.0.0.0/4"] if s.version == 4 else ["::/8", "100::/8", "200::/7", "400::/6", "800::/5", "1000::/4", "4000::/3", "6000::/3", "8000::/3", "a000::/3", "c000::/3", "e000::/4", "f000::/5", "f800::/6", "fe00::/9"]))
    is_site_local = property(lambda s: s.version == 6 and s._in(["fec0::/10"]))
    @property
    def ipv4_mapped(self): return IPv4Address(self._ip & 0xFFFFFFFF) if self._ip >> 32 == 0xFFFF else None
class IPv4Address(_Address): version, max_prefixlen, __slots__ = 4, 32, ()
class IPv6Address(_Address): version, max_prefixlen, __slots__ = 6, 128, ()
@_f.total_ordering
class _Network:
    def __init__(self, a, strict=True):
        A = self._A
        if isinstance(a, tuple): addr, p = (a[0], a[1]) if len(a) > 1 else (a[0], A.max_prefixlen)
        elif isinstance(a, str) and "/" in a: addr, p = a.split("/", 1)
        else: addr, p = a, A.max_prefixlen
        ip, self.version, self.max_prefixlen = A(addr), A.version, A.max_prefixlen
        p = str(p)
        if p.isdigit(): n = int(p)
        else:
            try:
                m = _v4(p)
                b = f"{m:032b}"
                n = b.count("1") if b.rstrip("0").count("0") == 0 else 32 - f"{m:b}".count("1") if "01" not in b[::-1].rstrip("0")[::-1] or m & (m + 1) == 0 else -1
            except AddressValueError: n = -1
        if not 0 <= n <= A.max_prefixlen: raise NetmaskValueError(f"{p!r} is not a valid netmask")
        self.prefixlen, self._mask = n, (1 << A.max_prefixlen) - (1 << A.max_prefixlen - n)
        if ip._ip & self._mask != ip._ip and strict: raise ValueError(f"{a if isinstance(a, str) else f'{ip}/{n}'} has host bits set")
        self.network_address = A(ip._ip & self._mask)
    netmask = property(lambda s: s._A(s._mask))
    hostmask = property(lambda s: s._A(s._mask ^ (1 << s.max_prefixlen) - 1))
    broadcast_address = property(lambda s: s._A(s.network_address._ip | s.hostmask._ip))
    num_addresses = property(lambda s: 1 << s.max_prefixlen - s.prefixlen)
    with_prefixlen, compressed = property(str), property(str)
    with_netmask = property(lambda s: f"{s.network_address}/{s.netmask}")
    exploded = property(lambda s: f"{s.network_address.exploded}/{s.prefixlen}")
    is_private, is_global, is_loopback, is_multicast, is_link_local = [property(lambda s, n=n: getattr(s.network_address, n) and getattr(s.broadcast_address, n)) for n in ("is_private", "is_global", "is_loopback", "is_multicast", "is_link_local")]
    def __iter__(self): return (self._A(i) for i in range(self.network_address._ip, self.broadcast_address._ip + 1))
    def hosts(self):
        a, b = self.network_address._ip, self.broadcast_address._ip
        if self.prefixlen < self.max_prefixlen - 1: a, b = a + 1, b - (self.version == 4)
        return (self._A(i) for i in range(a, b + 1))
    def __getitem__(self, i):
        n = self.network_address._ip + i if i >= 0 else self.broadcast_address._ip + i + 1
        if not self.network_address._ip <= n <= self.broadcast_address._ip: raise IndexError("address out of range")
        return self._A(n)
    def __contains__(self, a):
        a = a.ip if hasattr(a, "network") else a
        return isinstance(a, _Address) and a.version == self.version and a._ip & self._mask == self.network_address._ip
    def overlaps(self, o): return o.network_address in self or self.network_address in o
    def subnet_of(self, o):
        if self.version != o.version: raise TypeError(f"{self} and {o} are not of the same version")
        return o.prefixlen <= self.prefixlen and self.network_address in o
    def supernet_of(self, o): return o.subnet_of(self)
    def subnets(self, prefixlen_diff=1, new_prefix=None):
        n = self.prefixlen + prefixlen_diff if new_prefix is None else new_prefix
        if n > self.max_prefixlen: raise ValueError(f"prefix length diff {n - self.prefixlen} is invalid for netblock {self}")
        return (type(self)((i, n)) for i in range(self.network_address._ip, self.broadcast_address._ip + 1, 1 << self.max_prefixlen - n))
    def supernet(self, prefixlen_diff=1, new_prefix=None):
        n = self.prefixlen - prefixlen_diff if new_prefix is None else new_prefix
        if n < 0: raise ValueError(f"current prefixlen is {self.prefixlen}, cannot have a prefixlen_diff of {prefixlen_diff}")
        return type(self)((self.network_address._ip, n), strict=False)
    def address_exclude(self, o):
        if not o.subnet_of(self): raise ValueError(f"{o} not contained in {self}")
        cur = self
        while cur != o:
            a, b = cur.subnets()
            cur, other = (a, b) if o.subnet_of(a) else (b, a)
            yield other
    def __eq__(self, o): return isinstance(o, _Network) and (self.version, self.network_address, self.prefixlen) == (o.version, o.network_address, o.prefixlen)
    def __lt__(self, o): return (self.network_address, self.prefixlen) < (o.network_address, o.prefixlen)
    def __hash__(self): return hash((self.network_address._ip, self.prefixlen))
    def __str__(self): return f"{self.network_address}/{self.prefixlen}"
    def __repr__(self): return f"{type(self).__name__}({str(self)!r})"
class IPv4Network(_Network): _A = IPv4Address
class IPv6Network(_Network): _A = IPv6Address
class _Interface:
    def __init__(self, a):
        s = str(a)
        self._N.__init__
        self.network = self._N(s, strict=False)
        super().__init__(s.split("/")[0])
    ip = property(lambda s: s._B(s._ip))
    netmask = property(lambda s: s.network.netmask)
    with_prefixlen = property(lambda s: f"{s.ip}/{s.network.prefixlen}")
    def __str__(self): return f"{self.ip}/{self.network.prefixlen}"
    def __hash__(self): return hash((self._ip, self.network))
    def __eq__(self, o): return isinstance(o, _Interface) and self._ip == o._ip and self.network == o.network
class IPv4Interface(_Interface, IPv4Address): _N, _B = IPv4Network, IPv4Address
class IPv6Interface(_Interface, IPv6Address): _N, _B = IPv6Network, IPv6Address
def _any(a, c4, c6, what):
    for c in (c4, c6):
        try: return c(a) if what != "network" else None
        except (AddressValueError, NetmaskValueError): pass
    raise ValueError(f"{a!r} does not appear to be an IPv4 or IPv6 {what}")
def ip_address(a): return _any(a, IPv4Address, IPv6Address, "address")
def ip_interface(a): return _any(a, IPv4Interface, IPv6Interface, "interface")
def ip_network(a, strict=True):
    for c in (IPv4Network, IPv6Network):
        try: return c(a, strict)
)VX", R"VX(        except (AddressValueError, NetmaskValueError): pass
    raise ValueError(f"{a!r} does not appear to be an IPv4 or IPv6 network")
def collapse_addresses(nets):
    out = sorted({n if isinstance(n, _Network) else ip_network(n) for n in nets})
    changed = True
    while changed:
        changed, new = False, []
        for n in out:
            if new and n.subnet_of(new[-1]): changed = True
            elif new and new[-1].prefixlen == n.prefixlen and n.prefixlen and new[-1].supernet() == n.supernet(): new[-1], changed = n.supernet(), True
            else: new.append(n)
        out = new
    return iter(out)
def summarize_address_range(first, last):
    a, b, m = first._ip, last._ip, first.max_prefixlen
    while a <= b:
        k = min((a & -a).bit_length() - 1 if a else m, (b - a + 1).bit_length() - 1)
        yield (IPv4Network if first.version == 4 else IPv6Network)((a, m - k))
        a += 1 << k
)VX", nullptr};
const char* const M65[] = {R"VX(_END = object()

def count(start=0, step=1):
    n = start
    while True:
        yield n
        n += step

def cycle(iterable):
    saved = []
    for x in iterable:
        saved.append(x)
        yield x
    while saved:
        for x in saved:
            yield x

def repeat(value, times=None):
    if times is None:
        while True:
            yield value
    for _ in range(times):
        yield value

def _chain(iterables):
    for it in iterables:
        for x in it:
            yield x
def chain(*iterables):
    return _chain(iterables)
chain.from_iterable = _chain

def islice(iterable, *args):
    if not 1 <= len(args) <= 3:
        raise TypeError("islice expected 2 to 4 arguments")
    start, stop, step = (0, args[0], 1) if len(args) == 1 else (args + (None,))[:3]
    start = 0 if start is None else start
    step = 1 if step is None else step
    if start < 0 or (stop is not None and stop < 0) or step < 1:
        raise ValueError("Indices for islice() must be None or an integer: 0 <= x <= sys.maxsize.")
    return _islice(iter(iterable), start, stop, step)
def _islice(it, start, stop, step):
    i = 0
    want = start
    while stop is None or i < stop:
        x = next(it, _END)
        if x is _END:
            return
        if i == want:
            yield x
            want += step
        i += 1

def takewhile(predicate, iterable):
    for x in iterable:
        if not predicate(x):
            return
        yield x

def dropwhile(predicate, iterable):
    it = iter(iterable)
    for x in it:
        if not predicate(x):
            yield x
            break
    for x in it:
        yield x

def filterfalse(predicate, iterable):
    for x in iterable:
        if not (x if predicate is None else predicate(x)):
            yield x

def starmap(function, iterable):
    for args in iterable:
        yield function(*args)

def accumulate(iterable, func=None, *, initial=None):
    it = iter(iterable)
    total = initial
    if initial is None:
        total = next(it, _END)
        if total is _END:
            return
    yield total
    for x in it:
        total = total + x if func is None else func(total, x)
        yield total

def compress(data, selectors):
    for x, keep in zip(data, selectors):
        if keep:
            yield x

def pairwise(iterable):
    it = iter(iterable)
    a = next(it, _END)
    if a is _END:
        return
    for b in it:
        yield a, b
        a = b

def batched(iterable, n, *, strict=False):
    if n < 1:
        raise ValueError("n must be at least one")
    batch = []
    for x in iterable:
        batch.append(x)
        if len(batch) == n:
            yield tuple(batch)
            batch = []
    if batch:
        if strict:
            raise ValueError("batched(): incomplete batch")
        yield tuple(batch)

def zip_longest(*iterables, fillvalue=None):
    its = [iter(x) for x in iterables]
    active = len(its)
    while active:
        row = []
        for i, it in enumerate(its):
            x = fillvalue if it is None else next(it, _END)
            if x is _END:
                its[i] = None
                active -= 1
                if not active:
                    return
                x = fillvalue
            row.append(x)
        yield tuple(row)

def product(*iterables, repeat=1):
    pools = [tuple(p) for p in iterables] * repeat
    n = len(pools)
    if not all(pools):
        return
    idx = [0] * n
    row = [p[0] for p in pools]
    while True:
        yield tuple(row)
        i = n - 1
        while i >= 0:
            idx[i] += 1
            if idx[i] < len(pools[i]):
                row[i] = pools[i][idx[i]]
                break
            idx[i] = 0
            row[i] = pools[i][0]
            i -= 1
        if i < 0:
            return

def permutations(iterable, r=None):
    pool = tuple(iterable)
    n = len(pool)
    r = n if r is None else r
    if r > n:
        return
    used = [False] * n
    pick = []
    i = 0
    if r == 0:
        yield ()
        return
    while True:                     # depth-first over positions, in lexicographic order
        while i < n and used[i]:
            i += 1
        if i < n:
            used[i] = True
            pick.append(i)
            if len(pick) < r:
                i = 0
                continue
            yield tuple([pool[k] for k in pick])
        elif not pick:
            return
        i = pick.pop()
        used[i] = False
        i += 1

def _choose(pool, r, repeat):
    n = len(pool)
    if r == 0:
        yield ()
        return
    if n == 0 or (r > n and not repeat):
        return
    idx = [0] * r if repeat else list(range(r))
    while True:
        yield tuple([pool[i] for i in idx])
        k = r - 1
        while k >= 0 and idx[k] == (n - 1 if repeat else n - r + k):
            k -= 1
        if k < 0:
            return
        v = idx[k] + 1
        for j in range(k, r):
            idx[j] = v if repeat else v + j - k

def combinations(iterable, r):
    if r < 0:
        raise ValueError("r must be non-negative")
    return _choose(tuple(iterable), r, False)

def combinations_with_replacement(iterable, r):
    if r < 0:
        raise ValueError("r must be non-negative")
    return _choose(tuple(iterable), r, True)

class groupby:
    def __init__(self, iterable, key=None):
        self._it = iter(iterable)
        self._key = key
        self._cur = _END            # the item read ahead
        self._curkey = None
        self._group = 0             # number of the group that is being read
    def __iter__(self):
        return self
    def _advance(self):
        self._cur = next(self._it, _END)
        if self._cur is not _END:
            self._curkey = self._cur if self._key is None else self._key(self._cur)
    def __next__(self):
        if self._group == 0:
            self._advance()
        else:
            k = self._tgt
            while self._cur is not _END and self._curkey == k:
                self._advance()
        if self._cur is _END:
            self._group += 1
            self._tgt = _END
            raise StopIteration
        self._group += 1
        self._tgt = self._curkey
        return self._tgt, self._items(self._tgt, self._group)
    def _items(self, key, group):
        while self._group == group and self._cur is not _END and self._curkey == key:
            x = self._cur
            self._advance()
            yield x

def tee(iterable, n=2):
    it = iter(iterable)
    queues = [[] for _ in range(n)]
    def reader(mine):
        i = 0
        while True:
            if i == len(mine):
                mine.clear()
                i = 0
                x = next(it, _END)
                if x is _END:
                    return
                for q in queues:
                    q.append(x)
            x = mine[i]
            i += 1
            yield x
    return tuple([reader(q) for q in queues])
)VX", nullptr};
const char* const M66[] = {R"VX(from _json import JSONDecoder, JSONDecodeError, JSONEncoder
)VX", nullptr};
const char* const M67[] = {R"VX(from _json import JSONDecoder, JSONDecodeError, JSONEncoder
def py_encode_basestring(s):
    import json
    return json.dumps(s, ensure_ascii=False)
def py_encode_basestring_ascii(s):
    import json
    return json.dumps(s)
encode_basestring, encode_basestring_ascii = py_encode_basestring, py_encode_basestring_ascii
)VX", nullptr};
const char* const M68[] = {R"VX(kwlist = ["False", "None", "True", "and", "as", "assert", "async", "await", "break", "class", "continue", "def", "del", "elif", "else", "except", "finally", "for", "from", "global", "if", "import", "in", "is", "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try", "while", "with", "yield"]
softkwlist = ["_", "case", "match", "type"]
def iskeyword(s): return s in kwlist
def issoftkeyword(s): return s in softkwlist
)VX", nullptr};
const char* const M69[] = {R"VX(# profile: standard
import logging, logging.handlers, importlib
def _name(path):
    if not isinstance(path, str): return path
    parts = path.split(".")
    for k in range(len(parts), 0, -1):
        try: o = importlib.import_module(".".join(parts[:k]))
        except ImportError: continue
        for p in parts[k:]: o = getattr(o, p)
        return o
    raise ValueError(f"Cannot resolve {path!r}")
def dictConfig(config):
    if config.get("version") != 1: raise ValueError("Unsupported version: %s" % config.get("version"))
    root = logging.getLogger()
    def value(x):
        if isinstance(x, str) and x.startswith("ext://"): return _name(x[6:])
        if isinstance(x, str) and x.startswith("cfg://"):
            d = config
            for p in x[6:].split("."): d = d[p]
            return d
        return x
    def custom(d):
        d = {k: value(v) for k, v in d.items()}
        f = _name(d.pop("()"))
        attrs = d.pop(".", None)
        r = f(**d)
        for k, v in (attrs or {}).items(): setattr(r, k, value(v))
        return r
    formatters, filters, handlers = {}, {}, {}
    for n, d in config.get("formatters", {}).items(): formatters[n] = custom(d) if "()" in d else _name(d.get("class", logging.Formatter))(d.get("format"), d.get("datefmt"), d.get("style", "%"), d.get("validate", True), defaults=d.get("defaults"))
    for n, d in config.get("filters", {}).items(): filters[n] = custom(d) if "()" in d else logging.Filter(d.get("name", ""))
    if not config.get("incremental"):
        for h in list(logging._all): 
            if h in root.handlers: root.removeHandler(h)
    for n, d in config.get("handlers", {}).items():
        d = {k: value(v) for k, v in d.items()}
        fmt, level, flt = d.pop("formatter", None), d.pop("level", None), d.pop("filters", ())
        if "()" in d: h = custom(d)
        else:
            c = _name(d.pop("class"))
            if "target" in d: d["target"] = handlers[d["target"]]
            attrs = d.pop(".", None)
            h = c(**d)
            for k, v in (attrs or {}).items(): setattr(h, k, value(v))
        if fmt: h.setFormatter(formatters[fmt])
        if level is not None: h.setLevel(level)
        for f in flt: h.addFilter(filters[f] if isinstance(f, str) else f)
        h.name = n
        handlers[n] = h
    named = dict(config.get("loggers", {}))
    if config.get("disable_existing_loggers", True):
        for n, l in logging.Logger.manager.loggerDict.items():
            if isinstance(l, logging.Logger) and not any([n == x or n.startswith(x + ".") for x in named]): l.disabled = True
    for n, d in list(named.items()) + ([("", config["root"])] if "root" in config else []):
        l = logging.getLogger(n)
        l.disabled = False
        if "level" in d: l.setLevel(d["level"])
        if n and "propagate" in d: l.propagate = d["propagate"]
        if not config.get("incremental"):
            for h in l.handlers[:]: l.removeHandler(h)
            for h in d.get("handlers", ()): l.addHandler(handlers[h])
            for f in d.get("filters", ()): l.addFilter(filters[f])
def fileConfig(fname, defaults=None, disable_existing_loggers=True, encoding=None):
    import configparser
    cp = fname if isinstance(fname, configparser.RawConfigParser) else configparser.ConfigParser(defaults)
    if cp is not fname: cp.read(fname, encoding=encoding)
    keys = lambda s: [x.strip() for x in cp[s]["keys"].split(",") if x.strip()]
    formatters, handlers = {}, {}
    for f in keys("formatters") if cp.has_section("formatters") else ():
        s = cp["formatter_" + f]
        formatters[f] = logging.Formatter(s.get("format", raw=True), s.get("datefmt", raw=True, fallback=None), s.get("style", "%"))
    for h in keys("handlers"):
        s = cp["handler_" + h]
        c = s["class"]
        args = eval(s.get("args", "()"), {**vars(logging), "handlers": logging.handlers, "sys": importlib.import_module("sys")})
        o = handlers[h] = (getattr(logging.handlers, c[9:]) if c.startswith("handlers.") else getattr(logging, c, None) or _name(c))(*args)
        if "level" in s: o.setLevel(s["level"])
        if s.get("formatter"): o.setFormatter(formatters[s["formatter"]])
    for l in keys("loggers"):
        s = cp["logger_" + l]
        o = logging.getLogger("" if l == "root" else s.get("qualname", l))
        if "level" in s: o.setLevel(s["level"])
        if l != "root": o.propagate = s.getint("propagate", 1) == 1
        for h in o.handlers[:]: o.removeHandler(h)
        for h in s.get("handlers", "").split(","):
            if h.strip(): o.addHandler(handlers[h.strip()])
)VX", nullptr};
const char* const M70[] = {R"VX(# profile: standard
import logging, os, time, re
DEFAULT_TCP_LOGGING_PORT, SYSLOG_UDP_PORT = 9020, 514
class BaseRotatingHandler(logging.FileHandler):
    namer = rotator = None
    def emit(self, record):
        try:
            if self.shouldRollover(record): self.doRollover()
            logging.FileHandler.emit(self, record)
        except Exception: self.handleError(record)
    def rotation_filename(self, name): return self.namer(name) if callable(self.namer) else name
    def rotate(self, source, dest):
        if callable(self.rotator): self.rotator(source, dest)
        elif os.path.exists(source): os.replace(source, dest)
class RotatingFileHandler(BaseRotatingHandler):
    def __init__(self, filename, mode="a", maxBytes=0, backupCount=0, encoding=None, delay=False, errors=None):
        super().__init__(filename, "a" if maxBytes > 0 else mode, encoding, delay, errors)
        self.maxBytes, self.backupCount = maxBytes, backupCount
    def doRollover(self):
        if self.stream:
            self.stream.close()
            self.stream = None
        if self.backupCount > 0:
            for i in range(self.backupCount - 1, 0, -1):
                a, b = self.rotation_filename(f"{self.baseFilename}.{i}"), self.rotation_filename(f"{self.baseFilename}.{i + 1}")
                if os.path.exists(a): os.replace(a, b)
            self.rotate(self.baseFilename, self.rotation_filename(self.baseFilename + ".1"))
        self.mode = "w" if self.backupCount == 0 else "a"
        if not self.delay: self.stream = self._open()
    def shouldRollover(self, record):
        if self.maxBytes <= 0: return False
        if self.stream is None: self.stream = self._open()
        self.stream.flush()
        size = os.path.getsize(self.baseFilename)
        return size > 0 and size + len((self.format(record) + self.terminator).encode("utf-8")) >= self.maxBytes
class TimedRotatingFileHandler(BaseRotatingHandler):
    def __init__(self, filename, when="h", interval=1, backupCount=0, encoding=None, delay=False, utc=False, atTime=None, errors=None):
        super().__init__(filename, "a", encoding, delay, errors)
        self.when, self.backupCount, self.utc, self.atTime = when.upper(), backupCount, utc, atTime
        kinds = {"S": (1, "%Y-%m-%d_%H-%M-%S"), "M": (60, "%Y-%m-%d_%H-%M"), "H": (3600, "%Y-%m-%d_%H"), "D": (86400, "%Y-%m-%d"), "MIDNIGHT": (86400, "%Y-%m-%d"), "W": (604800, "%Y-%m-%d")}
        k = "W" if self.when.startswith("W") else self.when
        if k not in kinds: raise ValueError(f"Invalid rollover interval specified: {self.when}")
        self.interval, self.suffix = kinds[k][0] * interval, kinds[k][1]
        self.rolloverAt = self.computeRollover(int(os.path.getmtime(self.baseFilename) if os.path.exists(self.baseFilename) else time.time()))
    def computeRollover(self, now):
        if self.when != "MIDNIGHT" and not self.when.startswith("W"): return now + self.interval
        t = time.gmtime(now) if self.utc else time.localtime(now)
        at = self.atTime.hour * 3600 + self.atTime.minute * 60 + self.atTime.second if self.atTime else 0
        left = at - (t[3] * 3600 + t[4] * 60 + t[5])
        if left <= 0: left += 86400
        r = now + left
        if self.when.startswith("W"): r += (int(self.when[1]) - (t[6] + (left + t[3] * 3600 + t[4] * 60 + t[5]) // 86400) % 7) % 7 * 86400
        return r
    def shouldRollover(self, record): return time.time() >= self.rolloverAt
    def getFilesToDelete(self):
        d, base = os.path.split(self.baseFilename)
        out = sorted([os.path.join(d, f) for f in os.listdir(d) if f.startswith(base + ".") and re.match(r"\d{4}-\d\d-\d\d(_\d\d(-\d\d){0,2})?$", f[len(base) + 1:])])
        return out[:max(0, len(out) - self.backupCount)]
    def doRollover(self):
        t = self.rolloverAt - self.interval
        dest = self.rotation_filename(self.baseFilename + "." + time.strftime(self.suffix, time.gmtime(t) if self.utc else time.localtime(t)))
        if self.stream:
            self.stream.close()
            self.stream = None
        if os.path.exists(dest): os.remove(dest)
        self.rotate(self.baseFilename, dest)
        if self.backupCount > 0:
            for f in self.getFilesToDelete(): os.remove(f)
        if not self.delay: self.stream = self._open()
        now = int(time.time())
        while self.rolloverAt <= now: self.rolloverAt = self.computeRollover(max(self.rolloverAt, now - self.interval))
class WatchedFileHandler(logging.FileHandler): pass
class BufferingHandler(logging.Handler):
    def __init__(self, capacity):
        super().__init__()
        self.capacity, self.buffer = capacity, []
    def shouldFlush(self, record): return len(self.buffer) >= self.capacity
    def emit(self, record):
        self.buffer.append(record)
        if self.shouldFlush(record): self.flush()
    def flush(self): self.buffer.clear()
    def close(self):
        try: self.flush()
        finally: super().close()
class MemoryHandler(BufferingHandler):
    def __init__(self, capacity, flushLevel=logging.ERROR, target=None, flushOnClose=True):
        super().__init__(capacity)
        self.flushLevel, self.target, self.flushOnClose = flushLevel, target, flushOnClose
    def shouldFlush(self, record): return len(self.buffer) >= self.capacity or record.levelno >= self.flushLevel
    def setTarget(self, t): self.target = t
    def flush(self):
        if self.target:
            for r in self.buffer: self.target.handle(r)
            self.buffer.clear()
class QueueHandler(logging.Handler):
    listener = None
    def __init__(self, queue):
        super().__init__()
        self.queue = queue
    def enqueue(self, record): self.queue.put_nowait(record)
    def prepare(self, record):
        record.message = record.msg = self.format(record)
        record.args = record.exc_info = record.exc_text = record.stack_info = None
        return record
    def emit(self, record):
        try: self.enqueue(self.prepare(record))
        except Exception: self.handleError(record)
class QueueListener:
    def __init__(self, queue, *handlers, respect_handler_level=False): self.queue, self.handlers, self.respect_handler_level, self._thread = queue, handlers, respect_handler_level, None
    def handle(self, record):
        for h in self.handlers:
            if not self.respect_handler_level or record.levelno >= h.level: h.handle(record)
    def _run(self):
        while (r := self.queue.get()) is not None: self.handle(r)
    def start(self):
        import threading
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()
    def stop(self):
        self.queue.put_nowait(None)
        self._thread.join()
        self._thread = None
)VX", nullptr};
const char* const M71[] = {R"VX(import sys, time, io, traceback as _tb
CRITICAL = FATAL = 50
ERROR, WARNING, INFO, DEBUG, NOTSET = 40, 30, 20, 10, 0
WARN = WARNING
_names = {50: "CRITICAL", 40: "ERROR", 30: "WARNING", 20: "INFO", 10: "DEBUG", 0: "NOTSET"}
_levels = {**{v: k for k, v in _names.items()}, "WARN": 30, "FATAL": 50}
raiseExceptions = True
logThreads = logMultiprocessing = logProcesses = logAsyncioTasks = True
_start = time.time()
def getLevelName(level): return _names[level] if level in _names else _levels[level] if level in _levels else f"Level {level}"
def getLevelNamesMapping(): return dict(_levels)
def addLevelName(level, name): _names[level], _levels[name] = name, level
def _checkLevel(level):
    if isinstance(level, int): return level
    if not isinstance(level, str): raise TypeError(f"Level not an integer or a valid string: {level!r}")
    if level not in _levels: raise ValueError(f"Unknown level: {level!r}")
    return _levels[level]
def _thread():
    t = sys.modules.get("threading")
    if t is None: return 1, "MainThread"
    c = t.current_thread()
    return c.ident, c.name
class LogRecord:
    def __init__(self, name, level, pathname, lineno, msg, args, exc_info, func=None, sinfo=None, **kw):
        if args and len(args) == 1 and isinstance(args[0], dict) and args[0]: args = args[0]
        self.name, self.msg, self.args, self.levelno, self.levelname, self.pathname = name, msg, args, level, getLevelName(level), pathname
        self.filename = pathname.replace("\\", "/").split("/")[-1]
        self.module = self.filename.rpartition(".")[0] or self.filename
        self.exc_info, self.exc_text, self.stack_info, self.lineno, self.funcName = exc_info, None, sinfo, lineno, func
        self.created = time.time()
        self.msecs = int((self.created - int(self.created)) * 1000) + 0.0
        self.relativeCreated = (self.created - _start) * 1000
        self.thread, self.threadName = _thread()
        self.processName, self.process, self.taskName = "MainProcess", None, None
    def getMessage(self): return str(self.msg) % self.args if self.args else str(self.msg)
    def __repr__(self): return f'<LogRecord: {self.name}, {self.levelno}, {self.pathname}, {self.lineno}, "{self.msg}">'
_factory = LogRecord
def setLogRecordFactory(f):
    global _factory
    _factory = f
def getLogRecordFactory(): return _factory
def makeLogRecord(d):
    r = _factory(None, None, "", 0, "", (), None, None)
    r.__dict__.update(d)
    return r
class PercentStyle:
    default_format, asctime_search = "%(message)s", "%(asctime)"
    def __init__(self, fmt, *, defaults=None): self._fmt, self._defaults = fmt or self.default_format, defaults
    def usesTime(self): return self.asctime_search in self._fmt
    def _values(self, record): return {**(self._defaults or {}), **record.__dict__}
    def format(self, record):
        try: return self._fmt % self._values(record)
        except KeyError as e: raise ValueError(f"Formatting field not found in record: {e}") from None
    def validate(self): pass
class StrFormatStyle(PercentStyle):
    default_format, asctime_search = "{message}", "{asctime"
    def format(self, record): return self._fmt.format(**self._values(record))
class StringTemplateStyle(PercentStyle):
    default_format, asctime_search = "${message}", "asctime"
    def format(self, record):
        from string import Template
        return Template(self._fmt).substitute(self._values(record))
BASIC_FORMAT = "%(levelname)s:%(name)s:%(message)s"
_STYLES = {"%": (PercentStyle, BASIC_FORMAT), "{": (StrFormatStyle, "{levelname}:{name}:{message}"), "$": (StringTemplateStyle, "${levelname}:${name}:${message}")}
class Formatter:
    converter, default_time_format, default_msec_format = time.localtime, "%Y-%m-%d %H:%M:%S", "%s,%03d"
    def __init__(self, fmt=None, datefmt=None, style="%", validate=True, *, defaults=None):
        if style not in _STYLES: raise ValueError("Style must be one of: %s" % ",".join(_STYLES))
        self._style = _STYLES[style][0](fmt, defaults=defaults)
        self._fmt, self.datefmt = self._style._fmt, datefmt
    def usesTime(self): return self._style.usesTime()
    def formatTime(self, record, datefmt=None):
        t = type(self).__dict__.get("converter", Formatter.__dict__["converter"])(record.created) if "converter" not in self.__dict__ else self.converter(record.created)
        if datefmt: return time.strftime(datefmt, t)
        s = time.strftime(self.default_time_format, t)
        return self.default_msec_format % (s, record.msecs) if self.default_msec_format else s
    def formatException(self, ei): return "".join(_tb.format_exception(ei[0], ei[1], ei[2])).rstrip("\n")
    def formatStack(self, s): return s
    def formatMessage(self, record): return self._style.format(record)
    def format(self, record):
        record.message = record.getMessage()
        if self.usesTime(): record.asctime = self.formatTime(record, self.datefmt)
        s = self.formatMessage(record)
        if record.exc_info and not record.exc_text: record.exc_text = self.formatException(record.exc_info)
        for extra in (record.exc_text, record.stack_info and self.formatStack(record.stack_info)):
            if extra: s += ("" if s.endswith("\n") else "\n") + extra
        return s
_defaultFormatter = Formatter()
class BufferingFormatter:
    def __init__(self, linefmt=None): self.linefmt = linefmt or _defaultFormatter
    def formatHeader(self, records): return ""
    def formatFooter(self, records): return ""
    def format(self, records): return self.formatHeader(records) + "".join(map(self.linefmt.format, records)) + self.formatFooter(records) if records else ""
class Filter:
    def __init__(self, name=""): self.name = name
    def filter(self, record): return not self.name or record.name == self.name or record.name.startswith(self.name + ".")
class Filterer:
    def __init__(self): self.filters = []
    def addFilter(self, f):
        if f not in self.filters: self.filters.append(f)
    def removeFilter(self, f):
        if f in self.filters: self.filters.remove(f)
    def filter(self, record):
        for f in self.filters:
            r = f.filter(record) if hasattr(f, "filter") else f(record)
            if not r: return False
            if isinstance(r, LogRecord): record = r
        return record
_handlers, _all = {}, []
def getHandlerByName(name): return _handlers.get(name)
def getHandlerNames(): return frozenset(_handlers)
class Handler(Filterer):
    def __init__(self, level=NOTSET):
        super().__init__()
        self._name, self.level, self.formatter, self._closed, self.lock = None, _checkLevel(level), None, False, None
        _all.append(self)
    @property
    def name(self): return self._name
    @name.setter
    def name(self, n):
        _handlers.pop(self._name, None)
        self._name = n
        if n: _handlers[n] = self
    get_name = lambda self: self._name
    def set_name(self, n): self.name = n
    def createLock(self): pass
    def acquire(self): pass
    def release(self): pass
    def setLevel(self, level): self.level = _checkLevel(level)
    def setFormatter(self, f): self.formatter = f
    def format(self, record): return (self.formatter or _defaultFormatter).format(record)
    def emit(self, record): raise NotImplementedError("emit must be implemented by Handler subclasses")
    def handle(self, record):
        r = self.filter(record)
        if isinstance(r, LogRecord): record = r
        if r: self.emit(record)
        return r
    def flush(self): pass
    def close(self):
        self._closed = True
        _handlers.pop(self._name, None)
        if self in _all: _all.remove(self)
    def handleError(self, record):
        if not raiseExceptions: return
        print("--- Logging error ---", file=sys.stderr)
        _tb.print_exc()
        print(f"Message: {record.msg!r}\nArguments: {record.args}", file=sys.stderr)
    def __repr__(self): return f"<{type(self).__name__} ({getLevelName(self.level)})>"
class StreamHandler(Handler):
    terminator = "\n"
    def __init__(self, stream=None):
        super().__init__()
        self.stream = sys.stderr if stream is None else stream
    def flush(self):
        if self.stream and hasattr(self.stream, "flush"): self.stream.flush()
    def emit(self, record):
        try:
            self.stream.write(self.format(record) + self.terminator)
            self.flush()
        except RecursionError: raise
        except Exception: self.handleError(record)
    def setStream(self, stream):
        if stream is self.stream: return None
        old = self.stream
        self.flush()
        self.stream = stream
        return old
    def __repr__(self): return f"<{type(self).__name__} {getattr(self.stream, 'name', '') or ''}{' ' if getattr(self.stream, 'name', '') else ''}({getLevelName(self.level)})>"
class FileHandler(StreamHandler):
    def __init__(self, filename, mode="a", encoding=None, delay=False, errors=None):
        import os
        self.baseFilename, self.mode, self.encoding, self.delay, self.errors = os.path.abspath(os.fspath(filename)), mode, encoding, delay, errors
        Handler.__init__(self)
        self.stream = None if delay else self._open()
    def _open(self): return open(self.baseFilename, self.mode, encoding=self.encoding, errors=self.errors)
    def emit(self, record):
        if self.stream is None:
            if self._closed: return
            self.stream = self._open()
        StreamHandler.emit(self, record)
    def close(self):
        if self.stream:
            s, self.stream = self.stream, None
            s.close()
        Handler.close(self)
    def __repr__(self): return f"<{type(self).__name__} {self.baseFilename} ({getLevelName(self.level)})>"
class NullHandler(Handler):
    def handle(self, record): pass
    def emit(self, record): pass
class _Stderr(StreamHandler):
    def __init__(self, level=NOTSET): Handler.__init__(self, level)
    @property
    def stream(self): return sys.stderr
lastResort = _Stderr(WARNING)
class PlaceHolder: pass
class Manager:
    def __init__(self, root): self.root, self.disable, self.loggerDict, self.loggerClass, self.emittedNoHandlerWarning = root, 0, {}, None, False
    def getLogger(self, name):
        if not isinstance(name, str): raise TypeError("A logger name must be a string")
        l = self.loggerDict.get(name)
        if isinstance(l, Logger): return l
        new = self.loggerDict[name] = (self.loggerClass or _loggerClass)(name)
        new.manager = self
        new.parent = self.root
        p = name
        while "." in p:
            p = p.rpartition(".")[0]
            if isinstance(self.loggerDict.get(p), Logger):
                new.parent = self.loggerDict[p]
                break
            self.loggerDict.setdefault(p, PlaceHolder())
        for n, c in self.loggerDict.items():
            if n.startswith(name + ".") and isinstance(c, Logger) and (c.parent is new.parent): c.parent = new
        return new
    def setLoggerClass(self, c): self.loggerClass = c
class Logger(Filterer):
    def __init__(self, name, level=NOTSET):
        super().__init__()
        self.name, self.level, self.parent, self.propagate, self.handlers, self.disabled = name, _checkLevel(level), None, True, [], False
    def setLevel(self, level): self.level = _checkLevel(level)
    def debug(self, msg, *args, **kw):
        if self.isEnabledFor(DEBUG): self._log(DEBUG, msg, args, **kw)
    def info(self, msg, *args, **kw):
        if self.isEnabledFor(INFO): self._log(INFO, msg, args, **kw)
    def warning(self, msg, *args, **kw):
        if self.isEnabledFor(WARNING): self._log(WARNING, msg, args, **kw)
    warn = warning
    def error(self, msg, *args, **kw):
        if self.isEnabledFor(ERROR): self._log(ERROR, msg, args, **kw)
    def exception(self, msg, *args, exc_info=True, **kw):
        if self.isEnabledFor(ERROR): self._log(ERROR, msg, args, exc_info=exc_info, **kw)
    def critical(self, msg, *args, **kw):
)VX", R"VX(        if self.isEnabledFor(CRITICAL): self._log(CRITICAL, msg, args, **kw)
    fatal = critical
    def log(self, level, msg, *args, **kw):
        if not isinstance(level, int): raise TypeError("level must be an integer")
        if self.isEnabledFor(level): self._log(level, msg, args, **kw)
    def findCaller(self, stack_info=False, stacklevel=1):
        frames = [f for f in __stack() if f[0] != "<logging>"]
        f = frames[min(stacklevel, len(frames)) - 1] if frames else ("(unknown file)", 0, "(unknown function)")
        return f[0], f[1], f[2], "Stack (most recent call last):\n" + "".join([f'  File "{a[0]}", line {a[1]}, in {a[2]}\n' for a in reversed(frames)]).rstrip("\n") if stack_info else None
    def makeRecord(self, name, level, fn, lno, msg, args, exc_info, func=None, extra=None, sinfo=None):
        r = _factory(name, level, fn, lno, msg, args, exc_info, func, sinfo)
        for k, v in (extra or {}).items():
            if k in ("message", "asctime") or k in r.__dict__: raise KeyError(f"Attempt to overwrite {k!r} in LogRecord")
            r.__dict__[k] = v
        return r
    def _log(self, level, msg, args, exc_info=None, extra=None, stack_info=False, stacklevel=1):
        fn, lno, func, sinfo = self.findCaller(stack_info, stacklevel)
        if exc_info:
            if isinstance(exc_info, BaseException): exc_info = (type(exc_info), exc_info, exc_info.__traceback__)
            elif not isinstance(exc_info, tuple): exc_info = sys.exc_info()
        self.handle(self.makeRecord(self.name, level, fn, lno, msg, args, exc_info or None, func, extra, sinfo))
    def handle(self, record):
        if self.disabled: return
        r = self.filter(record)
        if r: self.callHandlers(r if isinstance(r, LogRecord) else record)
    def addHandler(self, h):
        if h not in self.handlers: self.handlers.append(h)
    def removeHandler(self, h):
        if h in self.handlers: self.handlers.remove(h)
    def hasHandlers(self):
        l = self
        while l:
            if l.handlers: return True
            if not l.propagate: return False
            l = l.parent
        return False
    def callHandlers(self, record):
        l, found = self, 0
        while l:
            for h in l.handlers:
                found += 1
                if record.levelno >= h.level: h.handle(record)
            l = l.parent if l.propagate else None
        if not found and lastResort and record.levelno >= lastResort.level: lastResort.handle(record)
    def getEffectiveLevel(self):
        l = self
        while l:
            if l.level: return l.level
            l = l.parent
        return NOTSET
    def isEnabledFor(self, level): return not self.disabled and self.manager.disable < level and level >= self.getEffectiveLevel()
    def getChild(self, suffix): return self.manager.getLogger(suffix if self.root is self else self.name + "." + suffix)
    def getChildren(self): return {l for l in self.manager.loggerDict.values() if isinstance(l, Logger) and l.parent is self}
    def __repr__(self): return f"<{type(self).__name__} {self.name} ({getLevelName(self.getEffectiveLevel())})>"
class RootLogger(Logger):
    def __init__(self, level): Logger.__init__(self, "root", level)
_loggerClass = Logger
root = RootLogger(WARNING)
Logger.root = root
Logger.manager = Manager(root)
class LoggerAdapter:
    def __init__(self, logger, extra=None, merge_extra=False): self.logger, self.extra, self.merge_extra = logger, extra, merge_extra
    def process(self, msg, kw):
        kw["extra"] = {**(self.extra or {}), **kw["extra"]} if self.merge_extra and "extra" in kw else self.extra
        return msg, kw
    def log(self, level, msg, *args, **kw):
        if self.isEnabledFor(level):
            msg, kw = self.process(msg, kw)
            self.logger.log(level, msg, *args, **kw)
    def debug(self, msg, *a, **kw): self.log(DEBUG, msg, *a, **kw)
    def info(self, msg, *a, **kw): self.log(INFO, msg, *a, **kw)
    def warning(self, msg, *a, **kw): self.log(WARNING, msg, *a, **kw)
    def error(self, msg, *a, **kw): self.log(ERROR, msg, *a, **kw)
    def exception(self, msg, *a, exc_info=True, **kw): self.log(ERROR, msg, *a, exc_info=exc_info, **kw)
    def critical(self, msg, *a, **kw): self.log(CRITICAL, msg, *a, **kw)
    def isEnabledFor(self, level): return self.logger.isEnabledFor(level)
    def setLevel(self, level): self.logger.setLevel(level)
    def getEffectiveLevel(self): return self.logger.getEffectiveLevel()
    def hasHandlers(self): return self.logger.hasHandlers()
    @property
    def name(self): return self.logger.name
def setLoggerClass(c):
    global _loggerClass
    _loggerClass = c
def getLoggerClass(): return _loggerClass
def getLogger(name=None): return root if not name or name == "root" else Logger.manager.getLogger(name)
def disable(level=CRITICAL): root.manager.disable = _checkLevel(level)
def basicConfig(**kw):
    force, encoding, errors = kw.pop("force", False), kw.pop("encoding", None), kw.pop("errors", "backslashreplace")
    if force:
        for h in root.handlers[:]:
            root.removeHandler(h)
            h.close()
    if root.handlers: return
    handlers, stream, filename, mode = kw.pop("handlers", None), kw.pop("stream", None), kw.pop("filename", None), kw.pop("filemode", "a")
    if stream is not None and filename is not None: raise ValueError("'stream' and 'filename' should not be specified together")
    if handlers is not None and (stream is not None or filename is not None): raise ValueError("'stream' or 'filename' should not be specified together with 'handlers'")
    if handlers is None: handlers = [FileHandler(filename, mode, encoding=encoding, errors=errors if encoding else None) if filename else StreamHandler(stream)]
    style = kw.pop("style", "%")
    if style not in _STYLES: raise ValueError("Style must be one of: %s" % ",".join(_STYLES))
    f = Formatter(kw.pop("format", _STYLES[style][1]), kw.pop("datefmt", None), style)
    for h in handlers:
        if h.formatter is None: h.setFormatter(f)
        root.addHandler(h)
    level = kw.pop("level", None)
    if kw: raise ValueError("Unrecognised argument(s): " + ", ".join(kw))
    if level is not None: root.setLevel(level)
def _root(f, *a, **kw):
    if not root.handlers: basicConfig()
    f(*a, **kw)
def debug(msg, *a, **kw): _root(root.debug, msg, *a, **kw)
def info(msg, *a, **kw): _root(root.info, msg, *a, **kw)
def warning(msg, *a, **kw): _root(root.warning, msg, *a, **kw)
warn = warning
def error(msg, *a, **kw): _root(root.error, msg, *a, **kw)
def exception(msg, *a, exc_info=True, **kw): _root(root.error, msg, *a, exc_info=exc_info, **kw)
def critical(msg, *a, **kw): _root(root.critical, msg, *a, **kw)
fatal = critical
def log(level, msg, *a, **kw): _root(root.log, level, msg, *a, **kw)
def captureWarnings(capture):
    import warnings
    if capture and not hasattr(warnings, "_plain"):
        warnings._plain = warnings.showwarning
        warnings.showwarning = lambda m, c, f, l, file=None, line=None: getLogger("py.warnings").warning("%s", warnings.formatwarning(m, c, f, l, line))
    elif not capture and hasattr(warnings, "_plain"):
        warnings.showwarning = warnings._plain
        del warnings._plain
def shutdown(handlers=None):
    for h in reversed(_all[:]):
        try:
            h.flush()
            h.close()
        except (OSError, ValueError): pass
import atexit
atexit.register(shutdown)
)VX", nullptr};
const char* const M72[] = {R"VX(import re
_T = """application/javascript js mjs|application/json json|application/manifest+json webmanifest|application/msword doc|application/octet-stream bin exe dll so o obj a|application/pdf pdf|application/postscript ps ai eps|application/rtf rtf|application/vnd.ms-excel xls|application/vnd.ms-powerpoint ppt|application/vnd.openxmlformats-officedocument.wordprocessingml.document docx|application/vnd.openxmlformats-officedocument.spreadsheetml.sheet xlsx|application/vnd.openxmlformats-officedocument.presentationml.presentation pptx|application/wasm wasm|application/x-tar tar|application/x-sh sh|application/xml xsl rdf wsdl|application/zip zip|application/x-7z-compressed 7z|application/vnd.android.package-archive apk|audio/aac aac|audio/mp4 m4a|audio/mpeg mp3 mp2|audio/ogg ogg oga opus|audio/x-wav wav|audio/flac flac|image/avif avif|image/bmp bmp|image/gif gif|image/jpeg jpg jpeg jpe|image/png png|image/svg+xml svg|image/tiff tiff tif|image/vnd.microsoft.icon ico|image/webp webp|text/css css|text/csv csv|text/html html htm|text/markdown md markdown|text/plain txt bat c h ksh pl srt|text/x-python py|text/x-vx vx|text/xml xml|text/calendar ics|text/tab-separated-values tsv|video/mp4 mp4|video/mpeg mpeg mpg|video/quicktime mov qt|video/webm webm|video/x-msvideo avi|video/x-matroska mkv|font/ttf ttf|font/otf otf|font/woff woff|font/woff2 woff2"""
types_map = {}
for _l in _T.split("|"):
    _p = _l.split()
    for _e in _p[1:]: types_map["." + _e] = _p[0]
types_map[".js"] = types_map[".mjs"] = "text/javascript"
encodings_map = {".gz": "gzip", ".Z": "compress", ".bz2": "bzip2", ".xz": "xz", ".br": "br"}
suffix_map = {".svgz": ".svg.gz", ".tgz": ".tar.gz", ".taz": ".tar.gz", ".tz": ".tar.gz", ".tbz2": ".tar.bz2", ".txz": ".tar.xz"}
common_types = {}
inited = True
def init(files=None): pass
def guess_type(url, strict=True):
    p = str(url)
    if p.startswith("data:"): return p[5:].split(",")[0].split(";")[0] or "text/plain", None
    p = re.sub(r"^[a-z]+://[^/]*", "", p).split("?")[0].split("#")[0] if "://" in p else p
    name = p.replace("\\", "/").rsplit("/", 1)[-1]
    def cut(n):
        k = n.rfind(".")
        return (n[:k], n[k:]) if k > 0 else (n, "")
    base, ext = cut(name)
    if ext in suffix_map: base, ext = cut(base + suffix_map[ext])
    enc = encodings_map.get(ext)
    if enc: base, ext = cut(base)
    return types_map.get(ext) or types_map.get(ext.lower()), enc
guess_file_type = guess_type
def guess_all_extensions(t, strict=True): return [e for e, x in types_map.items() if x == t.lower()]
def guess_extension(t, strict=True): return next(iter(guess_all_extensions(t)), None)
def add_type(t, ext, strict=True): types_map[ext] = t
)VX", nullptr};
const char* const M73[] = {R"VX(from abc import ABCMeta
class _Num(ABCMeta):
    def __subclasscheck__(cls, c): return super().__subclasscheck__(c) or any(b.__name__ in cls._natural for b in c.__mro__)
class Number(metaclass=_Num): _natural = ("int", "float", "complex", "bool", "Decimal", "Fraction")
class Complex(Number): _natural = ("int", "float", "complex", "bool", "Fraction")
class Real(Complex): _natural = ("int", "float", "bool", "Fraction")
class Rational(Real): _natural = ("int", "bool", "Fraction")
class Integral(Rational): _natural = ("int", "bool")
)VX", nullptr};
const char* const M74[] = {R"VX(def lt(a, b): return a < b
def le(a, b): return a <= b
def eq(a, b): return a == b
def ne(a, b): return a != b
def ge(a, b): return a >= b
def gt(a, b): return a > b
def not_(a): return not a
def truth(a): return bool(a)
def is_(a, b): return a is b
def is_not(a, b): return a is not b
def add(a, b): return a + b
def sub(a, b): return a - b
def mul(a, b): return a * b
def truediv(a, b): return a / b
def floordiv(a, b): return a // b
def mod(a, b): return a % b
def pow(a, b): return a ** b
def matmul(a, b): return a @ b
def neg(a): return -a
def pos(a): return +a
def inv(a): return ~a
invert = inv
def and_(a, b): return a & b
def or_(a, b): return a | b
def xor(a, b): return a ^ b
def lshift(a, b): return a << b
def rshift(a, b): return a >> b
def concat(a, b): return a + b
def contains(a, b): return b in a
def getitem(a, b): return a[b]
def setitem(a, b, c): a[b] = c
def delitem(a, b): del a[b]
def countOf(a, b): return sum([1 for x in a if x is b or x == b])
def indexOf(a, b):
    for i, x in enumerate(a):
        if x is b or x == b:
            return i
    raise ValueError("sequence.index(x): x not in sequence")
def index(a):
    if not hasattr(a, "__index__"): raise TypeError(f"'{type(a).__name__}' object cannot be interpreted as an integer")
    return a.__index__()
def abs(a): return a.__abs__()
def iadd(a, b):
    a += b
    return a
def isub(a, b):
    a -= b
    return a
def imul(a, b):
    a *= b
    return a
def itruediv(a, b):
    a /= b
    return a
def ifloordiv(a, b):
    a //= b
    return a
def imod(a, b):
    a %= b
    return a
def ipow(a, b):
    a **= b
    return a
def imatmul(a, b):
    a @= b
    return a
def iand(a, b):
    a &= b
    return a
def ior(a, b):
    a |= b
    return a
def ixor(a, b):
    a ^= b
    return a
def ilshift(a, b):
    a <<= b
    return a
def irshift(a, b):
    a >>= b
    return a
def iconcat(a, b):
    if not hasattr(a, "__getitem__"): raise TypeError(f"'{type(a).__name__}' object can't be concatenated")
    a += b
    return a
def length_hint(obj, default=0):
    if not isinstance(default, int): raise TypeError(f"'{type(default).__name__}' object cannot be interpreted as an integer")
    try: return len(obj)
    except TypeError: pass
    f = getattr(obj, "__length_hint__", None)
    if f is None: return default
    n = f()
    if n is NotImplemented: return default
    if not isinstance(n, int): raise TypeError(f"__length_hint__ must be an integer, not {type(n).__name__}")
    if n < 0: raise ValueError("__length_hint__() should return >= 0")
    return n
def call(f, *args, **kw): return f(*args, **kw)

class itemgetter:
    __slots__ = ("_items", "_call")
    def __init__(self, item, /, *items):
        self._items = (item,) + items
        keys = self._items
        self._call = (lambda obj: tuple([obj[k] for k in keys])) if items else lambda obj: obj[item]
    def __call__(self, obj, /): return self._call(obj)
    def __repr__(self): return f"operator.itemgetter({', '.join([repr(i) for i in self._items])})"
    def __reduce__(self): return itemgetter, self._items

def _resolve(obj, path):
    for name in path:
        obj = getattr(obj, name)
    return obj

class attrgetter:
    __slots__ = ("_attrs", "_call")
    def __init__(self, attr, /, *attrs):
        self._attrs = (attr,) + attrs
        for a in self._attrs:
            if not isinstance(a, str): raise TypeError("attribute name must be a string")
        paths = [a.split(".") for a in self._attrs]
        if attrs: self._call = lambda obj: tuple([_resolve(obj, p) for p in paths])
        elif len(paths[0]) == 1: self._call = lambda obj: getattr(obj, attr)
        else: self._call = lambda obj: _resolve(obj, paths[0])
    def __call__(self, obj, /): return self._call(obj)
    def __repr__(self): return f"operator.attrgetter({', '.join([repr(i) for i in self._attrs])})"
    def __reduce__(self): return attrgetter, self._attrs

class methodcaller:
    __slots__ = ("_name", "_args", "_kwargs")
    def __init__(self, name, /, *args, **kwargs):
        if not isinstance(name, str): raise TypeError("method name must be a string")
        self._name, self._args, self._kwargs = name, args, kwargs
    def __call__(self, obj, /): return getattr(obj, self._name)(*self._args, **self._kwargs)
    def __repr__(self): return "operator.methodcaller(" + ", ".join([repr(self._name)] + [repr(a) for a in self._args] + [f"{k}={v!r}" for k, v in self._kwargs.items()]) + ")"
    def __reduce__(self):
        if not self._kwargs: return methodcaller, (self._name,) + self._args
        from functools import partial
        return partial(methodcaller, self._name, **self._kwargs), self._args

__all__ = [n for n in list(globals()) if not n.startswith("_")]
for _n in __all__:                              # operator.__add__ and so on
    if _n not in ("attrgetter", "itemgetter", "methodcaller", "countOf", "indexOf", "length_hint", "is_", "is_not", "truth"): globals()[f"__{_n.strip('_')}__"] = globals()[_n]
)VX", nullptr};
const char* const M75[] = {R"VX(# Paths as text. The functions that look at the disk need the standard profile.
import sys
_nt = sys.platform == "win32"
sep = "\\" if _nt else "/"
altsep = "/" if _nt else None
extsep, curdir, pardir, pathsep, defpath, devnull = ".", ".", "..", ";" if _nt else ":", ".;C:\\bin" if _nt else "/bin:/usr/bin", "nul" if _nt else "/dev/null"
supports_unicode_filenames = _nt
_seps = "\\/" if _nt else "/"

def fspath(p):
    if isinstance(p, (str, bytes)):
        return p
    f = getattr(type(p), "__fspath__", None)
    if f is None:
        raise TypeError(f"expected str, bytes or os.PathLike object, not {type(p).__name__}")
    return f(p)
def _s(p):
    p = fspath(p)
    return p.decode() if isinstance(p, bytes) else p
def splitdrive(p):
    p = _s(p)
    if _nt and len(p) >= 2:
        if p[1] == ":":
            return p[:2], p[2:]
        q = p.replace("/", "\\")
        if q.startswith("\\\\") and not q.startswith("\\\\\\"):
            i = q.find("\\", 2)
            j = q.find("\\", i + 1) if i > 0 else -1
            return (p, "") if j < 0 else (p[:j], p[j:])
    return "", p
def splitroot(p):
    d, r = splitdrive(p)
    k = len(r) - len(r.lstrip(_seps))
    if not _nt and k == 2:
        return d, r[:2], r[2:]
    return d, r[:min(k, 1)], r[k:]
def isabs(p):
    d, r = splitdrive(p)
    return r[:1] in _seps and r != "" and (not _nt or d != "")
def join(a, *rest):
    out = _s(a)
    for b in rest:
        b = _s(b)
        d, r = splitdrive(b)
        if r[:1] and r[0] in _seps or d:
            out = b if d or not _nt else splitdrive(out)[0] + b
        elif not out or out[-1] in _seps + ":" * _nt:
            out += b
        else:
            out += sep + b
    return out
def split(p):
    d, r = splitdrive(p)
    i = len(r)
    while i and r[i - 1] not in _seps:
        i -= 1
    head, tail = r[:i], r[i:]
    return d + (head.rstrip(_seps) or head), tail
def basename(p): return split(p)[1]
def dirname(p): return split(p)[0]
def splitext(p):
    p = _s(p)
    s = max(p.rfind(c) for c in _seps)
    d = p.rfind(".")
    if d > s and p[s + 1:d].strip("."):
        return p[:d], p[d:]
    return p, ""
def normcase(p): return _s(p).replace("/", "\\").lower() if _nt else _s(p)
def normpath(p):
    d, r = splitdrive(p)
    if _nt:
        r = r.replace("/", "\\")
    lead = sep if r[:1] == sep else ""
    if not _nt and r.startswith("//") and not r.startswith("///"):
        lead = "//"
    out = []
    for c in r.split(sep):
        if c in ("", "."):
            continue
        if c != ".." or not lead and not out or out and out[-1] == "..":
            out.append(c)
        elif out:
            out.pop()
    return d + lead + sep.join(out) or "."
def commonprefix(m):
    m = [_s(x) for x in m] if m and not isinstance(m[0], (list, tuple)) else list(m)
    if not m:
        return ""
    a, b = min(m), max(m)
    for i, c in enumerate(a):
        if c != b[i]:
            return a[:i]
    return a
def commonpath(paths):
    paths = [_s(p) for p in paths]
    if not paths:
        raise ValueError("commonpath() arg is an empty sequence")
    if len({isabs(p) for p in paths}) > 1:
        raise ValueError("Can't mix absolute and relative paths")
    split_ = [[c for c in p.replace("\\", "/").split("/") if c and c != "."] if _nt else [c for c in p.split("/") if c and c != "."] for p in paths]
    return (sep if paths[0][:1] in _seps and paths[0] else "") + sep.join(commonprefix(split_))
def expanduser(p):
    p = _s(p)
    if not p.startswith("~"):
        return p
    import os
    i = min([k for k in (p.find(c) for c in _seps) if k >= 0] or [len(p)])
    home = os.environ.get("USERPROFILE" if _nt else "HOME")
    return p if home is None or i != 1 else (home.rstrip(_seps) or home) + p[i:]
def expandvars(p):
    import os, re
    return re.sub(r"\$(\w+|\{[^}]*\})" + (r"|%(\w+)%" if _nt else ""), lambda m: os.environ.get((m.group(1) or m.group(2)).strip("{}"), m.group(0)), _s(p))

# ---- the disk
def _stat(p, follow=True):
    import _os
    return _os.stat(p, follow)
def _test(name):
    def f(p):
        import fs
        return getattr(fs, name)(p)
    return f
exists, isfile, isdir, islink = _test("exists"), _test("is_file"), _test("is_dir"), _test("is_link")
def lexists(p): return exists(p) or islink(p)
def getsize(p): return _stat(p)[1]
def getmtime(p): return _stat(p)[2]
def getatime(p): return _stat(p)[3]
def getctime(p): return _stat(p)[4]
def ismount(p): return isdir(p) and (dirname(abspath(p)) == abspath(p) or _stat(p)[9] != _stat(join(p, ".."))[9])
def samefile(a, b):
    if _nt:
        return realpath(a) == realpath(b)
    x, y = _stat(a), _stat(b)
    return x[5] == y[5] and x[9] == y[9]
def samestat(a, b): return a.st_ino == b.st_ino and a.st_dev == b.st_dev
def abspath(p):
    p = _s(p)
    if not isabs(p):
        import _os
        p = join(_os.getcwd(), p)
    return normpath(p)
def realpath(p, *, strict=False):
    import _os
    if strict:
        _os.stat(p)
    return _os.realpath(p)
def relpath(p, start=None):
    if not p:
        raise ValueError("no path specified")
    a, b = [c for c in abspath(start or ".").split(sep) if c], [c for c in abspath(p).split(sep) if c]
    i = len(commonprefix([a, b]))
    return sep.join([".."] * (len(a) - i) + b[i:]) or "."
)VX", nullptr};
const char* const M76[] = {R"VX(# profile: standard
# Operating system: files and folders, environment, the process. `args`, `env`, `cwd`, `platform` and `arch` are VX additions.
import _os, sys
import os.path as path
from os.path import sep, altsep, curdir, pardir, pathsep, extsep, defpath, devnull, fspath

name = _os.name
linesep = "\r\n" if name == "nt" else "\n"
args = sys.argv[1:]
platform = {"win32": "windows", "darwin": "macos"}.get(sys.platform, sys.platform)
arch = _os.arch
error = OSError
F_OK, R_OK, W_OK, X_OK = 0, 4, 2, 1
SEEK_SET, SEEK_CUR, SEEK_END = 0, 1, 2
O_RDONLY, O_WRONLY, O_RDWR, O_CREAT, O_EXCL, O_TRUNC, O_APPEND = 0, 1, 2, 64, 128, 512, 1024

class _Environ(dict):
    """The environment as a dict; changes reach programs started from here."""
    def __setitem__(self, k, v):
        if not isinstance(k, str) or not isinstance(v, str):
            raise TypeError(f"str expected, not {type(v if isinstance(k, str) else k).__name__}")
        _os.setenv(k, v)
        dict.__setitem__(self, k, v)
    def __delitem__(self, k):
        dict.__delitem__(self, k)
        _os.setenv(k, None)
    def pop(self, k, *d):
        if k in self:
            _os.setenv(k, None)
        return dict.pop(self, k, *d)
    def setdefault(self, k, v):
        if k not in self:
            self[k] = v
        return self[k]
    def update(self, *a, **kw):
        for k, v in dict(*a, **kw).items():
            self[k] = v
    def clear(self):
        for k in list(self):
            del self[k]
    def copy(self): return dict(self)
environ = _Environ(_os.environ())
environb = {}
def getenv(key, default=None): return environ.get(key, default)
env = getenv
def putenv(k, v): environ[k] = v
def unsetenv(k): environ.pop(k, None)
def fsencode(p): return fspath(p).encode() if isinstance(fspath(p), str) else fspath(p)
def fsdecode(p): return fspath(p).decode() if isinstance(fspath(p), bytes) else fspath(p)

class PathLike:
    @classmethod
    def __class_getitem__(cls, item): return cls

class stat_result(tuple):
    st_mode = property(lambda s: s[0])
    st_ino = property(lambda s: s[1])
    st_dev = property(lambda s: s[2])
    st_nlink = property(lambda s: s[3])
    st_uid = property(lambda s: s[4])
    st_gid = property(lambda s: s[5])
    st_size = property(lambda s: s[6])
    st_atime = property(lambda s: s._t[0])
    st_mtime = property(lambda s: s._t[1])
    st_ctime = property(lambda s: s._t[2])
    st_atime_ns = property(lambda s: int(s._t[0] * 1000000000))
    st_mtime_ns = property(lambda s: int(s._t[1] * 1000000000))
    st_ctime_ns = property(lambda s: int(s._t[2] * 1000000000))
    def __repr__(self): return f"os.stat_result(st_mode={self[0]}, st_ino={self[1]}, st_dev={self[2]}, st_nlink={self[3]}, st_uid={self[4]}, st_gid={self[5]}, st_size={self[6]}, st_atime={self[7]}, st_mtime={self[8]}, st_ctime={self[9]})"
def stat(p, *, dir_fd=None, follow_symlinks=True):
    mode, size, mt, at, ct, ino, links, uid, gid, dev = _os.stat(p, follow_symlinks)
    r = stat_result((mode, ino, dev, links, uid, gid, size, int(at), int(mt), int(ct)))
    r._t = (at, mt, ct)
    return r
def lstat(p): return stat(p, follow_symlinks=False)

class DirEntry:
    def __init__(self, folder, name, d, f, l):
        self.name, self.path = name, path.join(folder, name)
        self._d, self._f, self._l = d, f, l
    def is_dir(self, *, follow_symlinks=True): return self._d and (follow_symlinks or not self._l)
    def is_file(self, *, follow_symlinks=True): return self._f and (follow_symlinks or not self._l)
    def is_symlink(self): return self._l
    def is_junction(self): return False
    def stat(self, *, follow_symlinks=True): return stat(self.path, follow_symlinks=follow_symlinks)
    def inode(self): return stat(self.path, follow_symlinks=False).st_ino
    def __fspath__(self): return self.path
    def __repr__(self): return f"<DirEntry {self.name!r}>"
class _Scan:
    def __init__(self, items): self._it = iter(items)
    def __iter__(self): return self
    def __next__(self): return next(self._it)
    def close(self): self._it = iter(())
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
def scandir(p="."):
    p = fspath(p)
    return _Scan([DirEntry(p, *e) for e in _os.scandir(p)])
def listdir(p="."): return [e[0] for e in _os.scandir(p)]
def walk(top, topdown=True, onerror=None, followlinks=False):
    top = fspath(top)
    try:
        entries = _os.scandir(top)
    except OSError as e:
        if onerror is not None:
            onerror(e)
        return
    dirs, files = [], []
    links = set()
    for n, d, f, l in entries:
        (dirs if d else files).append(n)
        if l:
            links.add(n)
    if topdown:
        yield top, dirs, files
    for d in list(dirs):
        if followlinks or d not in links:
            yield from walk(path.join(top, d), topdown, onerror, followlinks)
    if not topdown:
        yield top, dirs, files

def mkdir(p, mode=0o777, *, dir_fd=None): _os.mkdir(p)
def makedirs(p, mode=0o777, exist_ok=False):
    p = fspath(p)
    head, tail = path.split(p)
    if not tail:
        head, tail = path.split(head)
    if head and tail and not path.exists(head):
        makedirs(head, exist_ok=True)
        if tail == curdir:
            return
    try:
        _os.mkdir(p)
    except OSError:
        if not exist_ok or not path.isdir(p):
            raise
def rmdir(p, *, dir_fd=None): _os.rmdir(p)
def removedirs(p):
    rmdir(p)
    head = path.dirname(p)
    while head:
        try:
            rmdir(head)
        except OSError:
            break
        head = path.dirname(head)
def remove(p, *, dir_fd=None):
    import fs
    fs.remove(p)
unlink = remove
def rename(a, b):
    import fs
    fs.rename(a, b)
replace = rename
def renames(a, b):
    if path.dirname(b):
        makedirs(path.dirname(b), exist_ok=True)
    rename(a, b)
def symlink(src, dst, target_is_directory=False): _os.symlink(src, dst, target_is_directory)
def readlink(p): return _os.readlink(p)
def access(p, mode): return _os.access(p, mode)
def chmod(p, mode, **kw): _os.chmod(p, mode)
def utime(p, times=None, *, ns=None): _os.utime(p, None if times is None and ns is None else times[1] if ns is None else ns[1] / 1000000000)
def truncate(p, length):
    with open(p, "r+b") as f:
        f.truncate(length)
def getcwd(): return _os.getcwd()
cwd = getcwd
def getcwdb(): return _os.getcwd().encode()
def chdir(p): _os.chdir(p)
def getpid(): return _os.getpid()
def cpu_count(): return _os.cpu_count()
process_cpu_count = cpu_count
def strerror(n): return _os.strerror(n)
def isatty(fd): return _os.isatty(fd)
def urandom(n): return __urandom(n)
def getlogin(): return environ.get("USER") or environ.get("USERNAME") or environ.get("LOGNAME") or "user"
class terminal_size(tuple):
    columns, lines = property(lambda s: s[0]), property(lambda s: s[1])
    def __new__(cls, size): return tuple.__new__(cls, size)
def get_terminal_size(fd=1): return terminal_size((int(environ.get("COLUMNS") or 80), int(environ.get("LINES") or 24)))
def system(cmd):
    import subprocess
    return subprocess.call(cmd, shell=True)
def popen(cmd, mode="r"):
    import subprocess
    p = subprocess.Popen(cmd, shell=True, stdout=subprocess.PIPE, text=True)
    return p.stdout
def kill(pid, sig):
    import _process
    _process.kill(pid, int(sig))
def _exit(code): raise SystemExit(code)
def abort(): raise SystemExit(134)
def uname():
    from platform import uname as u
    return u()
if name != "nt":
    def getuid(): return _os.stat("/proc/self" if path.exists("/proc/self") else ".")[7]
    geteuid = getuid
supports_follow_symlinks = {stat}
supports_dir_fd = set()
supports_fd = set()
)VX", nullptr};
const char* const M77[] = {R"VX(# Paths as objects. PurePath works everywhere; the methods of Path that look at the disk need the standard profile.
import os.path as _p, sys as _sys

class PurePath:
    _nt = _sys.platform == "win32"
    __slots__ = ("_drive", "_root", "_parts", "_text")
    def __new__(cls, *args):
        if cls is PurePath:
            cls = PureWindowsPath if cls._nt else PurePosixPath
        elif cls is Path:
            cls = WindowsPath if cls._nt else PosixPath
        return object.__new__(cls)
    def __init__(self, *args):
        drive, root, parts = "", "", []
        for a in args:
            if isinstance(a, PurePath):
                d, r, ps = a._drive, a._root, list(a._parts)
            else:
                a = _p.fspath(a)
                if not isinstance(a, str):
                    raise TypeError(f"argument should be a str or an os.PathLike object where __fspath__ returns a str, not {type(a).__name__!r}")
                d, r, ps = self._parse(a)
            if r or d and d.lower() != drive.lower():
                drive, root, parts = d or drive, r, ps
            else:
                parts = parts + ps
        self._drive, self._root, self._parts, self._text = drive, root, parts, None
    @classmethod
    def _parse(cls, s):
        drive = ""
        if cls._nt:
            s = s.replace("/", "\\")
            if s[1:2] == ":":
                drive, s = s[:2], s[2:]
            elif s.startswith("\\\\") and s[2:3] != "\\":
                bits = s[2:].split("\\", 2)
                if len(bits) > 1:
                    drive, s = "\\\\" + bits[0] + "\\" + bits[1], "\\" + (bits[2] if len(bits) > 2 else "")
        sep = "\\" if cls._nt else "/"
        root = sep if s.startswith(sep) else ""
        if not cls._nt and s.startswith("//") and not s.startswith("///"):
            root = "//"
        return drive, root, [x for x in s.split(sep) if x and x != "."]
    def _make(self, drive, root, parts):
        r = type(self)()
        r._drive, r._root, r._parts = drive, root, list(parts)
        return r
    def with_segments(self, *a): return type(self)(*a)
    def __str__(self):
        if self._text is None:
            sep = "\\" if self._nt else "/"
            self._text = self._drive + self._root + sep.join(self._parts) or "."
        return self._text
    def __fspath__(self): return str(self)
    def __repr__(self): return f"{type(self).__name__}({self.as_posix()!r})"
    def __bytes__(self): return str(self).encode()
    def as_posix(self): return str(self).replace("\\", "/") if self._nt else str(self)
    def as_uri(self):
        if not self.is_absolute(): raise ValueError("relative path can't be expressed as a file URI")
        from urllib.parse import quote
        return ("file:///" if self._nt else "file://") + quote(self.as_posix(), safe="/:" if self._nt else "/")
    def _key(self): return [x.lower() for x in [self._drive, self._root, *self._parts]] if self._nt else [self._drive, self._root, *self._parts]
    def __eq__(self, o): return self._key() == o._key() if isinstance(o, PurePath) and self._nt == o._nt else NotImplemented
    def __hash__(self): return hash(tuple(self._key()))
    def __lt__(self, o): return self._key() < o._key() if isinstance(o, PurePath) else NotImplemented
    def __le__(self, o): return self._key() <= o._key() if isinstance(o, PurePath) else NotImplemented
    def __gt__(self, o): return self._key() > o._key() if isinstance(o, PurePath) else NotImplemented
    def __ge__(self, o): return self._key() >= o._key() if isinstance(o, PurePath) else NotImplemented
    def __truediv__(self, o):
        try: return self.with_segments(self, o)
        except TypeError: return NotImplemented
    def __rtruediv__(self, o):
        try: return self.with_segments(o, self)
        except TypeError: return NotImplemented
    def joinpath(self, *a): return self.with_segments(self, *a)
    @property
    def drive(self): return self._drive
    @property
    def root(self): return self._root
    @property
    def anchor(self): return self._drive + self._root
    @property
    def parts(self): return ((self.anchor,) if self.anchor else ()) + tuple(self._parts)
    @property
    def name(self): return self._parts[-1] if self._parts else ""
    @property
    def suffix(self):
        n = self.name
        i = n.rfind(".")
        return n[i:] if 0 < i < len(n) - 1 and n[:i].strip(".") else ""
    @property
    def suffixes(self):
        n = self.name
        return [] if n.endswith(".") else ["." + s for s in n.lstrip(".").split(".")[1:]]
    @property
    def stem(self): return self.name[:len(self.name) - len(self.suffix)] if self.suffix else self.name
    @property
    def parent(self): return self._make(self._drive, self._root, self._parts[:-1]) if self._parts else self
    @property
    def parents(self): return tuple(self._make(self._drive, self._root, self._parts[:i]) for i in range(len(self._parts) - 1, -1, -1))
    def is_absolute(self): return bool(self._root) and (not self._nt or bool(self._drive))
    def with_name(self, name):
        if not self._parts: raise ValueError(f"{self!r} has an empty name")
        if not name or name == "." or "/" in name or self._nt and "\\" in name: raise ValueError(f"Invalid name {name!r}")
        return self._make(self._drive, self._root, self._parts[:-1] + [name])
    def with_stem(self, stem): return self.with_name(stem + self.suffix)
    def with_suffix(self, suffix):
        if suffix and (not suffix.startswith(".") or suffix == "." or "/" in suffix): raise ValueError(f"Invalid suffix {suffix!r}")
        return self.with_name(self.stem + suffix)
    def relative_to(self, other, *more, walk_up=False):
        o = self.with_segments(other, *more)
        a, b = self._key(), o._key()
        if a[:2] != b[:2]: raise ValueError(f"{str(self)!r} and {str(o)!r} have different anchors")
        up, n = 0, len(b)
        while a[:n] != b[:n]:
            if not walk_up: raise ValueError(f"{str(self)!r} is not in the subpath of {str(o)!r}")
            n -= 1
            up += 1
        return self._make("", "", [".."] * up + self._parts[n - 2:])
    def is_relative_to(self, other, *more):
        b = self.with_segments(other, *more)._key()
        return self._key()[:len(b)] == b
    def is_reserved(self): return False
    def match(self, pattern, *, case_sensitive=None):
        from fnmatch import fnmatchcase
        p = self.with_segments(pattern)
        a, b = list(self.parts), list(p.parts)
        if not b: raise ValueError("empty pattern")
        if p.anchor and len(a) != len(b) or len(a) < len(b): return False
        fold = (lambda s: s.lower()) if (self._nt if case_sensitive is None else not case_sensitive) else str
        return all(fnmatchcase(fold(x), fold(y)) for x, y in zip(a[len(a) - len(b):], b))
    def full_match(self, pattern, *, case_sensitive=None):
        from fnmatch import fnmatchcase
        def go(a, b):
            if not b: return not a
            if b[0] == "**": return go(a, b[1:]) or bool(a) and go(a[1:], b)
            return bool(a) and fnmatchcase(a[0], b[0]) and go(a[1:], b[1:])
        return go(list(self.parts), list(self.with_segments(pattern).parts))

class PurePosixPath(PurePath):
    _nt = False
    __slots__ = ()
class PureWindowsPath(PurePath):
    _nt = True
    __slots__ = ()

def _on(name):
    def f(self, *a, **kw):
        import os
        return getattr(os, name)(str(self), *a, **kw)
    return f

class Path(PurePath):
    __slots__ = ()
    @classmethod
    def cwd(cls):
        import os
        return cls(os.getcwd())
    @classmethod
    def home(cls): return cls("~").expanduser()
    def expanduser(self):
        t = _p.expanduser(str(self))
        if t.startswith("~"): raise RuntimeError("Could not determine home directory.")
        return type(self)(t)
    def absolute(self): return self if self.is_absolute() else type(self)(self.cwd(), self)
    def resolve(self, strict=False):
        if strict: self.stat()
        return type(self)(_p.realpath(str(self)))
    def exists(self, *, follow_symlinks=True): return _p.exists(str(self)) if follow_symlinks else _p.lexists(str(self))
    def is_file(self, *, follow_symlinks=True): return _p.isfile(str(self))
    def is_dir(self, *, follow_symlinks=True): return _p.isdir(str(self))
    def is_symlink(self): return _p.islink(str(self))
    def is_mount(self): return _p.ismount(str(self))
    def samefile(self, o): return _p.samefile(str(self), str(o))
    stat, lstat, chmod, readlink_, rmdir = _on("stat"), _on("lstat"), _on("chmod"), _on("readlink"), _on("rmdir")
    def readlink(self): return type(self)(self.readlink_())
    def owner(self): return str(self.stat().st_uid)
    def open(self, mode="r", buffering=-1, encoding=None, errors=None, newline=None): return open(str(self), mode, buffering, encoding, errors, newline)
    def read_text(self, encoding=None, errors=None, newline=None):
        with self.open("r", -1, encoding, errors, newline) as f: return f.read()
    def read_bytes(self):
        with self.open("rb") as f: return f.read()
    def write_text(self, data, encoding=None, errors=None, newline=None):
        if not isinstance(data, str): raise TypeError(f"data must be str, not {type(data).__name__}")
        with self.open("w", -1, encoding, errors, newline) as f: return f.write(data)
    def write_bytes(self, data):
        with self.open("wb") as f: return f.write(data)
    def touch(self, mode=0o666, exist_ok=True):
        if self.exists():
            if not exist_ok: raise FileExistsError(17, "File exists", str(self))
            import os
            os.utime(str(self))
        else:
            self.open("w").close()
    def mkdir(self, mode=0o777, parents=False, exist_ok=False):
        import os
        try: os.mkdir(str(self))
        except FileNotFoundError:
            if not parents or self.parent == self: raise
            self.parent.mkdir(parents=True, exist_ok=True)
            self.mkdir(mode, exist_ok=exist_ok)
        except OSError:
            if not exist_ok or not self.is_dir(): raise
    def unlink(self, missing_ok=False):
        import os
        try: os.unlink(str(self))
        except FileNotFoundError:
            if not missing_ok: raise
    def rename(self, target):
        import os
        os.rename(str(self), _p.fspath(target))
        return type(self)(target)
    replace = rename
    def symlink_to(self, target, target_is_directory=False):
        import os
        os.symlink(_p.fspath(target), str(self), target_is_directory)
    def iterdir(self):
        import os
        for n in os.listdir(str(self)): yield self / n
    def walk(self, top_down=True, on_error=None, follow_symlinks=False):
        import os
        for d, dirs, files in os.walk(str(self), top_down, on_error, follow_symlinks): yield type(self)(d), dirs, files
    def glob(self, pattern, *, case_sensitive=None, recurse_symlinks=False):
        import glob as _g
        pattern = str(pattern)
        if not pattern: raise ValueError(f"Unacceptable pattern: {pattern!r}")
        if self.__class__(pattern).anchor: raise NotImplementedError("Non-relative patterns are unsupported")
        for r in _g.iglob(pattern, root_dir=str(self), recursive=True, include_hidden=True): yield self / r
        if pattern == "**" or pattern.startswith("**/") and pattern.strip("*/") == "": yield self
    def rglob(self, pattern, **kw): return self.glob("**/" + str(pattern), **kw)
    def copy(self, target, **kw):
        import shutil
        (shutil.copytree if self.is_dir() else shutil.copyfile)(str(self), _p.fspath(target))
        return type(self)(target)

class PosixPath(Path, PurePosixPath): __slots__ = ()
class WindowsPath(Path, PureWindowsPath):
    __slots__ = ()
    _nt = True
UnsupportedOperation = NotImplementedError
)VX", nullptr};
const char* const M78[] = {R"VX(# Python's pickle format, protocols 0 to 5. As in Python: loading data from a stranger can run any code this program may run.
import struct as _s, sys as _sys
from copyreg import _object__reduce_ex__ as _reduce_any, dispatch_table, _extension_registry, _inverted_registry, _restore
HIGHEST_PROTOCOL, DEFAULT_PROTOCOL, format_version = 5, 4, "4.0"
compatible_formats = ["1.0", "1.1", "1.2", "1.3", "2.0", "3.0", "4.0", "5.0"]
__all__ = ["PickleError", "PicklingError", "UnpicklingError", "Pickler", "Unpickler", "PickleBuffer", "dump", "dumps", "load", "loads", "HIGHEST_PROTOCOL", "DEFAULT_PROTOCOL"]
class PickleError(Exception): pass
class PicklingError(PickleError): pass
class UnpicklingError(PickleError): pass
class PickleBuffer:
    def __init__(self, obj): self._view = memoryview(obj)
    def raw(self): return self._view
    def release(self): self._view.release()

# names of Python 2 modules for the old protocols
_OLD = {"builtins": "__builtin__", "copyreg": "copy_reg", "queue": "Queue", "socketserver": "SocketServer", "configparser": "ConfigParser", "_thread": "thread", "http.cookies": "Cookie", "http.client": "httplib", "html.parser": "HTMLParser", "urllib.parse": "urlparse", "functools": "functools"}
_OLD_NAMES = {("builtins", "range"): ("__builtin__", "xrange"), ("functools", "reduce"): ("__builtin__", "reduce"), ("builtins", "chr"): ("__builtin__", "unichr"), ("builtins", "str"): ("__builtin__", "unicode"), ("builtins", "int"): ("__builtin__", "long"),
              ("itertools", "zip_longest"): ("itertools", "izip_longest"), ("builtins", "zip"): ("itertools", "izip"), ("builtins", "map"): ("itertools", "imap"), ("builtins", "filter"): ("itertools", "ifilter")}
_NEW_NAMES = {v: k for k, v in _OLD_NAMES.items()}
_NEW = {v: k for k, v in _OLD.items()}

def _long(n):
    if n == 0: return b""
    size = (n.bit_length() >> 3) + 1
    r = n.to_bytes(size, "little", signed=True)
    if n < 0 and size > 1 and r[-1] == 0xFF and r[-2] & 0x80: r = r[:-1]
    return r
def encode_long(x): return _long(x)
def decode_long(data): return int.from_bytes(data, "little", signed=True)

def _walk(top, name):
    obj = top
    for part in name.split("."):
        if part == "<locals>": raise AttributeError(f"Can't get local attribute {name!r} on {top!r}")
        try: obj = getattr(obj, part)
        except AttributeError: raise AttributeError(f"Can't get attribute {name!r} on {top!r}") from None
    return obj
def whichmodule(obj, name):
    m = getattr(obj, "__module__", None)
    if m is not None:
        try:
            if _walk(_module(m), name) is obj: return m
        except (AttributeError, ImportError): pass
    for n, module in list(_sys.modules.items()):
        if n in ("__main__", "__mp_main__") or n[:1] == "_" or module is None: continue
        try:
            if _walk(module, name) is obj: return n
        except AttributeError: pass
    return m or "__main__"
def _module(name):
    if name not in _sys.modules: __import__(name)
    return _sys.modules[name]

_FRAME = 64 * 1024
class Pickler:
    def __init__(self, file, protocol=None, *, fix_imports=True, buffer_callback=None):
        if protocol is None: protocol = DEFAULT_PROTOCOL
        if protocol < 0: protocol = HIGHEST_PROTOCOL
        elif protocol > HIGHEST_PROTOCOL: raise ValueError(f"pickle protocol must be <= {HIGHEST_PROTOCOL}")
        if buffer_callback is not None and protocol < 5: raise ValueError("buffer_callback needs protocol >= 5")
        if not hasattr(file, "write"): raise TypeError("file must have a 'write' attribute")
        self._file, self.proto, self.bin, self.fix_imports, self._callback = file, int(protocol), protocol >= 1, fix_imports and protocol < 3, buffer_callback
        self.memo, self.fast = {}, False
        self._framing, self._frame = False, bytearray()
    def clear_memo(self): self.memo.clear()
    def persistent_id(self, obj): return None
    def reducer_override(self, obj): return NotImplemented

    # ---- output in frames (protocol 4+)
    def _w(self, b):
        self._frame += b
    def _flush(self):
        f = self._frame
        if self._framing and len(f) >= 4: self._file.write(b"\x95" + _s.pack("<Q", len(f)) + bytes(f))
        elif f: self._file.write(bytes(f))
        self._frame = bytearray()
    def dump(self, obj):
        self._framing, self._frame = False, bytearray()
        if self.proto >= 2: self._w(b"\x80" + bytes([self.proto])); self._flush()
        self._framing = self.proto >= 4
        self.save(obj)
        self._w(b".")
        self._flush()
        self._framing = False
    def _big(self, head, data):
        if self._framing and len(data) >= _FRAME:
            self._flush()
            self._file.write(head)
            self._file.write(data)
        else: self._w(head + data)
    def memoize(self, obj):
        if self.fast: return
        i = len(self.memo)
        self.memo[id(obj)] = i, obj
        if self.proto >= 4: self._w(b"\x94")
        elif self.bin: self._w(b"q" + bytes([i]) if i < 256 else b"r" + _s.pack("<I", i))
        else: self._w(b"p%d\n" % i)
    def _get(self, i): self._w((b"h" + bytes([i]) if i < 256 else b"j" + _s.pack("<I", i)) if self.bin else b"g%d\n" % i)

    def save(self, obj, save_persistent_id=True):
        if self._framing and len(self._frame) >= _FRAME: self._flush()
        if save_persistent_id:
            pid = self.persistent_id(obj)
            if pid is not None:
                if self.bin: self.save(pid, False); self._w(b"Q")
                else:
                    try: self._w(b"P" + str(pid).encode("ascii") + b"\n")
                    except UnicodeEncodeError: raise PicklingError("persistent IDs in protocol 0 must be ASCII strings") from None
                return
        t = type(obj)
        if t in _SIMPLE: _SIMPLE[t](self, obj); return
        x = self.memo.get(id(obj))
        if x is not None: self._get(x[0]); return
        r = self.reducer_override(obj)
        if r is NotImplemented:
            f = _SAVE.get(t)
            if f is not None: f(self, obj); return
            f = getattr(self, "dispatch_table", dispatch_table).get(t)
            if f is not None: r = f(obj)
            elif isinstance(obj, type): self._save_type(obj); return
            else:
                f = getattr(obj, "__reduce_ex__", None)
                r = f(self.proto) if f is not None else _reduce_any(obj, self.proto)
        if isinstance(r, str): self.save_global(obj, r); return
        if not isinstance(r, tuple): raise PicklingError(f"__reduce__ must return a string or tuple, not {type(r).__name__}")
        if not 2 <= len(r) <= 6: raise PicklingError("tuple returned by __reduce__ must contain 2 through 6 elements")
        self.save_reduce(*r, obj=obj)

    def save_reduce(self, func, args, state=None, listitems=None, dictitems=None, state_setter=None, *, obj=None):
        if not isinstance(args, tuple): raise PicklingError(f"second item of the tuple returned by __reduce__ must be a tuple, not {type(args).__name__}")
        if not callable(func): raise PicklingError(f"first item of the tuple returned by __reduce__ must be callable, not {type(func).__name__}")
        name = getattr(func, "__name__", "")
        if self.proto >= 2 and name == "__newobj_ex__":
            cls, a, kw = args
            if self.proto >= 4: self.save(cls); self.save(a); self.save(kw); self._w(b"\x92")
            else:
                from functools import partial
                self.save(partial(cls.__new__, cls, *a, **kw)); self.save(()); self._w(b"R")
        elif self.proto >= 2 and name == "__newobj__":
            self.save(args[0])
            self.save(args[1:])
            self._w(b"\x81")
        else: self.save(func); self.save(args); self._w(b"R")
        if obj is not None:
            if id(obj) in self.memo: self._w(b"0"); self._get(self.memo[id(obj)][0])
            else: self.memoize(obj)
        if listitems is not None: self._appends(list(listitems))
        if dictitems is not None: self._setitems(list(dictitems))
        if state is not None:
            if state_setter is None: self.save(state); self._w(b"b")
            else: self.save(state_setter); self.save(obj); self.save(state); self._w(b"\x86R0")

    def _appends(self, items):
        if not self.bin:
            for x in items: self.save(x); self._w(b"a")
        elif len(items) == 1: self.save(items[0]); self._w(b"a")
        else:
            for i in range(0, len(items), 1000):
                self._w(b"(")
                for x in items[i:i + 1000]: self.save(x)
                self._w(b"e")
    def _setitems(self, items):
        if not self.bin or len(items) == 1:
            for k, v in items: self.save(k); self.save(v); self._w(b"s")
        else:
            for i in range(0, len(items), 1000):
                self._w(b"(")
                for k, v in items[i:i + 1000]: self.save(k); self.save(v)
                self._w(b"u")

    def _none(self, obj): self._w(b"N")
    def _bool(self, obj): self._w((b"\x88" if obj else b"\x89") if self.proto >= 2 else b"I01\n" if obj else b"I00\n")
    def _int(self, n):
        if self.bin:
            if n >= 0:
                if n < 256: self._w(b"K" + bytes([n])); return
                if n < 65536: self._w(b"M" + _s.pack("<H", n)); return
            if -0x80000000 <= n <= 0x7FFFFFFF: self._w(b"J" + _s.pack("<i", n)); return
        if self.proto >= 2:
            b = _long(n)
            self._w((b"\x8a" + bytes([len(b)]) if len(b) < 256 else b"\x8b" + _s.pack("<i", len(b))) + b)
        elif -0x80000000 <= n <= 0x7FFFFFFF: self._w(b"I%d\n" % n)
        else: self._w(b"L%dL\n" % n)
    def _float(self, x): self._w(b"G" + _s.pack(">d", x) if self.bin else b"F" + repr(x).encode() + b"\n")
    def _bytes(self, b):
        if self.proto < 3:
            if not b: self.save_reduce(bytes, (), obj=b)
            else:
                import codecs
                self.save_reduce(codecs.encode, (b.decode("latin1"), "latin1"), obj=b)
            return
        n = len(b)
        if n < 256: self._w(b"C" + bytes([n]) + b)
        elif n > 0xFFFFFFFF and self.proto >= 4: self._big(b"\x8e" + _s.pack("<Q", n), b)
        else: self._big(b"B" + _s.pack("<I", n), b)
        self.memoize(b)
    def _bytearray(self, b):
        if self.proto < 5:
            if b: self.save_reduce(bytearray, (bytes(b),), obj=b)
            else: self.save_reduce(bytearray, (), obj=b)
            return
        self._big(b"\x96" + _s.pack("<Q", len(b)), bytes(b))
        self.memoize(b)
    def _str(self, s):
        if self.bin:
            b = s.encode("utf-8", "surrogatepass")
            n = len(b)
            if n < 256 and self.proto >= 4: self._w(b"\x8c" + bytes([n]) + b)
            elif n > 0xFFFFFFFF and self.proto >= 4: self._big(b"\x8d" + _s.pack("<Q", n), b)
            else: self._big(b"X" + _s.pack("<I", n), b)
        else:
            for a, r in (("\\", "\\u005c"), ("\0", "\\u0000"), ("\n", "\\u000a"), ("\r", "\\u000d"), ("\x1a", "\\u001a")): s2 = s = s.replace(a, r)
            self._w(b"V" + "".join([c if ord(c) < 256 else f"\\u{ord(c):04x}" if ord(c) < 65536 else f"\\U{ord(c):08x}" for c in s]).encode("latin1") + b"\n")
    def _save_str(self, s): self._str(s); self.memoize(s)
    def _tuple(self, t):
        n = len(t)
        if not n: self._w(b")" if self.bin else b"(t"); return
        small = n <= 3 and self.proto >= 2
        if not small: self._w(b"(")
        for x in t: self.save(x)
        if id(t) in self.memo:                  # the tuple contains itself
            self._w(b"0" * n if small else b"1" if self.bin else b"0" * (n + 1))
            self._get(self.memo[id(t)][0])
            return
        self._w(b"\x85\x86\x87"[n - 1:n] if small else b"t")
        self.memoize(t)
    def _list(self, l):
        self._w(b"]" if self.bin else b"(l")
        self.memoize(l)
        self._appends(l)
    def _dict(self, d):
        self._w(b"}" if self.bin else b"(d")
        self.memoize(d)
)VX", R"VX(        self._setitems(list(d.items()))
    def _set(self, s):
        if self.proto < 4: self.save_reduce(set, (list(s),), obj=s); return
        self._w(b"\x8f")
        self.memoize(s)
        items = list(s)
        for i in range(0, len(items), 1000):
            self._w(b"(")
            for x in items[i:i + 1000]: self.save(x)
            self._w(b"\x90")
    def _frozenset(self, s):
        if self.proto < 4: self.save_reduce(frozenset, (list(s),), obj=s); return
        self._w(b"(")
        for x in s: self.save(x)
        if id(s) in self.memo: self._w(b"1"); self._get(self.memo[id(s)][0]); return
        self._w(b"\x91")
        self.memoize(s)
    def _buffer(self, obj):
        if self.proto < 5: raise PicklingError("PickleBuffer can only be pickled with protocol >= 5")
        m = obj.raw()
        if self._callback is None or self._callback(obj):
            b = m.tobytes()
            self._bytes(b) if m.readonly else self._bytearray(bytearray(b))
        else: self._w(b"\x97" + (b"\x98" if m.readonly else b""))
    def _save_type(self, obj):
        for v, n in ((None, "NoneType"), (NotImplemented, "NotImplementedType"), (Ellipsis, "ellipsis")):
            if obj is type(v): self.save_reduce(type, (v,), obj=obj); return
        self.save_global(obj)
    def save_global(self, obj, name=None, _memo=True):
        if name is None: name = getattr(obj, "__qualname__", None) or obj.__name__
        module = whichmodule(obj, name)
        try: found = _walk(_module(module), name)
        except (ImportError, KeyError, AttributeError): raise PicklingError(f"Can't pickle {obj!r}: it's not found as {module}.{name}") from None
        if found is not obj: raise PicklingError(f"Can't pickle {obj!r}: it's not the same object as {module}.{name}")
        if self.proto >= 2 and (code := _extension_registry.get((module, name))) is not None:
            self._w(b"\x82" + bytes([code]) if code < 256 else b"\x83" + _s.pack("<H", code) if code < 65536 else b"\x84" + _s.pack("<i", code))
            return
        if self.proto >= 4: self.save(module); self.save(name); self._w(b"\x93")
        elif "." in name:
            first, *rest = name.split(".")
            for _ in rest:
                self.save(getattr)
                if self.proto < 2: self._w(b"(")
            self.save_global(_walk(_module(module), first), first, False)
            for part in rest:
                self.save(part)
                self._w(b"tR" if self.proto < 2 else b"\x86R")
        else:
            if self.fix_imports:
                if (module, name) in _OLD_NAMES: module, name = _OLD_NAMES[module, name]
                else: module = _OLD.get(module, module)
            self._w(b"c" + module.encode() + b"\n" + name.encode() + b"\n")
        if _memo: self.memoize(obj)
P = Pickler
_SIMPLE = {type(None): P._none, bool: P._bool, int: P._int, float: P._float}
_SAVE = {str: P._save_str, bytes: P._bytes, bytearray: P._bytearray, tuple: P._tuple, list: P._list, dict: P._dict, set: P._set, frozenset: P._frozenset, PickleBuffer: P._buffer,
         type(lambda: 0): P.save_global, type(len): P.save_global, type(NotImplemented): lambda self, o: self.save_global(o, "NotImplemented"), type(Ellipsis): lambda self, o: self.save_global(o, "Ellipsis")}

_MARK = object()
class Unpickler:
    def __init__(self, file, *, fix_imports=True, encoding="ASCII", errors="strict", buffers=None):
        self._file, self.fix_imports, self.encoding, self.errors = file, fix_imports, encoding, errors
        self._buffers = iter(buffers) if buffers is not None else None
        self.memo, self.proto = {}, 0
        self._data, self._at = b"", 0
    def persistent_load(self, pid): raise UnpicklingError("unsupported persistent id encountered")
    def find_class(self, module, name):
        if self.proto < 3 and self.fix_imports:
            if (module, name) in _NEW_NAMES: module, name = _NEW_NAMES[module, name]
            else: module = _NEW.get(module, module)
        return _walk(_module(module), name) if self.proto >= 4 else getattr(_module(module), name)
    def _read(self, n):
        d, i = self._data, self._at
        if i + n <= len(d):
            self._at = i + n
            return d[i:i + n]
        out = d[i:]
        self._data, self._at = b"", 0
        out += self._file.read(n - len(out))
        if len(out) < n: raise (EOFError("Ran out of input") if not out else UnpicklingError("pickle data was truncated"))
        return out
    def _line(self):
        d, i = self._data, self._at
        j = d.find(b"\n", i)
        if j >= 0:
            self._at = j + 1
            return d[i:j]
        out = d[i:] + self._file.readline()
        self._data, self._at = b"", 0
        if out[-1:] != b"\n": raise UnpicklingError("pickle data was truncated")
        return out[:-1]
    def _to_mark(self):
        items, self._stack = self._stack, self._meta.pop() if self._meta else self._no_mark()
        return items
    def _no_mark(self): raise UnpicklingError("could not find MARK")
    def load(self):
        if not hasattr(self, "_file"): raise UnpicklingError(f"Unpickler.__init__() was not called by {type(self).__name__}.__init__()")
        self._stack, self._meta, self.proto = [], [], 0
        ops, read = _LOAD, self._read
        while True:
            c = read(1)[0]
            f = ops.get(c)
            if f is None:
                if c == 46:
                    if not self._stack: raise UnpicklingError("unpickling stack underflow")
                    return self._stack.pop()
                raise UnpicklingError(f"invalid load key, '{chr(c)}'." if 32 <= c < 127 else f"invalid load key, '\\x{c:02x}'.")
            try: f(self)
            except IndexError: raise UnpicklingError("unpickling stack underflow") from None
    def _push(self, x): self._stack.append(x)
    def _u(self, fmt, n): return _s.unpack(fmt, self._read(n))[0]
    def _text(self, b): return b if self.encoding == "bytes" else b.decode(self.encoding, self.errors)
    def _proto(self):
        self.proto = self._read(1)[0]
        if self.proto > HIGHEST_PROTOCOL: raise ValueError(f"unsupported pickle protocol: {self.proto}")
    def _frame(self):
        n = self._u("<Q", 8)
        if self._at < len(self._data): return               # the whole pickle is in memory
        self._data, self._at = self._file.read(n), 0
        if len(self._data) < n: raise UnpicklingError("pickle exhausted before end of frame")
    def _mark(self): self._meta.append(self._stack); self._stack = []
    def _int(self):
        t = self._line()
        self._push(False if t == b"00" else True if t == b"01" else int(t, 0))
    def _long(self):
        t = self._line()
        self._push(int(t[:-1] if t[-1:] == b"L" else t, 0))
    def _long1(self): self._push(decode_long(self._read(self._read(1)[0])))
    def _long4(self):
        n = self._u("<i", 4)
        if n < 0: raise UnpicklingError("LONG pickle has negative byte count")
        self._push(decode_long(self._read(n)))
    def _string(self):
        t = self._line()
        if len(t) < 2 or t[:1] != t[-1:] or t[:1] not in b"\"'": raise UnpicklingError("the STRING opcode argument must be quoted")
        import codecs
        self._push(self._text(codecs.escape_decode(t[1:-1])[0]))
    def _get(self, i):
        try: self._push(self.memo[i])
        except KeyError: raise UnpicklingError(f"Memo value not found at index {i}") from None
    def _global(self): self._push(self.find_class(self._line().decode(), self._line().decode()))
    def _stack_global(self):
        name, module = self._stack.pop(), self._stack.pop()
        if type(name) is not str or type(module) is not str: raise UnpicklingError("STACK_GLOBAL requires str")
        self._push(self.find_class(module, name))
    def _ext(self, code):
        if code not in _inverted_registry:
            if code <= 0: raise UnpicklingError("EXT specifies code <= 0")
            raise ValueError(f"unregistered extension code {code}")
        self._push(self.find_class(*_inverted_registry[code]))
    def _reduce(self):
        a = self._stack.pop()
        self._stack[-1] = self._stack[-1](*a)
    def _newobj(self):
        a = self._stack.pop()
        cls = self._stack.pop()
        self._push(cls.__new__(cls, *a))
    def _newobj_ex(self):
        kw, a, cls = self._stack.pop(), self._stack.pop(), self._stack.pop()
        self._push(cls.__new__(cls, *a, **kw))
    def _instance(self, cls, a): self._push(cls(*a) if a or not isinstance(cls, type) or hasattr(cls, "__getinitargs__") else cls.__new__(cls))
    def _obj(self): a = self._to_mark(); self._instance(a[0], a[1:])
    def _inst(self): cls = self.find_class(self._line().decode("ascii"), self._line().decode("ascii")); self._instance(cls, self._to_mark())
    def _build(self): state = self._stack.pop(); _restore(self._stack[-1], state)
    def _appends(self):
        items = self._to_mark()
        x = self._stack[-1]
        if hasattr(x, "extend"): x.extend(items)
        else:
            for i in items: x.append(i)
    def _append(self): v = self._stack.pop(); self._stack[-1].append(v)
    def _setitem(self): v, k = self._stack.pop(), self._stack.pop(); self._stack[-1][k] = v
    def _setitems(self):
        items = self._to_mark()
        d = self._stack[-1]
        for i in range(0, len(items), 2): d[items[i]] = items[i + 1]
    def _additems(self):
        items = self._to_mark()
        s = self._stack[-1]
        if isinstance(s, set): s.update(items)
        else:
            for x in items: s.add(x)
    def _dict(self): i = self._to_mark(); self._push({i[k]: i[k + 1] for k in range(0, len(i), 2)})
    def _last(self, n): x = tuple(self._stack[-n:]); self._stack[-n:] = [x]
    def _pop(self):
        if self._stack: self._stack.pop()
        else: self._to_mark()
    def _next_buffer(self):
        if self._buffers is None: raise UnpicklingError("pickle stream refers to out-of-band data but no *buffers* argument was given")
        try: self._push(next(self._buffers))
        except StopIteration: raise UnpicklingError("not enough out-of-band buffers") from None
    def _readonly(self): self._stack[-1] = memoryview(self._stack[-1]).toreadonly()
    def _put(self, i):
        if i < 0: raise ValueError("negative PUT argument")
        self.memo[i] = self._stack[-1]
_LOAD = {ord(k): f for k, f in {
    "\x80": Unpickler._proto, "\x95": Unpickler._frame, "(": Unpickler._mark, "N": lambda s: s._push(None), "\x88": lambda s: s._push(True), "\x89": lambda s: s._push(False),
    "I": Unpickler._int, "L": Unpickler._long, "\x8a": Unpickler._long1, "\x8b": Unpickler._long4, "K": lambda s: s._push(s._read(1)[0]), "M": lambda s: s._push(s._u("<H", 2)), "J": lambda s: s._push(s._u("<i", 4)),
    "F": lambda s: s._push(float(s._line())), "G": lambda s: s._push(s._u(">d", 8)), "S": Unpickler._string, "T": lambda s: s._push(s._text(s._read(s._u("<i", 4)))), "U": lambda s: s._push(s._text(s._read(s._read(1)[0]))),
    "B": lambda s: s._push(s._read(s._u("<I", 4))), "C": lambda s: s._push(s._read(s._read(1)[0])), "\x8e": lambda s: s._push(s._read(s._u("<Q", 8))), "\x96": lambda s: s._push(bytearray(s._read(s._u("<Q", 8)))),
    "V": lambda s: s._push(s._line().decode("raw-unicode-escape")), "X": lambda s: s._push(s._read(s._u("<I", 4)).decode("utf-8", "surrogatepass")), "\x8c": lambda s: s._push(s._read(s._read(1)[0]).decode("utf-8", "surrogatepass")), "\x8d": lambda s: s._push(s._read(s._u("<Q", 8)).decode("utf-8", "surrogatepass")),
    ")": lambda s: s._push(()), "t": lambda s: s._push(tuple(s._to_mark())), "\x85": lambda s: s._last(1), "\x86": lambda s: s._last(2), "\x87": lambda s: s._last(3), "]": lambda s: s._push([]), "l": lambda s: s._push(s._to_mark()),
)VX", R"VX(    "}": lambda s: s._push({}), "d": Unpickler._dict, "\x8f": lambda s: s._push(set()), "\x91": lambda s: s._push(frozenset(s._to_mark())), "a": Unpickler._append, "e": Unpickler._appends, "s": Unpickler._setitem, "u": Unpickler._setitems, "\x90": Unpickler._additems,
    "0": Unpickler._pop, "1": lambda s: s._to_mark(), "2": lambda s: s._push(s._stack[-1]), "g": lambda s: s._get(int(s._line())), "h": lambda s: s._get(s._read(1)[0]), "j": lambda s: s._get(s._u("<I", 4)),
    "p": lambda s: s._put(int(s._line())), "q": lambda s: s._put(s._read(1)[0]), "r": lambda s: s._put(s._u("<I", 4)), "\x94": lambda s: s.memo.__setitem__(len(s.memo), s._stack[-1]),
    "c": Unpickler._global, "\x93": Unpickler._stack_global, "\x82": lambda s: s._ext(s._read(1)[0]), "\x83": lambda s: s._ext(s._u("<H", 2)), "\x84": lambda s: s._ext(s._u("<i", 4)),
    "R": Unpickler._reduce, "\x81": Unpickler._newobj, "\x92": Unpickler._newobj_ex, "o": Unpickler._obj, "i": Unpickler._inst, "b": Unpickler._build,
    "P": lambda s: s._push(s.persistent_load(s._line().decode("ascii"))), "Q": lambda s: s._push(s.persistent_load(s._stack.pop())), "\x97": Unpickler._next_buffer, "\x98": Unpickler._readonly}.items()}

def dump(obj, file, protocol=None, *, fix_imports=True, buffer_callback=None): Pickler(file, protocol, fix_imports=fix_imports, buffer_callback=buffer_callback).dump(obj)
def dumps(obj, protocol=None, *, fix_imports=True, buffer_callback=None):
    from io import BytesIO
    f = BytesIO()
    Pickler(f, protocol, fix_imports=fix_imports, buffer_callback=buffer_callback).dump(obj)
    return f.getvalue()
def load(file, *, fix_imports=True, encoding="ASCII", errors="strict", buffers=None): return Unpickler(file, fix_imports=fix_imports, encoding=encoding, errors=errors, buffers=buffers).load()
def loads(data, /, *, fix_imports=True, encoding="ASCII", errors="strict", buffers=None):
    if isinstance(data, str): raise TypeError("a bytes-like object is required, not 'str'")
    from io import BytesIO
    u = Unpickler(BytesIO(b""), fix_imports=fix_imports, encoding=encoding, errors=errors, buffers=buffers)
    u._data = bytes(data)
    return u.load()
_Pickler, _Unpickler, _dumps, _loads = Pickler, Unpickler, dumps, loads
)VX", nullptr};
const char* const M79[] = {R"VX(import io as _io
def pprint(object, stream=None, indent=1, width=80, depth=None, *, compact=False, sort_dicts=True, underscore_numbers=False): PrettyPrinter(indent, width, depth, stream, compact=compact, sort_dicts=sort_dicts, underscore_numbers=underscore_numbers).pprint(object)
def pp(object, *args, sort_dicts=False, **kw): pprint(object, *args, sort_dicts=sort_dicts, **kw)
def pformat(object, indent=1, width=80, depth=None, *, compact=False, sort_dicts=True, underscore_numbers=False): return PrettyPrinter(indent, width, depth, compact=compact, sort_dicts=sort_dicts, underscore_numbers=underscore_numbers).pformat(object)
def saferepr(object): return PrettyPrinter()._repr(object, set(), 0)
def isreadable(object): return "<" not in saferepr(object)
def isrecursive(object): return "<Recursion on" in saferepr(object)
def _safe_sort(items):
    try: return sorted(items)
    except TypeError: return sorted(items, key=lambda k: (str(type(k)), str(k)))
class PrettyPrinter:
    def __init__(self, indent=1, width=80, depth=None, stream=None, *, compact=False, sort_dicts=True, underscore_numbers=False):
        if indent < 0: raise ValueError("indent must be >= 0")
        if depth is not None and depth <= 0: raise ValueError("depth must be > 0")
        if not width: raise ValueError("width must be != 0")
        self._ind, self._width, self._depth, self._stream, self._compact, self._sort, self._under = indent, width, depth, stream, compact, sort_dicts, underscore_numbers
    def pprint(self, object):
        import sys
        (self._stream or sys.stdout).write(self.pformat(object) + "\n")
    def pformat(self, object):
        out = _io.StringIO()
        self._format(object, out, 0, 0, set(), 0)
        return out.getvalue()
    def isrecursive(self, o): return isrecursive(o)
    def isreadable(self, o): return isreadable(o)
    def format(self, object, context, maxlevels, level):
        r = self._repr(object, set(context), level)
        return r, "<" not in r, "<Recursion on" in r
    def _keys(self, d): return [(k, d[k]) for k in _safe_sort(d)] if self._sort else list(d.items())
    def _repr(self, o, seen, level):
        t = type(o).__repr__
        if isinstance(o, dict) and t is dict.__repr__ or isinstance(o, (list, tuple)) and t in (list.__repr__, tuple.__repr__):
            if not o: return "{}" if isinstance(o, dict) else "[]" if isinstance(o, list) else "()"
            if self._depth and level >= self._depth: return "{...}" if isinstance(o, dict) else "[...]" if isinstance(o, list) else "(...)"
            if id(o) in seen: return f"<Recursion on {type(o).__name__} with id={id(o)}>"
            seen = seen | {id(o)}
            if isinstance(o, dict): return "{" + ", ".join([self._part(k, seen, level + 1) + ": " + self._part(v, seen, level + 1) for k, v in self._keys(o)]) + "}"
            s = ", ".join([self._part(x, seen, level + 1) for x in o])
            return "[" + s + "]" if isinstance(o, list) else "(" + s + ("," if len(o) == 1 else "") + ")"
        if self._under and type(o) is int: return f"{o:_d}"
        return repr(o)
    def _part(self, x, seen, level):
        r = self.format(x, seen, self._depth, level)[0] if type(self).format is not PrettyPrinter.format else self._repr(x, seen, level)
        return r
    def _format(self, o, out, at, allowance, seen, level):
        if id(o) in seen:
            out.write(f"<Recursion on {type(o).__name__} with id={id(o)}>")
            return
        r = self._part(o, set(seen), level)
        if len(r) <= self._width - at - allowance:
            out.write(r)
            return
        inner, level = seen | {id(o)}, level + 1
        t, name = type(o).__repr__, type(o).__name__
        fields = getattr(type(o), "__dataclass_fields__", None)
        if isinstance(o, dict) and t is dict.__repr__:
            if not o: out.write(r)
            else:
                out.write("{" + " " * (self._ind - 1))
                items, a = self._keys(o), at + self._ind
                for i, (k, v) in enumerate(items):
                    s = self._part(k, inner, level)
                    out.write(s + ": ")
                    last = i == len(items) - 1
                    self._format(v, out, a + len(s) + 2, allowance + 1 if last else 1, inner, level)
                    if not last: out.write(",\n" + " " * a)
                out.write("}")
        elif name == "OrderedDict" and o:
            out.write(name + "(")
            self._format([(k, v) for k, v in o.items()], out, at + len(name) + 1, allowance + 1, inner, level) if False else self._items(o.items(), out, at + len(name) + 1, allowance + 1, inner, level)
            out.write(")")
        elif name in ("defaultdict", "Counter", "UserDict", "mappingproxy", "deque") and o:
            head = {"defaultdict": lambda: f"defaultdict({self._part(o.default_factory, inner, level)},\n" + " " * (at + 12), "Counter": lambda: "Counter(", "mappingproxy": lambda: "mappingproxy(", "deque": lambda: "deque("}.get(name, lambda: "")()
            out.write(head)
            a = at + (12 if name == "defaultdict" else len(head))
            if name == "Counter":
                saved, self._sort = self._sort, False
                self._format(dict(o.most_common()), out, a, allowance + 1, inner, level)
                self._sort = saved
            elif name == "deque": self._format(list(o), out, a, allowance + 1, inner, level)
            else: self._format(dict(o), out, a, allowance + 1, inner, level)
            out.write(")" if head else "")
        elif isinstance(o, (list, tuple)) and t in (list.__repr__, tuple.__repr__) or isinstance(o, (set, frozenset)) and t in (set.__repr__, frozenset.__repr__):
            if not o:
                out.write(r)
                return
            if isinstance(o, list): a, b, items = "[", "]", o
            elif isinstance(o, tuple): a, b, items = "(", ",)" if len(o) == 1 else ")", o
            else: a, b, items = ("{", "}", _safe_sort(o)) if type(o) is set else (name + "({", "})", _safe_sort(o))
            out.write(a)
            self._seq(items, out, at + len(a) - 1, allowance + len(b), inner, level)
            out.write(b)
        elif isinstance(o, str) and t is str.__repr__ and o: self._str(o, out, at, allowance, level)
        elif isinstance(o, bytes) and t is bytes.__repr__ and len(o) > 4: self._bytes(o, out, at, allowance, level)
        elif name == "SimpleNamespace" or fields is not None and getattr(type(o), "__dataclass_params__", None) is not None and getattr(t, "__dataclass_repr__", False):
            name = "namespace" if fields is None else type(o).__qualname__
            out.write(name + "(")
            items, a = [(f.name, getattr(o, f.name)) for f in fields.values() if f.repr] if fields is not None else list(o.__dict__.items()), at + len(name) + 1
            for i, (k, v) in enumerate(items):
                out.write(k + "=")
                last = i == len(items) - 1
                self._format(v, out, a + len(k) + 1, allowance + 1 if last else 1, inner, level)
                if not last: out.write(",\n" + " " * a)
            out.write(")")
        else: out.write(r)
    def _items(self, items, out, at, allowance, seen, level):
        items = list(items)
        out.write("[")
        a = at + self._ind
        for i, (k, v) in enumerate(items):
            s, last = self._part(k, seen, level), i == len(items) - 1
            out.write("(" + s + ", ")
            self._format(v, out, a + len(s) + 3, allowance + 1 if last else 1, seen, level)
            out.write(")" if last else "),\n" + " " * a)
        out.write("]")
    def _seq(self, items, out, at, allowance, seen, level):
        at += self._ind
        if self._ind > 1: out.write(" " * (self._ind - 1))
        room = width = self._width - at + 1
        items, first = list(items), True
        for i, x in enumerate(items):
            last = i == len(items) - 1
            if last: room, width = room - allowance, width - allowance
            if self._compact:
                s = self._part(x, seen, level)
                w = len(s) + 2
                if room < w:
                    room = width
                    if not first: out.write(",\n" + " " * at)
                    first = True
                if room >= w:
                    room -= w
                    out.write(s if first else ", " + s)
                    first = False
                    continue
            elif not first: out.write(",\n" + " " * at)
            first = False
            self._format(x, out, at, allowance if last else 1, seen, level)
    def _str(self, o, out, at, allowance, level):
        import re
        chunks, lines = [], o.splitlines(True)
        if level == 1: at, allowance = at + 1, allowance + 1
        width = room = self._width - at
        r = ""
        for i, line in enumerate(lines):
            r = repr(line)
            if i == len(lines) - 1: room -= allowance
            if len(r) <= room: chunks.append(r)
            else:
                parts = re.findall(r"\S*\s*", line)
                if parts and not parts[-1]: parts.pop()
                room2, cur = width, ""
                for j, p in enumerate(parts):
                    if j == len(parts) - 1 and i == len(lines) - 1: room2 -= allowance
                    if len(repr(cur + p)) > room2:
                        if cur: chunks.append(repr(cur))
                        cur = p
                    else: cur += p
                if cur: chunks.append(repr(cur))
        if len(chunks) == 1: out.write(r)
        else:
            out.write(("(" if level == 1 else "") + ("\n" + " " * at).join(chunks) + (")" if level == 1 else ""))
    def _bytes(self, o, out, at, allowance, level):
        p = level == 1
        if p: at, allowance = at + 1, allowance + 1
        width, cur, last, chunks = self._width - at, b"", len(o) // 4 * 4, []
        for i in range(0, len(o), 4):
            c = o[i:i + 4]
            if i == last: width -= allowance
            if len(repr(cur + c)) > width:
                if cur: chunks.append(repr(cur))
                cur = c
            else: cur += c
        if cur: chunks.append(repr(cur))
        out.write(("(" if p else "") + ("\n" + " " * at).join(chunks) + (")" if p else ""))
)VX", nullptr};
const char* const M80[] = {R"VX(# profile: standard
import threading, heapq as _h
from collections import deque as _deque
from time import monotonic as _now
class Empty(Exception): pass
class Full(Exception): pass
class ShutDown(Exception): pass
class Queue:
    def __init__(self, maxsize=0):
        self.maxsize, self.mutex = maxsize, threading.Lock()
        self.not_empty, self.not_full, self.all_tasks_done = [threading.Condition(self.mutex) for _ in range(3)]
        self.unfinished_tasks, self.is_shutdown = 0, False
        self._init(maxsize)
    def __class_getitem__(cls, i): return cls
    def _init(self, n): self.queue = _deque()
    def _qsize(self): return len(self.queue)
    def _put(self, x): self.queue.append(x)
    def _get(self): return self.queue.popleft()
    def qsize(self):
        with self.mutex: return self._qsize()
    def empty(self): return self.qsize() == 0
    def full(self): return 0 < self.maxsize <= self.qsize()
    def put(self, x, block=True, timeout=None):
        if timeout is not None and timeout < 0: raise ValueError("'timeout' must be a non-negative number")
        with self.not_full:
            room = lambda: self.is_shutdown or self.maxsize <= 0 or self._qsize() < self.maxsize
            if not room() and (not block or not self.not_full.wait_for(room, timeout)): raise Full
            if self.is_shutdown: raise ShutDown
            self._put(x)
            self.unfinished_tasks += 1
            self.not_empty.notify()
    def get(self, block=True, timeout=None):
        if timeout is not None and timeout < 0: raise ValueError("'timeout' must be a non-negative number")
        with self.not_empty:
            some = lambda: self.is_shutdown or self._qsize() > 0
            if not some() and (not block or not self.not_empty.wait_for(some, timeout)): raise Empty
            if not self._qsize(): raise ShutDown
            x = self._get()
            self.not_full.notify()
            return x
    def put_nowait(self, x): self.put(x, False)
    def get_nowait(self): return self.get(False)
    def task_done(self):
        with self.all_tasks_done:
            if self.unfinished_tasks <= 0: raise ValueError("task_done() called too many times")
            self.unfinished_tasks -= 1
            if not self.unfinished_tasks: self.all_tasks_done.notify_all()
    def join(self):
        with self.all_tasks_done: self.all_tasks_done.wait_for(lambda: not self.unfinished_tasks)
    def shutdown(self, immediate=False):
        with self.mutex:
            self.is_shutdown = True
            if immediate:
                self.unfinished_tasks -= min(self.unfinished_tasks, self._qsize())
                while self._qsize(): self._get()
                self.all_tasks_done.notify_all()
            self.not_empty.notify_all()
            self.not_full.notify_all()
class PriorityQueue(Queue):
    def _init(self, n): self.queue = []
    def _put(self, x): _h.heappush(self.queue, x)
    def _get(self): return _h.heappop(self.queue)
class LifoQueue(Queue):
    def _init(self, n): self.queue = []
    def _get(self): return self.queue.pop()
SimpleQueue = Queue
)VX", nullptr};
const char* const M81[] = {R"VX(import re
def decodestring(s, header=False):
    s = s.encode() if isinstance(s, str) else s
    if header: s = s.replace(b"_", b" ")
    s = re.sub(rb"[ \t]*=[ \t]*\r?\n", b"", s) if True else s
    out, i = bytearray(), 0
    while i < len(s):
        if s[i] == 61 and re.match(rb"[0-9A-Fa-f]{2}", s[i + 1:i + 3]):
            out.append(int(s[i + 1:i + 3], 16))
            i += 3
        else:
            out.append(s[i])
            i += 1
    return bytes(out)
def encodestring(s, quotetabs=False, header=False):
    out = []
    for line in s.split(b"\n"):
        cur = ""
        for k, b in enumerate(line):
            c = chr(b) if 33 <= b <= 126 and b != 61 or b in (9, 32) and k < len(line) - 1 and not quotetabs else f"={b:02X}"
            if len(cur) + len(c) > 75:
                out.append(cur + "=\n")
                cur = ""
            cur += c
        out.append(cur + "\n")
    return "".join(out)[:-1].encode()
)VX", nullptr};
const char* const M82[] = {R"VX(import enum as _enum
class RegexFlag(_enum.IntFlag):
    NOFLAG, IGNORECASE, LOCALE, MULTILINE, DOTALL, UNICODE, VERBOSE, DEBUG, ASCII = 0, 2, 4, 8, 16, 32, 64, 128, 256
    I, L, M, S, U, X, A = 2, 4, 8, 16, 32, 64, 256
    def __repr__(self):
        names = [f"re.{n}" for n, b in (("IGNORECASE", 2), ("LOCALE", 4), ("MULTILINE", 8), ("DOTALL", 16), ("UNICODE", 32), ("VERBOSE", 64), ("DEBUG", 128), ("ASCII", 256)) if self._value_ & b]
        return "|".join(names) or "re.NOFLAG"
    __str__ = __repr__
NOFLAG, I, L, M, S, U, X, A = [RegexFlag(n) for n in (0, 2, 4, 8, 16, 32, 64, 256)]
IGNORECASE, LOCALE, MULTILINE, DOTALL, UNICODE, VERBOSE, ASCII, DEBUG, TEMPLATE, T = I, L, M, S, U, X, A, RegexFlag(128), 0, 0

class PatternError(Exception):
    def __init__(self, msg, pattern=None, pos=None):
        self.msg, self.pattern, self.pos, self.lineno, self.colno = msg, pattern, pos, None, None
        if pos is not None:
            msg = f"{msg} at position {pos}"
            if pattern is not None:
                nl = "\n" if isinstance(pattern, str) else b"\n"
                self.lineno, self.colno = pattern.count(nl, 0, pos) + 1, pos - pattern.rfind(nl, 0, pos)
                if nl in pattern: msg = f"{msg} (line {self.lineno}, column {self.colno})"
        super().__init__(msg)
PatternError.__module__ = "re"
error = PatternError
def _error(msg, pos): return PatternError(msg, _now, pos)
_now = None

class Match:
    __slots__ = ("re", "string", "_s", "pos", "endpos")
    def __init__(self, pattern, string, spans, pos, endpos): self.re, self.string, self._s, self.pos, self.endpos = pattern, string, spans, pos, endpos
    lastindex = property(lambda self: None if self._s[-1] < 0 else self._s[-1])
    @property
    def lastgroup(self):
        i = self._s[-1]
        for k, v in self.re.groupindex.items():
            if v == i: return k
    def _idx(self, g):
        if isinstance(g, str):
            i = self.re.groupindex.get(g)
            if i is None: raise IndexError("no such group")
            return i
        g = g.__index__()
        if g < 0 or g > self.re.groups: raise IndexError("no such group")
        return g
    def _one(self, g):
        i = 2 * self._idx(g)
        s, e = self._s[i], self._s[i + 1]
        return None if s < 0 or e < 0 else self.string[s:e]
    def group(self, *gs): return self._one(0) if not gs else self._one(gs[0]) if len(gs) == 1 else tuple([self._one(g) for g in gs])
    def __getitem__(self, g): return self._one(g)
    def groups(self, default=None):
        s, t = self._s, self.string
        return tuple([t[s[i]:s[i + 1]] if s[i] >= 0 and s[i + 1] >= 0 else default for i in range(2, len(s) - 1, 2)])
    def groupdict(self, default=None): return {k: default if (x := self._one(v)) is None else x for k, v in self.re.groupindex.items()}
    def start(self, g=0): return self._s[2 * self._idx(g)] if self._s[2 * self._idx(g) + 1] >= 0 else -1
    def end(self, g=0): return self._s[2 * self._idx(g) + 1]
    def span(self, g=0): return (self.start(g), self.end(g))
    @property
    def regs(self): return tuple([(self._s[i], self._s[i + 1]) for i in range(0, len(self._s) - 1, 2)])
    def expand(self, template): return _expand(self, _template(self.re, template))
    def __copy__(self): return self
    def __deepcopy__(self, memo): return self
    def __repr__(self): return f"<re.Match object; span={self.span()}, match={self._one(0)!r}>"
    def __class_getitem__(cls, i): return cls

class Pattern:
    __slots__ = ("pattern", "flags", "groups", "groupindex", "_run", "_t")
    def __init__(self, pattern, flags=0):
        global _now
        if not isinstance(pattern, (str, bytes)): raise TypeError("first argument must be string or compiled pattern")
        flags = int(flags)
        if isinstance(pattern, str):
            if flags & 4: raise ValueError("cannot use LOCALE flag with a str pattern")
            if flags & 256 and flags & 32: raise ValueError("ASCII and UNICODE flags are incompatible")
        elif flags & 32: raise ValueError("cannot use UNICODE flag with a bytes pattern")
        _now = pattern
        self.pattern, self._t = pattern, {}
        self._run, self.groups, self.groupindex, self.flags = __re_compile(pattern, flags)
    def match(self, string, pos=0, endpos=None):
        s = self._run(0, string, pos, endpos, None)
        return None if s is None else Match(self, string, s, max(pos, 0), len(string) if endpos is None else min(endpos, len(string)))
    def search(self, string, pos=0, endpos=None):
        s = self._run(1, string, pos, endpos, None)
        return None if s is None else Match(self, string, s, max(pos, 0), len(string) if endpos is None else min(endpos, len(string)))
    def fullmatch(self, string, pos=0, endpos=None):
        s = self._run(2, string, pos, endpos, None)
        return None if s is None else Match(self, string, s, max(pos, 0), len(string) if endpos is None else min(endpos, len(string)))
    def finditer(self, string, pos=0, endpos=None): return self._iter(string, pos, endpos, self._run(3, string, pos, endpos, 16))
    def _iter(self, string, pos, endpos, found):
        end, k, n = len(string) if endpos is None else min(endpos, len(string)), max(pos, 0), 16
        while found:
            for s in found: yield Match(self, string, s, k, end)
            if len(found) < n: return
            n = 256
            found = self._run(3, string, found[-1][1], endpos, n, found[-1][0] == found[-1][1])
    def findall(self, string, pos=0, endpos=None): return self._run(4, string, pos, endpos, None)
    def split(self, string, maxsplit=0): return self._run(5, string, 0, None, maxsplit)
    def sub(self, repl, string, count=0): return self.subn(repl, string, count)[0]
    def subn(self, repl, string, count=0):
        if not callable(repl): return self._run(6, string, 0, None, max(count, 0), _template(self, repl))
        out, last, n = [], 0, 0
        for m in self.finditer(string):
            if count and n >= count: break
            out.append(string[last:m._s[0]])
            r = repl(m)
            if r: out.append(r)
            last = m._s[1]
            n += 1
        if not n: return string, 0
        out.append(string[last:])
        return (string[:0]).join(out), n
    def scanner(self, string, pos=0, endpos=None): return _Scanner(self, string, pos, endpos)
    def __eq__(self, o): return isinstance(o, Pattern) and self.pattern == o.pattern and self.flags == o.flags and type(self.pattern) is type(o.pattern)
    def __hash__(self): return hash((self.pattern, self.flags))
    def __copy__(self): return self
    def __deepcopy__(self, memo): return self
    def __reduce__(self): return _compile, (self.pattern, self.flags)
    def __class_getitem__(cls, i): return cls
    def __repr__(self):
        f = self.flags & ~32 if isinstance(self.pattern, str) else self.flags
        names = "|".join([f"re.{n}" for n, b in (("IGNORECASE", 2), ("LOCALE", 4), ("MULTILINE", 8), ("DOTALL", 16), ("VERBOSE", 64), ("DEBUG", 128), ("ASCII", 256)) if f & b])
        return f"re.compile({repr(self.pattern)[:200]}" + (f", {names})" if names else ")")
class _Scanner:
    def __init__(self, pattern, string, pos, endpos): self.pattern, self._it, self._string, self._pos, self._end = pattern, pattern.finditer(string, pos, endpos if endpos is not None else len(string)), string, pos, endpos
    def search(self): return next(self._it, None)
    def match(self):
        m = self.pattern.match(self._string, self._pos, self._end)
        if m: self._pos = m.end() if m.end() > self._pos else self._pos + 1
        return m
class Scanner:
    def __init__(self, lexicon, flags=0):
        self.lexicon = lexicon
        self._ps = [(Pattern(p, flags), a) for p, a in lexicon]
    def scan(self, string):
        out, i = [], 0
        while True:
            for p, a in self._ps:
                m = p.match(string, i)
                if m and m.end() > i: break
            else: break
            if callable(a):
                self.match = m
                a = a(self, m.group())
            if a is not None: out.append(a)
            i = m.end()
        return out, string[i:]

def _template(pattern, t):
    """Replacement text → list of texts and group numbers."""
    if t in pattern._t: return pattern._t[t]
    b = isinstance(t, (bytes, bytearray))
    if not b and not isinstance(t, str): raise TypeError(f"decoding to str: need a bytes-like object, {type(t).__name__} found" if isinstance(pattern.pattern, str) else "sequence item 0: expected a bytes-like object")
    if b is isinstance(pattern.pattern, str): raise TypeError("sequence item 1: expected str instance, bytes found" if b else "sequence item 1: expected a bytes-like object, str found")
    s = bytes(t).decode("latin-1") if b else str(t)
    out, i, n, text = [], 0, len(s), []
    def group(g, at):
        if text:
            out.append("".join(text))
            text.clear()
        if g > pattern.groups: raise PatternError(f"invalid group reference {g}", t, at)
        out.append(g)
    while i < n:
        k = s.find("\\", i)
        if k < 0:
            text.append(s[i:])
            break
        text.append(s[i:k])
        d = s[k + 1:k + 2]
        i = k + 2
        if not d: raise PatternError("bad escape (end of pattern)", t, k)
        if d == "g":
            if s[i:i + 1] != "<": raise PatternError("missing <", t, i)
            j = s.find(">", i)
            if j < 0: raise PatternError("missing >, unterminated name", t, i + 1)
            name = s[i + 1:j]
            if not name: raise PatternError("missing group name", t, i + 1)
            if name.isascii() and name.isdigit(): g = int(name)
            elif not name.isidentifier(): raise PatternError(f"bad character in group name {name!r}", t, i + 1)
            else:
                if name not in pattern.groupindex: raise IndexError(f"unknown group name {name!r}")
                g = pattern.groupindex[name]
            group(g, i + 1)
            i = j + 1
        elif d == "0":
            j = i
            while j < i + 2 and s[j:j + 1] in "01234567" and j < n: j += 1
            text.append(chr(int(s[k + 1:j], 8) & 255))
            i = j
        elif d in "123456789":
            if s[i:i + 1] in "0123456789" and i < n:
                if d in "0123" and s[i] in "01234567" and s[i + 1:i + 2] in "01234567" and i + 1 < n:
                    text.append(chr(int(s[k + 1:i + 2], 8)))
                    i += 2
                    continue
                d += s[i]
                i += 1
            group(int(d), k + 1)
        else:
            e = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", "a": "\a", "b": "\b", "f": "\f", "v": "\v"}.get(d)
            if e is None and d.isascii() and d.isalpha(): raise PatternError("bad escape \\" + d, t, k)
            text.append("\\" + d if e is None else e)
    if text: out.append("".join(text))
    if b: out = [x if isinstance(x, int) else x.encode("latin-1") for x in out]
    if len(pattern._t) > 50: pattern._t.clear()
    pattern._t[t] = out
    return out
def _expand(m, parts):
    e = m.string[:0]
    return e.join([(m._one(x) or e) if isinstance(x, int) else x for x in parts])

_cache = {}
def _compile(pattern, flags=0):
    if isinstance(pattern, Pattern):
        if flags: raise ValueError("cannot process flags argument with a compiled pattern")
        return pattern
    k = (pattern, int(flags), type(pattern))
    p = _cache.get(k)
    if p is None:
        if len(_cache) >= 512: _cache.clear()
        p = _cache[k] = Pattern(pattern, flags)
    return p
def compile(pattern, flags=0): return _compile(pattern, flags)
def match(pattern, string, flags=0): return _compile(pattern, flags).match(string)
def search(pattern, string, flags=0): return _compile(pattern, flags).search(string)
def fullmatch(pattern, string, flags=0): return _compile(pattern, flags).fullmatch(string)
)VX", R"VX(def findall(pattern, string, flags=0): return _compile(pattern, flags).findall(string)
def finditer(pattern, string, flags=0): return _compile(pattern, flags).finditer(string)
def sub(pattern, repl, string, count=0, flags=0): return _compile(pattern, flags).subn(repl, string, count)[0]
def subn(pattern, repl, string, count=0, flags=0): return _compile(pattern, flags).subn(repl, string, count)
def split(pattern, string, maxsplit=0, flags=0): return _compile(pattern, flags).split(string, maxsplit)
def purge(): _cache.clear()
_SPECIAL = {ord(c): "\\" + c for c in "()[]{}?*+-|^$\\.&~# \t\n\r\v\f"}
def escape(s): return s.translate(_SPECIAL) if isinstance(s, str) else s.decode("latin-1").translate(_SPECIAL).encode("latin-1")
)VX", nullptr};
const char* const M83[] = {R"VX(# Short representations of large objects, and a guard against endless recursion in __repr__.
from itertools import islice
__all__ = ["Repr", "repr", "recursive_repr"]
_repr = repr

def recursive_repr(fillvalue="..."):
    def decorate(f):
        active = set()
        def wrapper(self):
            from threading import get_ident
            key = id(self), get_ident()
            if key in active: return fillvalue
            active.add(key)
            try: return f(self)
            finally: active.discard(key)
        for n in ("__module__", "__name__", "__qualname__", "__doc__"): setattr(wrapper, n, getattr(f, n, None))
        wrapper.__wrapped__ = f
        return wrapper
    return decorate

class Repr:
    def __init__(self, *, maxlevel=6, maxtuple=6, maxlist=6, maxarray=5, maxdict=4, maxset=6, maxfrozenset=6, maxdeque=6, maxstring=30, maxlong=40, maxother=30, fillvalue="...", indent=None):
        self.maxlevel, self.maxtuple, self.maxlist, self.maxarray, self.maxdict, self.maxset, self.maxfrozenset = maxlevel, maxtuple, maxlist, maxarray, maxdict, maxset, maxfrozenset
        self.maxdeque, self.maxstring, self.maxlong, self.maxother, self.fillvalue, self.indent = maxdeque, maxstring, maxlong, maxother, fillvalue, indent
    def repr(self, x): return self.repr1(x, self.maxlevel)
    def repr1(self, x, level):
        for c in type(x).__mro__ if type(x).__module__ != "builtins" else (type(x),):
            f = getattr(self, "repr_" + c.__name__.replace(" ", "_"), None)
            if f is not None and (c.__module__ == "builtins" or c.__name__ in ("deque", "array")): return f(x, level)
        return self.repr_instance(x, level)
    def _join(self, pieces, level):
        if self.indent is None: return ", ".join(pieces)
        if not pieces: return ""
        ind = self.indent
        if isinstance(ind, int):
            if ind < 0: raise ValueError(f"Repr.indent cannot be negative int (was {ind!r})")
            ind = " " * ind
        try: sep = ",\n" + (self.maxlevel - level + 1) * ind
        except TypeError as e: raise TypeError(f"Repr.indent must be a str, int or None, not {type(ind)}") from e
        return sep.join(("", *pieces, ""))[1:-len(ind) or None]
    def _iterable(self, x, level, left, right, limit, trail=""):
        n = len(x)
        if level <= 0 and n: s = self.fillvalue
        else:
            pieces = [self.repr1(i, level - 1) for i in islice(x, limit)]
            if n > limit: pieces.append(self.fillvalue)
            s = self._join(pieces, level)
            if n == 1 and trail and self.indent is None: right = trail + right
        return left + s + right
    def repr_tuple(self, x, level): return self._iterable(x, level, "(", ")", self.maxtuple, ",")
    def repr_list(self, x, level): return self._iterable(x, level, "[", "]", self.maxlist)
    def repr_array(self, x, level): return self._iterable(x, level, f"array('{x.typecode}', [", "])", self.maxarray) if x else f"array('{x.typecode}')"
    def _sorted(self, x):
        try: return sorted(x)
        except Exception: return list(x)
    def repr_set(self, x, level): return self._iterable(self._sorted(x), level, "{", "}", self.maxset) if x else "set()"
    def repr_frozenset(self, x, level): return self._iterable(self._sorted(x), level, "frozenset({", "})", self.maxfrozenset) if x else "frozenset()"
    def repr_deque(self, x, level): return self._iterable(x, level, "deque([", "])", self.maxdeque)
    def repr_dict(self, x, level):
        if not x: return "{}"
        if level <= 0: return "{" + self.fillvalue + "}"
        pieces = [f"{self.repr1(k, level - 1)}: {self.repr1(x[k], level - 1)}" for k in islice(self._sorted(x), self.maxdict)]
        if len(x) > self.maxdict: pieces.append(self.fillvalue)
        return "{" + self._join(pieces, level) + "}"
    def _cut(self, s, limit):
        if len(s) <= limit: return s
        i = max(0, (limit - len(self.fillvalue)) // 2)
        j = max(0, limit - len(self.fillvalue) - i)
        return s[:i] + self.fillvalue + s[len(s) - j:]
    def repr_str(self, x, level):
        s = _repr(x[:self.maxstring])
        if len(s) <= self.maxstring and len(x) <= self.maxstring: return s
        i = max(0, (self.maxstring - 3) // 2)
        j = max(0, self.maxstring - 3 - i)
        s = _repr(x[:i] + x[len(x) - j:])
        return s[:i] + self.fillvalue + s[len(s) - j:]
    def repr_int(self, x, level): return self._cut(_repr(x), self.maxlong)
    def repr_instance(self, x, level):
        try: s = _repr(x)
        except Exception: return f"<{type(x).__name__} instance>"
        return self._cut(s, self.maxother)
aRepr = Repr()
repr = aRepr.repr
)VX", nullptr};
const char* const M84[] = {R"VX(# Running modules as programs (vx -m name).
import sys
def _source(name):
    for d in sys.path:
        base = (d or ".") + "/" + name.replace(".", "/")
        for end in ("/__main__.vx", "/__main__.py", ".vx", ".py"):
            try:
                with open(base + end) as f: return f.read(), base + end
            except OSError: pass
    return None, None
def _run(src, path, name, extra=None):
    g = {"__name__": name, "__file__": path, "__package__": None, **(extra or {})}
    import types
    m = types.ModuleType(name)
    m.__dict__.update(g)
    if name == "__main__": sys.modules[name] = m
    exec(compile(src, path, "exec"), m.__dict__)
    return m.__dict__
def run_path(path, init_globals=None, run_name="<run_path>"):
    with open(path) as f: return _run(f.read(), path, run_name, init_globals)
def run_module(mod_name, init_globals=None, run_name=None, alter_sys=False):
    src, path = _source(mod_name)
    if src is None: raise ImportError(f"No module named {mod_name}")
    pkg = mod_name if path.endswith(("__main__.vx", "__main__.py")) else mod_name.rpartition(".")[0]
    if pkg: __import__(pkg)
    return _run(src, path, run_name or mod_name, {"__package__": pkg, **(init_globals or {})})
def _main(name):
    src, path = _source(name)
    if src is not None:
        sys.argv[0] = path
        pkg = name if path.endswith(("__main__.vx", "__main__.py")) else name.rpartition(".")[0]
        if pkg: __import__(pkg)
        _run(src, path, "__main__", {"__package__": pkg})
        return
    m = __import__(name, None, None, ["x"])
    if not hasattr(m, "_cli"):
        raise SystemExit(f"vx: module {name!r} cannot be run as a program")
    raise SystemExit(m._cli(sys.argv[1:]))
)VX", nullptr};
const char* const M85[] = {R"VX(# Random numbers for passwords and tokens, from the operating system.
from hmac import compare_digest
from random import SystemRandom
DEFAULT_ENTROPY = 32
_sys = SystemRandom()
choice = _sys.choice
def randbits(k): return int.from_bytes(__urandom((k + 7) // 8), "big") >> (-k % 8)
def randbelow(n):
    if n <= 0: raise ValueError("Upper bound must be positive.")
    k = n.bit_length()
    while (r := randbits(k)) >= n: pass
    return r
def token_bytes(n=None): return __urandom(DEFAULT_ENTROPY if n is None else n)
def token_hex(n=None): return token_bytes(n).hex()
def token_urlsafe(n=None):
    import base64
    return base64.urlsafe_b64encode(token_bytes(n)).rstrip(b"=").decode()
)VX", nullptr};
const char* const M86[] = {R"VX(# profile: standard
import _socket as _s
error = OSError
def _fd(x): return x if isinstance(x, int) else x.fileno()
def select(rlist, wlist, xlist, timeout=None):
    want = {}
    for l, bit in ((rlist, 1), (wlist, 2)):
        for x in l: want[_fd(x)] = want.get(_fd(x), 0) | bit
    got = dict(_s.poll(list(want.items()), timeout))
    return [x for x in rlist if got.get(_fd(x), 0) & 1], [x for x in wlist if got.get(_fd(x), 0) & 2], []
)VX", nullptr};
const char* const M87[] = {R"VX(# profile: standard
import _socket as _s
from collections import namedtuple
EVENT_READ, EVENT_WRITE = 1, 2
SelectorKey = namedtuple("SelectorKey", "fileobj fd events data")
class BaseSelector:
    def __init__(self): self._keys = {}
    def _fd(self, x): return x if isinstance(x, int) else x.fileno()
    def register(self, fileobj, events, data=None):
        fd = self._fd(fileobj)
        if not events or events & ~3: raise ValueError(f"Invalid events: {events!r}")
        if fd in self._keys: raise KeyError(f"{fileobj!r} (FD {fd}) is already registered")
        k = self._keys[fd] = SelectorKey(fileobj, fd, events, data)
        return k
    def unregister(self, fileobj):
        for fd, k in self._keys.items():
            if k.fileobj is fileobj or fd == fileobj: return self._keys.pop(fd)
        raise KeyError(f"{fileobj!r} is not registered")
    def modify(self, fileobj, events, data=None):
        self.unregister(fileobj)
        return self.register(fileobj, events, data)
    def select(self, timeout=None): return [(self._keys[fd], ev & self._keys[fd].events) for fd, ev in _s.poll([(k.fd, k.events) for k in self._keys.values()], timeout) if ev & self._keys[fd].events]
    def get_key(self, fileobj): return self._keys[self._fd(fileobj)]
    def get_map(self): return {k.fileobj: k for k in self._keys.values()}
    def close(self): self._keys.clear()
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
class DefaultSelector(BaseSelector): pass
SelectSelector = PollSelector = DefaultSelector
)VX", nullptr};
const char* const M88[] = {R"VX(import re as _re
def quote(s):
    if not s: return "''"
    return s if s.isascii() and _re.fullmatch(r"[\w@%+=:,./-]+", s) else "'" + s.replace("'", "'\"'\"'") + "'"
def join(parts): return " ".join([quote(p) for p in parts])
class shlex:
    def __init__(self, instream=None, infile=None, posix=False, punctuation_chars=False):
        if instream is None:
            import sys
            instream = sys.stdin
        self._s = instream if isinstance(instream, str) else instream.read()
        self.infile, self.posix, self._p, self.lineno, self.debug, self.token = infile, posix, 0, 1, 0, ""
        self.eof = None if posix else ""
        self.commenters, self.whitespace, self.whitespace_split, self.quotes, self.escape, self.escapedquotes = "#", " \t\r\n", False, "'\"", "\\", '"'
        self.wordchars = "abcdfeghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_" + ("ßàáâãäåæçèéêëìíîïðñòóôõöøùúûüýþÿÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÐÑÒÓÔÕÖØÙÚÛÜÝÞ" if posix else "")
        self.punctuation_chars = "();<>|&" if punctuation_chars is True else punctuation_chars or ""
        if self.punctuation_chars: self.wordchars = "".join([c for c in self.wordchars + "~-./*?=" if c not in self.punctuation_chars])
        self._back = []
    def push_token(self, t): self._back.insert(0, t)
    def get_token(self): return self._back.pop(0) if self._back else self.read_token()
    def read_token(self):
        s, word, quoted = self._s, "", False
        while self._p < len(s):
            c = s[self._p]
            self._p += 1
            if c == "\n": self.lineno += 1
            if c in self.whitespace:
                if word or quoted: break
            elif c in self.commenters:
                k = s.find("\n", self._p)
                self._p = len(s) if k < 0 else k + 1
                self.lineno += k >= 0
                if self.posix and (word or quoted) or word: break
            elif self.posix and c in self.escape:
                if self._p >= len(s): raise ValueError("No escaped character")
                word += s[self._p]
                self._p += 1
            elif c in self.quotes:
                if not self.posix and word and not self.whitespace_split:
                    self._p -= 1
                    break
                quoted = True
                if not self.posix: word += c
                while True:
                    if self._p >= len(s): raise ValueError("No closing quotation")
                    d = s[self._p]
                    self._p += 1
                    if d == "\n": self.lineno += 1
                    if d == c:
                        if not self.posix: word += d
                        break
                    if self.posix and d in self.escape and c in self.escapedquotes:
                        if self._p >= len(s): raise ValueError("No escaped character")
                        e = s[self._p]
                        self._p += 1
                        word += e if e in (c, d) else d + e
                    else: word += d
                if not self.posix and not self.whitespace_split: break
            elif c in self.punctuation_chars:
                if word or quoted:
                    self._p -= 1
                    break
                word = c
                while self._p < len(s) and s[self._p] in self.punctuation_chars:
                    word += s[self._p]
                    self._p += 1
                break
            elif c in self.wordchars or self.whitespace_split: word += c
            else:
                if word or quoted: self._p -= 1
                else: word = c
                break
        else:
            if not word and not quoted: return self.eof
        return self.eof if not word and not quoted else word
    def __iter__(self): return self
    def __next__(self):
        t = self.get_token()
        if t == self.eof and (t is None or not t): raise StopIteration
        return t
def split(s, comments=False, posix=True):
    if s is None: raise ValueError("s argument must not be None")
    l = shlex(s, posix=posix)
    l.whitespace_split = True
    if not comments: l.commenters = ""
    return list(l)
)VX", nullptr};
const char* const M89[] = {R"VX(# profile: standard
import os
class Error(OSError): pass
class SameFileError(Error): pass
class SpecialFileError(OSError): pass
class ReadError(OSError): pass
def copyfileobj(src, dst, length=65536):
    while buf := src.read(length):
        dst.write(buf)
def copyfile(src, dst, *, follow_symlinks=True):
    import _os
    if os.path.exists(dst) and os.path.samefile(src, dst):
        raise SameFileError(f"{src!r} and {dst!r} are the same file")
    if not follow_symlinks and os.path.islink(src):
        os.symlink(os.readlink(src), dst)
    else:
        _os.copyfile(src, dst)
    return dst
def copymode(src, dst, *, follow_symlinks=True): os.chmod(dst, os.stat(src).st_mode & 0o7777)
def copystat(src, dst, *, follow_symlinks=True):
    s = os.stat(src)
    os.chmod(dst, s.st_mode & 0o7777)
    os.utime(dst, (s.st_atime, s.st_mtime))
def _into(src, dst): return os.path.join(dst, os.path.basename(src)) if os.path.isdir(dst) else dst
def copy(src, dst, *, follow_symlinks=True):
    dst = _into(src, dst)
    copyfile(src, dst, follow_symlinks=follow_symlinks)
    copymode(src, dst)
    return dst
def copy2(src, dst, *, follow_symlinks=True):
    dst = _into(src, dst)
    copyfile(src, dst, follow_symlinks=follow_symlinks)
    copystat(src, dst)
    return dst
def ignore_patterns(*pats):
    import fnmatch
    return lambda folder, names: {n for p in pats for n in fnmatch.filter(names, p)}
def copytree(src, dst, symlinks=False, ignore=None, copy_function=copy2, ignore_dangling_symlinks=False, dirs_exist_ok=False):
    names = os.listdir(src)
    skip = set(ignore(os.fspath(src), names)) if ignore else set()
    os.makedirs(dst, exist_ok=dirs_exist_ok)
    for n in names:
        if n in skip: continue
        a, b = os.path.join(src, n), os.path.join(dst, n)
        if symlinks and os.path.islink(a): os.symlink(os.readlink(a), b)
        elif os.path.isdir(a): copytree(a, b, symlinks, ignore, copy_function, ignore_dangling_symlinks, dirs_exist_ok)
        else: copy_function(a, b)
    return dst
def rmtree(path, ignore_errors=False, onerror=None, *, onexc=None, dir_fd=None):
    def guard(f, p):
        try: f(p)
        except OSError as e:
            if ignore_errors: return
            if onexc is not None: onexc(f, p, e)
            elif onerror is not None: onerror(f, p, (type(e), e, e.__traceback__))
            else: raise
    if os.path.islink(path):
        raise OSError("Cannot call rmtree on a symbolic link")
    def go(p):
        for e in list(os.scandir(p)):
            if e.is_dir(follow_symlinks=False): guard(go, e.path)
            else: guard(os.unlink, e.path)
        os.rmdir(p)
    guard(go, os.fspath(path))
def move(src, dst, copy_function=copy2):
    real = os.path.join(dst, os.path.basename(os.fspath(src).rstrip("/\\"))) if os.path.isdir(dst) else dst
    if real != dst and os.path.exists(real):
        raise Error(f"Destination path {real!r} already exists")
    try: os.rename(src, real)
    except OSError:
        if os.path.isdir(src):
            copytree(src, real, symlinks=True, copy_function=copy_function)
            rmtree(src)
        else:
            copy_function(src, real)
            os.unlink(src)
    return real
def disk_usage(p):
    import _os
    from collections import namedtuple
    return namedtuple("usage", "total used free")(*_os.disk(p))
def which(cmd, mode=1, path=None):
    ok = lambda p: os.path.isfile(p) and os.access(p, mode)
    exts = os.environ.get("PATHEXT", ".EXE;.CMD;.BAT").split(";") if os.name == "nt" else [""]
    names = [cmd] if os.name != "nt" or any(cmd.lower().endswith(e.lower()) for e in exts) else [cmd + e for e in exts]
    if os.path.dirname(cmd):
        return next((n for n in names if ok(n)), None)
    for d in (path or os.environ.get("PATH", os.defpath)).split(os.pathsep):
        for n in names:
            p = os.path.join(d or ".", n)
            if ok(p): return p
    return None
def get_terminal_size(fallback=(80, 24)): return os.get_terminal_size()
def make_archive(base_name, format, root_dir=None, base_dir=None):
    if format != "zip": raise ValueError(f"unknown archive format {format!r}")
    import zipfile
    root = root_dir or os.curdir
    with zipfile.ZipFile(base_name + ".zip", "w", zipfile.ZIP_DEFLATED) as z:
        for folder, dirs, files in os.walk(os.path.join(root, base_dir or "")):
            for f in files:
                p = os.path.join(folder, f)
                z.write(p, os.path.relpath(p, root))
    return base_name + ".zip"
def unpack_archive(filename, extract_dir=None, format=None):
    name = os.fspath(filename)
    if name.endswith((".zip", ".whl")):
        import zipfile
        with zipfile.ZipFile(name) as z: z.extractall(extract_dir or os.curdir)
    else:
        import tarfile
        with tarfile.open(name) as t: t.extractall(extract_dir or os.curdir)
)VX", nullptr};
const char* const M90[] = {R"VX(# profile: standard
# Sockets like in Python, plus the short VX functions connect / listen / accept / send / recv / close.
import _socket as _s, enum as _enum, io as _io, sys as _sys
_win = _sys.platform == "win32"
class AddressFamily(_enum.IntEnum): AF_UNSPEC, AF_UNIX, AF_INET, AF_INET6 = 0, 1, 2, 23 if _win else 10
class SocketKind(_enum.IntEnum): SOCK_STREAM, SOCK_DGRAM, SOCK_RAW = 1, 2, 3
AF_UNSPEC, AF_UNIX, AF_INET, AF_INET6 = AddressFamily
SOCK_STREAM, SOCK_DGRAM, SOCK_RAW = SocketKind
IPPROTO_IP, IPPROTO_TCP, IPPROTO_UDP, IPPROTO_IPV6, TCP_NODELAY = 0, 6, 17, 41, 1
SOL_SOCKET, SO_REUSEADDR, SO_KEEPALIVE, SO_BROADCAST, SO_ERROR, SO_SNDBUF, SO_RCVBUF = (0xFFFF, 4, 8, 32, 0x1007, 0x1001, 0x1002) if _win else (1, 2, 9, 6, 4, 7, 8)
SOMAXCONN, SHUT_RD, SHUT_WR, SHUT_RDWR, INADDR_ANY, MSG_PEEK = 128, 0, 1, 2, 0, 2
AI_PASSIVE, AI_CANONNAME, AI_NUMERICHOST, NI_NUMERICHOST, IPV6_V6ONLY = 1, 2, 4, 1, 27 if _win else 26
has_ipv6, has_dualstack_ipv6 = True, lambda: False
error = OSError
timeout = TimeoutError
class herror(OSError): pass
class gaierror(OSError): pass
_default = None
def setdefaulttimeout(t):
    global _default
    _default = t
def getdefaulttimeout(): return _default
class socket:
    def __init__(self, family=AF_INET, type=SOCK_STREAM, proto=0, fileno=None):
        family = AF_INET if family == -1 else family
        type = SOCK_STREAM if type == -1 else type
        self.family, self.type, self.proto = AddressFamily(int(family)), SocketKind(int(type) & 15), max(proto, 0)
        self._fd = _s.open(int(family), int(type) & 15, max(proto, 0)) if fileno is None else fileno
        self._timeout = _default
        if _default is not None: _s.settimeout(self._fd, _default)
    def fileno(self): return -1 if self._fd is None else self._fd
    def _id(self):
        if self._fd is None: raise OSError(9, "Bad file descriptor")
        return self._fd
    def settimeout(self, t):
        if t is not None and t < 0: raise ValueError("Timeout value out of range")
        self._timeout = t
        _s.settimeout(self._id(), t)
    def gettimeout(self): return self._timeout
    def setblocking(self, on): self.settimeout(None if on else 0.0)
    def getblocking(self): return self._timeout != 0
    def setsockopt(self, level, option, value): _s.setsockopt(self._id(), level, option, int(value))
    def getsockopt(self, level, option, *a): return 0
    def connect(self, address): _s.connect(self._id(), address[0], address[1])
    def connect_ex(self, address):
        try: self.connect(address)
        except OSError as e: return e.errno or 1
        return 0
    def bind(self, address): _s.bind(self._id(), address[0], address[1])
    def listen(self, backlog=128): _s.listen(self._id(), backlog)
    def accept(self):
        fd, address = _s.accept(self._id())
        return socket(self.family, self.type, self.proto, fd), address
    def recv(self, n, flags=0): return _s.recv(self._id(), n, flags)
    def recv_into(self, buffer, nbytes=0, flags=0):
        b = self.recv(nbytes or len(buffer), flags)
        buffer[:len(b)] = b
        return len(b)
    def recvfrom(self, n, flags=0): return _s.recvfrom(self._id(), n)
    def send(self, data, flags=0): return _s.send(self._id(), _bytes(data))
    def sendall(self, data, flags=0): _s.sendall(self._id(), _bytes(data))
    def sendto(self, data, *a): return _s.sendto(self._id(), _bytes(data), a[-1][0], a[-1][1])
    def sendfile(self, file, offset=0, count=None):
        n = 0
        while b := file.read(65536):
            self.sendall(b)
            n += len(b)
        return n
    def shutdown(self, how): _s.shutdown(self._id(), how)
    def getsockname(self): return _s.name(self._id(), False)
    def getpeername(self): return _s.name(self._id(), True)
    def makefile(self, mode="r", buffering=None, *, encoding=None, errors=None, newline=None):
        raw = _SocketFile(self)
        if "b" not in mode: return _io.TextIOWrapper(raw, encoding, errors, newline)
        return raw
    def detach(self):
        fd, self._fd = self._fd, None
        return fd
    def close(self):
        if self._fd is not None:
            _s.close(self._fd)
            self._fd = None
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
    def __repr__(self): return f"<socket.socket fd={self.fileno()}, family={int(self.family)}, type={int(self.type)}, proto={self.proto}>"
SocketType = socket
def _bytes(d):
    if isinstance(d, str): raise TypeError("a bytes-like object is required, not 'str'")
    return d if isinstance(d, bytes) else bytes(d)
class _SocketFile(_io.BufferedReader):
    def __init__(self, s):
        self._sock = s
        super().__init__(self)
    def _fill(self):
        d = b"" if self._eof else self._sock.recv(65536)
        self._eof = not d
        self._b += d
        return bool(d)
    def readline(self, size=-1):
        while (k := self._b.find(b"\n")) < 0 and (size < 0 or len(self._b) < size) and self._fill(): pass
        n = k + 1 if k >= 0 else len(self._b)
        if size >= 0: n = min(n, size)
        d, self._b = self._b[:n], self._b[n:]
        return d
    def writable(self): return True
    def write(self, d):
        self._sock.sendall(d)
        return len(d)
    def flush(self): pass
    def close(self): self.closed = True
def create_connection(address, timeout=-1, source_address=None, *, all_errors=False):
    t = _default if timeout == -1 else timeout
    fd = _s.dial(address[0], int(address[1]), t)
    s = socket(AF_INET, SOCK_STREAM, 6, fd)
    s._timeout = t
    return s
def create_server(address, *, family=AF_INET, backlog=None, reuse_port=False, dualstack_ipv6=False):
    s = socket(family)
    if not _win: s.setsockopt(SOL_SOCKET, SO_REUSEADDR, 1)
    try:
        s.bind(address)
        s.listen(backlog or 128)
    except BaseException:
        s.close()
        raise
    return s
def socketpair(family=None, type=SOCK_STREAM, proto=0):
    with create_server(("127.0.0.1", 0)) as l:
        a = create_connection(l.getsockname())
        b, peer = l.accept()
        if peer != a.getsockname(): raise ConnectionError("unexpected peer")
    return a, b
def fromfd(fd, family, type, proto=0): raise OSError("fromfd is not available")
def getaddrinfo(host, port, family=0, type=0, proto=0, flags=0):
    p = 0 if port is None else _PORTS.get(port) or int(port) if isinstance(port, str) else port
    try: found = _s.resolve(host or ("0.0.0.0" if flags & AI_PASSIVE else "127.0.0.1"), p, int(family), int(type))
    except OSError as e: raise gaierror(-2, "Name or service not known") if "resolve" in str(e) else e from None
    return [(AddressFamily(f), SocketKind(t) if t else t, pr, "", a) for f, t, pr, a in found]
_PORTS = {"http": 80, "https": 443, "ftp": 21, "ssh": 22, "smtp": 25, "domain": 53}
def getservbyname(name, proto=None):
    if name not in _PORTS: raise OSError("service/proto not found")
    return _PORTS[name]
def gethostbyname(host): return getaddrinfo(host, 0, AF_INET, SOCK_STREAM)[0][4][0]
def gethostbyname_ex(host): return host, [], sorted({x[4][0] for x in getaddrinfo(host, 0, AF_INET, SOCK_STREAM)})
def gethostname():
    import os
    return os.environ.get("HOSTNAME") or os.environ.get("COMPUTERNAME") or "localhost"
def getfqdn(name=""): return name or gethostname()
def htons(x): return (x & 0xFF) << 8 | x >> 8 & 0xFF
ntohs = htons
def htonl(x): return int.from_bytes(x.to_bytes(4, "little"), "big")
ntohl = htonl
def inet_aton(s):
    p = [int(x) for x in s.split(".")]
    if len(p) != 4 or any([not 0 <= x <= 255 for x in p]): raise OSError("illegal IP address string passed to inet_aton")
    return bytes(p)
def inet_ntoa(b): return ".".join(map(str, b))
def inet_pton(family, s):
    if family == AF_INET: return inet_aton(s)
    import ipaddress
    return ipaddress.IPv6Address(s).packed
def inet_ntop(family, b):
    if family == AF_INET: return inet_ntoa(b)
    import ipaddress
    return str(ipaddress.IPv6Address(b))
# ---- short VX functions: a connection is a number
def connect(host, port): return _s.dial(host, port, None)
def listen(port, host="127.0.0.1"): return create_server((host, port)).detach()
def accept(fd): return _s.accept(fd)[0]
def send(fd, data):
    data = data.encode() if isinstance(data, str) else data
    _s.sendall(fd, data)
    return len(data)
def recv(fd, size=65536): return _s.recv(fd, size).decode("utf-8", "replace")
def recv_bytes(fd, size=65536): return _s.recv(fd, size)
def close(fd): _s.close(fd)
)VX", nullptr};
const char* const M91[] = {R"VX(# profile: standard
import socket, sys, threading, selectors
class BaseServer:
    timeout = None
    def __init__(self, server_address, RequestHandlerClass):
        self.server_address, self.RequestHandlerClass, self._stop, self._done = server_address, RequestHandlerClass, False, threading.Event()
        self._done.set()
    def server_activate(self): pass
    def serve_forever(self, poll_interval=0.5):
        self._done.clear()
        try:
            with selectors.DefaultSelector() as s:
                s.register(self, selectors.EVENT_READ)
                while not self._stop:
                    if s.select(min(poll_interval, 0.1)) and not self._stop: self._handle_request_noblock()
                    self.service_actions()
        finally:
            self._stop = False
            self._done.set()
    def shutdown(self):
        self._stop = True
        self._done.wait()
    def service_actions(self): pass
    def handle_request(self):
        with selectors.DefaultSelector() as s:
            s.register(self, selectors.EVENT_READ)
            if s.select(self.timeout): self._handle_request_noblock()
            else: self.handle_timeout()
    def _handle_request_noblock(self):
        try: request, addr = self.get_request()
        except OSError: return
        if not self.verify_request(request, addr): return self.shutdown_request(request)
        try: self.process_request(request, addr)
        except Exception:
            self.handle_error(request, addr)
            self.shutdown_request(request)
    def handle_timeout(self): pass
    def verify_request(self, request, addr): return True
    def process_request(self, request, addr):
        self.finish_request(request, addr)
        self.shutdown_request(request)
    def server_close(self): pass
    def finish_request(self, request, addr): self.RequestHandlerClass(request, addr, self)
    def shutdown_request(self, request): self.close_request(request)
    def close_request(self, request): pass
    def handle_error(self, request, addr):
        import traceback
        print("-" * 40, file=sys.stderr)
        print("Exception occurred during processing of request from", addr, file=sys.stderr)
        traceback.print_exc()
        print("-" * 40, file=sys.stderr)
    def __enter__(self): return self
    def __exit__(self, *a): self.server_close()
class TCPServer(BaseServer):
    address_family, socket_type, request_queue_size, allow_reuse_address = socket.AF_INET, socket.SOCK_STREAM, 5, False
    def __init__(self, server_address, RequestHandlerClass, bind_and_activate=True):
        super().__init__(server_address, RequestHandlerClass)
        self.socket = socket.socket(self.address_family, self.socket_type)
        if bind_and_activate:
            try:
                self.server_bind()
                self.server_activate()
            except BaseException:
                self.server_close()
                raise
    def server_bind(self):
        if self.allow_reuse_address and sys.platform != "win32": self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.socket.bind(self.server_address)
        self.server_address = self.socket.getsockname()
    def server_activate(self): self.socket.listen(self.request_queue_size)
    def server_close(self): self.socket.close()
    def fileno(self): return self.socket.fileno()
    def get_request(self): return self.socket.accept()
    def shutdown_request(self, request):
        try: request.shutdown(socket.SHUT_WR)
        except OSError: pass
        self.close_request(request)
    def close_request(self, request): request.close()
class UDPServer(TCPServer):
    socket_type, max_packet_size = socket.SOCK_DGRAM, 8192
    def get_request(self):
        data, addr = self.socket.recvfrom(self.max_packet_size)
        return (data, self.socket), addr
    def server_activate(self): pass
    def shutdown_request(self, request): pass
    def close_request(self, request): pass
class ThreadingMixIn:
    daemon_threads, block_on_close = False, True
    def _run(self, request, addr):
        try: self.finish_request(request, addr)
        except Exception: self.handle_error(request, addr)
        finally: self.shutdown_request(request)
    def process_request(self, request, addr): threading.Thread(target=self._run, args=(request, addr), daemon=self.daemon_threads).start()
class ThreadingTCPServer(ThreadingMixIn, TCPServer): pass
class ThreadingUDPServer(ThreadingMixIn, UDPServer): pass
class BaseRequestHandler:
    def __init__(self, request, client_address, server):
        self.request, self.client_address, self.server = request, client_address, server
        self.setup()
        try: self.handle()
        finally: self.finish()
    def setup(self): pass
    def handle(self): pass
    def finish(self): pass
class StreamRequestHandler(BaseRequestHandler):
    timeout = None
    def setup(self):
        self.connection = self.request
        if self.timeout is not None: self.connection.settimeout(self.timeout)
        self.rfile = self.wfile = self.connection.makefile("rwb")
class DatagramRequestHandler(BaseRequestHandler):
    def setup(self):
        import io
        self.packet, self.socket = self.request
        self.rfile, self.wfile = io.BytesIO(self.packet), io.BytesIO()
    def finish(self): self.socket.sendto(self.wfile.getvalue(), self.client_address)
)VX", nullptr};
const char* const M92[] = {R"VX(# profile: standard
from sqlite3 import *
)VX", nullptr};
const char* const M93[] = {R"VX(# profile: standard
import _sqlite3 as _s, _collections_abc as _abc
class Warning(Exception): pass
class Error(Exception): sqlite_errorcode = sqlite_errorname = None
class InterfaceError(Error): pass
class DatabaseError(Error): pass
class DataError(DatabaseError): pass
class OperationalError(DatabaseError): pass
class IntegrityError(DatabaseError): pass
class InternalError(DatabaseError): pass
class ProgrammingError(DatabaseError): pass
class NotSupportedError(DatabaseError): pass
apilevel, paramstyle, threadsafety, sqlite_version = "2.0", "qmark", 3, _s.version
sqlite_version_info, version = tuple([int(x) for x in _s.version.split(".")]), "2.6.0"
PARSE_DECLTYPES, PARSE_COLNAMES, SQLITE_OK, SQLITE_DENY, SQLITE_IGNORE, LEGACY_TRANSACTION_CONTROL = 1, 2, 0, 1, 2, -1
import datetime as _dt, time as _time
Date, Time, Timestamp, Binary = _dt.date, _dt.time, _dt.datetime, memoryview
STRING, BINARY, NUMBER, DATETIME, ROWID = str, bytes, float, _dt.datetime, int
_adapters, _converters = {_dt.date: lambda d: d.isoformat(), _dt.datetime: lambda d: d.isoformat(" ")}, {"DATE": lambda b: _dt.date.fromisoformat(b.decode()), "TIMESTAMP": lambda b: _dt.datetime.fromisoformat(b.decode())}
def register_adapter(t, f): _adapters[t] = f
def register_converter(name, f): _converters[name.upper()] = f
def complete_statement(s): return s.rstrip().endswith(";")
def _call(f, *a):
    try: return f(*a)
    except RuntimeError as e:
        if not (e.args and isinstance(e.args[0], tuple) and e.args[0][0] == "sqlite"): raise
        _, code, text = e.args[0]
        k = {2: InternalError, 12: InternalError, 11: DatabaseError, 19: IntegrityError, 20: IntegrityError, 18: DataError, 21: InterfaceError, 25: InterfaceError, 26: DatabaseError}.get(code & 255, OperationalError)
        err = k(text)
        err.sqlite_errorcode = code
        raise err from None
class Row:
    def __init__(self, cursor, values): self._n, self._v = [d[0] for d in cursor.description], tuple(values)
    def keys(self): return list(self._n)
    def __getitem__(self, i):
        if isinstance(i, str):
            for n, v in zip(self._n, self._v):
                if n.lower() == i.lower(): return v
            raise IndexError("No item with that key")
        return self._v[i]
    def __len__(self): return len(self._v)
    def __iter__(self): return iter(self._v)
    def __eq__(self, o): return isinstance(o, Row) and self._n == o._n and self._v == o._v
    def __hash__(self): return hash(self._v)
    def __repr__(self): return "<sqlite3.Row object>"
class Cursor:
    arraysize = 1
    def __init__(self, connection): self.connection, self.description, self.rowcount, self.lastrowid, self._st, self._next, self.row_factory, self._closed = connection, None, -1, None, None, None, connection.row_factory, False
    def _done(self):
        if self._st is not None:
            _s.finalize(self._st)
            self._st = self._next = None
    def _bind(self, st, names, args):
        named = [n for n in names if n and n[0] in ":@$"]
        if isinstance(args, dict) or named and not isinstance(args, (list, tuple)):
            vals = []
            for i, n in enumerate(names):
                if not n: raise ProgrammingError(f"Binding {i + 1} has no name, but you supplied a dictionary (which has only names).")
                try: vals.append(args[n[1:]])
                except KeyError: raise ProgrammingError(f"You did not supply a value for binding parameter :{n[1:]}.") from None
        else:
            vals = list(args)
            if len(vals) != len(names): raise ProgrammingError(f"Incorrect number of bindings supplied. The current statement uses {len(names)}, and there are {len(vals)} supplied.")
        for i, v in enumerate(vals, 1):
            if not isinstance(v, (int, float, str, bytes, type(None))) or type(v) in _adapters:
                f = _adapters.get(type(v))
                v = f(v) if f else v.__conform__(PrepareProtocol) if hasattr(v, "__conform__") else bytes(v) if isinstance(v, (bytearray, memoryview)) else v
            if not _call(_s.bind, st, i, v): raise ProgrammingError(f"Error binding parameter {i}: type '{type(v).__name__}' is not supported")
    def _step(self): return _call(_s.step, self._st, self.connection._id())
    def execute(self, sql, parameters=()): return self._run(sql, [parameters], False)
    def executemany(self, sql, seq): return self._run(sql, seq, True)
    def _run(self, sql, sets, many):
        c, db = self.connection, self.connection._id()
        if self._closed: raise ProgrammingError("Cannot operate on a closed cursor.")
        self._done()
        st, end, cols, changes, names = _call(_s.prepare, db, sql, 0)
        self.description, self.rowcount = None, -1
        if st is None: return self
        rest = sql[end:] if sql.isascii() else sql.encode()[end:].decode()
        try:
            if rest.strip() and _s.prepare(db, rest, 0)[0] is not None: raise ProgrammingError("You can only execute one statement at a time.")
        except RuntimeError: raise ProgrammingError("You can only execute one statement at a time.") from None
        word = sql.lstrip().split(None, 1)[0].upper() if sql.strip() else ""
        while word.startswith("--") or word.startswith("/*"):
            sql = sql.lstrip()
            sql = sql[sql.find("\n") + 1:] if word.startswith("--") else sql[sql.find("*/") + 2:]
            word = (sql.split(None, 1) or [""])[0].upper()
        dml = word in ("INSERT", "UPDATE", "DELETE", "REPLACE")
        if many and not dml:
            _s.finalize(st)
            raise ProgrammingError("executemany() can only execute DML statements.")
        if dml and c.isolation_level is not None and not c.in_transaction: c._plain("BEGIN " + c.isolation_level)
        self._st, total = st, 0
        try:
            for args in sets:
                if total == 0 and not many: pass
                elif self._st is None: self._st, *_ = _call(_s.prepare, db, sql, 0)
                self._bind(self._st, names, args)
                if cols: self.description = tuple([(n, None, None, None, None, None, None) for n in cols])
                self._next = self._step()
                if dml:
                    if many or not cols: self._done()
                    total += _s.info(db)[0]
                elif self._next is None: self._done()
        except BaseException:
            self._done()
            raise
        if dml:
            self.rowcount = total
            if word in ("INSERT", "REPLACE") and not many: self.lastrowid = _s.info(db)[2]
        return self
    def executescript(self, script):
        c, db, at = self.connection, self.connection._id(), 0
        if c.in_transaction: c.commit()
        data = script.encode()
        while at < len(data):
            st, end, *_ = _call(_s.prepare, db, script, at)
            if st is not None:
                try:
                    while _call(_s.step, st, db) is not None: pass
                finally: _s.finalize(st)
            if end <= at: break
            at = end
        return self
    def __iter__(self): return self
    def __next__(self):
        r = self._next
        if r is None: raise StopIteration
        self._next = self._step()
        if self._next is None: self._done()
        tf = self.connection.text_factory
        if tf is not str: r = tuple([tf(x.encode()) if isinstance(x, str) else x for x in r])
        f = self.row_factory
        return r if f is None else f(self, r)
    def fetchone(self): return next(self, None)
    def fetchmany(self, size=None):
        out = []
        for _ in range(self.arraysize if size is None else size):
            r = next(self, None)
            if r is None: break
            out.append(r)
        return out
    def fetchall(self): return list(self)
    def setinputsizes(self, s): pass
    def setoutputsize(self, s, c=None): pass
    def close(self):
        self._done()
        self._closed = True
class PrepareProtocol: pass
class Connection:
    def __init__(self, database, timeout=5.0, detect_types=0, isolation_level="", check_same_thread=True, factory=None, cached_statements=128, uri=False, *, autocommit=LEGACY_TRANSACTION_CONTROL):
        self._db = _call(_s.open, database, timeout)
        self.isolation_level, self.row_factory, self.text_factory, self._funcs, self.autocommit = isolation_level, None, str, {}, autocommit
        if autocommit is True: self.isolation_level = None
    def _id(self):
        if self._db is None: raise ProgrammingError("Cannot operate on a closed database.")
        return self._db
    def _plain(self, sql):
        st, *_ = _call(_s.prepare, self._id(), sql, 0)
        try: _call(_s.step, st, self._db)
        finally: _s.finalize(st)
    in_transaction = property(lambda self: _s.info(self._id())[3])
    total_changes = property(lambda self: _s.info(self._id())[1])
    def cursor(self, factory=Cursor): return factory(self)
    def execute(self, *a): return self.cursor().execute(*a)
    def executemany(self, *a): return self.cursor().executemany(*a)
    def executescript(self, *a): return self.cursor().executescript(*a)
    def commit(self):
        if self.in_transaction: self._plain("COMMIT")
    def rollback(self):
        if self.in_transaction: self._plain("ROLLBACK")
    def close(self):
        if self._db is not None:
            _s.close(self._db)
            self._db = None
    def iterdump(self):
        yield "BEGIN TRANSACTION;"
        q = lambda v: "NULL" if v is None else "X'" + v.hex() + "'" if isinstance(v, bytes) else "'" + v.replace("'", "''") + "'" if isinstance(v, str) else repr(v)
        for name, kind, sql in self.execute("SELECT name, type, sql FROM sqlite_master WHERE sql NOT NULL AND type == 'table' ORDER BY name").fetchall():
            if name.startswith("sqlite_"): continue
            yield sql + ";"
            n = name.replace('"', '""')
            for r in self.execute(f'SELECT * FROM "{n}"'): yield f'INSERT INTO "{n}" VALUES({",".join(map(q, r))});'
        for _, _, sql in self.execute("SELECT name, type, sql FROM sqlite_master WHERE sql NOT NULL AND type IN ('index', 'trigger', 'view')").fetchall(): yield sql + ";"
        yield "COMMIT;"
    def create_function(self, *a, **kw): raise NotSupportedError("functions written in VX cannot be called from SQL")
    create_aggregate = create_collation = create_window_function = set_authorizer = set_progress_handler = set_trace_callback = create_function
    def interrupt(self): pass
    def __enter__(self): return self
    def __exit__(self, t, v, tb): self.commit() if t is None else self.rollback()
def connect(database, timeout=5.0, *a, factory=Connection, **kw): return (factory or Connection)(database, timeout, *a, **kw)
)VX", nullptr};
const char* const M94[] = {R"VX(# profile: standard
# TLS for clients, by the OpenSSL of the system.
import _socket as _s, socket as _so, enum as _enum
class SSLError(OSError): pass
class SSLCertVerificationError(SSLError, ValueError): pass
CertificateError = SSLCertVerificationError
class SSLZeroReturnError(SSLError): pass
class SSLEOFError(SSLError): pass
class SSLWantReadError(SSLError): pass
class SSLWantWriteError(SSLError): pass
class VerifyMode(_enum.IntEnum): CERT_NONE, CERT_OPTIONAL, CERT_REQUIRED = 0, 1, 2
CERT_NONE, CERT_OPTIONAL, CERT_REQUIRED = VerifyMode
class TLSVersion(_enum.IntEnum): MINIMUM_SUPPORTED, TLSv1_2, TLSv1_3, MAXIMUM_SUPPORTED = -2, 771, 772, -1
class Purpose(_enum.Enum): SERVER_AUTH, CLIENT_AUTH = "1.3.6.1.5.5.7.3.1", "1.3.6.1.5.5.7.3.2"
PROTOCOL_TLS, PROTOCOL_TLS_CLIENT, PROTOCOL_TLS_SERVER, HAS_SNI, HAS_TLSv1_3, OP_NO_SSLv2, OP_NO_SSLv3, OP_NO_COMPRESSION, OP_ALL = 2, 16, 17, True, True, 0, 0x2000000, 0x20000, 0x80000050
OPENSSL_VERSION, OPENSSL_VERSION_INFO = "OpenSSL (system library)", (3, 0, 0, 0, 0)
class SSLContext:
    def __init__(self, protocol=PROTOCOL_TLS_CLIENT): self.protocol, self.verify_mode, self.check_hostname, self._ca, self.options, self.minimum_version, self.maximum_version = protocol, CERT_REQUIRED, True, None, 0, TLSVersion.TLSv1_2, TLSVersion.MAXIMUM_SUPPORTED
    def load_verify_locations(self, cafile=None, capath=None, cadata=None): self._ca = cafile
    def load_default_certs(self, purpose=None): pass
    def set_default_verify_paths(self): pass
    def set_ciphers(self, c): pass
    def set_alpn_protocols(self, p): pass
    def load_cert_chain(self, *a, **kw): raise NotImplementedError("certificates of the program itself are not supported")
    def wrap_socket(self, sock, server_side=False, do_handshake_on_connect=True, suppress_ragged_eofs=True, server_hostname=None):
        if server_side: raise NotImplementedError("TLS servers are not supported")
        if self.check_hostname and not server_hostname: raise ValueError("check_hostname requires server_hostname")
        try: _s.start_tls(sock.fileno(), server_hostname or "", self.verify_mode != CERT_NONE, self._ca)
        except OSError as e: raise (SSLCertVerificationError if "certificate" in str(e) else SSLError)(*e.args) from None
        s = SSLSocket(sock.family, sock.type, sock.proto, sock.detach())
        s._timeout, s.context, s.server_hostname = sock._timeout, self, server_hostname
        return s
class SSLSocket(_so.socket):
    def unwrap(self): return self
    def getpeercert(self, binary_form=False): return {}
    def version(self): return "TLSv1.3"
    def cipher(self): return None
    def selected_alpn_protocol(self): return None
def create_default_context(purpose=Purpose.SERVER_AUTH, *, cafile=None, capath=None, cadata=None):
    c = SSLContext()
    c._ca = cafile
    return c
def _create_unverified_context(*a, **kw):
    c = SSLContext()
    c.check_hostname, c.verify_mode = False, CERT_NONE
    return c
_create_default_https_context = create_default_context
def wrap_socket(sock, **kw): return create_default_context().wrap_socket(sock, **kw)
)VX", nullptr};
const char* const M95[] = {R"VX(S_IFDIR, S_IFCHR, S_IFBLK, S_IFREG, S_IFIFO, S_IFLNK, S_IFSOCK = 0o040000, 0o020000, 0o060000, 0o100000, 0o010000, 0o120000, 0o140000
S_ISUID, S_ISGID, S_ISVTX = 0o4000, 0o2000, 0o1000
S_IRWXU, S_IRUSR, S_IWUSR, S_IXUSR = 0o700, 0o400, 0o200, 0o100
S_IRWXG, S_IRGRP, S_IWGRP, S_IXGRP = 0o70, 0o40, 0o20, 0o10
S_IRWXO, S_IROTH, S_IWOTH, S_IXOTH = 0o7, 0o4, 0o2, 0o1
S_IREAD, S_IWRITE, S_IEXEC = 0o400, 0o200, 0o100
ST_MODE, ST_INO, ST_DEV, ST_NLINK, ST_UID, ST_GID, ST_SIZE, ST_ATIME, ST_MTIME, ST_CTIME = range(10)
def S_IMODE(m): return m & 0o7777
def S_IFMT(m): return m & 0o170000
def S_ISDIR(m): return S_IFMT(m) == S_IFDIR
def S_ISREG(m): return S_IFMT(m) == S_IFREG
def S_ISLNK(m): return S_IFMT(m) == S_IFLNK
def S_ISCHR(m): return S_IFMT(m) == S_IFCHR
def S_ISBLK(m): return S_IFMT(m) == S_IFBLK
def S_ISFIFO(m): return S_IFMT(m) == S_IFIFO
def S_ISSOCK(m): return S_IFMT(m) == S_IFSOCK
def filemode(m):
    kind = {S_IFDIR: "d", S_IFREG: "-", S_IFLNK: "l", S_IFCHR: "c", S_IFBLK: "b", S_IFIFO: "p", S_IFSOCK: "s"}.get(S_IFMT(m), "?")
    out = ""
    for i, c in enumerate("rwxrwxrwx"):
        out += c if m & (0o400 >> i) else "-"
    out = list(out)
    for bit, pos, ch in ((S_ISUID, 2, "s"), (S_ISGID, 5, "s"), (S_ISVTX, 8, "t")):
        if m & bit:
            out[pos] = ch if out[pos] == "x" else ch.upper()
    return kind + "".join(out)
)VX", nullptr};
const char* const M96[] = {R"VX(# Statistics with exact sums: floats are added as fractions, so the order of the data does not change a result.
import math
import random as _random
from bisect import bisect_left, bisect_right
from collections import Counter
from decimal import Decimal
from fractions import Fraction
from itertools import groupby
from operator import itemgetter

class StatisticsError(ValueError): pass

_RANK = {int: 0, bool: 0, Fraction: 1, float: 2, Decimal: 3}

def _exact(x):
    """The value as numerator and denominator; None for nan and infinity."""
    if isinstance(x, int): return x, 1
    try: return x.as_integer_ratio()
    except AttributeError: raise TypeError(f"can't convert type '{type(x).__name__}' to numerator/denominator") from None
    except (OverflowError, ValueError): return None

def _kind(types):
    kinds = {int if t is bool else t for t in types} or {int}
    if Decimal in kinds and float in kinds or Decimal in kinds and Fraction in kinds:
        a, b = sorted([t.__name__ for t in kinds if t is not int][:2])
        raise TypeError(f"don't know how to coerce {a} and {b}")
    return max(kinds, key=lambda t: _RANK.get(t, 4))

def _sum(data):
    """(type of the result, exact sum, number of items)"""
    parts, types, n, special = {}, set(), 0, None
    for x in data:
        n += 1
        types.add(type(x))
        e = _exact(x)
        if e is None: special = x if special is None else special + x
        else: parts[e[1]] = parts.get(e[1], 0) + e[0]
    if special is not None: return _kind(types), special, n
    total = Fraction(0)
    for d, p in parts.items(): total += Fraction(p, d)
    return _kind(types), total, n

def _to(x, T):
    if type(x) is T: return x
    if not isinstance(x, Fraction): return T(x)
    if T is int and x.denominator != 1: T = float
    if T is Decimal: return Decimal(x.numerator) / x.denominator
    return T(x)

def _squares(data, c=None):
    """(type, exact sum of squared distances from the mean, mean, number of items)"""
    if c is not None:
        center = Fraction(*_exact(c)) if _exact(c) else c
        T, s, n = _sum([d * d for d in [(Fraction(*_exact(x)) - center) for x in data]])
        kinds = {type(x) for x in data}
        return _kind(kinds | {type(c)}), s, c, n
    types, n, sx, sxx, special = set(), 0, {}, {}, None
    for x in data:
        n += 1
        types.add(type(x))
        e = _exact(x)
        if e is None: special = x if special is None else special + x
        else:
            sx[e[1]] = sx.get(e[1], 0) + e[0]
            sxx[e[1]] = sxx.get(e[1], 0) + e[0] * e[0]
    T = _kind(types)
    if special is not None: return T, special - special, special, n
    if not n: return T, Fraction(0), Fraction(0), 0
    a = sum([Fraction(p, d) for d, p in sx.items()], Fraction(0))
    b = sum([Fraction(p, d * d) for d, p in sxx.items()], Fraction(0))
    return T, (n * b - a * a) / n, a / n, n

def _root(x):
    """Square root of a fraction, rounded once."""
    if x == 0: return 0.0
    n, m = x.numerator, x.denominator
    q = (n.bit_length() - m.bit_length() - 109) // 2
    if q >= 0: s = _odd_root(n, m << 2 * q) << q; return float(s)
    return _odd_root(n << -2 * q, m) / (1 << -q)
def _odd_root(n, m):
    a = math.isqrt(n // m)
    return a | (a * a * m != n)
def _root_as(x, T):
    if T is Decimal:
        return (Decimal(x.numerator) / x.denominator).sqrt() if isinstance(x, Fraction) else x.sqrt()
    return _root(x) if isinstance(x, Fraction) else math.sqrt(x)

def _list(data):
    d = list(data)
    if not d: raise StatisticsError("no data points")
    return d

# ---- averages
def mean(data):
    T, total, n = _sum(data)
    if n < 1: raise StatisticsError("mean requires at least one data point")
    return _to(total / n, T)
def fmean(data, weights=None):
    data = list(data)
    if weights is None:
        if not data: raise StatisticsError("fmean requires at least one data point")
        return math.fsum(data) / len(data)
    weights = list(weights)
    if len(weights) != len(data): raise StatisticsError("data and weights must be the same length")
    total = math.fsum(weights)
    if not total: raise StatisticsError("sum of weights must be non-zero")
    return math.sumprod([float(x) for x in data], [float(w) for w in weights]) / total
def geometric_mean(data):
    logs = []
    zero = False
    for x in data:
        if x > 0.0 or math.isnan(x): logs.append(math.log(x))
        elif x == 0.0: zero = True
        else: raise StatisticsError(f"No negative inputs allowed {x!r}")
    if not logs and not zero: raise StatisticsError("Must have a non-empty dataset")
    return 0.0 if zero else math.exp(math.fsum(logs) / len(logs))
def harmonic_mean(data, weights=None):
    data = list(data)
    if not data: raise StatisticsError("harmonic_mean requires at least one data point")
    if len(data) == 1 and weights is None:
        if not isinstance(data[0], (int, float, Fraction, Decimal)): raise TypeError("unsupported type")
        if data[0] < 0: raise StatisticsError("harmonic mean does not support negative values")
        return data[0]
    if weights is None: weights, total = [1] * len(data), len(data)
    else:
        weights = list(weights)
        if len(weights) != len(data): raise StatisticsError("Number of weights does not match data size")
        total = _sum(weights)[1]
    if any([x < 0 for x in data]): raise StatisticsError("harmonic mean does not support negative values")
    if not all(data): return 0
    T, s, n = _sum([w / x if w else 0 for w, x in zip(weights, data)])
    if total <= 0: raise StatisticsError("Weighted sum must be positive")
    return _to(total / s, T)
def median(data):
    d = sorted(_median_data(data))
    n = len(d)
    return d[n // 2] if n % 2 else (d[n // 2 - 1] + d[n // 2]) / 2
def _median_data(data):
    d = list(data)
    if not d: raise StatisticsError("no median for empty data")
    return d
def median_low(data):
    d = sorted(_median_data(data))
    return d[(len(d) - 1) // 2]
def median_high(data):
    d = sorted(_median_data(data))
    return d[len(d) // 2]
def median_grouped(data, interval=1.0):
    d = sorted(_median_data(data))
    n = len(d)
    x = d[n // 2]
    i, j = bisect_left(d, x), bisect_right(d, x)
    try: interval, x = float(interval), float(x)
    except ValueError: raise TypeError("Value cannot be converted to a float") from None
    return x - interval / 2.0 + interval * (n / 2 - i) / (j - i)
def mode(data):
    top = Counter(iter(data)).most_common(1)
    if not top: raise StatisticsError("no mode for empty data")
    return top[0][0]
def multimode(data):
    counts = Counter(iter(data))
    if not counts: return []
    top = max(counts.values())
    return [x for x, n in counts.items() if n == top]

# ---- spread
def pvariance(data, mu=None):
    data = list(data)
    T, s, c, n = _squares(data, mu)
    if n < 1: raise StatisticsError("pvariance requires at least one data point")
    return _to(s / n, T)
def variance(data, xbar=None):
    data = list(data)
    T, s, c, n = _squares(data, xbar)
    if n < 2: raise StatisticsError("variance requires at least two data points")
    return _to(s / (n - 1), T)
def pstdev(data, mu=None):
    data = list(data)
    T, s, c, n = _squares(data, mu)
    if n < 1: raise StatisticsError("pstdev requires at least one data point")
    return _root_as(s / n, T)
def stdev(data, xbar=None):
    data = list(data)
    T, s, c, n = _squares(data, xbar)
    if n < 2: raise StatisticsError("stdev requires at least two data points")
    return _root_as(s / (n - 1), T)
def quantiles(data, *, n=4, method="exclusive"):
    if n < 1: raise StatisticsError("n must be at least 1")
    d = sorted(data)
    size = len(d)
    if size < 2:
        if size == 1: return d * (n - 1)
        raise StatisticsError("must have at least one data point")
    out = []
    if method == "inclusive":
        for i in range(1, n):
            j, r = divmod(i * (size - 1), n)
            out.append((d[j] * (n - r) + d[j + 1] * r) / n)
    elif method == "exclusive":
        for i in range(1, n):
            j = i * (size + 1) // n
            j = 1 if j < 1 else size - 1 if j > size - 1 else j
            r = i * (size + 1) - j * n
            out.append((d[j - 1] * (n - r) + d[j] * r) / n)
    else: raise ValueError(f"Unknown method: {method!r}")
    return out

# ---- two series
def _pair(x, y, what):
    if len(x) != len(y): raise StatisticsError(f"{what} requires that both inputs have same number of data points")
    if len(x) < 2: raise StatisticsError(f"{what} requires at least two data points")
def covariance(x, y, /):
    _pair(x, y, "covariance")
    mx, my = math.fsum(x) / len(x), math.fsum(y) / len(y)
    return math.sumprod([a - mx for a in x], [b - my for b in y]) / (len(x) - 1)
def correlation(x, y, /, *, method="linear"):
    _pair(x, y, "correlation")
    if method not in ("linear", "ranked"): raise ValueError(f"Unknown method: {method!r}")
    if method == "ranked":
        start = (len(x) - 1) / -2
        x, y = _rank(x, start=start), _rank(y, start=start)
    else:
        mx, my = math.fsum(x) / len(x), math.fsum(y) / len(y)
        x, y = [a - mx for a in x], [b - my for b in y]
    sxy, sxx, syy = math.sumprod(x, y), math.sumprod(x, x), math.sumprod(y, y)
    try: return sxy / _root(Fraction(sxx) * Fraction(syy)) if sxx != 0 != syy else 1 / 0
    except ZeroDivisionError: raise StatisticsError("at least one of the inputs is constant") from None
def _rank(data, *, start=1):
    order = sorted(zip(data, range(len(data))))
    i = start - 1
    out = [0] * len(data)
    for _, g in groupby(order, key=itemgetter(0)):
        group = list(g)
        for _, at in group: out[at] = i + (len(group) + 1) / 2
        i += len(group)
    return out
class LinearRegression(tuple):
    _fields = ("slope", "intercept")
    def __new__(cls, slope, intercept): return tuple.__new__(cls, (slope, intercept))
    slope = property(lambda s: s[0])
    intercept = property(lambda s: s[1])
    def __repr__(self): return f"LinearRegression(slope={self[0]!r}, intercept={self[1]!r})"
def linear_regression(x, y, /, *, proportional=False):
    _pair(x, y, "linear regression")
    if not proportional:
        mx, my = math.fsum(x) / len(x), math.fsum(y) / len(y)
        x, y = [a - mx for a in x], [b - my for b in y]
    sxy = math.sumprod(x, y) + 0.0
    sxx = math.sumprod(x, x)
    if not sxx: raise StatisticsError("x is constant")
    slope = sxy / sxx
    return LinearRegression(slope=slope, intercept=0.0 if proportional else my - slope * mx)

# ---- kernel density
_SQ5 = math.sqrt(5)
def _kernels():
    pi, cosh, exp, tau = math.pi, math.cosh, math.exp, math.tau
    k = {
        "normal": (lambda t: exp(-t * t / 2) / math.sqrt(tau), lambda t: 0.5 * math.erfc(-t / math.sqrt(2)), lambda p: NormalDist().inv_cdf(p), None),
        "logistic": (lambda t: 0.5 / (1.0 + cosh(t)), lambda t: 1.0 - 1.0 / (exp(t) + 1.0), lambda p: math.log(p / (1 - p)), None),
        "sigmoid": (lambda t: 1 / pi / cosh(t), lambda t: 2 / pi * math.atan(exp(t)), lambda p: math.log(math.tan(p * pi / 2)), None),
        "rectangular": (lambda t: 0.5, lambda t: 0.5 * t + 0.5, lambda p: 2 * p - 1, 1.0),
        "triangular": (lambda t: 1.0 - abs(t), lambda t: t * t * (0.5 if t < 0 else -0.5) + t + 0.5, lambda p: math.sqrt(2 * p) - 1 if p < 0.5 else 1 - math.sqrt(2 - 2 * p), 1.0),
        "parabolic": (lambda t: 0.75 * (1 - t * t), lambda t: -0.25 * t ** 3 + 0.75 * t + 0.5, lambda p: 2.0 * math.cos((math.acos(2.0 * p - 1.0) + pi) / 3.0), 1.0),
        "quartic": (lambda t: 0.9375 * (1 - t * t) ** 2, lambda t: math.sumprod((3 / 16, -5 / 8, 15 / 16, 0.5), (t ** 5, t ** 3, t, 1.0)), None, 1.0),
        "triweight": (lambda t: 1.09375 * (1 - t * t) ** 3, lambda t: math.sumprod((-5 / 32, 21 / 32, -35 / 32, 35 / 32, 0.5), (t ** 7, t ** 5, t ** 3, t, 1.0)), None, 1.0),
)VX", R"VX(        "cosine": (lambda t: pi / 4 * math.cos(pi / 2 * t), lambda t: 0.5 * math.sin(pi / 2 * t) + 0.5, lambda p: 2 * math.asin(2 * p - 1) / pi, 1.0)}
    k["gauss"], k["uniform"], k["epanechnikov"], k["biweight"] = k["normal"], k["rectangular"], k["parabolic"], k["quartic"]
    return k
def _kernel(data, h, kernel):
    if not len(data): raise StatisticsError("Empty data sequence")
    if not isinstance(data[0], (int, float)): raise TypeError("Data sequence must contain ints or floats")
    if h <= 0.0: raise StatisticsError(f"Bandwidth h must be positive, not {h=!r}")
    k = _kernels()
    if kernel not in k: raise StatisticsError(f"Unknown kernel name: {kernel!r}")
    return k[kernel]
def kde(data, h, kernel="normal", *, cumulative=False):
    pdf, cdf, inv, support = _kernel(data, h, kernel)
    f = cdf if cumulative else pdf
    n = len(data)
    if support is None:
        g = lambda x: math.fsum([f((x - d) / h) for d in data]) / (n if cumulative else n * h)
    else:
        d = sorted(data)
        w = h * support
        def g(x):
            i, j = bisect_left(d, x - w), bisect_right(d, x + w)
            s = math.fsum([f((x - q) / h) for q in d[i:j]])
            return (s + i) / n if cumulative else s / (n * h)
    g.__doc__ = f"{'CDF' if cumulative else 'PDF'} estimate with {h=!r} and {kernel=!r}"
    return g
def kde_random(data, h, kernel="normal", *, seed=None):
    pdf, cdf, inv, support = _kernel(data, h, kernel)
    if inv is None:
        def inv(p):
            lo, hi = -1.0, 1.0
            for _ in range(60):
                mid = (lo + hi) / 2
                if cdf(mid) < p: lo = mid
                else: hi = mid
            return (lo + hi) / 2
    r = _random.Random(seed)
    return lambda: r.choice(data) + h * inv(r.random())

# ---- the normal distribution
class NormalDist:
    __slots__ = {"_mu": "Arithmetic mean of a normal distribution", "_sigma": "Standard deviation of a normal distribution"}
    def __init__(self, mu=0.0, sigma=1.0):
        if sigma < 0.0: raise StatisticsError("sigma must be non-negative")
        self._mu, self._sigma = float(mu), float(sigma)
    @classmethod
    def from_samples(cls, data):
        data = list(data)
        T, s, c, n = _squares(data)
        if n < 2: raise StatisticsError("stdev requires at least two data points")
        return cls(float(c), _root(s / (n - 1)) if isinstance(s, Fraction) else s)
    def samples(self, n, *, seed=None):
        rnd = _random.random if seed is None else _random.Random(seed).random
        return [self.inv_cdf(rnd()) for _ in range(n)] if _NEW_SAMPLES else [_random.gauss(self._mu, self._sigma) for _ in range(n)]
    def pdf(self, x):
        v = self._sigma * self._sigma
        if not v: raise StatisticsError("pdf() not defined when sigma is zero")
        d = x - self._mu
        return math.exp(d * d / (-2.0 * v)) / math.sqrt(math.tau * v)
    def cdf(self, x):
        if not self._sigma: raise StatisticsError("cdf() not defined when sigma is zero")
        return 0.5 * math.erfc((self._mu - x) / (self._sigma * math.sqrt(2.0)))
    def inv_cdf(self, p):
        if p <= 0.0 or p >= 1.0: raise StatisticsError("p must be in the range 0.0 < p < 1.0")
        return _inverse_normal(p, self._mu, self._sigma)
    def quantiles(self, n=4): return [self.inv_cdf(i / n) for i in range(1, n)]
    def overlap(self, other):
        if not isinstance(other, NormalDist): raise TypeError("Expected another NormalDist instance")
        X, Y = (self, other) if (self._sigma, self._mu) <= (other._sigma, other._mu) else (other, self)
        vx, vy = X.variance, Y.variance
        if not vx or not vy: raise StatisticsError("overlap() not defined when sigma is zero")
        dv, dm = vy - vx, abs(Y._mu - X._mu)
        if not dv: return math.erfc(dm / (2.0 * X._sigma * math.sqrt(2.0)))
        a = X._mu * vy - Y._mu * vx
        b = X._sigma * Y._sigma * math.sqrt(dm * dm + dv * math.log(vy / vx))
        p, q = (a + b) / dv, (a - b) / dv
        return 1.0 - (abs(Y.cdf(p) - X.cdf(p)) + abs(Y.cdf(q) - X.cdf(q)))
    def zscore(self, x):
        if not self._sigma: raise StatisticsError("zscore() not defined when sigma is zero")
        return (x - self._mu) / self._sigma
    mean = property(lambda self: self._mu)
    median = property(lambda self: self._mu)
    mode = property(lambda self: self._mu)
    stdev = property(lambda self: self._sigma)
    variance = property(lambda self: self._sigma * self._sigma)
    def __add__(a, b):
        if isinstance(b, NormalDist): return NormalDist(a._mu + b._mu, math.hypot(a._sigma, b._sigma))
        return NormalDist(a._mu + b, a._sigma)
    def __sub__(a, b):
        if isinstance(b, NormalDist): return NormalDist(a._mu - b._mu, math.hypot(a._sigma, b._sigma))
        return NormalDist(a._mu - b, a._sigma)
    def __mul__(a, b): return NormalDist(a._mu * b, a._sigma * abs(b))
    def __truediv__(a, b): return NormalDist(a._mu / b, a._sigma / abs(b))
    def __pos__(a): return NormalDist(a._mu, a._sigma)
    def __neg__(a): return NormalDist(-a._mu, a._sigma)
    __radd__, __rmul__ = __add__, __mul__
    def __rsub__(a, b): return -(a - b)
    def __eq__(a, b): return a._mu == b._mu and a._sigma == b._sigma if isinstance(b, NormalDist) else NotImplemented
    def __hash__(self): return hash((self._mu, self._sigma))
    def __repr__(self): return f"{type(self).__name__}(mu={self._mu!r}, sigma={self._sigma!r})"
    def __getstate__(self): return self._mu, self._sigma
    def __setstate__(self, state): self._mu, self._sigma = state
_NEW_SAMPLES = True

# Rational approximations of the inverse (Wichura 1988, algorithm AS241, PPND16)
_A = (2.50908_09287_30122_6727e+3, 3.34305_75583_58812_8105e+4, 6.72657_70927_00870_0853e+4, 4.59219_53931_54987_1457e+4, 1.37316_93765_50946_1125e+4, 1.97159_09503_06551_4427e+3, 1.33141_66789_17843_7745e+2, 3.38713_28727_96366_6080e+0)
_B = (5.22649_52788_52854_5610e+3, 2.87290_85735_72194_2674e+4, 3.93078_95800_09271_0610e+4, 2.12137_94301_58659_5867e+4, 5.39419_60214_24751_1077e+3, 6.87187_00749_20579_0830e+2, 4.23133_30701_60091_1252e+1, 1.0)
_C = (7.74545_01427_83414_07640e-4, 2.27238_44989_26918_45833e-2, 2.41780_72517_74506_11770e-1, 1.27045_82524_52368_38258e+0, 3.64784_83247_63204_60504e+0, 5.76949_72214_60691_40550e+0, 4.63033_78461_56545_29590e+0, 1.42343_71107_49683_57734e+0)
_D = (1.05075_00716_44416_84324e-9, 5.47593_80849_95344_94600e-4, 1.51986_66563_61645_71966e-2, 1.48103_97642_74800_74590e-1, 6.89767_33498_51000_04550e-1, 1.67638_48301_83803_84940e+0, 2.05319_16266_37758_82187e+0, 1.0)
_E = (2.01033_43992_92288_13265e-7, 2.71155_55687_43487_57815e-5, 1.24266_09473_88078_43860e-3, 2.65321_89526_57612_30930e-2, 2.96560_57182_85048_91230e-1, 1.78482_65399_17291_33580e+0, 5.46378_49111_64114_36990e+0, 6.65790_46435_01103_77720e+0)
_F = (2.04426_31033_89939_78564e-15, 1.42151_17583_16445_88870e-7, 1.84631_83175_10054_68180e-5, 7.86869_13114_56132_59100e-4, 1.48753_61290_85061_48525e-2, 1.36929_88092_27358_05310e-1, 5.99832_20655_58879_37690e-1, 1.0)
def _poly(c, x):
    r = 0.0
    for k in c: r = r * x + k
    return r
def _inverse_normal(p, mu, sigma):
    q = p - 0.5
    if math.fabs(q) <= 0.425:
        r = 0.180625 - q * q
        return mu + _poly(_A, r) * q / _poly(_B, r) * sigma
    r = math.sqrt(-math.log(p if q <= 0.0 else 1.0 - p))
    if r <= 5.0: x = _poly(_C, r - 1.6) / _poly(_D, r - 1.6)
    else: x = _poly(_E, r - 5.0) / _poly(_F, r - 5.0)
    return mu + (-x if q < 0.0 else x) * sigma
)VX", nullptr};
const char* const M97[] = {R"VX(whitespace = " \t\n\r\x0b\x0c"
ascii_lowercase = "abcdefghijklmnopqrstuvwxyz"
ascii_uppercase = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
ascii_letters = ascii_lowercase + ascii_uppercase
digits = "0123456789"
hexdigits = digits + "abcdef" + "ABCDEF"
octdigits = "01234567"
punctuation = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"
printable = digits + ascii_letters + punctuation + whitespace

def capwords(s, sep=None):
    return (sep or " ").join([w.capitalize() for w in s.split(sep)])

class Template:
    delimiter = "$"
    idpattern = "(?a:[_a-z][_a-z0-9]*)"
    braceidpattern = None
    flags = None
    def __init_subclass__(cls):
        super().__init_subclass__()
        cls._compile()
    @classmethod
    def _compile(cls):
        import re
        p = cls.__dict__.get("pattern")
        if not p:
            d = re.escape(cls.delimiter)
            p = rf"{d}(?:(?P<escaped>{d})|(?P<named>{cls.idpattern})|{{(?P<braced>{cls.braceidpattern or cls.idpattern})}}|(?P<invalid>))"
        cls.pattern = p if isinstance(p, re.Pattern) else re.compile(p, (re.IGNORECASE if cls.flags is None else cls.flags) | re.VERBOSE)
    def __init__(self, template):
        self.template = template
        if isinstance(self.pattern, str): type(self)._compile()
    pattern = ""
    def _invalid(self, m):
        i = m.start("invalid")
        lines = self.template[:i].splitlines(keepends=True)
        col, line = (1, 1) if not lines else (i - len("".join(lines[:-1])), len(lines))
        raise ValueError(f"Invalid placeholder in string: line {line}, col {col}")
    def _run(self, values, safe):
        def replace(m):
            name = m.group("named") or m.group("braced")
            if name is not None:
                if safe:
                    try: return str(values[name])
                    except KeyError: return m.group()
                return str(values[name])
            if m.group("escaped") is not None: return self.delimiter
            if m.group("invalid") is not None:
                if safe: return m.group()
                self._invalid(m)
            raise ValueError("Unrecognized named group in pattern", self.pattern)
        return self.pattern.sub(replace, self.template)
    def _values(self, mapping, kw):
        if mapping is None: return kw
        if not kw: return mapping
        from collections import ChainMap
        return ChainMap(kw, mapping)
    def substitute(self, mapping=None, /, **kw): return self._run(self._values(mapping, kw), False)
    def safe_substitute(self, mapping=None, /, **kw): return self._run(self._values(mapping, kw), True)
    def is_valid(self): return all([m.group("invalid") is None for m in self.pattern.finditer(self.template)])
    def get_identifiers(self):
        out = []
        for m in self.pattern.finditer(self.template):
            n = m.group("named") or m.group("braced")
            if n is not None and n not in out: out.append(n)
        return out

class Formatter:
    """str.format() in steps that a subclass can replace."""
    def format(self, format_string, /, *args, **kwargs): return self.vformat(format_string, args, kwargs)
    def vformat(self, format_string, args, kwargs):
        used = set()
        result, _ = self._vformat(format_string, args, kwargs, used, 2)
        self.check_unused_args(used, args, kwargs)
        return result
    def _vformat(self, text, args, kwargs, used, depth, auto=0):
        if depth < 0: raise ValueError("Max string recursion exceeded")
        out = []
        for literal, field, spec, conversion in self.parse(text):
            if literal: out.append(literal)
            if field is None: continue
            first, _ = _split_field(field)
            if first == "":
                if auto is False: raise ValueError("cannot switch from manual field specification to automatic field numbering")
                field = str(auto) + field
                auto += 1
            elif isinstance(first, int):
                if auto: raise ValueError("cannot switch from automatic field numbering to manual field specification")
                auto = False
            obj, key = self.get_field(field, args, kwargs)
            used.add(key)
            obj = self.convert_field(obj, conversion)
            spec, auto = self._vformat(spec, args, kwargs, used, depth - 1, auto)
            out.append(self.format_field(obj, spec))
        return "".join(out), auto
    def get_value(self, key, args, kwargs): return args[key] if isinstance(key, int) else kwargs[key]
    def check_unused_args(self, used_args, args, kwargs): pass
    def format_field(self, value, format_spec): return format(value, format_spec)
    def convert_field(self, value, conversion):
        if conversion is None: return value
        if conversion == "s": return str(value)
        if conversion == "r": return repr(value)
        if conversion == "a": return ascii(value)
        raise ValueError(f"Unknown conversion specifier {conversion!s}")
    def get_field(self, field_name, args, kwargs):
        first, rest = _split_field(field_name)
        obj = self.get_value(first, args, kwargs)
        for is_attr, i in rest: obj = getattr(obj, i) if is_attr else obj[i]
        return obj, first
    def parse(self, format_string):
        """(text before the field, field name, format spec, conversion) for every field"""
        s, i, lit = format_string, 0, []
        while i < len(s):
            c = s[i]
            if c in "{}" and s[i + 1:i + 2] == c:
                yield "".join(lit) + c, None, None, None
                lit, i = [], i + 2
                continue
            if c == "}": raise ValueError("Single '}' encountered in format string")
            if c != "{":
                lit.append(c)
                i += 1
                continue
            depth, j, brackets = 1, i + 1, False
            colon = None
            while j < len(s) and depth:
                ch = s[j]
                if ch == "[" and colon is None: brackets = True
                elif ch == "]" and colon is None: brackets = False
                elif not brackets:
                    if ch == "{": depth += 1
                    elif ch == "}": depth -= 1
                    elif ch == ":" and depth == 1 and colon is None: colon = j
                j += 1
            if depth: raise ValueError("Single '{' encountered in format string" if j == i + 1 else "expected '}' before end of string")
            name, spec = s[i + 1:colon if colon is not None else j - 1], s[colon + 1:j - 1] if colon is not None else ""
            conversion = None
            k = name.rfind("!")
            if k >= 0 and "]" not in name[k:]:
                name, conversion = name[:k], name[k + 1:]
                if len(conversion) != 1: raise ValueError("end of string while looking for conversion specifier" if not conversion else "expected ':' after conversion specifier")
            yield "".join(lit), name, spec, conversion
            lit, i = [], j
        if lit: yield "".join(lit), None, None, None

def _split_field(name):
    end = min([i for i in (name.find("."), name.find("[")) if i >= 0] or [len(name)])
    first, rest, i = name[:end], [], end
    while i < len(name):
        if name[i] == ".":
            j = i + 1
            while j < len(name) and name[j] not in ".[": j += 1
            if j == i + 1: raise ValueError("Empty attribute in format string")
            rest.append((True, name[i + 1:j]))
            i = j
        elif name[i] == "[":
            j = name.find("]", i)
            if j < 0: raise ValueError("Missing ']' in format string")
            key = name[i + 1:j]
            if not key: raise ValueError("Empty attribute in format string")
            rest.append((False, int(key) if key.isdecimal() else key))
            i = j + 1
        else: raise ValueError("Only '.' or '[' may follow ']' in format field specifier")
    return int(first) if first.isdecimal() else first, rest
)VX", nullptr};
const char* const M98[] = {R"VX(# Binary records: struct.pack("<IH", 1, 2)
class error(Exception): pass
def calcsize(fmt): return __struct_size(fmt)
def pack(fmt, *values): return __struct_pack(fmt, values)
def pack_into(fmt, buffer, offset, *values):
    b = __struct_pack(fmt, values)
    if offset < 0: offset += len(buffer)
    if offset < 0 or offset + len(b) > len(buffer): raise error(f"pack_into requires a buffer of at least {offset + len(b)} bytes for packing {len(b)} bytes at offset {offset} (actual buffer size is {len(buffer)})")
    buffer[offset:offset + len(b)] = b
def _bytes(b): return b if isinstance(b, (bytes, bytearray)) else bytes(b)
def unpack(fmt, buffer): return __struct_unpack(fmt, _bytes(buffer), 0, True)
def unpack_from(fmt, /, buffer, offset=0): return __struct_unpack(fmt, _bytes(buffer), offset, False)
def iter_unpack(fmt, buffer):
    b, n = _bytes(buffer), calcsize(fmt)
    if n == 0: raise error("cannot iteratively unpack with a struct of length 0")
    if len(b) % n: raise error(f"iterative unpacking requires a buffer of a multiple of {n} bytes")
    return (__struct_unpack(fmt, b[i:i + n], 0, True) for i in range(0, len(b), n))
class Struct:
    def __init__(self, format): self.format, self.size = format, calcsize(format)
    def pack(self, *values): return __struct_pack(self.format, values)
    def pack_into(self, buffer, offset, *values): pack_into(self.format, buffer, offset, *values)
    def unpack(self, buffer): return unpack(self.format, buffer)
    def unpack_from(self, buffer, offset=0): return unpack_from(self.format, buffer, offset)
    def iter_unpack(self, buffer): return iter_unpack(self.format, buffer)
    def __repr__(self): return f"_struct.Struct({self.format!r})"
)VX", nullptr};
const char* const M99[] = {R"VX(# profile: standard
# Running other programs. The module can be imported in the standard profile, but starting a program needs the trusted one.
import _process, os, sys, io, time as _time
PIPE, STDOUT, DEVNULL = -1, -2, -3
class SubprocessError(Exception): pass
class CalledProcessError(SubprocessError):
    def __init__(self, returncode, cmd, output=None, stderr=None):
        super().__init__(returncode, cmd, output, stderr)
        self.returncode, self.cmd, self.output, self.stderr = returncode, cmd, output, stderr
    stdout = property(lambda s: s.output)
    def __str__(self): return f"Command '{self.cmd}' died with <Signals {-self.returncode}>." if self.returncode < 0 else f"Command '{self.cmd}' returned non-zero exit status {self.returncode}."
class TimeoutExpired(SubprocessError):
    def __init__(self, cmd, timeout, output=None, stderr=None):
        super().__init__(cmd, timeout, output, stderr)
        self.cmd, self.timeout, self.output, self.stderr = cmd, timeout, output, stderr
    stdout = property(lambda s: s.output)
    def __str__(self): return f"Command '{self.cmd}' timed out after {self.timeout} seconds"
class CompletedProcess:
    def __init__(self, args, returncode, stdout=None, stderr=None): self.args, self.returncode, self.stdout, self.stderr = args, returncode, stdout, stderr
    def check_returncode(self):
        if self.returncode: raise CalledProcessError(self.returncode, self.args, self.stdout, self.stderr)
    def __repr__(self): return "CompletedProcess(" + ", ".join([f"args={self.args!r}", f"returncode={self.returncode!r}"] + [f"{n}={v!r}" for n, v in (("stdout", self.stdout), ("stderr", self.stderr)) if v is not None]) + ")"
class _Pipe:
    """One end of a pipe to the program, as a file."""
    def __init__(self, fd, encoding=None, errors="strict"): self._fd, self._enc, self._err, self._buf, self.closed, self._end = fd, encoding, errors or "strict", b"", False, False
    def fileno(self): return self._fd
    def _fill(self):
        if self.closed: raise ValueError("I/O operation on closed file.")
        d = b"" if self._end else _process.read(self._fd, 65536)
        self._end = not d
        self._buf += d
        return bool(d)
    def _out(self, d): return d if self._enc is None else d.decode(self._enc, self._err).replace("\r\n", "\n")
    def read(self, n=-1):
        while (n is None or n < 0 or len(self._buf) < n) and self._fill(): pass
        k = len(self._buf) if n is None or n < 0 else n
        d, self._buf = self._buf[:k], self._buf[k:]
        return self._out(d)
    def readline(self):
        while b"\n" not in self._buf and self._fill(): pass
        k = self._buf.find(b"\n") + 1 or len(self._buf)
        d, self._buf = self._buf[:k], self._buf[k:]
        return self._out(d)
    def readlines(self): return list(self)
    def __iter__(self):
        while line := self.readline(): yield line
    def write(self, d):
        if self.closed: raise ValueError("I/O operation on closed file.")
        _process.write(self._fd, d if self._enc is None else d.encode(self._enc, self._err))
        return len(d)
    def flush(self): pass
    def close(self):
        if not self.closed:
            self.closed = True
            _process.close(self._fd)
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
def list2cmdline(seq):
    out = []
    for a in map(os.fsdecode, seq):
        out.append('"' + a.replace('"', '\\"') + '"' if not a or " " in a or "\t" in a or '"' in a else a)
    return " ".join(out)
def _stdio(x):
    if x is None or isinstance(x, int): return x
    if isinstance(x, _Pipe): raise ValueError("connecting two programs directly is not supported: read the output and pass it as input")
    x.flush()
    if x in (sys.stdout, sys.stderr): return None
    return x.fileno()
class Popen:
    def __init__(self, args, bufsize=-1, executable=None, stdin=None, stdout=None, stderr=None, preexec_fn=None, close_fds=True, shell=False, cwd=None, env=None, universal_newlines=None,
                 startupinfo=None, creationflags=0, restore_signals=True, start_new_session=False, pass_fds=(), *, encoding=None, errors=None, text=None, **kw):
        self.args = args
        if preexec_fn is not None: raise ValueError("preexec_fn is not supported")
        text = text or universal_newlines or encoding or errors
        enc = encoding or "utf-8" if text else None
        if shell:
            cmd = args if isinstance(args, str) else list2cmdline(args)
            if os.name == "nt": argv = [os.environ.get("COMSPEC", "cmd.exe"), "/c", cmd]
            else: argv = ["/system/bin/sh" if sys.platform == "android" and not os.path.exists("/bin/sh") else "/bin/sh", "-c", cmd]
        elif isinstance(args, (str, bytes)) or hasattr(args, "__fspath__"): argv = [os.fsdecode(args)]
        else: argv = [os.fsdecode(a) for a in args]
        if executable is not None: argv[0] = os.fsdecode(executable)
        sys.stdout.flush()
        self.pid, i, o, e = _process.spawn(argv, cwd, None if env is None else {os.fsdecode(k): os.fsdecode(v) for k, v in env.items()}, _stdio(stdin), _stdio(stdout), _stdio(stderr))
        self.stdin, self.stdout, self.stderr = [None if p is None else _Pipe(p, enc, errors) for p in (i, o, e)]
        self.returncode, self._enc, self._errors = None, enc, errors or "strict"
        self._got = (b"", b"")
    def __class_getitem__(cls, i): return cls
    def poll(self):
        if self.returncode is None: self.returncode = _process.poll(self.pid)
        return self.returncode
    def wait(self, timeout=None):
        if self.returncode is None:
            self.returncode = _process.wait(self.pid, timeout)
            if self.returncode is None: raise TimeoutExpired(self.args, timeout)
        return self.returncode
    def communicate(self, input=None, timeout=None):
        if input is not None and self.stdin is None: raise ValueError("Cannot send input: stdin is not a pipe")
        if input is not None and self._enc: input = input.encode(self._enc, self._errors)
        fds = [None if p is None or p.closed else p._fd for p in (self.stdin, self.stdout, self.stderr)]
        out, err, finished = _process.communicate(self.pid, *fds, input, timeout)
        out, err = self._got[0] + (self.stdout._buf if self.stdout else b"") + out, self._got[1] + (self.stderr._buf if self.stderr else b"") + err
        if self.stdin: self.stdin.closed = True
        if not finished:
            self._got = (out, err)
            if self.stdout: self.stdout._buf = b""
            if self.stderr: self.stderr._buf = b""
            raise TimeoutExpired(self.args, timeout, out, err)
        for p in (self.stdout, self.stderr):
            if p: p.closed = True
        self.wait()
        conv = lambda p, d: None if p is None else p._out(d)
        return conv(self.stdout, out), conv(self.stderr, err)
    def send_signal(self, sig):
        if self.poll() is None: _process.kill(self.pid, int(sig))
    def terminate(self): self.send_signal(15)
    def kill(self): self.send_signal(9)
    def __enter__(self): return self
    def __exit__(self, *a):
        for p in (self.stdout, self.stderr, self.stdin):
            if p: p.close()
        self.wait()
    def __repr__(self): return f"<Popen: returncode: {self.returncode} args: {self.args!r}>"
def run(*popenargs, input=None, capture_output=False, timeout=None, check=False, **kw):
    if input is not None:
        if kw.get("stdin") is not None: raise ValueError("stdin and input arguments may not both be used.")
        kw["stdin"] = PIPE
    if capture_output:
        if kw.get("stdout") is not None or kw.get("stderr") is not None: raise ValueError("stdout and stderr arguments may not be used with capture_output.")
        kw["stdout"] = kw["stderr"] = PIPE
    with Popen(*popenargs, **kw) as p:
        try: out, err = p.communicate(input, timeout=timeout)
        except TimeoutExpired as e:
            p.kill()
            e.output, e.stderr = (p._got if p._got != (b"", b"") else (None, None))
            raise
        if check and p.returncode: raise CalledProcessError(p.returncode, p.args, out, err)
        return CompletedProcess(p.args, p.returncode, out, err)
def call(*a, timeout=None, **kw):
    with Popen(*a, **kw) as p:
        try: return p.wait(timeout=timeout)
        except BaseException:
            p.kill()
            raise
def check_call(*a, **kw):
    if r := call(*a, **kw): raise CalledProcessError(r, a[0] if a else kw.get("args"))
    return 0
def check_output(*a, timeout=None, **kw): return run(*a, stdout=PIPE, timeout=timeout, check=True, **kw).stdout
def getstatusoutput(cmd, *, encoding=None, errors=None):
    r = run(cmd, shell=True, text=True, stdout=PIPE, stderr=STDOUT)
    return r.returncode, r.stdout.removesuffix("\n")
def getoutput(cmd, **kw): return getstatusoutput(cmd)[1]
)VX", nullptr};
const char* const M100[] = {R"VX(# Interpreter information. version_info is the version of Python whose language and library VX follows; the version of VX is vx_version.
maxsize = 9223372036854775807
maxunicode = 0x10FFFF
byteorder = "little"
class _VersionInfo(tuple):
    major, minor, micro, releaselevel, serial = property(lambda s: s[0]), property(lambda s: s[1]), property(lambda s: s[2]), property(lambda s: s[3]), property(lambda s: s[4])
    def __repr__(self): return "sys.version_info(major=%d, minor=%d, micro=%d, releaselevel=%r, serial=%d)" % tuple(self)
version_info = _VersionInfo((3, 13, 0, "final", 0))
vx_version = "1.1"
hexversion = 0x030d00f0
version = f"3.13.0 (VX {vx_version}, C++20 bytecode VM)"
copyright = "VX is a part of Vexa."
platform = __sys_platform()
argv = __sys_argv()
path = __sys_path()
orig_argv = list(argv)
executable = ""
prefix = base_prefix = exec_prefix = base_exec_prefix = ""
api_version = 1013
abiflags = ""
builtin_module_names = ()
modules = __sys_modules()
meta_path, path_hooks, path_importer_cache, warnoptions = [], [], {}, []
dont_write_bytecode = True
stdlib_module_names = frozenset(__sys_library())
class _Info:
    def __init__(self, **kw): self.__dict__.update(kw)
    def __repr__(self): return "(" + ", ".join([f"{k}={v!r}" for k, v in self.__dict__.items()]) + ")"
class _Implementation(_Info): pass
implementation = _Implementation(name="vexa", version=version_info, cache_tag=None, hexversion=hexversion)
float_info = _Info(max=1.7976931348623157e308, max_exp=1024, max_10_exp=308, min=2.2250738585072014e-308, min_exp=-1021, min_10_exp=-307, dig=15, mant_dig=53, epsilon=2.220446049250313e-16, radix=2, rounds=1)
int_info = _Info(bits_per_digit=32, sizeof_digit=4, default_max_str_digits=4300, str_digits_check_threshold=640)
hash_info = _Info(width=53, modulus=9007199254740881, inf=314159, nan=0)
flags = _Info(debug=0, inspect=0, interactive=0, optimize=0, dont_write_bytecode=1, no_user_site=0, no_site=0, ignore_environment=0, verbose=0, bytes_warning=0, quiet=0, hash_randomization=0, isolated=0, dev_mode=False, utf8_mode=1, safe_path=False)

class _Binary:
    def __init__(self, stream): self._s = stream
    def write(self, b):
        self._s.write(bytes(b).decode("utf-8", "replace"))
        return len(b)
    def flush(self): self._s.flush()
class _Stream:
    encoding, errors, newlines, closed, mode = "utf-8", "strict", None, False, "w"
    def __init__(self, err): self._err, self.name = err, "<stderr>" if err else "<stdout>"
    def write(self, s):
        if not isinstance(s, str): raise TypeError(f"write() argument must be str, not {type(s).__name__}")
        __sys_write(s, self._err)
        return len(s)
    def writelines(self, lines):
        for l in lines: self.write(l)
    def flush(self): __sys_flush(self._err)
    def isatty(self):
        try: import _os
        except ImportError: return False
        return _os.isatty(2 if self._err else 1)
    def fileno(self): return 2 if self._err else 1
    def readable(self): return False
    def writable(self): return True
    def reconfigure(self, **kw): pass
    @property
    def buffer(self): return _Binary(self)
class _Input:
    encoding, errors, closed, name, mode = "utf-8", "strict", False, "<stdin>", "r"
    def readline(self, n=-1):
        try: return input() + "\n"
        except EOFError: return ""
    def __iter__(self): return self
    def __next__(self):
        l = self.readline()
        if not l: raise StopIteration
        return l
    def read(self, n=-1): return "".join(self)
    def readlines(self): return list(self)
    def isatty(self):
        try: import _os
        except ImportError: return False
        return _os.isatty(0)
    def fileno(self): return 0
    def readable(self): return True
    def reconfigure(self, **kw): pass
stdout = __stdout__ = _Stream(False)
stderr = __stderr__ = _Stream(True)
stdin = __stdin__ = _Input()

def exit(code=None): raise SystemExit(code)
def getrecursionlimit(): return __sys_getrec()
def setrecursionlimit(n): __sys_setrec(n)
def exc_info():
    e = __exc_current()
    return (None, None, None) if e is None else (type(e), e, e.__traceback__)
def exception(): return __exc_current()
def excepthook(t, v, tb):
    import traceback
    traceback.print_exception(v)
__excepthook__ = excepthook
def intern(s): return s
def getsizeof(x, default=0):
    n = len(x) if hasattr(x, "__len__") else 0
    return {str: 49 + n, bytes: 33 + n, list: 56 + 16 * n, tuple: 40 + 16 * n, dict: 64 + 40 * n, set: 64 + 40 * n}.get(type(x), 32 if isinstance(x, (int, float)) else 64)
def getdefaultencoding(): return "utf-8"
def getfilesystemencoding(): return "utf-8"
def getrefcount(x): return 2
def gettrace(): return None
def settrace(f): pass
def setprofile(f): pass
def getswitchinterval(): return 0.005
def setswitchinterval(n): pass
def is_finalizing(): return False
def get_int_max_str_digits(): return 0
def set_int_max_str_digits(n): pass
def audit(*a): pass
def addaudithook(f): pass
def displayhook(v):
    if v is not None: print(repr(v))
def _getframe(depth=0):
    from _types import _Frame
    out = None
    for file, line, name, module, g in reversed(__stack()[1 + depth:]):
        f = _Frame(file, name, line)
        f.f_globals, f.f_back, out = g, out, f
    if out is None: raise ValueError("call stack is not deep enough")
    return out
def _getframemodulename(depth=0): return __stack()[1 + depth][3]
)VX", nullptr};
const char* const M101[] = {R"VX(# TAR archives (ustar, GNU long names, PAX), plain or gzip. Extracting refuses members that would leave the target folder.
import io, struct, time as _time
class TarError(Exception): pass
class ReadError(TarError): pass
class CompressionError(TarError): pass
class StreamError(TarError): pass
class HeaderError(TarError): pass
class ExtractError(TarError): pass
class FilterError(TarError): pass
class AbsolutePathError(FilterError): pass
class OutsideDestinationError(FilterError): pass
class SpecialFileError(FilterError): pass
class AbsoluteLinkError(FilterError): pass
class LinkOutsideDestinationError(FilterError): pass
BLOCKSIZE, RECORDSIZE = 512, 10240
REGTYPE, AREGTYPE, LNKTYPE, SYMTYPE, CHRTYPE, BLKTYPE, DIRTYPE, FIFOTYPE, CONTTYPE = b"0", b"\0", b"1", b"2", b"3", b"4", b"5", b"6", b"7"
USTAR_FORMAT, GNU_FORMAT, PAX_FORMAT = 0, 1, 2
DEFAULT_FORMAT, ENCODING = PAX_FORMAT, "utf-8"
def _num(b): return int.from_bytes(b[1:], "big") if b[:1] in (b"\x80", b"\xff") else int(b.split(b"\0")[0].strip() or b"0", 8)
def _text(b): return b.split(b"\0", 1)[0].decode("utf-8", "surrogateescape")
class TarInfo:
    def __init__(self, name=""):
        self.name, self.mode, self.uid, self.gid, self.size, self.mtime, self.type, self.linkname, self.uname, self.gname, self.devmajor, self.devminor, self.offset, self.offset_data, self.pax_headers, self.chksum = name, 0o644, 0, 0, 0, 0, REGTYPE, "", "", "", 0, 0, 0, 0, {}, 0
    path = property(lambda s: s.name, lambda s, v: setattr(s, "name", v))
    linkpath = property(lambda s: s.linkname, lambda s, v: setattr(s, "linkname", v))
    def isfile(self): return self.type in (REGTYPE, AREGTYPE, CONTTYPE)
    isreg = isfile
    def isdir(self): return self.type == DIRTYPE
    def issym(self): return self.type == SYMTYPE
    def islnk(self): return self.type == LNKTYPE
    def isdev(self): return self.type in (CHRTYPE, BLKTYPE, FIFOTYPE)
    def ischr(self): return self.type == CHRTYPE
    def isblk(self): return self.type == BLKTYPE
    def isfifo(self): return self.type == FIFOTYPE
    def replace(self, **kw):
        t = TarInfo()
        t.__dict__.update({**self.__dict__, **{k: v for k, v in kw.items() if k != "deep"}})
        return t
    def _block(self, name, size, kind, link=""):
        n, prefix = name.encode("utf-8", "surrogateescape"), b""
        if len(n) > 100:
            k = n.rfind(b"/", 0, 156)
            prefix, n = (n[:k], n[k + 1:]) if k > 0 and len(n) - k - 1 <= 100 else (b"", n[:100])
        o = lambda v, w: (b"%0*o\0" % (w - 1, v)) if 0 <= v < 8 ** (w - 1) else b"\x80" + v.to_bytes(w - 1, "big")
        b = n.ljust(100, b"\0") + o(self.mode & 0o7777, 8) + o(self.uid, 8) + o(self.gid, 8) + o(size, 12) + o(int(self.mtime), 12) + b" " * 8 + kind + link.encode()[:100].ljust(100, b"\0") + b"ustar\x0000" + self.uname.encode()[:31].ljust(32, b"\0") + self.gname.encode()[:31].ljust(32, b"\0") + o(0, 8) + o(0, 8) + prefix.ljust(155, b"\0") + b"\0" * 12
        return b[:148] + b"%06o\0 " % sum(b) + b[156:]
    def tobuf(self, format=DEFAULT_FORMAT, encoding=ENCODING, errors="surrogateescape"):
        name, pax = self.name + ("/" if self.isdir() and not self.name.endswith("/") else ""), dict(self.pax_headers)
        n = name.encode("utf-8", "surrogateescape")
        if len(n) > 100 and not (0 < n.rfind(b"/", 0, 156) and len(n) - n.rfind(b"/", 0, 156) - 1 <= 100) or not name.isascii(): pax["path"] = name
        if len(self.linkname.encode()) > 100 or not self.linkname.isascii(): pax["linkpath"] = self.linkname
        if isinstance(self.mtime, float) and self.mtime != int(self.mtime): pax["mtime"] = str(self.mtime)
        out = b""
        if pax:
            recs = b""
            for k, v in pax.items():
                r = f" {k}={v}\n".encode("utf-8", "surrogateescape")
                l = len(r) + 1
                while len(str(l)) + len(r) != l: l = len(str(l)) + len(r)
                recs += str(l).encode() + r
            h = TarInfo()
            out = h._block("././@PaxHeader", len(recs), b"x") + recs.ljust((len(recs) + 511) // 512 * 512, b"\0")
        return out + self._block(name, self.size if self.isfile() else 0, self.type, self.linkname)
    def __repr__(self): return f"<TarInfo {self.name!r}>"
def data_filter(m, dest):
    m = tar_filter(m, dest)
    import os
    if m.issym() or m.islnk():
        if os.path.isabs(m.linkname): raise AbsoluteLinkError(f"{m.name!r} is a link to an absolute path")
        t = os.path.realpath(os.path.join(dest, os.path.dirname(m.name) if m.issym() else "", m.linkname))
        if os.path.commonpath([t, os.path.realpath(dest)]) != os.path.realpath(dest): raise LinkOutsideDestinationError(f"{m.name!r} would link to {t!r}, which is outside the destination")
    elif not m.isfile() and not m.isdir(): raise SpecialFileError(f"{m.name!r} is a special file")
    return m.replace(mode=(m.mode & 0o755 | 0o600) if m.isfile() else 0o755, uid=0, gid=0, uname="", gname="")
def tar_filter(m, dest):
    import os
    name = m.name.lstrip("/" + os.sep)
    if os.path.isabs(name): raise AbsolutePathError(f"member {m.name!r} has an absolute path")
    t, d = os.path.realpath(os.path.join(dest, name)), os.path.realpath(dest)
    if os.path.commonpath([t, d]) != d: raise OutsideDestinationError(f"{m.name!r} would be extracted to {t!r}, which is outside the destination")
    return m.replace(name=name, mode=m.mode & 0o755)
def fully_trusted_filter(m, dest): return tar_filter(m, dest)          # no archive may leave the folder
class TarFile:
    tarinfo, format = TarInfo, DEFAULT_FORMAT
    def __init__(self, name=None, mode="r", fileobj=None, **kw):
        self._own, self.mode, self.name, self.members, self.closed, self._loaded, self.pax_headers = fileobj is None, mode, name, [], False, mode != "r", {}
        self.fileobj = fileobj or _open(name, {"r": "rb", "w": "wb", "x": "xb", "a": "r+b"}[mode])
        self.offset = 0
        if mode == "r":
            self._first = self._read()
            if self._first is None and self._bad: raise ReadError("file could not be opened successfully:\n- method tar: ReadError('invalid header')")
        elif mode == "a":
            self.mode, self._loaded = "r", False
            self._first = self._read()
            self.getmembers()
            self.mode, self.offset = "a", self._stop
            self.fileobj.seek(self._stop)
    @classmethod
    def open(cls, name=None, mode="r", fileobj=None, bufsize=RECORDSIZE, **kw):
        if name is None and fileobj is None: raise ValueError("nothing to open")
        m, _, comp = mode.replace("|", ":").partition(":")
        m = m or "r"
        if comp == "*": comp = ""
        if comp in ("bz2", "xz", "zst"): raise CompressionError(f"{comp} compression is not available")
        import gzip
        if m == "r":
            f = fileobj or _open(name, "rb")
            at = f.tell() if hasattr(f, "tell") else 0
            head = f.read(2)
            f.seek(at)
            if comp == "gz" or not comp and head == b"\x1f\x8b" and ":" not in mode.rstrip(":*").rstrip("*"):
                try: data = gzip.decompress(f.read())
                except (OSError, EOFError) as e: raise ReadError(f"not a gzip file: {e}") from None
                if fileobj is None: f.close()
                f = io.BytesIO(data)
            t = cls(name, "r", f, **kw)
            t._own = True if fileobj is None else False
            return t
        if comp == "gz":
            g = gzip.GzipFile(None if fileobj else name, m + "b", kw.pop("compresslevel", 9), fileobj)
            t = cls(name, m, g, **kw)
            t._own = True
            return t
        return cls(name, m, fileobj, **kw)
    def _read(self):
        """Next member, or None."""
        f, self._bad, long, link, pax = self.fileobj, False, None, None, dict(self.pax_headers)
        while True:
            self._stop = self.offset
            f.seek(self.offset)
            b = f.read(512)
            if len(b) < 512 or b == b"\0" * 512:
                self._bad = 0 < len(b) < 512 or not b and self.offset == 0 and False
                return None
            try:
                if _num(b[148:156]) not in (256 + sum(b[:148]) + sum(b[156:]),): raise ValueError
                t = TarInfo(_text(b[:100]))
                t.mode, t.uid, t.gid, t.size, t.mtime, t.type = _num(b[100:108]), _num(b[108:116]), _num(b[116:124]), _num(b[124:136]), _num(b[136:148]), b[156:157]
            except ValueError:
                self._bad = True
                return None
            t.linkname, t.uname, t.gname, t.offset, t.offset_data = _text(b[157:257]), _text(b[265:297]), _text(b[297:329]), self.offset, self.offset + 512
            if b[257:262] == b"ustar" and b[345:346] != b"\0" and b[257:265] != b"ustar  \0": t.name = _text(b[345:500]) + "/" + t.name
            data = t.size if t.type not in (LNKTYPE, SYMTYPE, CHRTYPE, BLKTYPE, DIRTYPE, FIFOTYPE) else 0
            self.offset += 512 + (data + 511) // 512 * 512
            if t.type in (b"L", b"K"):
                v = _text(f.read(t.size))
                if t.type == b"L": long = v
                else: link = v
                continue
            if t.type in (b"x", b"g"):
                d, recs = f.read(t.size), {}
                while d and d[:1] != b"\0":
                    l = int(d[:d.index(b" ")])
                    if l < 5: raise ReadError("invalid header")
                    k, _, v = d[d.index(b" ") + 1:l - 1].partition(b"=")
                    recs[k.decode()] = v.decode("utf-8", "surrogateescape")
                    d = d[l:]
                if t.type == b"g": self.pax_headers.update(recs)
                pax.update(recs)
                continue
            if t.type == AREGTYPE and t.name.endswith("/"): t.type = DIRTYPE
            t.name, t.linkname, t.pax_headers = pax.get("path", long or t.name), pax.get("linkpath", link or t.linkname), pax
            if "size" in pax:
                t.size = int(pax["size"])
                self.offset = t.offset_data + (t.size + 511) // 512 * 512
            if "mtime" in pax: t.mtime = float(pax["mtime"])
            t.name = t.name.rstrip("/") if t.isdir() else t.name
            return t
    def next(self):
        if self._first is not None: t, self._first = self._first, None
        else: t = None if self._loaded else self._read()
        if t is None: self._loaded = True
        else: self.members.append(t)
        return t
    _first = None
    def getmembers(self):
        while self.next() is not None: pass
        return self.members
    def getnames(self): return [m.name for m in self.getmembers()]
    def getmember(self, name):
        for m in reversed(self.getmembers()):
            if m.name == name.rstrip("/"): return m
        raise KeyError(f"filename {name!r} not found")
    def __iter__(self):
        for m in self.members: yield m
        while (m := self.next()) is not None: yield m
    def extractfile(self, member):
        m = self.getmember(member) if isinstance(member, str) else member
        if m.issym() or m.islnk(): return self.extractfile(self.getmember(m.linkname if m.islnk() else "/".join([p for p in (m.name.rpartition("/")[0], m.linkname) if p])))
        if not m.isfile(): return None
        self.fileobj.seek(m.offset_data)
        f = io.BufferedReader(io.BytesIO(self.fileobj.read(m.size)))
        f.name = m.name
        return f
    def extract(self, member, path="", set_attrs=True, *, numeric_owner=False, filter=None):
        import os
        m = self.getmember(member) if isinstance(member, str) else member
        flt = {"data": data_filter, "tar": tar_filter, "fully_trusted": fully_trusted_filter, None: data_filter}.get(filter, filter)
        m2 = flt(m, path or ".")
        if m2 is None: return
        t = os.path.join(path, m2.name)
        if m2.isdir():
            os.makedirs(t, exist_ok=True)
            return
        os.makedirs(os.path.dirname(t) or ".", exist_ok=True)
)VX", R"VX(        if os.path.lexists(t) and not os.path.isdir(t): os.remove(t)
        if m2.issym(): os.symlink(m2.linkname, t)
        elif m2.isfile() or m2.islnk():
            with _open(t, "wb") as f: f.write(self.extractfile(m).read())
            if set_attrs and not m2.islnk():
                if os.name != "nt": os.chmod(t, m2.mode)
                os.utime(t, (m2.mtime, m2.mtime))
    def extractall(self, path=".", members=None, *, numeric_owner=False, filter=None):
        for m in list(self.getmembers() if members is None else members): self.extract(m, path, filter=filter)
    def gettarinfo(self, name=None, arcname=None, fileobj=None):
        import os, stat
        st = os.fstat(fileobj.fileno()) if fileobj is not None and name is None else os.lstat(name)
        t = TarInfo((str(name) if arcname is None else str(arcname)).replace(os.sep, "/").lstrip("/"))
        t.mode, t.mtime, t.uid, t.gid, m = st.st_mode & 0o7777, st.st_mtime, st.st_uid, st.st_gid, st.st_mode
        if stat.S_ISDIR(m): t.type = DIRTYPE
        elif stat.S_ISLNK(m): t.type, t.linkname = SYMTYPE, os.readlink(name)
        else: t.size = st.st_size
        return t
    def add(self, name, arcname=None, recursive=True, *, filter=None):
        import os
        t = self.gettarinfo(name, arcname)
        if filter is not None:
            t = filter(t)
            if t is None: return
        if t.isfile():
            with _open(name, "rb") as f: self.addfile(t, f)
        else:
            self.addfile(t)
            if t.isdir() and recursive:
                for n in sorted(os.listdir(name)): self.add(os.path.join(name, n), os.path.join(str(name) if arcname is None else str(arcname), n), recursive, filter=filter)
    def addfile(self, tarinfo, fileobj=None):
        if self.mode not in ("w", "x", "a"): raise OSError("bad operation for mode " + repr(self.mode))
        h = tarinfo.tobuf()
        self.fileobj.write(h)
        self.offset += len(h)
        if fileobj is not None and tarinfo.size:
            left = tarinfo.size
            while left > 0:
                b = fileobj.read(min(left, 1 << 20))
                if not b: raise OSError("unexpected end of data")
                self.fileobj.write(b)
                left -= len(b)
            self.fileobj.write(b"\0" * (-tarinfo.size % 512))
            self.offset += (tarinfo.size + 511) // 512 * 512
        self.members.append(tarinfo)
    def list(self, verbose=True, *, members=None):
        for m in members or self: print(m.name + ("/" if m.isdir() else ""))
    def close(self):
        if self.closed: return
        self.closed = True
        if self.mode in ("w", "x", "a"):
            self.fileobj.write(b"\0" * (1024 + -(self.offset + 1024) % RECORDSIZE))
        if self._own: self.fileobj.close()
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
_open = open
open = TarFile.open
def is_tarfile(name):
    try:
        with TarFile.open(name if not hasattr(name, "read") else None, "r", name if hasattr(name, "read") else None): return True
    except (TarError, OSError): return False
)VX", nullptr};
const char* const M102[] = {R"VX(# profile: standard
import os, shutil as _sh
tempdir = None
template = "tmp"
def gettempdir():
    global tempdir
    if tempdir is None:
        for d in [os.environ.get(n) for n in ("TMPDIR", "TEMP", "TMP")] + (["C:\\TEMP", "."] if os.name == "nt" else ["/tmp", "/var/tmp", "/data/data/com.termux/files/usr/tmp", "/data/local/tmp", "."]):
            if d and os.path.isdir(d) and os.access(d, os.W_OK):
                tempdir = os.path.abspath(d)
                break
        else:
            raise FileNotFoundError("No usable temporary directory found")
    return tempdir
def gettempprefix(): return template
def _name(prefix, suffix, dir):
    alphabet = "abcdefghijklmnopqrstuvwxyz0123456789_"
    return os.path.join(dir or gettempdir(), (template if prefix is None else prefix) + "".join([alphabet[b % 37] for b in __urandom(8)]) + (suffix or ""))
def mkdtemp(suffix=None, prefix=None, dir=None):
    for _ in range(100):
        p = _name(prefix, suffix, dir)
        try:
            os.mkdir(p)
            if os.name != "nt": os.chmod(p, 0o700)
            return p
        except FileExistsError: pass
    raise FileExistsError("No usable temporary directory name found")
def _create(mode, suffix, prefix, dir, **kw):
    for _ in range(100):
        p = _name(prefix, suffix, dir)
        try:
            f = open(p, "x+" + ("b" if "b" in mode else ""), **kw)
            if os.name != "nt": os.chmod(p, 0o600)
            return f
        except FileExistsError: pass
    raise FileExistsError("No usable temporary file name found")
def mkstemp(suffix=None, prefix=None, dir=None, text=False):
    """Unlike Python the first item is an open file object, not a number: it has close() and write()."""
    f = _create("w" if text else "wb", suffix, prefix, dir)
    return f, f.name
def mktemp(suffix="", prefix=None, dir=None): return _name(prefix, suffix, dir)
class _Temporary:
    def __init__(self, f, delete): self.file, self.name, self.delete = f, f.name, delete
    def __getattr__(self, n): return getattr(self.file, n)
    def __iter__(self): return iter(self.file)
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
    def close(self):
        if not self.file.closed:
            self.file.close()
            if self.delete and os.path.exists(self.name): os.unlink(self.name)
def NamedTemporaryFile(mode="w+b", buffering=-1, encoding=None, newline=None, suffix=None, prefix=None, dir=None, delete=True, *, errors=None, delete_on_close=True):
    kw = {k: v for k, v in dict(encoding=encoding, newline=newline, errors=errors).items() if v is not None}
    return _Temporary(_create(mode, suffix, prefix, dir, **kw), delete)
TemporaryFile = NamedTemporaryFile
class SpooledTemporaryFile(_Temporary):
    def __init__(self, max_size=0, mode="w+b", **kw):
        super().__init__(_create(mode, None, None, None, **{k: v for k, v in kw.items() if k in ("encoding", "newline")}), True)
class TemporaryDirectory:
    def __init__(self, suffix=None, prefix=None, dir=None, ignore_cleanup_errors=False, *, delete=True):
        self.name, self._ignore, self._delete = mkdtemp(suffix, prefix, dir), ignore_cleanup_errors, delete
    def __enter__(self): return self.name
    def __exit__(self, *a):
        if self._delete: self.cleanup()
    def cleanup(self):
        if os.path.exists(self.name): _sh.rmtree(self.name, ignore_errors=self._ignore)
    def __repr__(self): return f"<TemporaryDirectory {self.name!r}>"
)VX", nullptr};
const char* const M103[] = {R"VX(import re
__all__ = ["TextWrapper", "wrap", "fill", "dedent", "indent", "shorten"]

def dedent(text):
    lines = [l if l.strip() else "" for l in text.split("\n")]
    margin = None
    for l in lines:
        if l:
            ind = l[:len(l) - len(l.lstrip())]
            if margin is None:
                margin = ind
            while not ind.startswith(margin):
                margin = margin[:-1]
    n = len(margin or "")
    return "\n".join([l[n:] for l in lines])

def indent(text, prefix, predicate=None):
    return "".join([prefix + l if (predicate(l) if predicate else l.strip()) else l for l in text.splitlines(True)])

_SPACE = "\t\n\x0b\x0c\r "
_WORD = r"""[\w!"'&.,?]"""
# pieces a line may be broken between: spaces, em dashes, words up to a hyphen
_PIECES = re.compile(rf"""([{_SPACE}]+|(?<={_WORD})-{{2,}}(?=\w)|[^{_SPACE}]+?(?:-(?:(?<=[^\d\W]{{2}}-)|(?<=[^\d\W]-[^\d\W]-))(?=[^\d\W]-?[^\d\W])|(?=[{_SPACE}]|\Z)|(?<={_WORD})(?=-{{2,}}\w)))""")
_SIMPLE = re.compile(rf"([{_SPACE}]+)")
_END = re.compile(r"[a-z][\.\!\?][\"\']?\Z")

class TextWrapper:
    unicode_whitespace_trans = {ord(c): " " for c in _SPACE}
    wordsep_re, wordsep_simple_re, sentence_end_re = _PIECES, _SIMPLE, _END
    def __init__(self, width=70, initial_indent="", subsequent_indent="", expand_tabs=True, replace_whitespace=True, fix_sentence_endings=False, break_long_words=True, drop_whitespace=True, break_on_hyphens=True, tabsize=8, *, max_lines=None, placeholder=" [...]"):
        self.width, self.initial_indent, self.subsequent_indent, self.expand_tabs, self.replace_whitespace = width, initial_indent, subsequent_indent, expand_tabs, replace_whitespace
        self.fix_sentence_endings, self.break_long_words, self.drop_whitespace, self.break_on_hyphens, self.tabsize = fix_sentence_endings, break_long_words, drop_whitespace, break_on_hyphens, tabsize
        self.max_lines, self.placeholder = max_lines, placeholder
    def _munge_whitespace(self, text):
        if self.expand_tabs: text = text.expandtabs(self.tabsize)
        return text.translate(self.unicode_whitespace_trans) if self.replace_whitespace else text
    def _split(self, text): return [c for c in (self.wordsep_re if self.break_on_hyphens else self.wordsep_simple_re).split(text) if c]
    def _fix_sentence_endings(self, chunks):
        i = 0
        while i < len(chunks) - 1:
            if chunks[i + 1] == " " and self.sentence_end_re.search(chunks[i]):
                chunks[i + 1] = "  "
                i += 2
            else: i += 1
    def _long_word(self, chunks, line, size, width):
        room = 1 if width < 1 else width - size
        if self.break_long_words and room > 0:
            end, word = room, chunks[-1]
            if self.break_on_hyphens and len(word) > room:
                h = word.rfind("-", 0, room)
                if h > 0 and any([c != "-" for c in word[:h]]): end = h + 1
            line.append(word[:end])
            chunks[-1] = word[end:]
        elif not line: line.append(chunks.pop())
    def _wrap_chunks(self, chunks):
        if self.width <= 0: raise ValueError(f"invalid width {self.width!r} (must be > 0)")
        lines = []
        if self.max_lines is not None:
            if len(self.subsequent_indent if self.max_lines > 1 else self.initial_indent) + len(self.placeholder.lstrip()) > self.width: raise ValueError("placeholder too large for max width")
        chunks.reverse()
        while chunks:
            line, size = [], 0
            indent = self.subsequent_indent if lines else self.initial_indent
            width = self.width - len(indent)
            if self.drop_whitespace and chunks[-1].strip() == "" and lines: chunks.pop()
            while chunks and size + len(chunks[-1]) <= width:
                size += len(chunks[-1])
                line.append(chunks.pop())
            if chunks and len(chunks[-1]) > width:
                self._long_word(chunks, line, size, width)
                size = sum([len(c) for c in line])
            if self.drop_whitespace and line and line[-1].strip() == "": size -= len(line.pop())
            if not line: continue
            if self.max_lines is None or len(lines) + 1 < self.max_lines or (not chunks or self.drop_whitespace and len(chunks) == 1 and not chunks[0].strip()) and size <= width:
                lines.append(indent + "".join(line))
                continue
            while line:                                 # the last line: make room for the placeholder
                if line[-1].strip() and size + len(self.placeholder) <= width:
                    lines.append(indent + "".join(line) + self.placeholder)
                    return lines
                size -= len(line.pop())
            if lines and len(lines[-1].rstrip()) + len(self.placeholder) <= self.width:
                lines[-1] = lines[-1].rstrip() + self.placeholder
                return lines
            lines.append(indent + self.placeholder.lstrip())
            break
        return lines
    def wrap(self, text):
        chunks = self._split(self._munge_whitespace(text))
        if self.fix_sentence_endings: self._fix_sentence_endings(chunks)
        return self._wrap_chunks(chunks)
    def fill(self, text): return "\n".join(self.wrap(text))

def wrap(text, width=70, **kwargs): return TextWrapper(width=width, **kwargs).wrap(text)
def fill(text, width=70, **kwargs): return TextWrapper(width=width, **kwargs).fill(text)
def shorten(text, width, **kwargs): return TextWrapper(width=width, max_lines=1, **kwargs).fill(" ".join(text.strip().split()))
)VX", nullptr};
const char* const M104[] = {R"VX(# profile: standard
# Threads and locks on top of _thread: a lock is a list [taken] that only acquire/release change.
import _thread, time as _time
from collections import deque as _deque
TIMEOUT_MAX = 100000000.0
class ThreadError(RuntimeError): pass
ThreadError = RuntimeError
class BrokenBarrierError(RuntimeError): pass

class Lock:
    __slots__ = ("_l",)
    def __init__(self): self._l = [False]
    def acquire(self, blocking=True, timeout=-1):
        if not blocking and timeout != -1: raise ValueError("can't specify a timeout for a non-blocking call")
        return _thread.acquire(self._l, 0 if not blocking else None if timeout == -1 else timeout)
    def release(self): _thread.release(self._l)
    def locked(self): return self._l[0]
    def __enter__(self): return _thread.acquire(self._l, None)
    def __exit__(self, *a): _thread.release(self._l)
class RLock:
    def __init__(self): self._l, self._owner, self._count = [False], None, 0
    def acquire(self, blocking=True, timeout=-1):
        me = _thread.ident()
        if self._owner == me and self._count:
            self._count += 1
            return True
        ok = _thread.acquire(self._l, 0 if not blocking else None if timeout == -1 else timeout)
        if ok: self._owner, self._count = me, 1
        return ok
    def release(self):
        if self._owner != _thread.ident() or not self._count: raise RuntimeError("cannot release un-acquired lock")
        self._count -= 1
        if not self._count:
            self._owner = None
            _thread.release(self._l)
    def locked(self): return self._l[0]
    def _is_owned(self): return self._owner == _thread.ident() and self._count > 0
    def _drop(self):
        n, self._count, self._owner = self._count, 0, None
        _thread.release(self._l)
        return n
    def _restore(self, n):
        _thread.acquire(self._l, None)
        self._owner, self._count = _thread.ident(), n
    def __enter__(self): return self.acquire()
    def __exit__(self, *a): self.release()
class Condition:
    def __init__(self, lock=None):
        self._lock = lock or RLock()
        self.acquire, self.release = self._lock.acquire, self._lock.release
        self._waiters = _deque()
    def __enter__(self): return self._lock.__enter__()
    def __exit__(self, *a): self._lock.__exit__(*a)
    def _owned(self): return self._lock._is_owned() if isinstance(self._lock, RLock) else self._lock.locked()
    def wait(self, timeout=None):
        if not self._owned(): raise RuntimeError("cannot wait on un-acquired lock")
        w = [True]
        self._waiters.append(w)
        n = self._lock._drop() if isinstance(self._lock, RLock) else self._lock.release()
        got = False
        try:
            got = _thread.acquire(w, timeout if timeout is None else max(0, timeout))
            return got
        finally:
            if isinstance(self._lock, RLock): self._lock._restore(n)
            else: self._lock.acquire()
            if not got:
                for i, x in enumerate(self._waiters):
                    if x is w:
                        del self._waiters[i]
                        break
    def wait_for(self, pred, timeout=None):
        end = None if timeout is None else _time.monotonic() + timeout
        r = pred()
        while not r:
            left = None if end is None else end - _time.monotonic()
            if left is not None and left <= 0: break
            self.wait(left)
            r = pred()
        return r
    def notify(self, n=1):
        if not self._owned(): raise RuntimeError("cannot notify on un-acquired lock")
        while n > 0 and self._waiters:
            _thread.release(self._waiters.popleft())
            n -= 1
    def notify_all(self): self.notify(len(self._waiters))
class Semaphore:
    def __init__(self, value=1):
        if value < 0: raise ValueError("semaphore initial value must be >= 0")
        self._cond, self._value = Condition(Lock()), value
    def acquire(self, blocking=True, timeout=None):
        with self._cond:
            if not blocking and self._value <= 0: return False
            if not self._cond.wait_for(lambda: self._value > 0, timeout): return False
            self._value -= 1
            return True
    def release(self, n=1):
        with self._cond:
            self._value += n
            self._cond.notify(n)
    def __enter__(self): return self.acquire()
    def __exit__(self, *a): self.release()
class BoundedSemaphore(Semaphore):
    def __init__(self, value=1):
        super().__init__(value)
        self._initial = value
    def release(self, n=1):
        if self._value + n > self._initial: raise ValueError("Semaphore released too many times")
        super().release(n)
class Event:
    def __init__(self): self._cond, self._flag = Condition(Lock()), False
    def is_set(self): return self._flag
    isSet = is_set
    def set(self):
        with self._cond:
            self._flag = True
            self._cond.notify_all()
    def clear(self):
        with self._cond: self._flag = False
    def wait(self, timeout=None):
        with self._cond:
            if not self._flag: self._cond.wait_for(lambda: self._flag, timeout)
            return self._flag
class Barrier:
    def __init__(self, parties, action=None, timeout=None): self.parties, self._action, self._timeout, self._cond, self._n, self._round, self.broken = parties, action, timeout, Condition(Lock()), 0, 0, False
    @property
    def n_waiting(self): return self._n
    def wait(self, timeout=None):
        with self._cond:
            if self.broken: raise BrokenBarrierError
            i, r = self._n, self._round
            self._n += 1
            if self._n == self.parties:
                if self._action: self._action()
                self._n, self._round = 0, r + 1
                self._cond.notify_all()
            elif not self._cond.wait_for(lambda: self._round != r or self.broken, timeout or self._timeout) or self.broken:
                self.broken = True
                self._cond.notify_all()
                raise BrokenBarrierError
            return i
    def abort(self):
        with self._cond:
            self.broken = True
            self._cond.notify_all()
    def reset(self):
        with self._cond: self.broken, self._n, self._round = False, 0, self._round + 1

_names = [0]
_active = {}
class Thread:
    _main = False
    def __init__(self, group=None, target=None, name=None, args=(), kwargs=None, *, daemon=None, context=None):
        if name is None:
            _names[0] += 1
            name = f"Thread-{_names[0]}" + (f" ({target.__name__})" if hasattr(target, "__name__") else "")
        self._target, self._args, self._kwargs, self.name = target, tuple(args), dict(kwargs or {}), str(name)
        self.daemon = current_thread().daemon if daemon is None else bool(daemon)
        self.ident, self._started, self._done = None, False, [True]
    native_id = property(lambda s: s.ident)
    def start(self):
        if self._started: raise RuntimeError("threads can only be started once")
        self._started = True
        ready = [True]
        def boot():
            self.ident = _thread.ident()
            _active[self.ident] = self
            _thread.release(ready)
            try: self.run()
            except SystemExit: pass
            except BaseException as e: excepthook(ExceptHookArgs((type(e), e, e.__traceback__, self)))
            finally:
                _active.pop(self.ident, None)
                _locals.pop(self.ident, None)
                _thread.release(self._done)
        _thread.start(boot, ())
        _thread.acquire(ready, None)
    def run(self):
        if self._target is not None: self._target(*self._args, **self._kwargs)
    def join(self, timeout=None):
        if not self._started: raise RuntimeError("cannot join thread before it is started")
        if self is current_thread(): raise RuntimeError("cannot join current thread")
        if _thread.acquire(self._done, None if timeout is None else max(0, timeout)): _thread.release(self._done)
    def is_alive(self): return self._started and self._done[0]
    def isDaemon(self): return self.daemon
    def setDaemon(self, d): self.daemon = d
    def getName(self): return self.name
    def setName(self, n): self.name = n
    def __repr__(self): return f"<{type(self).__name__}({self.name}, {'initial' if not self._started else 'started' if self.is_alive() else 'stopped'}{' daemon' if self.daemon else ''} {self.ident})>"
class _MainThread(Thread):
    def __init__(self): self.name, self.daemon, self.ident, self._started, self._done = "MainThread", False, 0, True, [True]
_active[0] = _MainThread()
class ExceptHookArgs(tuple):
    exc_type, exc_value, exc_traceback, thread = property(lambda s: s[0]), property(lambda s: s[1]), property(lambda s: s[2]), property(lambda s: s[3])
def excepthook(args):
    import sys, traceback
    print(f"Exception in thread {args.thread.name}:\n" + "".join(traceback.format_exception(args.exc_value)), end="", file=sys.stderr)
def current_thread(): return _active.get(_thread.ident()) or _active[0]
currentThread = current_thread
def main_thread(): return _active[0]
def get_ident(): return _thread.ident()
get_native_id = get_ident
def enumerate(): return list(_active.values())
def active_count(): return len(_active)
activeCount = active_count
class Timer(Thread):
    def __init__(self, interval, function, args=None, kwargs=None):
        super().__init__()
        self.interval, self.function, self.args, self.kwargs, self.finished = interval, function, args or (), kwargs or {}, Event()
    def cancel(self): self.finished.set()
    def run(self):
        if not self.finished.wait(self.interval): self.function(*self.args, **self.kwargs)
        self.finished.set()
_locals = {}
class local:
    def __getattribute__(self, n):
        if n.startswith("__"): return object.__getattribute__(self, n)
        d = _locals.get(_thread.ident(), {}).get(id(self), {})
        if n in d: return d[n]
        return object.__getattribute__(self, n)
    def __setattr__(self, n, v): _locals.setdefault(_thread.ident(), {}).setdefault(id(self), {})[n] = v
    def __delattr__(self, n):
        try: del _locals[_thread.ident()][id(self)][n]
        except KeyError: raise AttributeError(n) from None
def settrace(f): pass
def setprofile(f): pass
def stack_size(n=0): return 0
def _at_end():              # the program waits for its ordinary threads
    for t in list(_active.values()):
        if t is not _active[0] and not t.daemon: t.join()
)VX", nullptr};
const char* const M105[] = {R"VX(# TOML 1.0 reader.
import re as _re
class TOMLDecodeError(ValueError):
    def __init__(self, msg="", doc=None, pos=None):
        if doc is not None:
            line = doc.count("\n", 0, pos) + 1
            where = "end of document" if pos >= len(doc) else f"line {line}, column {pos - doc.rfind(chr(10), 0, pos)}"
            self.msg, self.doc, self.pos, self.lineno, self.colno = msg, doc, pos, line, pos - doc.rfind(chr(10), 0, pos)
            msg = f"{msg} (at {where})"
        ValueError.__init__(self, msg)
_BARE = _re.compile(r"[A-Za-z0-9_-]+")
_DATE = _re.compile(r"(\d{4})-(\d\d)-(\d\d)(?:[Tt ](\d\d):(\d\d):(\d\d)(?:\.(\d+))?([Zz]|[+-]\d\d:\d\d)?)?")
_TIME = _re.compile(r"(\d\d):(\d\d):(\d\d)(?:\.(\d+))?")
_NUM = _re.compile(r"0(?:x[0-9A-Fa-f](?:_?[0-9A-Fa-f])*|b[01](?:_?[01])*|o[0-7](?:_?[0-7])*)|[+-]?(?:0|[1-9](?:_?[0-9])*)((?:\.[0-9](?:_?[0-9])*)?(?:[eE][+-]?[0-9](?:_?[0-9])*)?)")
_ESC = {"b": "\b", "t": "\t", "n": "\n", "f": "\f", "r": "\r", '"': '"', "\\": "\\"}
def load(fp, /, *, parse_float=float):
    b = fp.read()
    if isinstance(b, str): raise TypeError("File must be opened in binary mode, e.g. use `open('foo.toml', 'rb')`")
    return loads(b.decode(), parse_float=parse_float)
def loads(s, /, *, parse_float=float):
    if not isinstance(s, str): raise TypeError(f"Expected str object, not '{type(s).__qualname__}'")
    return _Parser(s.replace("\r\n", "\n"), parse_float).run()
class _Parser:
    def __init__(self, s, pf): self.s, self.p, self.pf = s, 0, pf
    def bad(self, m, at=None): raise TOMLDecodeError(m, self.s, self.p if at is None else at)
    def ws(self):
        while self.s[self.p:self.p + 1] in (" ", "\t"): self.p += 1
    def comment(self):
        if self.s[self.p:self.p + 1] == "#":
            k = self.s.find("\n", self.p)
            k = len(self.s) if k < 0 else k
            for i in range(self.p, k):
                c = self.s[i]
                if c < " " and c != "\t" or c == "\x7f": self.bad(f"Found invalid character {c!r}", i)
            self.p = k
    def blank(self):
        while True:
            self.ws()
            self.comment()
            if self.s[self.p:self.p + 1] != "\n": return
            self.p += 1
    def eol(self):
        self.ws()
        self.comment()
        if self.p < len(self.s) and self.s[self.p] != "\n": self.bad("Expected newline or end of document after a statement")
    def run(self):
        root, cur, prefix = {}, None, ()
        self.closed, self.explicit, self.dotted, self.arrays = set(), set(), set(), set()       # paths of tables by how they were made
        cur = root
        while True:
            self.blank()
            if self.p >= len(self.s): return root
            at = self.p
            if self.s[self.p] == "[":
                arr = self.s[self.p:self.p + 2] == "[["
                self.p += 2 if arr else 1
                self.ws()
                key = self.key()
                if self.s[self.p:self.p + (2 if arr else 1)] != ("]]" if arr else "]"): self.bad(f"Expected ']{']' if arr else ''}' at the end of a{'n array' if arr else ' table'} declaration")
                self.p += 2 if arr else 1
                cur, prefix = self.table(root, key, arr, at), key
            else: self.pair(cur, at)
            self.eol()
    def table(self, root, key, arr, at):
        d, path = root, ()
        for i, k in enumerate(key):
            path += (k,)
            last = i == len(key) - 1
            if last and arr:
                l = d.setdefault(k, [])
                if not isinstance(l, list) or path not in self.arrays and l: self.bad("Cannot overwrite a value" if not isinstance(l, list) else f"Cannot mutate immutable namespace {key}", at)
                self.arrays.add(path)
                l.append({})
                for s in (self.explicit, self.arrays): s -= {x for x in s if len(x) > len(path) and x[:len(path)] == path}
                return l[-1]
            v = d.setdefault(k, {})
            if isinstance(v, list):
                if path not in self.arrays or last: self.bad("Cannot overwrite a value" if path not in self.arrays else f"Cannot declare {key} twice", at)
                v = v[-1]
            if not isinstance(v, dict): self.bad("Cannot overwrite a value", at)
            if id(v) in self.closed: self.bad(f"Cannot declare {key} twice", at)
            if last:
                if path in self.explicit or id(v) in self.dotted: self.bad(f"Cannot declare {key} twice", at)
                self.explicit.add(path)
            d = v
        return d
    def key(self):
        out = [self.part()]
        while True:
            self.ws()
            if self.s[self.p:self.p + 1] != ".": return tuple(out)
            self.p += 1
            self.ws()
            out.append(self.part())
    def part(self):
        c = self.s[self.p:self.p + 1]
        if c in ("'", '"'):
            if self.s[self.p:self.p + 3] == c * 3: self.bad("Expected a key, not a multi-line string")
            return self.string()
        m = _BARE.match(self.s, self.p)
        if not m: self.bad("Invalid initial character for a key part")
        self.p = m.end()
        return m.group()
    def pair(self, d, at):
        key = self.key()
        if self.s[self.p:self.p + 1] != "=": self.bad("Expected '=' after a key in a key/value pair")
        self.p += 1
        self.ws()
        for k in key[:-1]:
            new = k not in d
            v = d.setdefault(k, {})
            if not isinstance(v, dict): self.bad("Cannot overwrite a value", at)
            if id(v) in self.closed or not new and id(v) not in self.dotted: self.bad(f"Cannot redefine namespace {key[:-1]}", at)
            self.dotted.add(id(v))
            d = v
        v = self.value()
        if key[-1] in d: self.bad("Cannot overwrite a value", at)
        d[key[-1]] = v
    def string(self):
        s, q = self.s, self.s[self.p]
        multi = s[self.p:self.p + 3] == q * 3
        at, self.p = self.p, self.p + (3 if multi else 1)
        if multi and s[self.p:self.p + 1] == "\n": self.p += 1
        out = []
        while True:
            if self.p >= len(s): self.bad("Unterminated string", at)
            c = s[self.p]
            if c == q:
                if not multi:
                    self.p += 1
                    return "".join(out)
                n = 0
                while s[self.p + n:self.p + n + 1] == q and n < 5: n += 1
                self.p += n
                if n >= 3: return "".join(out) + q * (n - 3)
                out.append(q * n)
                continue
            if c == "\\" and q == '"':
                e = s[self.p + 1:self.p + 2]
                self.p += 2
                if e in _ESC and e: out.append(_ESC[e])
                elif e in ("u", "U"):
                    n = 4 if e == "u" else 8
                    h = s[self.p:self.p + n]
                    if len(h) != n or not _re.fullmatch("[0-9A-Fa-f]+", h): self.bad("Invalid hex value")
                    x = int(h, 16)
                    if 0xD800 <= x <= 0xDFFF or x > 0x10FFFF: self.bad("Escaped character is not a Unicode scalar value")
                    out.append(chr(x))
                    self.p += n
                elif multi and e in (" ", "\t", "\n"):
                    self.p -= 1
                    self.ws()
                    if s[self.p:self.p + 1] != "\n": self.bad("Unescaped '\\' in a string")
                    while self.p < len(s) and s[self.p] in " \t\n": self.p += 1
                else: self.bad("Unescaped '\\' in a string", self.p - 2)
                continue
            if c == "\n" and not multi or c < " " and c not in "\t\n" or c == "\x7f": self.bad(f"Illegal character {c!r}")
            k = self.p
            while k < len(s) and s[k] != q and s[k] != "\\" and s[k] >= " " and s[k] != "\x7f": k += 1
            if k == self.p: k += 1
            out.append(s[self.p:k])
            self.p = k
    def value(self):
        s, c = self.s, self.s[self.p:self.p + 1]
        if c in ("'", '"') and c: return self.string()
        if s.startswith("true", self.p) or s.startswith("false", self.p):
            v = c == "t"
            self.p += 4 if v else 5
            return v
        if c == "[":
            self.p += 1
            out = []
            while True:
                self.blank()
                if s[self.p:self.p + 1] == "]": break
                out.append(self.value())
                self.blank()
                if s[self.p:self.p + 1] == ",": self.p += 1
                elif s[self.p:self.p + 1] != "]": self.bad("Unclosed array")
            self.p += 1
            for x in out:
                if isinstance(x, dict): self.closed.add(id(x))
            return out
        if c == "{":
            self.p += 1
            d = {}
            self.ws()
            if s[self.p:self.p + 1] != "}":
                while True:
                    self.ws()
                    self.pair(d, self.p)
                    self.ws()
                    if s[self.p:self.p + 1] == ",": self.p += 1
                    elif s[self.p:self.p + 1] == "}": break
                    else: self.bad("Unclosed inline table")
            self.p += 1
            self.freeze(d)
            return d
        m = _DATE.match(s, self.p)
        if m:
            import datetime as dt
            y, mo, d, h, mi, sec, us, tz = m.groups()
            self.p = m.end()
            try:
                if h is None: return dt.date(int(y), int(mo), int(d))
                z = None if tz is None else dt.timezone.utc if tz in "Zz" else dt.timezone((-1 if tz[0] == "-" else 1) * dt.timedelta(hours=int(tz[1:3]), minutes=int(tz[4:6])))
                return dt.datetime(int(y), int(mo), int(d), int(h), int(mi), int(sec), int(((us or "0") + "000000")[:6]), z)
            except ValueError: self.bad("Invalid date or datetime", m.start())
        m = _TIME.match(s, self.p)
        if m:
            import datetime as dt
            self.p = m.end()
            try: return dt.time(int(m.group(1)), int(m.group(2)), int(m.group(3)), int(((m.group(4) or "0") + "000000")[:6]))
            except ValueError: self.bad("Invalid time", m.start())
        for t in ("inf", "nan", "+inf", "+nan", "-inf", "-nan"):
            if s.startswith(t, self.p):
                self.p += len(t)
                return self.pf(t)
        m = _NUM.match(s, self.p)
        if not m: self.bad("Invalid value")
        self.p = m.end()
        return self.pf(m.group()) if m.group(1) else int(m.group(), 0)
    def freeze(self, d):
        self.closed.add(id(d))
        self.keep = getattr(self, "keep", [])
        self.keep.append(d)
        for v in d.values():
            if isinstance(v, dict): self.freeze(v)
)VX", nullptr};
const char* const M106[] = {R"VX(import sys
class FrameSummary:
    def __init__(self, filename, lineno, name, *, lookup_line=True, locals=None, line=None):
        self.filename, self.lineno, self.name, self.locals = filename, lineno, name, locals
        self._line = line
    @property
    def line(self):
        if self._line is None: self._line = __source_line(self.filename, self.lineno or 0).strip()
        return self._line
    def __iter__(self): return iter((self.filename, self.lineno, self.name, self.line))
    def __getitem__(self, i): return (self.filename, self.lineno, self.name, self.line)[i]
    def __len__(self): return 4
    def __repr__(self): return f"<FrameSummary file {self.filename}, line {self.lineno} in {self.name}>"
class StackSummary(list):
    @classmethod
    def from_list(cls, items): return cls([x if isinstance(x, FrameSummary) else FrameSummary(x[0], x[1], x[2], line=x[3]) for x in items])
    def format(self):
        return [f'  File "{f.filename}", line {f.lineno}, in {f.name}\n' + (f"    {f.line}\n" if f.line else "") for f in self]
def extract_tb(tb, limit=None):
    out = StackSummary()
    while tb is not None:
        out.append(FrameSummary(tb.tb_frame.f_code.co_filename, tb.tb_lineno, tb.tb_frame.f_code.co_name))
        tb = tb.tb_next
    return out if limit is None else StackSummary(out[:limit] if limit >= 0 else out[limit:])
def extract_stack(f=None, limit=None): return StackSummary()
def format_list(l): return StackSummary.from_list(l).format()
def format_tb(tb, limit=None): return extract_tb(tb, limit).format()
def print_tb(tb, limit=None, file=None): print("".join(format_tb(tb, limit)), end="", file=file or sys.stderr)
def _title(e):
    t = type(e)
    mod = t.__module__
    n = t.__name__ if mod in ("builtins", "__main__", None, "vx") else mod + "." + t.__name__
    s = str(e)
    return n + (f": {s}" if s else "") + "\n" + "".join([x + "\n" for x in getattr(e, "__notes__", None) or ()])
_none = object()
def _exc(exc, value): return value if value is not _none else exc if isinstance(exc, BaseException) else None
def format_exception_only(exc, value=_none, **kw):
    e = _exc(exc, value)
    return ["NoneType: None\n"] if e is None else [_title(e)]
def format_exception(exc, value=_none, tb=None, limit=None, chain=True, **kw):
    e = _exc(exc, value)
    if e is None: return ["NoneType: None\n"]
    out = []
    if chain:
        if e.__cause__ is not None: out += format_exception(e.__cause__) + ["\nThe above exception was the direct cause of the following exception:\n\n"]
        elif e.__context__ is not None and not e.__suppress_context__: out += format_exception(e.__context__) + ["\nDuring handling of the above exception, another exception occurred:\n\n"]
    frames = format_tb(e.__traceback__, limit)
    if frames: out += ["Traceback (most recent call last):\n"] + frames
    out.append(_title(e))
    if isinstance(e, BaseExceptionGroup):
        for i, x in enumerate(e.exceptions): out += [f"  +---------------- {i + 1} ----------------\n"] + ["  | " + l + "\n" for l in "".join(format_exception(x)).splitlines()]
    return out
def print_exception(exc, value=_none, tb=None, limit=None, file=None, chain=True, **kw): print("".join(format_exception(exc, value, tb, limit, chain)), end="", file=file or sys.stderr)
def format_exc(limit=None, chain=True): return "".join(format_exception(__exc_current(), limit=limit, chain=chain))
def print_exc(limit=None, file=None, chain=True): print(format_exc(limit, chain), end="", file=file or sys.stderr)
def print_stack(*a, **kw): pass
def format_stack(*a, **kw): return []
def walk_tb(tb):
    while tb is not None:
        yield tb.tb_frame, tb.tb_lineno
        tb = tb.tb_next
class TracebackException:
    def __init__(self, exc_type, exc_value, exc_traceback=None, **kw):
        self.exc_type, self._e = exc_type, exc_value
        self.stack = extract_tb(exc_value.__traceback__)
        self._str = str(exc_value)
    @classmethod
    def from_exception(cls, e, **kw): return cls(type(e), e, e.__traceback__)
    def format(self, *, chain=True, **kw): return iter(format_exception(self._e, chain=chain))
    def format_exception_only(self, **kw): return iter(format_exception_only(self._e))
    def __str__(self): return self._str
)VX", nullptr};
const char* const M107[] = {R"VX(class SimpleNamespace:
    def __init__(self, mapping=None, /, **kw):
        for k, v in {**(mapping or {}), **kw}.items():
            setattr(self, k, v)
    def __eq__(self, o): return isinstance(o, SimpleNamespace) and self.__dict__ == o.__dict__
    __hash__ = None
    def __replace__(self, **kw): return SimpleNamespace(**{**self.__dict__, **kw})
    def __repr__(self): return "namespace(" + ", ".join([f"{k}={v!r}" for k, v in self.__dict__.items()]) + ")"

def _f(): pass
def _g(): yield
class _C:
    def m(self): pass
FunctionType = type(_f)
LambdaType = FunctionType
GeneratorType = type(_g())
MethodType = type(_C().m)
BuiltinFunctionType = type(len)
NoneType = type(None)
BuiltinMethodType = BuiltinFunctionType
WrapperDescriptorType = MethodWrapperType = MethodDescriptorType = ClassMethodDescriptorType = GetSetDescriptorType = MemberDescriptorType = BuiltinFunctionType
async def _co(): pass
async def _ag(): yield
_c = _co()
CoroutineType = type(_c)
_c.close()
AsyncGeneratorType = type(_ag())
EllipsisType, NotImplementedType = type(...), type(NotImplemented)
from _types import GenericAlias, UnionType, traceback as TracebackType, _Frame as FrameType, _Code as CodeType
class ModuleType:
    """module(name): a new module."""
    def __new__(cls, name="", doc=None): return __new_module(name, doc)
    def __instancecheck__(self, v): return False
class _ModuleMeta(type):
    def __instancecheck__(cls, v): return __is_module(v)
ModuleType = _ModuleMeta("ModuleType", (), {"__new__": ModuleType.__dict__["__new__"], "__doc__": "module(name): a new module."})
class CellType:
    def __init__(self, *v):
        if v: self.cell_contents = v[0]
    def __repr__(self): return "<cell>" if hasattr(self, "cell_contents") else "<cell: empty>"
class mappingproxy:
    """Read-only view of a dict."""
    __slots__ = ("_m",)
    def __init__(self, mapping): object.__setattr__(self, "_m", mapping)
    def __getitem__(self, k): return self._m[k]
    def __len__(self): return len(self._m)
    def __iter__(self): return iter(self._m)
    def __contains__(self, k): return k in self._m
    def get(self, k, d=None): return self._m.get(k, d)
    def keys(self): return self._m.keys()
    def values(self): return self._m.values()
    def items(self): return self._m.items()
    def copy(self): return self._m.copy()
    def __or__(self, o): return self._m | (o._m if isinstance(o, mappingproxy) else o)
    def __ror__(self, o): return o | self._m
    def __eq__(self, o): return self._m == (o._m if isinstance(o, mappingproxy) else o)
    def __reversed__(self): return reversed(self._m)
    def __hash__(self): return hash(self._m)
    def __str__(self): return str(self._m)
    def __repr__(self): return f"mappingproxy({self._m!r})"
MappingProxyType = mappingproxy
class DynamicClassAttribute(property): pass
def coroutine(f): return f
def resolve_bases(bases):
    out = []
    for b in bases:
        if not isinstance(b, type) and hasattr(b, "__mro_entries__"): out += b.__mro_entries__(bases)
        else: out.append(b)
    return tuple(out)
def get_original_bases(cls): return cls.__dict__.get("__orig_bases__", cls.__bases__)
def prepare_class(name, bases=(), kwds=None):
    kwds = dict(kwds or {})
    return kwds.pop("metaclass", type(bases[0]) if bases else type), {}, kwds
def new_class(name, bases=(), kwds=None, exec_body=None):
    ns = {}
    if exec_body is not None:
        exec_body(ns)
    kwds = dict(kwds or {})
    return kwds.pop("metaclass", type(bases[0]) if bases else type)(name, resolve_bases(bases), ns, **kwds)
)VX", nullptr};
const char* const M108[] = {R"VX(# Types for annotations: described and compared at run time, never checked, like in Python.
from _types import GenericAlias, UnionType, _union_type, _type_name, _parameters, _substitute
from types import MappingProxyType, NoneType
import _collections_abc as _abc, collections as _col, re as _re, contextlib as _ctx, sys as _sys

class _Alias(GenericAlias):
    """typing.List[int], Callable[[int], str], Literal["a"]…"""
    __slots__ = ("_form",)
    def __init__(self, form, args):
        GenericAlias.__init__(self, form.__origin__ or form, args)
        object.__setattr__(self, "_form", form)
    def __getitem__(self, item): return _Alias(self._form, _substitute(self.__args__, self.__parameters__, item))
    def __call__(self, *a, **kw):
        if self._form.__origin__ is None: raise TypeError(f"Cannot instantiate {self!r}")
        return self.__origin__(*a, **kw)
    def __repr__(self):
        a, n = self.__args__, self._form._name
        if n == "Callable" and len(a) > 1: return f"typing.Callable[[{', '.join([_type_name(x) for x in a[:-1]])}], {_type_name(a[-1])}]" if a[0] is not ... else f"typing.Callable[..., {_type_name(a[-1])}]"
        return f"typing.{n}[{', '.join([_type_name(x) for x in a])}]" if n != "Literal" else f"typing.Literal[{', '.join(map(repr, a))}]"
class _Form:
    def __init__(self, name, origin=None): self._name, self.__name__, self.__origin__, self.__args__, self.__parameters__ = name, name, origin, (), ()
    def __getitem__(self, item):
        n = self._name
        if n in ("Union", "Optional"):
            items = item if isinstance(item, tuple) and n == "Union" else (item,)
            out = None if len(items) else Never
            for i, x in enumerate(items): out = _hint(x) if i == 0 else _union(out, _hint(x))
            return _union(out, None) if n == "Optional" else out
        if n == "Callable":
            if not isinstance(item, tuple) or len(item) != 2: raise TypeError("Callable must be used as Callable[[arg, ...], result].")
            a, r = item
            return _Alias(self, (*(a if isinstance(a, (list, tuple)) else (a,)), _hint(r)))
        if n == "Annotated": return _Annotated(item[0], item[1:])
        if n == "Literal":
            out = []
            for x in item if isinstance(item, tuple) else (item,):
                for y in x.__args__ if isinstance(x, _Alias) and x._form is Literal else (x,):
                    if y not in out or type(y) is not type(out[out.index(y)]): out.append(y)
            return _Alias(self, tuple(out))
        return _Alias(self, tuple([_hint(x) for x in item]) if isinstance(item, tuple) else (_hint(item),))
    def __call__(self, *a, **kw):
        if self.__origin__ is None: raise TypeError(f"Cannot instantiate typing.{self._name}")
        return self.__origin__(*a, **kw)
    def __mro_entries__(self, bases): return (self.__origin__,) if self.__origin__ else ()
    def __instancecheck__(self, v):
        if self.__origin__ is None: raise TypeError(f"typing.{self._name} cannot be used with isinstance()")
        return isinstance(v, self.__origin__)
    def __subclasscheck__(self, c): return issubclass(c, self.__origin__) if self.__origin__ else False
    def __or__(self, o): return _union(self, o)
    def __ror__(self, o): return _union(o, self)
    def __reduce__(self): return self._name
    def __repr__(self): return "typing." + self._name
def _hint(x): return NoneType if x is None else ForwardRef(x) if isinstance(x, str) else x
def _union(a, b): return _union_type(_hint(a), _hint(b))
class ForwardRef:
    def __init__(self, arg, is_argument=True, module=None, *, is_class=False): self.__forward_arg__ = arg
    def __eq__(self, o): return isinstance(o, ForwardRef) and self.__forward_arg__ == o.__forward_arg__
    def __hash__(self): return hash(self.__forward_arg__)
    def __or__(self, o): return _union(self, o)
    def __ror__(self, o): return _union(o, self)
    def __repr__(self): return f"ForwardRef({self.__forward_arg__!r})"
class _Annotated:
    def __init__(self, t, meta):
        if isinstance(t, _Annotated): t, meta = t.__origin__, t.__metadata__ + meta
        self.__origin__, self.__metadata__, self.__args__ = _hint(t), meta, (_hint(t),)
    __parameters__ = property(lambda self: _parameters(self.__args__))
    def __call__(self, *a, **kw): return self.__origin__(*a, **kw)
    def __eq__(self, o): return isinstance(o, _Annotated) and (self.__origin__, self.__metadata__) == (o.__origin__, o.__metadata__)
    def __hash__(self): return hash((self.__origin__, self.__metadata__))
    def __or__(self, o): return _union(self, o)
    def __ror__(self, o): return _union(o, self)
    def __mro_entries__(self, bases): return (self.__origin__,)
    def __repr__(self): return f"typing.Annotated[{_type_name(self.__origin__)}, {', '.join(map(repr, self.__metadata__))}]"
_AnnotatedAlias, _GenericAlias, _SpecialForm = _Annotated, _Alias, _Form

for _n in "Any Union Optional Literal Final ClassVar Annotated NoReturn Never Self TypeAlias TypeGuard TypeIs Concatenate Required NotRequired ReadOnly LiteralString Unpack".split(): globals()[_n] = _Form(_n)
Callable = _Form("Callable", _abc.Callable)
for _n, _o in {"List": list, "Dict": dict, "Set": set, "FrozenSet": frozenset, "Tuple": tuple, "Type": type, "Deque": _col.deque, "DefaultDict": _col.defaultdict, "OrderedDict": _col.OrderedDict, "Counter": _col.Counter, "ChainMap": _col.ChainMap, "Pattern": _re.Pattern, "Match": _re.Match, "ContextManager": _ctx.AbstractContextManager, "AsyncContextManager": _ctx.AbstractAsyncContextManager, "AbstractSet": _abc.Set}.items(): globals()[_n] = _Form(_n, _o)
for _n in "Iterable Iterator Reversible Generator Sequence MutableSequence Mapping MutableMapping MutableSet Collection Container Hashable Sized Awaitable Coroutine AsyncIterator AsyncIterable AsyncGenerator KeysView ItemsView ValuesView MappingView ByteString Buffer".split():
    if hasattr(_abc, _n): globals()[_n] = _Form(_n, getattr(_abc, _n))
Text = str
TYPE_CHECKING = False

class TypeVar:
    def __init__(self, name, *constraints, bound=None, covariant=False, contravariant=False, infer_variance=False, default=None):
        self.__name__, self.__constraints__, self.__bound__, self.__covariant__, self.__contravariant__, self.__default__ = name, constraints, bound, covariant, contravariant, default
    def has_default(self): return self.__default__ is not None
    def __or__(self, o): return _union(self, o)
    def __ror__(self, o): return _union(o, self)
    def __mro_entries__(self, bases): raise TypeError("Cannot subclass an instance of TypeVar")
    def __repr__(self): return ("+" if self.__covariant__ else "-" if self.__contravariant__ else "~") + self.__name__
AnyStr = TypeVar("AnyStr", bytes, str)
class ParamSpec(TypeVar):
    def __init__(self, name, **kw):
        TypeVar.__init__(self, name, **kw)
        self.args, self.kwargs = ParamSpecArgs(self), ParamSpecKwargs(self)
class ParamSpecArgs:
    def __init__(self, origin): self.__origin__ = origin
class ParamSpecKwargs(ParamSpecArgs): pass
class TypeVarTuple(TypeVar):
    def __iter__(self): yield Unpack[self]
class TypeAliasType:
    def __init__(self, name, value, *, type_params=()): self.__name__, self.__value__, self.__type_params__ = name, value, type_params
    def __repr__(self): return self.__name__

class Generic:
    __slots__ = ()
    def __class_getitem__(cls, item):
        items = item if isinstance(item, tuple) else (item,)
        if cls in (Generic, Protocol): return _Parameters(cls, items)
        return _ClassAlias(cls, tuple([_hint(x) for x in items]))
class _ClassAlias(GenericAlias):         # Box[int]
    __slots__ = ()
    def __call__(self, *a, **kw):
        r = self.__origin__(*a, **kw)
        try: r.__orig_class__ = self
        except (AttributeError, TypeError): pass
        return r
class _Parameters(GenericAlias): __slots__ = ()        # Generic[T] in a list of bases
def _members(cls):
    out = set()
    for b in cls.__mro__:
        if b in (object, Protocol, Generic): continue
        for n in list(b.__dict__) + list(b.__dict__.get("__annotations__", ())):
            if n not in ("__module__", "__doc__", "__annotations__", "__dict__", "__slots__", "__qualname__", "_is_protocol", "_is_runtime_protocol", "__orig_bases__", "__parameters__", "__init__", "__subclasshook__", "__abstractmethods__", "__match_args__"): out.add(n)
    return out
class _ProtocolMeta(type):
    def __instancecheck__(cls, v):
        if type.__instancecheck__(cls, v): return True
        if not cls.__dict__.get("_is_protocol"): return False
        if cls is Protocol: return False
        if not cls.__dict__.get("_is_runtime_protocol"): raise TypeError("Instance and class checks can only be used with @runtime_checkable protocols")
        return all(hasattr(v, n) for n in _members(cls))
    def __subclasscheck__(cls, c):
        if type.__subclasscheck__(cls, c): return True
        if not cls.__dict__.get("_is_protocol") or cls is Protocol: return False
        if not cls.__dict__.get("_is_runtime_protocol"): raise TypeError("Instance and class checks can only be used with @runtime_checkable protocols")
        return all(hasattr(c, n) for n in _members(cls))
class Protocol(Generic, metaclass=_ProtocolMeta):
    _is_protocol = True
    __slots__ = ()
    def __init_subclass__(cls, **kw):
        super().__init_subclass__(**kw)
        cls._is_protocol = Protocol in cls.__bases__
def runtime_checkable(cls):
    cls._is_runtime_protocol = True
    return cls
runtime = runtime_checkable
def is_protocol(tp): return isinstance(tp, type) and bool(tp.__dict__.get("_is_protocol")) and tp is not Protocol
def get_protocol_members(tp): return frozenset(_members(tp))
def _proto(name, method): return _ProtocolMeta(name, (Protocol,), {method: lambda self: None, "_is_runtime_protocol": True, "_is_protocol": True})
SupportsInt, SupportsFloat, SupportsComplex, SupportsBytes, SupportsIndex, SupportsAbs, SupportsRound = [_proto("Supports" + n.capitalize(), f"__{n}__") for n in ("int", "float", "complex", "bytes", "index", "abs", "round")]
class IO(Generic): pass
class TextIO(IO): pass
class BinaryIO(IO): pass

class NewType:
    def __init__(self, name, tp): self.__name__, self.__qualname__, self.__supertype__, self.__module__ = name, name, tp, "__main__"
    def __call__(self, x): return x
    def __or__(self, o): return _union(self, o)
    def __ror__(self, o): return _union(o, self)
    def __repr__(self): return self.__module__ + "." + self.__name__
class _NoDefault:
    def __repr__(self): return "typing.NoDefault"
NoDefault = _NoDefault()

def get_origin(tp):
    if isinstance(tp, _Annotated): return Annotated
    if isinstance(tp, UnionType): return Union if any([isinstance(a, (_Form, _Alias, ForwardRef, TypeVar)) for a in tp.__args__]) else UnionType
    if isinstance(tp, (GenericAlias, _Form)): return tp.__origin__
    return Generic if tp is Generic else None
def get_args(tp):
    if isinstance(tp, _Annotated): return (tp.__origin__,) + tp.__metadata__
    if isinstance(tp, _Alias) and tp._form is Callable and tp.__args__ and tp.__args__[0] is not ...: return list(tp.__args__[:-1]), tp.__args__[-1]
    return tp.__args__ if isinstance(tp, (GenericAlias, UnionType)) else ()
def _resolve(t, g, l, extras):
    if t is None: return NoneType
    if isinstance(t, str): t = eval(t, {**g, **l})
    if isinstance(t, ForwardRef): t = eval(t.__forward_arg__, {**g, **l})
    if t is None: return NoneType
    if isinstance(t, _Annotated): return t if extras else _resolve(t.__origin__, g, l, extras)
    if isinstance(t, _Alias) and t._form in (Required, NotRequired, ReadOnly) and not extras: return _resolve(t.__args__[0], g, l, extras)
    if isinstance(t, UnionType):
        out = None
        for i, a in enumerate(t.__args__): out = _resolve(a, g, l, extras) if i == 0 else _union(out, _resolve(a, g, l, extras))
        return out
)VX", R"VX(    if isinstance(t, _Alias) and t._form is not Literal: return _Alias(t._form, tuple([_resolve(a, g, l, extras) if a is not ... and not isinstance(a, (list, tuple)) else a for a in t.__args__]))
    if type(t) is GenericAlias: return GenericAlias(t.__origin__, tuple([_resolve(a, g, l, extras) if a is not ... and not isinstance(a, (list, tuple)) else a for a in t.__args__]))
    return t
def get_type_hints(obj, globalns=None, localns=None, include_extras=False):
    out = {}
    l = localns or {}
    if isinstance(obj, type):
        for c in reversed(obj.__mro__):
            m = _sys.modules.get(getattr(c, "__module__", None))
            g = globalns if globalns is not None else vars(m) if m is not None else {}
            for k, v in c.__dict__.get("__annotations__", {}).items(): out[k] = _resolve(v, g, {c.__name__: c, **l}, include_extras)
        return out
    while hasattr(obj, "__wrapped__"): obj = obj.__wrapped__
    g = globalns if globalns is not None else getattr(obj, "__globals__", None) or getattr(obj, "__dict__", {})
    for k, v in (getattr(obj, "__annotations__", None) or {}).items(): out[k] = _resolve(v, g, l, include_extras)
    return out

def cast(tp, value): return value
_overloads = {}
def overload(f):
    _overloads.setdefault((f.__module__, f.__qualname__), []).append(f)
    return _overload_dummy
def _overload_dummy(*a, **kw): raise NotImplementedError("You should not call an overloaded function. A series of @overload-decorated functions outside a stub module should always be followed by an implementation that is not @overload-ed.")
def get_overloads(f): return _overloads.get((f.__module__, f.__qualname__), [])
def clear_overloads(): _overloads.clear()
def final(f):
    try: f.__final__ = True
    except (AttributeError, TypeError): pass
    return f
def override(f):
    try: f.__override__ = True
    except (AttributeError, TypeError): pass
    return f
def no_type_check(f): return f
def no_type_check_decorator(d): return d
def dataclass_transform(**kw): return lambda f: f
def assert_never(value): raise AssertionError(f"Expected code to be unreachable, but got: {value!r}")
def assert_type(value, tp): return value
def reveal_type(value):
    print(f"Runtime type is {type(value).__name__!r}", file=_sys.stderr)
    return value

class _NamedTupleMeta(type):
    def __new__(mcs, name, bases, ns, **kw):
        types = ns.get("__annotations__", {})
        fields = list(types)
        base = _col.namedtuple(name, fields, defaults=[ns[f] for f in fields if f in ns])
        for k, v in ns.items():
            if k not in fields and k != "__slots__": setattr(base, k, v)
        base.__annotations__ = types
        return base
class _NamedTuple:
    def __call__(self, typename, fields=(), /, **kw):
        fields = dict(fields) or kw
        t = _col.namedtuple(typename, list(fields))
        t.__annotations__ = fields
        return t
    def __mro_entries__(self, bases): return (_NamedTupleBase,)         # class P(NamedTuple): x: int
class _NamedTupleBase(metaclass=type): pass
_NamedTupleBase = type.__new__(_NamedTupleMeta, "NamedTuple", (), {})
NamedTuple = _NamedTuple()

class _TypedDictMeta(type):
    def __new__(mcs, name, bases, ns, total=True):
        c = type.__new__(_TypedDictMeta, name, (), {k: v for k, v in ns.items() if k != "__annotations__"})
        own, req, opt, ann = ns.get("__annotations__", {}), set(), set(), {}
        for b in bases:
            ann.update(getattr(b, "__annotations__", {}))
            req |= getattr(b, "__required_keys__", set())
            opt |= getattr(b, "__optional_keys__", set())
        for k, t in own.items():
            form = t._form if isinstance(t, _Alias) else None
            (req if form is Required or total and form is not NotRequired else opt).add(k)
        ann.update(own)
        c.__annotations__, c.__required_keys__, c.__optional_keys__, c.__total__ = ann, frozenset(req), frozenset(opt), total
        return c
    def __call__(cls, *a, **kw): return dict(*a, **kw)
    def __instancecheck__(cls, v): raise TypeError("TypedDict does not support instance and class checks")
class _TypedDict:
    def __call__(self, name, fields=(), /, *, total=True, **kw): return _TypedDictMeta(name, (), {"__annotations__": dict(fields)}, total=total)
    def __mro_entries__(self, bases): return (_TypedDictBase,)
_TypedDictBase = type.__new__(_TypedDictMeta, "TypedDict", (), {})
TypedDict = _TypedDict()
def is_typeddict(tp): return isinstance(tp, _TypedDictMeta)
)VX", nullptr};
const char* const M109[] = {R"VX(# Properties of characters. Names (name, lookup) are left out: they would add more than a megabyte.
unidata_version = __uni(10, "a")
_none = object()
def _or(v, default, what):
    if v is not None: return v
    if default is _none: raise ValueError(f"not a {what}")
    return default
def category(c): return __uni(0, c)
def combining(c): return __uni(1, c)
def east_asian_width(c): return __uni(2, c)
def bidirectional(c): return __uni(3, c)
def mirrored(c): return __uni(4, c)
def decimal(c, default=_none): return _or(__uni(5, c), default, "decimal")
def digit(c, default=_none): return _or(__uni(6, c), default, "digit")
def numeric(c, default=_none): return _or(__uni(7, c), default, "numeric character")
def decomposition(c): return __uni(8, c)
_FORMS = {"NFC": 1, "NFD": 0, "NFKC": 3, "NFKD": 2}
def normalize(form, s):
    if form not in _FORMS: raise ValueError("invalid normalization form")
    return s if s.isascii() else __uni(9, s, _FORMS[form])
def is_normalized(form, s): return normalize(form, s) == s
def name(c, default=_none):
    if default is _none: raise ValueError("no such name (VX has no table of character names)")
    return default
def lookup(name): raise KeyError(f"undefined character name '{name}' (VX has no table of character names)")
)VX", nullptr};
const char* const M110[] = {R"VX(class URLError(OSError):
    def __init__(self, reason, filename=None):
        super().__init__(reason)
        self.reason = reason
        if filename is not None: self.filename = filename
    def __str__(self): return f"<urlopen error {self.reason}>"
class HTTPError(URLError):
    def __init__(self, url, code, msg, hdrs, fp):
        super().__init__(msg)
        self.url, self.filename, self.code, self.status, self.msg, self.hdrs, self.headers, self.fp = url, url, code, code, msg, hdrs, hdrs, fp
    def read(self, *a): return self.fp.read(*a) if self.fp else b""
    def info(self): return self.headers
    def geturl(self): return self.url
    def getcode(self): return self.code
    def close(self): self.fp and self.fp.close()
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
    def __str__(self): return f"HTTP Error {self.code}: {self.msg}"
class ContentTooShortError(URLError):
    def __init__(self, message, content):
        super().__init__(message)
        self.content = content
)VX", nullptr};
const char* const M111[] = {R"VX(import re, collections as _c
_SAFE = frozenset("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-~")
_HIER = {"", "ftp", "http", "https", "ws", "wss", "file", "sftp", "nfs", "imap", "gopher", "wais", "mms", "shttp", "prospero", "rtsp", "rtsps", "rtspu", "svn", "svn+ssh"}
uses_relative, uses_netloc, uses_params = sorted(_HIER), sorted(_HIER | {"git", "git+ssh", "telnet", "snews", "rsync", "nntp"}), ["", "ftp", "hdl", "prospero", "http", "imap", "https", "shttp", "rtsp", "rtsps", "rtspu", "sip", "sips", "mms", "sftp", "tel"]
def quote_from_bytes(b, safe="/"):
    if not isinstance(b, (bytes, bytearray)): raise TypeError("quote_from_bytes() expected bytes")
    ok = _SAFE | set(safe if isinstance(safe, str) else safe.decode("ascii"))
    return "".join([chr(x) if chr(x) in ok else "%%%02X" % x for x in b])
def quote(s, safe="/", encoding=None, errors=None):
    if isinstance(s, str): s = s.encode(encoding or "utf-8", errors or "strict")
    elif encoding is not None: raise TypeError("quote() doesn't support 'encoding' for bytes")
    return quote_from_bytes(s, safe)
def quote_plus(s, safe="", encoding=None, errors=None): return quote(s, (safe if isinstance(safe, str) else safe.decode()) + " ", encoding, errors).replace(" ", "+")
def unquote_to_bytes(s):
    b = s.encode("utf-8") if isinstance(s, str) else bytes(s)
    p = b.split(b"%")
    out = [p[0]]
    for x in p[1:]:
        try: out.append(bytes.fromhex(x[:2].decode("ascii")) + x[2:] if len(x) >= 2 and not x[:2].isspace() else b"%" + x)
        except ValueError: out.append(b"%" + x)
    return b"".join(out)
def unquote(s, encoding="utf-8", errors="replace"):
    if isinstance(s, bytes): return unquote_to_bytes(s).decode(encoding or "utf-8", errors or "replace")
    return s if "%" not in s else unquote_to_bytes(s).decode(encoding or "utf-8", errors or "replace")
def unquote_plus(s, encoding="utf-8", errors="replace"): return unquote(s.replace("+", " "), encoding, errors)
def urlencode(query, doseq=False, safe="", encoding=None, errors=None, quote_via=quote_plus):
    one = lambda v: quote_via(v if isinstance(v, bytes) else str(v), safe) if isinstance(v, bytes) else quote_via(str(v), safe, encoding, errors)
    out = []
    for k, v in query.items() if hasattr(query, "items") else query:
        if doseq and not isinstance(v, (str, bytes)) and hasattr(v, "__iter__"): out += [one(k) + "=" + one(x) for x in v]
        else: out.append(one(k) + "=" + one(v))
    return "&".join(out)
def parse_qsl(qs, keep_blank_values=False, strict_parsing=False, encoding="utf-8", errors="replace", max_num_fields=None, separator="&"):
    if isinstance(qs, bytes): return [(k.encode(), v.encode()) for k, v in parse_qsl(qs.decode(), keep_blank_values, strict_parsing, encoding, errors, max_num_fields, separator)]
    out = []
    if max_num_fields is not None and qs.count(separator) + 1 > max_num_fields: raise ValueError("Max number of fields exceeded")
    for p in (qs or "").split(separator):
        if not p and not strict_parsing: continue
        k, eq, v = p.partition("=")
        if not eq and strict_parsing: raise ValueError(f"bad query field: {p!r}")
        if v or keep_blank_values: out.append((unquote_plus(k, encoding, errors), unquote_plus(v, encoding, errors)))
    return out
def parse_qs(qs, *a, **kw):
    out = {}
    for k, v in parse_qsl(qs, *a, **kw): out.setdefault(k, []).append(v)
    return out
class _Net:
    def _parts(self):
        user, at, host = self.netloc.rpartition("@")
        if host.startswith("["):
            h, _, rest = host[1:].partition("]")
            return user if at else None, h, rest[1:] if rest[:1] == ":" else None
        h, c, p = host.partition(":")
        return user if at else None, h, p if c else None
    @property
    def username(self):
        u = self._parts()[0]
        return None if u is None else u.partition(":")[0]
    @property
    def password(self):
        u = self._parts()[0]
        return None if u is None or ":" not in u else u.partition(":")[2]
    @property
    def hostname(self):
        h = self._parts()[1]
        a, s, z = h.partition("%")
        return a.lower() + s + z if h else None
    @property
    def port(self):
        p = self._parts()[2]
        if not p: return None
        if not (p.isdigit() and p.isascii()): raise ValueError(f"Port could not be cast to integer value as {p!r}")
        if int(p) > 65535: raise ValueError("Port out of range 0-65535")
        return int(p)
    def encode(self, encoding="ascii", errors="strict"): return self
class SplitResult(_Net, _c.namedtuple("SplitResult", "scheme netloc path query fragment")):
    def geturl(self): return urlunsplit(self)
class ParseResult(_Net, _c.namedtuple("ParseResult", "scheme netloc path params query fragment")):
    def geturl(self): return urlunparse(self)
class DefragResult(_c.namedtuple("DefragResult", "url fragment")):
    def geturl(self): return self.url + ("#" + self.fragment if self.fragment else "")
def urlsplit(url, scheme="", allow_fragments=True):
    if isinstance(url, bytes): url = url.decode("ascii")
    url = url.lstrip("".join(map(chr, range(33)))).replace("\t", "").replace("\r", "").replace("\n", "")
    net = query = frag = ""
    m = re.match(r"([A-Za-z][A-Za-z0-9+.-]*):", url)
    if m: scheme, url = m.group(1).lower(), url[m.end():]
    if url[:2] == "//":
        k = min([x for x in (url.find(c, 2) for c in "/?#") if x >= 0], default=len(url))
        net, url = url[2:k], url[k:]
        if ("[" in net) != ("]" in net): raise ValueError("Invalid IPv6 URL")
    if allow_fragments and "#" in url: url, frag = url.split("#", 1)
    if "?" in url: url, query = url.split("?", 1)
    return SplitResult(scheme, net, url, query, frag)
def urlparse(url, scheme="", allow_fragments=True):
    s, n, p, q, f = urlsplit(url, scheme, allow_fragments)
    params = ""
    if s in uses_params and ";" in p:
        head, slash, last = p.rpartition("/")
        last, semi, params = last.partition(";")
        p = head + slash + last
    return ParseResult(s, n, p, params, q, f)
def urlunsplit(t):
    s, n, p, q, f = t
    u = p
    if n or s == "file" and p[:1] == "/" or s and s in uses_netloc and p[:2] == "//": u = "//" + (n or "") + ("/" if p and p[:1] != "/" else "") + p
    elif p[:2] == "//": u = "//" + p
    if s: u = s + ":" + u
    return u + ("?" + q if q else "") + ("#" + f if f else "")
def urlunparse(t):
    s, n, p, params, q, f = t
    return urlunsplit((s, n, f"{p};{params}" if params else p, q, f))
def urljoin(base, url, allow_fragments=True):
    if not base: return url
    if not url: return base
    b, u = urlparse(base, "", allow_fragments), urlparse(url, urlparse(base).scheme, allow_fragments)
    if u.scheme != b.scheme or u.scheme not in uses_relative: return url
    if u.netloc: return urlunparse(u)
    if not u.path and not u.params: return urlunparse((u.scheme, b.netloc, b.path, b.params, u.query or b.query, u.fragment))
    if u.path[:1] == "/": parts = u.path.split("/")
    else: parts = b.path.split("/")[:-1] + u.path.split("/")
    if b.netloc and parts[:1] != [""]: parts.insert(0, "")
    out = []
    for i, x in enumerate(parts):
        if x == "..":
            if len(out) > 1 or out and out[0]: out.pop()
        elif x != ".": out.append(x)
    if parts[-1] in (".", ".."): out.append("")
    return urlunparse((u.scheme, b.netloc, "/".join(out) or "/", u.params, u.query, u.fragment))
def urldefrag(url):
    p = urlparse(url)
    return DefragResult(urlunparse(p._replace(fragment="")), p.fragment) if "#" in url else DefragResult(url, "")
def unwrap(url): return url.strip().removeprefix("<").removesuffix(">").removeprefix("URL:")
)VX", nullptr};
const char* const M112[] = {R"VX(# profile: standard
import http.client, base64 as _b64, io as _io, os as _os
from urllib.parse import urlsplit, urljoin, unquote, quote, urlparse
from urllib.error import URLError, HTTPError
class Request:
    def __init__(self, url, data=None, headers={}, origin_req_host=None, unverifiable=False, method=None):
        self.full_url, self.data, self.headers, self.unredirected_hdrs, self.timeout = url, data, {}, {}, None
        for k, v in headers.items(): self.add_header(k, v)
        if method: self.method = method
        s = urlsplit(url)
        if not s.scheme: raise ValueError(f"unknown url type: {url!r}")
        self.type, self.host, self.selector, self.fragment = s.scheme, s.netloc.rpartition("@")[2], (s.path or "/") + ("?" + s.query if s.query else ""), s.fragment or None
    def get_method(self): return getattr(self, "method", None) or ("GET" if self.data is None else "POST")
    def get_full_url(self): return self.full_url
    def add_header(self, k, v): self.headers[k.capitalize()] = v
    def add_unredirected_header(self, k, v): self.unredirected_hdrs[k.capitalize()] = v
    def has_header(self, k): return k in self.headers or k in self.unredirected_hdrs
    def get_header(self, k, default=None): return self.headers.get(k, self.unredirected_hdrs.get(k, default))
    def remove_header(self, k):
        self.headers.pop(k, None)
        self.unredirected_hdrs.pop(k, None)
    def header_items(self): return list({**self.unredirected_hdrs, **self.headers}.items())
class BaseHandler:
    handler_order = 500
    def add_parent(self, p): self.parent = p
class HTTPHandler(BaseHandler): pass
class HTTPSHandler(BaseHandler):
    def __init__(self, debuglevel=None, context=None, check_hostname=None): self._context = context
class HTTPRedirectHandler(BaseHandler):
    max_redirections = 10
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        m = req.get_method()
        if not (code in (301, 302, 303, 307, 308) and m in ("GET", "HEAD") or code in (301, 302, 303) and m == "POST"): raise HTTPError(req.full_url, code, msg, headers, fp)
        same = urlsplit(newurl).netloc == urlsplit(req.full_url).netloc
        return Request(newurl.replace(" ", "%20"), headers={k: v for k, v in req.headers.items() if k.lower() not in ("content-length", "content-type") and (same or k.lower() not in ("authorization", "cookie"))}, method="HEAD" if m == "HEAD" else "GET")
class HTTPCookieProcessor(BaseHandler):
    def __init__(self, cookiejar=None): self.cookiejar = cookiejar
class ProxyHandler(BaseHandler):
    def __init__(self, proxies=None): self.proxies = getproxies() if proxies is None else proxies
class HTTPErrorProcessor(BaseHandler): pass
class HTTPDefaultErrorHandler(BaseHandler): pass
class HTTPPasswordMgrWithDefaultRealm:
    def __init__(self): self._p = []
    def add_password(self, realm, uri, user, passwd): self._p.append((uri, user, passwd))
    def find_user_password(self, realm, uri): return next(((u, p) for x, u, p in self._p if uri.startswith(x)), (None, None))
HTTPPasswordMgr = HTTPPasswordMgrWithDefaultRealm
class HTTPBasicAuthHandler(BaseHandler):
    def __init__(self, mgr=None): self.passwd = mgr or HTTPPasswordMgrWithDefaultRealm()
    add_password = lambda self, *a, **kw: self.passwd.add_password(*a, **kw)
def getproxies(): return {k[:-6].lower(): v for k, v in _os.environ.items() if k.lower().endswith("_proxy") and v and k.lower() != "no_proxy"}
def proxy_bypass(host):
    no = _os.environ.get("no_proxy") or _os.environ.get("NO_PROXY") or ""
    h = host.split(":")[0]
    return any([p == "*" or h == p.lstrip(".") or h.endswith("." + p.lstrip(".")) for p in no.replace(" ", "").split(",") if p])
class OpenerDirector:
    def __init__(self): self.handlers, self.addheaders = [], [("User-agent", "VX-urllib/3.13")]
    def add_handler(self, h):
        self.handlers.append(h)
        h.add_parent(self)
    def _of(self, kind): return next((h for h in self.handlers if isinstance(h, kind)), None)
    def open(self, url, data=None, timeout=None):
        req = url if isinstance(url, Request) else Request(url, data)
        if data is not None: req.data = data
        seen, red = 0, self._of(HTTPRedirectHandler) or HTTPRedirectHandler()
        while True:
            for h in self.handlers:                         # hooks of custom handlers
                f = getattr(h, req.type + "_request", None)
                if f: req = f(req)
            r = self._one(req, timeout)
            for h in self.handlers:
                f = getattr(h, req.type + "_response", None)
                if f: r = f(req, r)
            if req.type not in ("http", "https") or 200 <= r.status < 300: return r
            to = r.headers.get("location")
            if r.status in (301, 302, 303, 307, 308) and to:
                new = red.redirect_request(req, r, r.status, r.reason, r.headers, urljoin(req.full_url, to))
                if new is not None:
                    if new.type not in ("http", "https"): raise HTTPError(req.full_url, r.status, f"{r.reason} - Redirection to url '{new.full_url}' is not allowed", r.headers, r)
                    seen += 1
                    if seen > red.max_redirections: raise HTTPError(req.full_url, r.status, "The HTTP server returned a redirect error that would lead to an infinite loop.\nThe last 30x error message was:\n" + r.reason, r.headers, r)
                    r.close()
                    req = new
                    continue
            raise HTTPError(req.full_url, r.status, r.reason, r.headers, r)
    def _one(self, req, timeout):
        if req.type == "data":
            head, _, body = req.full_url[5:].partition(",")
            b = _b64.b64decode(unquote(body)) if head.endswith(";base64") else unquote(body).encode("latin-1")
            r = http.client._Local(b, [("Content-type", head.removesuffix(";base64") or "text/plain;charset=US-ASCII"), ("Content-length", str(len(b)))], req.full_url)
            return r
        if req.type == "file":
            p = url2pathname(urlsplit(req.full_url).path)
            try:
                with open(p, "rb") as f: b = f.read()
            except OSError as e: raise URLError(e) from None
            return http.client._Local(b, [("Content-length", str(len(b)))], req.full_url)
        if req.type not in ("http", "https"): raise URLError(f"unknown url type: {req.type}")
        s, tls, ctx = urlsplit(req.full_url), req.type == "https", getattr(self._of(HTTPSHandler), "_context", None)
        if not s.hostname: raise URLError("no host given")
        heads = {"Accept-encoding": "identity", **{k.capitalize(): v for k, v in self.addheaders}, **dict(req.header_items()), "Connection": "close"}
        auth = self._of(HTTPBasicAuthHandler)
        if auth and "Authorization" not in heads:
            u, p = auth.passwd.find_user_password(None, req.full_url)
            if u is not None: heads["Authorization"] = "Basic " + _b64.b64encode(f"{u}:{p}".encode()).decode()
        proxies = getattr(self._of(ProxyHandler), "proxies", None)
        proxy = None if proxy_bypass(s.hostname) else (getproxies() if proxies is None else proxies).get(req.type)
        target = req.selector
        if proxy:
            q = urlsplit(proxy if "://" in proxy else "http://" + proxy)
            extra = {"Proxy-Authorization": "Basic " + _b64.b64encode(f"{unquote(q.username)}:{unquote(q.password or '')}".encode()).decode()} if q.username else {}
            if tls:
                c = http.client.HTTPSConnection(q.hostname, q.port or 8080, timeout=timeout, context=ctx)
                c.set_tunnel(s.hostname, s.port or 443, extra)
            else:
                c = http.client.HTTPConnection(q.hostname, q.port or 80, timeout=timeout)
                target = req.full_url
                heads.update(extra)
        else: c = (http.client.HTTPSConnection(s.hostname, s.port, timeout=timeout, context=ctx) if tls else http.client.HTTPConnection(s.hostname, s.port, timeout=timeout))
        body = req.data
        if body is not None:
            if isinstance(body, str): raise TypeError("POST data should be bytes, an iterable of bytes, or a file object. It cannot be of type str.")
            heads.setdefault("Content-type", "application/x-www-form-urlencoded")
        heads.setdefault("Host", s.netloc.rpartition("@")[2])
        try:
            c.request(req.get_method(), target, body, heads)
            r = c.getresponse()
        except OSError as e:
            c.close()
            raise URLError(e) from None
        r.url = req.full_url
        r.msg = r.reason
        r._owner = c
        return r
def build_opener(*handlers):
    o = OpenerDirector()
    for h in handlers: o.add_handler(h() if isinstance(h, type) else h)
    return o
_opener = None
def install_opener(o):
    global _opener
    _opener = o
def urlopen(url, data=None, timeout=None, *, context=None): return (build_opener(HTTPSHandler(context=context)) if context else _opener or build_opener()).open(url, data, timeout)
def urlretrieve(url, filename=None, reporthook=None, data=None):
    import tempfile
    with urlopen(url, data) as r:
        if filename is None:
            fd, filename = tempfile.mkstemp()
            _os.close(fd)
        n, total = 0, int(r.headers.get("content-length") or -1)
        with open(filename, "wb") as f:
            if reporthook: reporthook(0, 8192, total)
            while b := r.read(8192):
                f.write(b)
                n += 1
                if reporthook: reporthook(n, 8192, total)
        return filename, r.headers
def urlcleanup(): pass
def pathname2url(p): return quote(p.replace("\\", "/")) if _os.name != "nt" or ":" not in p[:2] else "///" + quote(p.replace("\\", "/"), safe="/:")
def url2pathname(u):
    p = unquote(u)
    return p.lstrip("/").replace("/", "\\") if _os.name == "nt" and p[2:3] == ":" else p
def parse_http_list(s): return [x.strip() for x in s.split(",")]
)VX", nullptr};
const char* const M113[] = {R"VX()VX", nullptr};
const char* const M114[] = {R"VX()VX", nullptr};
const char* const M115[] = {R"VX(import hashlib as _h
RESERVED_NCS, RFC_4122, RESERVED_MICROSOFT, RESERVED_FUTURE = "reserved for NCS compatibility", "specified in RFC 4122", "reserved for Microsoft compatibility", "reserved for future definition"
class SafeUUID:
    safe, unsafe, unknown = 0, -1, None
class UUID:
    __slots__ = ("int", "is_safe")
    def __init__(self, hex=None, bytes=None, bytes_le=None, fields=None, int=None, version=None, *, is_safe=SafeUUID.unknown):
        if [hex, bytes, bytes_le, fields, int].count(None) != 4: raise TypeError("one of the hex, bytes, bytes_le, fields, or int arguments must be given")
        if hex is not None:
            h = hex.replace("urn:", "").replace("uuid:", "").strip("{}").replace("-", "")
            if len(h) != 32: raise ValueError("badly formed hexadecimal UUID string")
            int = _int(h, 16)
        if bytes_le is not None:
            if len(bytes_le) != 16: raise ValueError("bytes_le is not a 16-char string")
            bytes = bytes_le[3::-1] + bytes_le[5:3:-1] + bytes_le[7:5:-1] + bytes_le[8:]
        if bytes is not None:
            if len(bytes) != 16: raise ValueError("bytes is not a 16-char string")
            int = _int.from_bytes(bytes, "big")
        if fields is not None:
            if len(fields) != 6: raise ValueError("fields is not a 6-tuple")
            a, b, c, d, e, f = fields
            int = a << 96 | b << 80 | c << 64 | d << 56 | e << 48 | f
        if not 0 <= int < 1 << 128: raise ValueError("int is out of range (need a 128-bit value)")
        if version is not None:
            if not 1 <= version <= 8: raise ValueError("illegal version number")
            int = int & ~(0xC000 << 48) | 0x8000 << 48
            int = int & ~(0xF000 << 64) | version << 76
        object.__setattr__(self, "int", int)
        object.__setattr__(self, "is_safe", is_safe)
    def __setattr__(self, n, v): raise TypeError("UUID objects are immutable")
    def __eq__(self, o): return self.int == o.int if isinstance(o, UUID) else NotImplemented
    def __lt__(self, o): return self.int < o.int if isinstance(o, UUID) else NotImplemented
    def __gt__(self, o): return self.int > o.int if isinstance(o, UUID) else NotImplemented
    def __le__(self, o): return self.int <= o.int if isinstance(o, UUID) else NotImplemented
    def __ge__(self, o): return self.int >= o.int if isinstance(o, UUID) else NotImplemented
    def __hash__(self): return hash(self.int)
    def __int__(self): return self.int
    def __repr__(self): return f"{type(self).__name__}({str(self)!r})"
    def __str__(self):
        h = self.hex
        return f"{h[:8]}-{h[8:12]}-{h[12:16]}-{h[16:20]}-{h[20:]}"
    def __reduce__(self): return UUID, (self.hex,)
    hex = property(lambda s: "%032x" % s.int)
    bytes = property(lambda s: s.int.to_bytes(16, "big"))
    @property
    def bytes_le(self):
        b = self.bytes
        return b[3::-1] + b[5:3:-1] + b[7:5:-1] + b[8:]
    fields = property(lambda s: (s.time_low, s.time_mid, s.time_hi_version, s.clock_seq_hi_variant, s.clock_seq_low, s.node))
    time_low, time_mid, time_hi_version = property(lambda s: s.int >> 96), property(lambda s: s.int >> 80 & 0xFFFF), property(lambda s: s.int >> 64 & 0xFFFF)
    clock_seq_hi_variant, clock_seq_low, node = property(lambda s: s.int >> 56 & 0xFF), property(lambda s: s.int >> 48 & 0xFF), property(lambda s: s.int & 0xFFFFFFFFFFFF)
    clock_seq = property(lambda s: (s.clock_seq_hi_variant & 0x3F) << 8 | s.clock_seq_low)
    @property
    def time(self): return self.int >> 80 if self.version == 7 else (self.time_hi_version & 0xFFF) << 48 | self.time_mid << 32 | self.time_low
    urn = property(lambda s: "urn:uuid:" + str(s))
    @property
    def variant(self): return RESERVED_NCS if not self.int & 0x8000 << 48 else RFC_4122 if not self.int & 0x4000 << 48 else RESERVED_MICROSOFT if not self.int & 0x2000 << 48 else RESERVED_FUTURE
    @property
    def version(self): return self.int >> 76 & 0xF if self.variant == RFC_4122 else None
_int = int
_node = None
def getnode():
    """A random node number (not the hardware address: that would name the computer)."""
    global _node
    if _node is None: _node = int.from_bytes(__urandom(6), "big") | 1 << 40
    return _node
def uuid1(node=None, clock_seq=None):
    import time
    t = time.time_ns() // 100 + 0x01B21DD213814000
    if clock_seq is None: clock_seq = int.from_bytes(__urandom(2), "big") & 0x3FFF
    return UUID(fields=(t & 0xFFFFFFFF, t >> 32 & 0xFFFF, t >> 48 & 0xFFF, clock_seq >> 8 & 0x3F, clock_seq & 0xFF, getnode() if node is None else node), version=1)
def _named(ns, name, h, v): return UUID(bytes=h(ns.bytes + (name.encode() if isinstance(name, str) else name)).digest()[:16], version=v)
def uuid3(namespace, name): return _named(namespace, name, _h.md5, 3)
def uuid4(): return UUID(bytes=__urandom(16), version=4)
def uuid5(namespace, name): return _named(namespace, name, _h.sha1, 5)
def uuid7():
    import time
    return UUID(int=(time.time_ns() // 1000000 & 0xFFFFFFFFFFFF) << 80 | int.from_bytes(__urandom(10), "big"), version=7)
def uuid8(a=None, b=None, c=None): return UUID(int=((a if a is not None else int.from_bytes(__urandom(6), "big")) & 0xFFFFFFFFFFFF) << 80 | ((b if b is not None else int.from_bytes(__urandom(2), "big")) & 0xFFF) << 64 | (c if c is not None else int.from_bytes(__urandom(8), "big")) & 0x3FFFFFFFFFFFFFFF, version=8)
NAMESPACE_DNS, NAMESPACE_URL, NAMESPACE_OID, NAMESPACE_X500 = [UUID(f"6ba7b81{n}-9dad-11d1-80b4-00c04fd430c8") for n in (0, 1, 2, 4)]
NIL, MAX = UUID(int=0), UUID(int=(1 << 128) - 1)
)VX", nullptr};
const char* const M116[] = {R"VX(import sys
filters, _once, onceregistry = [], set(), {}
_default = [("ignore", DeprecationWarning), ("ignore", PendingDeprecationWarning), ("ignore", ImportWarning), ("ignore", ResourceWarning)]
class WarningMessage:
    def __init__(self, message, category, filename, lineno, file=None, line=None, source=None): self.message, self.category, self.filename, self.lineno, self.file, self.line, self.source = message, category, filename, lineno, file, line, source
    def __str__(self): return f"{{message : {self.message!r}, category : {self.category.__name__!r}, filename : {self.filename!r}, lineno : {self.lineno}, line : {self.line!r}}}"
def formatwarning(message, category, filename, lineno, line=None):
    s = f"{filename}:{lineno}: {category.__name__}: {message}\n"
    text = line if line is not None else __source_line(filename, lineno)
    return s + (f"  {text.strip()}\n" if text else "")
def showwarning(message, category, filename, lineno, file=None, line=None): (file or sys.stderr).write(formatwarning(message, category, filename, lineno, line))
def _matches(f, category, text, module):
    import re
    return issubclass(category, f[1]) and (not f[2] or re.match(f[2], text, re.I)) and (not f[3] or re.match(f[3], module)) if len(f) > 2 else issubclass(category, f[1])
def _emit(message, category, filename, lineno, module, source=None):
    if isinstance(message, Warning): category, text = type(message), str(message)
    else:
        text = str(message)
        message = category(message)
    action = "default"
    for f in filters + _default:
        if _matches(f, category, text, module):
            action = f[0]
            break
    if action == "ignore": return
    if action == "error": raise message
    key = (text, category) if action == "once" else (text, category, filename) if action == "module" else (text, category, filename, lineno)
    if action != "always" and action != "all":
        if key in _once: return
        _once.add(key)
    if _record:
        _record[-1].append(WarningMessage(message, category, filename, lineno, None, None, source))
        return
    showwarning(message, category, filename, lineno)
def warn(message, category=None, stacklevel=1, source=None, *, skip_file_prefixes=()):
    category = category or UserWarning
    if not isinstance(message, Warning) and not (isinstance(category, type) and issubclass(category, Warning)): raise TypeError(f"category must be a Warning subclass, not '{type(category).__name__}'")
    frames = __stack()
    f = frames[min(stacklevel, len(frames) - 1)]
    _emit(message, category, f[0], f[1], f[3], source)
def warn_explicit(message, category, filename, lineno, module=None, registry=None, module_globals=None, source=None): _emit(message, category, filename, lineno, module or filename, source)
def filterwarnings(action, message="", category=Warning, module="", lineno=0, append=False):
    if action not in ("error", "ignore", "always", "all", "default", "module", "once"): raise ValueError(f"invalid action: {action!r}")
    filters.insert(len(filters) if append else 0, (action, category, message, module, lineno))
def simplefilter(action, category=Warning, lineno=0, append=False): filterwarnings(action, "", category, "", lineno, append)
def resetwarnings():
    filters.clear()
    _default.clear()
_record = []
class catch_warnings:
    def __init__(self, *, record=False, module=None, action=None, category=Warning, lineno=0, append=False): self._rec, self._first = record, (action, category, lineno, append)
    def __enter__(self):
        self._saved = (list(filters), set(_once), list(_default), len(_record))
        _once.clear()
        if self._first[0]: simplefilter(*self._first)
        if self._rec:
            _record.append([])
            return _record[-1]
    def __exit__(self, *a):
        filters[:], old, _default[:], n = self._saved
        _once.clear()
        _once.update(old)
        del _record[n:]
class deprecated:
    def __init__(self, message, /, *, category=DeprecationWarning, stacklevel=1): self.message, self.category, self.stacklevel = message, category, stacklevel
    def __call__(self, f):
        import functools
        msg, cat, level = self.message, self.category, self.stacklevel
        if isinstance(f, type):
            init = f.__init__
            def __init__(self, *a, **kw):
                warn(msg, cat, level + 1)
                return init(self, *a, **kw)
            f.__init__ = __init__
            f.__deprecated__ = msg
            return f
        @functools.wraps(f)
        def g(*a, **kw):
            warn(msg, cat, level + 1)
            return f(*a, **kw)
        g.__deprecated__ = msg
        return g
)VX", nullptr};
const char* const M117[] = {R"VX(# Weak references: the collector clears them, so an object lives until the next collection (gc.collect()), not until its last name goes away.
class ReferenceType:
    __slots__ = ("_r", "__callback__", "_h", "__weakref__")
    def __init__(self, obj, callback=None): self._r, self.__callback__, self._h = __weak(obj, self if callback else None), callback, None
    def __call__(self): return __weak_get(self._r)
    def __eq__(self, o):
        if not isinstance(o, ReferenceType): return NotImplemented
        a, b = self(), o()
        return self is o if a is None or b is None else a == b
    def __hash__(self):
        if self._h is None:
            o = self()
            if o is None: raise TypeError("weak object has gone away")
            self._h = hash(o)
        return self._h
    def __repr__(self):
        o = self()
        return "<weakref; dead>" if o is None else f"<weakref; to '{type(o).__name__}'>"
ref = ReferenceType
class WeakMethod(ref):
    def __init__(self, m, callback=None):
        self._f, self._t = m.__func__, type(m)
        ref.__init__(self, m.__self__, callback)
    def __call__(self):
        o = ref.__call__(self)
        return None if o is None else self._f.__get__(o, type(o))
class CallableProxyType: pass
class ProxyType:
    def __init__(self, obj, callback=None): object.__setattr__(self, "_ref", ref(obj, callback))
    def _o(self):
        o = object.__getattribute__(self, "_ref")()
        if o is None: raise ReferenceError("weakly-referenced object no longer exists")
        return o
    def __getattr__(self, n): return getattr(ProxyType._o(self), n)
    def __setattr__(self, n, v): setattr(ProxyType._o(self), n, v)
    def __call__(self, *a, **kw): return ProxyType._o(self)(*a, **kw)
    def __getitem__(self, k): return ProxyType._o(self)[k]
    def __len__(self): return len(ProxyType._o(self))
    def __iter__(self): return iter(ProxyType._o(self))
    def __bool__(self): return bool(ProxyType._o(self))
    def __eq__(self, o): return ProxyType._o(self) == o
    def __hash__(self): raise TypeError("unhashable type: 'weakref.ProxyType'")
    def __str__(self): return str(ProxyType._o(self))
proxy = ProxyType
def getweakrefcount(o): return 0
def getweakrefs(o): return []
class WeakValueDictionary:
    def __init__(self, other=(), /, **kw):
        self._d = {}
        self.update(other, **kw)
    def _clean(self):
        for k in [k for k, r in self._d.items() if r() is None]: del self._d[k]
    def __getitem__(self, k):
        o = self._d[k]()
        if o is None: raise KeyError(k)
        return o
    def __setitem__(self, k, v):
        if len(self._d) % 64 == 63: self._clean()
        self._d[k] = ref(v)
    def __delitem__(self, k): del self._d[k]
    def __contains__(self, k): return k in self._d and self._d[k]() is not None
    def __len__(self):
        self._clean()
        return len(self._d)
    def get(self, k, default=None):
        r = self._d.get(k)
        o = None if r is None else r()
        return default if o is None else o
    def items(self):
        for k, r in list(self._d.items()):
            if (o := r()) is not None: yield k, o
    def keys(self): return (k for k, _ in self.items())
    __iter__ = keys
    def values(self): return (v for _, v in self.items())
    def valuerefs(self): return list(self._d.values())
    def pop(self, k, *default):
        r = self._d.pop(k, None)
        o = None if r is None else r()
        if o is None:
            if default: return default[0]
            raise KeyError(k)
        return o
    def popitem(self):
        while self._d:
            k, r = self._d.popitem()
            if (o := r()) is not None: return k, o
        raise KeyError("dictionary is empty")
    def setdefault(self, k, v=None):
        o = self.get(k)
        if o is not None: return o
        self[k] = v
        return v
    def update(self, other=(), /, **kw):
        for k, v in {**dict(other), **kw}.items(): self[k] = v
    def clear(self): self._d.clear()
    def copy(self): return WeakValueDictionary(dict(self.items()))
    def __repr__(self): return f"<WeakValueDictionary with {len(self)} items>"
class WeakKeyDictionary:
    def __init__(self, other=None):
        self._d = {}
        if other is not None: self.update(other)
    def _clean(self):
        if any([r() is None for r in self._d]): self._d = {r: v for r, v in self._d.items() if r() is not None}
    def __getitem__(self, k): return self._d[ref(k)]
    def __setitem__(self, k, v):
        if len(self._d) % 64 == 63: self._clean()
        self._d[ref(k)] = v
    def __delitem__(self, k): del self._d[ref(k)]
    def __contains__(self, k):
        try: return ref(k) in self._d
        except TypeError: return False
    def __len__(self):
        self._clean()
        return len(self._d)
    def get(self, k, default=None): return self._d.get(ref(k), default)
    def items(self):
        for r, v in list(self._d.items()):
            if (o := r()) is not None: yield o, v
    def keys(self): return (k for k, _ in self.items())
    __iter__ = keys
    def values(self): return (v for _, v in self.items())
    def keyrefs(self): return list(self._d)
    def pop(self, k, *default): return self._d.pop(ref(k), *default)
    def setdefault(self, k, v=None): return self._d.setdefault(ref(k), v)
    def update(self, other=(), /, **kw):
        for k, v in other.items() if hasattr(other, "items") else other: self[k] = v
    def clear(self): self._d.clear()
    def copy(self): return WeakKeyDictionary(self)
    def __repr__(self): return f"<WeakKeyDictionary with {len(self)} items>"
class WeakSet:
    def __init__(self, data=None):
        self._d = WeakKeyDictionary()
        for x in data or (): self.add(x)
    def add(self, x): self._d[x] = True
    def discard(self, x): self._d.pop(x, None)
    def remove(self, x): del self._d[x]
    def __contains__(self, x): return x in self._d
    def __iter__(self): return iter(self._d.keys())
    def __len__(self): return len(self._d)
    def clear(self): self._d.clear()
    def copy(self): return WeakSet(self)
    def update(self, other):
        for x in other: self.add(x)
    def pop(self):
        for x in self:
            self.discard(x)
            return x
        raise KeyError("pop from empty WeakSet")
    def __or__(self, o): return WeakSet(list(self) + list(o))
    def __repr__(self): return "{" + ", ".join(map(repr, self)) + "}"
_finalizers = {}
class finalize:
    _next = 0
    def __init__(self, obj, func, /, *args, **kw):
        self.atexit = True
        self._k = finalize._next
        finalize._next += 1
        _finalizers[self._k] = (ref(obj, lambda r: self()), func, args, kw)
        if self._k == 0:
            import atexit
            atexit.register(_run_finalizers)
    def __call__(self, _=None):
        x = _finalizers.pop(self._k, None)
        if x is not None: return x[1](*x[2], **x[3])
    def detach(self):
        x = _finalizers.pop(self._k, None)
        return None if x is None else (x[0](), *x[1:])
    def peek(self):
        x = _finalizers.get(self._k)
        return None if x is None else (x[0](), *x[1:])
    @property
    def alive(self): return self._k in _finalizers
def _run_finalizers():
    for k in sorted(_finalizers, reverse=True):
        _, f, a, kw = _finalizers.pop(k)
        f(*a, **kw)
)VX", nullptr};
const char* const M118[] = {R"VX(# ZIP archives: stored and deflated members, ZIP64. Reading checks sizes and CRC; extracting never leaves the target folder.
import io, struct, zlib, time as _time
class BadZipFile(Exception): pass
class LargeZipFile(Exception): pass
BadZipfile = error = BadZipFile
ZIP_STORED, ZIP_DEFLATED, ZIP_BZIP2, ZIP_LZMA, ZIP64_LIMIT = 0, 8, 12, 14, (1 << 31) - 1
class ZipInfo:
    def __init__(self, filename="NoName", date_time=(1980, 1, 1, 0, 0, 0)):
        k = filename.find("\0")
        self.orig_filename = filename
        self.filename = (filename if k < 0 else filename[:k]).replace("\\", "/")
        if date_time[0] < 1980: raise ValueError("ZIP does not support timestamps before 1980")
        self.date_time, self.compress_type, self.compress_level, self.comment, self.extra, self.create_system, self.create_version, self.extract_version, self.flag_bits, self.external_attr, self.internal_attr, self.header_offset, self.CRC, self.compress_size, self.file_size, self.volume = tuple(date_time), 0, None, b"", b"", 3, 20, 20, 0, 0, 0, 0, 0, 0, 0, 0
    @classmethod
    def from_file(cls, filename, arcname=None, *, strict_timestamps=True):
        import os
        st = os.stat(filename)
        d = os.path.isdir(filename)
        t = _time.localtime(st.st_mtime)[:6]
        name = os.path.normpath(os.path.splitdrive(str(filename) if arcname is None else str(arcname))[1]).replace(os.sep, "/").lstrip("/")
        z = cls(name + "/" if d else name, t if t[0] >= 1980 else (1980, 1, 1, 0, 0, 0))
        z.external_attr = (st.st_mode & 0xFFFF) << 16 | (0x10 if d else 0)
        z.file_size = 0 if d else st.st_size
        return z
    def is_dir(self): return self.filename.endswith("/")
    def __repr__(self): return f"<ZipInfo filename={self.filename!r}" + (f" compress_type={'deflate' if self.compress_type == 8 else self.compress_type}" if self.compress_type else "") + (f" file_size={self.file_size!r}" if not self.is_dir() or self.file_size else "") + (f" compress_size={self.compress_size!r}" if (not self.is_dir() or self.compress_size) and (self.compress_type or self.file_size != self.compress_size) else "") + ">"
def is_zipfile(f):
    try:
        if hasattr(f, "read"):
            at = f.tell()
            ok = _end(f) is not None
            f.seek(at)
            return ok
        with open(f, "rb") as g: return _end(g) is not None
    except (OSError, BadZipFile): return False
def _end(f):
    f.seek(0, 2)
    size = f.tell()
    f.seek(max(0, size - 65557))
    b = f.read()
    k = b.rfind(b"PK\5\6")
    if k < 0 or len(b) - k < 22: return None
    _, _, _, _, n, csize, cat, clen = struct.unpack("<4s4H2LH", b[k:k + 22])
    comment, at = b[k + 22:k + 22 + clen], size - len(b) + k
    if (n == 0xFFFF or csize == 0xFFFFFFFF or cat == 0xFFFFFFFF) and at >= 20:
        f.seek(at - 20)
        l = f.read(20)
        if l[:4] == b"PK\6\7":
            f.seek(struct.unpack("<4sLQL", l)[2])
            e = f.read(56)
            if e[:4] == b"PK\6\6":
                n, csize, cat = struct.unpack("<QQQ", e[32:56])
                at -= 20 + 56
    return n, csize, cat, comment, at
class ZipExtFile(io.BytesIO):
    def __init__(self, data, info):
        super().__init__(data)
        self.name, self.mode, self.compress_type = info.filename, "r", info.compress_type
class _Writer(io.BytesIO):
    def __init__(self, zf, info):
        super().__init__()
        self._zf, self._zi = zf, info
    def close(self):
        if not self.closed:
            data = self.getvalue()
            super().close()
            self._zf._writing = False
            self._zf._put(self._zi, data)
class ZipFile:
    fp = None
    def __init__(self, file, mode="r", compression=ZIP_STORED, allowZip64=True, compresslevel=None, *, strict_timestamps=True, metadata_encoding=None):
        if mode not in ("r", "w", "x", "a"): raise ValueError("ZipFile requires mode 'r', 'w', 'x', or 'a'")
        if compression not in (0, 8): raise NotImplementedError("That compression method is not supported")
        self.compression, self.compresslevel, self.mode, self.NameToInfo, self.filelist, self.pwd, self.comment, self._writing, self.debug = compression, compresslevel, mode, {}, [], None, b"", False, 0
        self._own = not hasattr(file, "read") and not hasattr(file, "write")
        if self._own:
            import os
            file = os.fspath(file)
            self.filename = file
            if mode == "a" and not os.path.exists(file): mode = "w"
            self.fp = open(file, {"r": "rb", "w": "w+b", "x": "x+b", "a": "r+b"}[mode])
        else: self.fp, self.filename = file, getattr(file, "name", None)
        self._dirty, self._base = mode in ("w", "x"), 0
        try:
            if mode in ("r", "a"):
                e = _end(self.fp)
                if e is None:
                    if mode == "r": raise BadZipFile("File is not a zip file")
                    self.fp.seek(0, 2)
                    self.start_dir = self.fp.tell()
                    self._dirty = True
                else: self._directory(e)
            else:
                try: self.start_dir = self.fp.tell()
                except (OSError, AttributeError): self.start_dir = 0
        except BaseException:
            if self._own: self.fp.close()
            self.fp = None
            raise
    def _directory(self, e):
        n, size, cat, self.comment, at = e
        shift = at - size - cat                         # data in front of the archive
        if shift < 0: raise BadZipFile("Bad magic number for central directory")
        self.fp.seek(cat + shift)
        self.start_dir = cat + shift
        b, p = self.fp.read(size), 0
        while p + 46 <= len(b):
            if b[p:p + 4] != b"PK\1\2": raise BadZipFile("Bad magic number for central directory")
            _, cv, sysv, ev, _, flags, method, t, d, crc, cs, us, ln, le, lc, disk, ia, ea, off = struct.unpack("<4s4B4HL2L5H2L", b[p:p + 46])
            name = b[p + 46:p + 46 + ln]
            z = ZipInfo(name.decode("utf-8") if flags & 0x800 else name.decode("cp437"), (1980 + (d >> 9), d >> 5 & 15, d & 31, t >> 11, t >> 5 & 63, (t & 31) * 2))
            z.extra, z.comment = b[p + 46 + ln:p + 46 + ln + le], b[p + 46 + ln + le:p + 46 + ln + le + lc]
            z.create_version, z.create_system, z.extract_version, z.flag_bits, z.compress_type, z.CRC, z.compress_size, z.file_size, z.internal_attr, z.external_attr = cv, sysv, ev, flags, method, crc, cs, us, ia, ea
            x = z.extra
            while len(x) >= 4:
                kind, l = struct.unpack("<HH", x[:4])
                if kind == 1:
                    q = x[4:4 + l]
                    for a in ("file_size", "compress_size"):
                        if getattr(z, a) == 0xFFFFFFFF:
                            setattr(z, a, int.from_bytes(q[:8], "little"))
                            q = q[8:]
                    if off == 0xFFFFFFFF: off = int.from_bytes(q[:8], "little")
                x = x[4 + l:]
            z.header_offset = off + shift
            self.filelist.append(z)
            self.NameToInfo[z.filename] = z
            p += 46 + ln + le + lc
        if len(self.filelist) != n: raise BadZipFile("wrong number of entries in the central directory")
    def _open(self):
        if self.fp is None: raise ValueError("Attempt to use ZIP archive that was already closed")
    def namelist(self): return [z.filename for z in self.filelist]
    def infolist(self): return self.filelist
    def getinfo(self, name):
        if name not in self.NameToInfo: raise KeyError(f"There is no item named {name!r} in the archive")
        return self.NameToInfo[name]
    def read(self, name, pwd=None):
        self._open()
        z = name if isinstance(name, ZipInfo) else self.getinfo(name)
        self.fp.seek(z.header_offset)
        h = self.fp.read(30)
        if len(h) != 30 or h[:4] != b"PK\3\4": raise BadZipFile("Bad magic number for file header")
        ln, le = struct.unpack("<HH", h[26:30])
        self.fp.seek(ln + le, 1)
        if z.flag_bits & 1: raise RuntimeError(f"File {z.filename!r} is encrypted, password required for extraction")
        if z.compress_type not in (0, 8): raise NotImplementedError("That compression method is not supported")
        data = self.fp.read(z.compress_size)
        if len(data) < z.compress_size: raise EOFError
        if z.compress_type == 8:
            try: data = zlib.decompressobj(-15).decompress(data, z.file_size + 1)       # never more than the directory promises
            except zlib.error as e: raise BadZipFile(f"{z.filename}: {e}") from None
        if len(data) != z.file_size or zlib.crc32(data) != z.CRC: raise BadZipFile(f"Bad CRC-32 for file {z.filename!r}")
        return data
    def open(self, name, mode="r", pwd=None, *, force_zip64=False):
        self._open()
        if mode == "w":
            if self._writing: raise ValueError("Can't write to the ZIP file while there is another write handle open on it. Close the first handle before opening another.")
            self._writing = True
            return _Writer(self, name if isinstance(name, ZipInfo) else self._info(name))
        if mode != "r": raise ValueError('open() requires mode "r" or "w"')
        z = name if isinstance(name, ZipInfo) else self.getinfo(name)
        return ZipExtFile(self.read(z), z)
    def testzip(self):
        for z in self.filelist:
            try: self.read(z)
            except (BadZipFile, EOFError): return z.filename
    def _info(self, name):
        z = ZipInfo(name, _time.localtime()[:6])
        z.compress_type, z.compress_level, z.external_attr = self.compression, self.compresslevel, (0o40775 << 16 | 0x10) if name.endswith("/") else 0o600 << 16
        return z
    def writestr(self, name, data, compress_type=None, compresslevel=None):
        z = name if isinstance(name, ZipInfo) else self._info(name)
        if compress_type is not None: z.compress_type = compress_type
        if compresslevel is not None: z.compress_level = compresslevel
        self._put(z, data.encode() if isinstance(data, str) else bytes(data))
    def write(self, filename, arcname=None, compress_type=None, compresslevel=None):
        z = ZipInfo.from_file(filename, arcname)
        if z.is_dir(): return self._put(z, b"")
        z.compress_type, z.compress_level = self.compression if compress_type is None else compress_type, self.compresslevel if compresslevel is None else compresslevel
        with open(filename, "rb") as f: self._put(z, f.read())
    def mkdir(self, name, mode=511):
        n = name.filename if isinstance(name, ZipInfo) else name
        z = ZipInfo(n if n.endswith("/") else n + "/", _time.localtime()[:6])
        z.external_attr = (0o40000 | mode) << 16 | 0x10
        self._put(z, b"")
    def _put(self, z, data):
        self._open()
        if self.mode == "r": raise ValueError("write() requires mode 'w', 'x', or 'a'")
        if self._writing: raise ValueError("Can't write to ZIP archive while an open writing handle exists.")
        if z.filename in self.NameToInfo:
            import warnings
            warnings.warn(f"Duplicate name: {z.filename!r}", stacklevel=3)
        z.CRC, z.file_size = zlib.crc32(data), len(data)
        if z.is_dir() or not data: z.compress_type = 0 if z.is_dir() else z.compress_type
        body = zlib._d.deflate(data, -1 if z.compress_level is None else z.compress_level) if z.compress_type == 8 else data
        z.compress_size, z.header_offset = len(body), self.start_dir
        name = z.filename.encode()
        if not z.filename.isascii(): z.flag_bits |= 0x800
        self.fp.seek(self.start_dir)
        big = z.file_size > ZIP64_LIMIT or z.compress_size > ZIP64_LIMIT
        extra = z.extra + (struct.pack("<HHQQ", 1, 16, z.file_size, z.compress_size) if big else b"")
)VX", R"VX(        self.fp.write(struct.pack("<4s5H3L2H", b"PK\3\4", 45 if big else 20, z.flag_bits, z.compress_type, *self._when(z), z.CRC, 0xFFFFFFFF if big else z.compress_size, 0xFFFFFFFF if big else z.file_size, len(name), len(extra)) + name + extra)
        self.fp.write(body)
        self.start_dir = self.fp.tell()
        self.filelist.append(z)
        self.NameToInfo[z.filename] = z
        self._dirty = True
    @staticmethod
    def _when(z):
        y, mo, d, h, mi, s = z.date_time
        return h << 11 | mi << 5 | s // 2, (y - 1980) << 9 | mo << 5 | d
    def _target(self, z, path):
        import os
        name = z.filename.replace("/", os.sep)
        parts = [p for p in os.path.splitdrive(name)[1].split(os.sep) if p not in ("", ".", "..")]
        if os.name == "nt": parts = ["".join(["_" if c in ':<>|"?*' else c for c in p]).rstrip(". ") for p in parts]
        return os.path.normpath(os.path.join(path, *[p for p in parts if p]))
    def extract(self, member, path=None, pwd=None):
        import os
        z = member if isinstance(member, ZipInfo) else self.getinfo(member)
        t = self._target(z, os.getcwd() if path is None else os.fspath(path))
        if z.is_dir():
            os.makedirs(t, exist_ok=True)
            return t
        os.makedirs(os.path.dirname(t), exist_ok=True)
        data = self.read(z)
        with open(t, "wb") as f: f.write(data)
        return t
    def extractall(self, path=None, members=None, pwd=None):
        for m in self.namelist() if members is None else members: self.extract(m, path)
    def printdir(self, file=None):
        print("%-46s %19s %12s" % ("File Name", "Modified    ", "Size"), file=file)
        for z in self.filelist: print("%-46s %s %12d" % (z.filename, "%d-%02d-%02d %02d:%02d:%02d" % z.date_time, z.file_size), file=file)
    def setpassword(self, pwd): self.pwd = pwd
    def close(self):
        if self.fp is None: return
        if self._writing: raise ValueError("Can't close the ZIP file while there is an open writing handle on it. Close the writing handle before closing the zip.")
        try:
            if self.mode != "r" and self._dirty:
                self.fp.seek(self.start_dir)
                for z in self.filelist:
                    name, wide = z.filename.encode(), b""
                    vals = [z.file_size, z.compress_size, z.header_offset]
                    if any([v > ZIP64_LIMIT for v in vals]):
                        big = [v for v in vals if v > ZIP64_LIMIT]
                        wide = struct.pack(f"<HH{len(big)}Q", 1, 8 * len(big), *big)
                        vals = [0xFFFFFFFF if v > ZIP64_LIMIT else v for v in vals]
                    extra = z.extra + wide
                    self.fp.write(struct.pack("<4s4B4HL2L5H2L", b"PK\1\2", z.create_version, z.create_system, 45 if wide else z.extract_version, 0, z.flag_bits, z.compress_type, *self._when(z), z.CRC, vals[1], vals[0], len(name), len(extra), len(z.comment), 0, z.internal_attr, z.external_attr, vals[2]) + name + extra + z.comment)
                end = self.fp.tell()
                n, size, at = len(self.filelist), end - self.start_dir, self.start_dir
                if n > 65535 or at > ZIP64_LIMIT or size > ZIP64_LIMIT:
                    self.fp.write(struct.pack("<4sQ2H2L4Q", b"PK\6\6", 44, 45, 45, 0, 0, n, n, size, at) + struct.pack("<4sLQL", b"PK\6\7", 0, end, 1))
                    n, size, at = min(n, 65535), min(size, 0xFFFFFFFF), min(at, 0xFFFFFFFF)
                self.fp.write(struct.pack("<4s4H2LH", b"PK\5\6", 0, 0, n, n, size, at, len(self.comment)) + self.comment)
                if self.mode == "a" and hasattr(self.fp, "truncate"): self.fp.truncate()
                if hasattr(self.fp, "flush"): self.fp.flush()
        finally:
            f, self.fp = self.fp, None
            if self._own: f.close()
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
    def __repr__(self): return f"<zipfile.ZipFile filename={self.filename!r} mode={self.mode!r}>" if self.fp else "<zipfile.ZipFile [closed]>"
class Path:
    def __init__(self, root, at=""): self.root, self.at = root if isinstance(root, ZipFile) else ZipFile(root), at
    def _names(self):
        out = set()
        for n in self.root.namelist():
            out.add(n)
            p = n.rstrip("/").split("/")
            for k in range(1, len(p)): out.add("/".join(p[:k]) + "/")
        return out
    name = property(lambda s: s.at.rstrip("/").split("/")[-1] or s.root.filename)
    suffix = property(lambda s: "." + s.name.rpartition(".")[2] if "." in s.name[1:] else "")
    stem = property(lambda s: s.name[:len(s.name) - len(s.suffix)])
    parent = property(lambda s: Path(s.root, "/".join(s.at.rstrip("/").split("/")[:-1] + [""]) if "/" in s.at.rstrip("/") else ""))
    def is_dir(self): return not self.at or self.at.endswith("/")
    def is_file(self): return self.exists() and not self.is_dir()
    def exists(self): return not self.at or self.at in self._names()
    def joinpath(self, *o):
        n = "/".join([self.at.rstrip("/")] * bool(self.at) + [str(x) for x in o])
        return Path(self.root, n + "/" if n + "/" in self._names() and n not in self._names() else n)
    __truediv__ = joinpath
    def iterdir(self):
        if not self.is_dir(): raise ValueError("Can't listdir a file")
        return (Path(self.root, n) for n in sorted(self._names()) if n.startswith(self.at) and n != self.at and "/" not in n[len(self.at):].rstrip("/"))
    def open(self, mode="r", *a, **kw):
        if self.is_dir(): raise IsADirectoryError(self)
        if "w" not in mode and not self.exists(): raise FileNotFoundError(self)
        f = self.root.open(self.at, mode.replace("b", "")[0])
        return f if "b" in mode else io.TextIOWrapper(f, *a, **kw)
    def read_text(self, *a, **kw): return self.root.read(self.at).decode(*a or ("utf-8",))
    def read_bytes(self): return self.root.read(self.at)
    def __str__(self): return f"{self.root.filename}/{self.at}" if self.at else str(self.root.filename)
    def __repr__(self): return f"Path({self.root.filename!r}, {self.at!r})"
def main(args=None): raise SystemExit("use vx pm or the module zipfile from a program")
)VX", nullptr};
const char* const M119[] = {R"VX(import _deflate as _d
class error(Exception): pass
Z_NO_COMPRESSION, Z_BEST_SPEED, Z_BEST_COMPRESSION, Z_DEFAULT_COMPRESSION = 0, 1, 9, -1
Z_DEFAULT_STRATEGY, Z_FILTERED, Z_HUFFMAN_ONLY, Z_RLE, Z_FIXED = 0, 1, 2, 3, 4
Z_NO_FLUSH, Z_PARTIAL_FLUSH, Z_SYNC_FLUSH, Z_FULL_FLUSH, Z_FINISH, Z_BLOCK = 0, 1, 2, 3, 4, 5
DEFLATED, MAX_WBITS, DEF_MEM_LEVEL, DEF_BUF_SIZE = 8, 15, 8, 16384
ZLIB_VERSION = ZLIB_RUNTIME_VERSION = "1.3 (VX)"
def _bytes(b):
    if isinstance(b, str) or isinstance(b, int): raise TypeError(f"a bytes-like object is required, not '{type(b).__name__}'")
    return b if isinstance(b, bytes) else bytes(b)
def crc32(data, value=0): return _d.crc32(_bytes(data), value)
def adler32(data, value=1): return _d.adler32(_bytes(data), value)
def _head(wbits, level): return b"" if wbits < 0 else b"\x1f\x8b\x08\0\0\0\0\0" + (b"\x02" if level == 9 else b"\x04" if level == 1 else b"\0") + b"\xff" if wbits > 15 else b"\x78" + (b"\x01" if level in (0, 1) else b"\x5e" if 2 <= level <= 5 else b"\xda" if level > 6 else b"\x9c")
def _tail(wbits, data): return b"" if wbits < 0 else crc32(data).to_bytes(4, "little") + (len(data) & 0xFFFFFFFF).to_bytes(4, "little") if wbits > 15 else adler32(data).to_bytes(4, "big")
def compress(data, /, level=-1, wbits=15):
    data = _bytes(data)
    if not -1 <= level <= 9: raise error("Bad compression level")
    return _head(wbits, level) + _d.deflate(data, level) + _tail(wbits, data)
def _start(b, wbits):
    """Skips the header: position of the deflate data and the format, or None when more data is needed."""
    if wbits < 0: return 0, "raw"
    if wbits > 15 and b[:2] == b"\x1f\x8b" or wbits >= 24 and wbits < 32:
        if len(b) < 10: return None if b[:2] == b"\x1f\x8b"[:len(b)] else _bad("incorrect header check")
        if b[:3] != b"\x1f\x8b\x08": _bad("incorrect header check")
        f, p = b[3], 10
        if f & 4:
            if len(b) < 12: return None
            p += 2 + b[10] + (b[11] << 8)
        for bit in (8, 16):
            if f & bit:
                k = b.find(b"\0", p)
                if k < 0: return None
                p = k + 1
        if f & 2: p += 2
        return (p, "gzip") if p <= len(b) else None
    if len(b) < 2: return None
    if b[0] & 15 != 8 or (b[0] << 8 | b[1]) % 31: _bad("incorrect header check")
    if b[1] & 32: raise error("Error 2 while decompressing data")
    return 2, "zlib"
def _bad(m): raise error("Error -3 while decompressing data: " + m)
def _inflate(b, start, limit):
    try: return _d.inflate(b, start, limit)
    except ValueError as e: raise error("Error -3 while decompressing data: " + str(e)) from None
def _check(kind, b, end, out):
    """Position after the checksum, or None when it has not arrived yet."""
    n = {"raw": 0, "zlib": 4, "gzip": 8}[kind]
    t = b[end:end + n]
    if len(t) < n: return None
    if kind == "zlib" and int.from_bytes(t, "big") != adler32(out) or kind == "gzip" and int.from_bytes(t[:4], "little") != crc32(out): _bad("incorrect data check")
    if kind == "gzip" and int.from_bytes(t[4:], "little") != len(out) & 0xFFFFFFFF: _bad("incorrect length check")
    return end + n
def decompress(data, /, wbits=15, bufsize=16384):
    b = _bytes(data)
    s = _start(b, wbits)
    if s is not None:
        out, end = _inflate(b, s[0], 0)
        if end >= 0 and _check(s[1], b, end, out) is not None: return out
    raise error("Error -5 while decompressing data: incomplete or truncated stream")
class _Compress:
    def __init__(self, level, wbits): self._level, self._wbits, self._parts = level, wbits, []
    def compress(self, data):
        self._parts.append(_bytes(data))
        return b""
    def flush(self, mode=Z_FINISH):
        if mode != Z_FINISH or self._parts is None: return b""
        data, self._parts = b"".join(self._parts), None
        return compress(data, self._level, self._wbits)
    def copy(self):
        c = _Compress(self._level, self._wbits)
        c._parts = self._parts[:]
        return c
def compressobj(level=-1, method=DEFLATED, wbits=15, memLevel=8, strategy=0, zdict=None): return _Compress(level, wbits)
class _Decompress:
    """Decodes again from the start when more input arrives; big steps keep that cheap."""
    def __init__(self, wbits): self._wbits, self._b, self._given, self._next, self.unused_data, self.unconsumed_tail, self.eof = wbits, b"", 0, 0, b"", b"", False
    def decompress(self, data, max_length=0):
        data = _bytes(data)
        if self.eof:
            self.unused_data += data
            return b""
        self._b += data[len(self.unconsumed_tail):] if self.unconsumed_tail and data.startswith(self.unconsumed_tail) else data
        self.unconsumed_tail = b""
        if not max_length and len(self._b) < self._next: return b""
        return self._run(max_length)
    def _run(self, max_length):
        s = _start(self._b, self._wbits)
        if s is None: return b""
        out, end = _inflate(self._b, s[0], self._given + max_length if max_length else 0)
        new = out[self._given:]
        self._given = len(out)
        self._next = len(self._b) * 5 // 4 if len(self._b) > 65536 else 0
        if end >= 0:
            stop = _check(s[1], self._b, end, out)
            if stop is not None: self.eof, self.unused_data, self._b = True, self._b[stop:], b""
        elif max_length and len(new) >= max_length: self.unconsumed_tail = self._b[-1:]
        return new
    def flush(self, length=0): return b"" if self.eof else self._run(0)
    def copy(self):
        d = _Decompress(self._wbits)
        d.__dict__.update(self.__dict__)
        return d
def decompressobj(wbits=15, zdict=b""): return _Decompress(wbits)
)VX", nullptr};
const char* const M120[] = {R"VX(# profile: standard
# Time zones of the IANA database, read from the operating system or from the package `tzdata`.
import datetime as _dt, os as _os
class ZoneInfoNotFoundError(KeyError): pass
class InvalidTZPathWarning(RuntimeWarning): pass
TZPATH = tuple([p for p in ("/usr/share/zoneinfo", "/usr/lib/zoneinfo", "/usr/share/lib/zoneinfo", "/etc/zoneinfo") if _os.path.isdir(p)])
def reset_tzpath(to=None):
    global TZPATH
    if to is not None: TZPATH = tuple(to)
_cache = {}
def _load(key):
    if not key or key.startswith(("/", ".")) or ".." in key.split("/") or "\\" in key: raise ValueError(f"ZoneInfo keys may not be absolute paths or leave the database: {key!r}")
    roots = list(TZPATH)
    try:
        import tzdata
        roots.append(_os.path.join(_os.path.dirname(tzdata.__file__), "zoneinfo"))
    except ImportError: pass
    for r in roots:
        p = _os.path.join(r, *key.split("/"))
        if _os.path.isfile(p):
            with open(p, "rb") as f: return f.read()
    if key == "UTC": return None
    raise ZoneInfoNotFoundError(f"No time zone found with key {key}")
def _num(b, at, n): return int.from_bytes(b[at:at + n], "big", signed=True)
def _parse(b):
    if b[:4] != b"TZif": raise ValueError("Invalid TZif file: magic not found")
    def block(at, size):
        isut, isstd, leap, times, types, chars = [int.from_bytes(b[at + 20 + 4 * i:at + 24 + 4 * i], "big") for i in range(6)]
        p = at + 44
        trans = [_num(b, p + i * size, size) for i in range(times)]
        p += times * size
        idx = list(b[p:p + times])
        p += times
        info = [(_num(b, p + 6 * i, 4), b[p + 6 * i + 4], b[p + 6 * i + 5]) for i in range(types)]
        p += types * 6
        names = b[p:p + chars]
        p += chars + leap * (size + 4) + isstd + isut
        return trans, idx, [(off, dst, names[k:names.index(b"\0", k)].decode()) for off, dst, k in info], p
    trans, idx, info, end = block(0, 4)
    rule = ""
    if b[4] >= 50:
        trans, idx, info, end = block(end, 8)
        rule = b[end + 1:b.index(b"\n", end + 1)].decode()
    return trans, idx, info, rule
class _Rule:
    """POSIX rule for the years after the table: CET-1CEST,M3.5.0,M10.5.0/3"""
    def __init__(self, text):
        import re
        m = re.match(r"(<[^>]+>|[A-Za-z]+)([-+]?[\d:]+)(?:(<[^>]+>|[A-Za-z]+)([-+]?[\d:]+)?,([^,]+),([^,]+))?$", text)
        if not m: raise ValueError("bad TZ rule " + repr(text))
        std, off, dst, off2, a, b = m.groups()
        self.std = (-self._sec(off), 0, std.strip("<>"))
        self.dst = None if dst is None else (-self._sec(off2) if off2 else self.std[0] + 3600, 1, dst.strip("<>"))
        if dst: self.on, self.off = self._date(a), self._date(b)
    @staticmethod
    def _sec(t):
        s = -1 if t[0] == "-" else 1
        p = [int(x) for x in t.lstrip("+-").split(":")] + [0, 0]
        return s * (p[0] * 3600 + p[1] * 60 + p[2])
    def _date(self, t):
        d, _, h = t.partition("/")
        return d, self._sec(h) if h else 7200
    def _at(self, year, spec):
        """Local seconds since 1970 of a change."""
        d, h = spec
        jan1 = _dt.date(year, 1, 1).toordinal()
        if d[0] == "M":
            m, w, wd = [int(x) for x in d[1:].split(".")]
            first = _dt.date(year, m, 1)
            day = first.toordinal() + (wd - (first.weekday() + 1) % 7) % 7 + (w - 1) * 7
            last = (_dt.date(year + m // 12, m % 12 + 1, 1) if year < 9999 or m < 12 else _dt.date(9999, 12, 31)).toordinal()
            if day >= last: day -= 7
        elif d[0] == "J":
            n = int(d[1:])
            day = jan1 + n - 1 + (n > 59 and _dt._is_leap(year))
        else: day = jan1 + int(d)
        return (day - 719163) * 86400 + h
    def local(self, t, year, fold):
        if self.dst is None: return self.std
        on, off, gain = self._at(year, self.on), self._at(year, self.off), self.dst[0] - self.std[0]
        # the hour that is skipped or repeated belongs to the first or the second offset, as `fold` says
        up, down = max(gain, 0), min(gain, 0)
        a, b = (on + down, off - up) if fold else (on + up, off - down)
        inside = a <= t < b if on < off else not b <= t < a
        return self.dst if inside else self.std
    def utc(self, t):
        year = _dt._ord2ymd(t // 86400 + 719163)[0]
        if self.dst is None: return self.std, 0
        year = _dt._ord2ymd((t + self.std[0]) // 86400 + 719163)[0]
        on, off = self._at(year, self.on) - self.std[0], self._at(year, self.off) - self.dst[0]
        inside = on <= t < off if on < off else not off <= t < on
        fold = int(not inside and off <= t < off + self.dst[0] - self.std[0])
        return (self.dst if inside else self.std), fold
class ZoneInfo(_dt.tzinfo):
    def __new__(cls, key):
        if key in _cache: return _cache[key]
        z = _cache[key] = cls.no_cache(key)
        return z
    @classmethod
    def no_cache(cls, key):
        b = _load(key)
        z = object.__new__(cls)
        z.key = key
        z._set(b)
        return z
    @classmethod
    def from_file(cls, f, key=None):
        z = object.__new__(cls)
        z.key = key
        z._set(f.read())
        return z
    @classmethod
    def clear_cache(cls, *, only_keys=None):
        for k in list(_cache if only_keys is None else only_keys): _cache.pop(k, None)
    def _set(self, b):
        self._trans, self._idx, self._info, rule = ([], [], [(0, 0, "UTC")], "UTC0") if b is None else _parse(b)
        self._rule = _Rule(rule) if rule else None
        self._first = next((i for i in self._info if not i[1]), self._info[0])
        info = [self._info[i] for i in self._idx]
        before = [self._first] + info[:-1]
        # the same moments on the clock of the wall: before the change (fold=0) and after it (fold=1)
        self._wall = ([t + max(a[0], b[0]) for t, a, b in zip(self._trans, before, info)], [t + min(a[0], b[0]) for t, a, b in zip(self._trans, before, info)])
        std, out = self._first[0], []
        for i in info:
            if not i[1]: std = i[0]
            out.append((i[0], i[0] - std if i[1] else 0, i[2]))
        # the first summer time after a change of the standard offset may be measured against the next standard one
        for k in range(len(out)):
            if info[k][1] and out[k][1] <= 0:
                nxt = next((x[0] for x in info[k:] if not x[1]), out[k][0] - 3600)
                out[k] = (out[k][0], out[k][0] - nxt, out[k][2])
        self._after = out
    def _find(self, dt):
        if dt is None: return (self._rule.std if self._rule and self._rule.dst is None and not self._trans else None)
        import bisect
        t = (dt.toordinal() - 719163) * 86400 + dt.hour * 3600 + dt.minute * 60 + dt.second
        wall = self._wall[dt.fold]
        if not wall or t < wall[0]:
            if not wall and self._rule: return self._dst(self._rule.local(t, dt.year, dt.fold))
            return self._dst(self._first)
        if t >= wall[-1] and self._rule: return self._dst(self._rule.local(t, dt.year, dt.fold))
        return self._after[bisect.bisect_right(wall, t) - 1]
    def _dst(self, i): return (i[0], (i[0] - self._rule.std[0] if self._rule else 3600) if i[1] else 0, i[2])
    def utcoffset(self, dt):
        i = self._find(dt)
        return None if i is None else _dt.timedelta(seconds=i[0])
    def dst(self, dt):
        i = self._find(dt)
        return None if i is None else _dt.timedelta(seconds=i[1])
    def tzname(self, dt):
        i = self._find(dt)
        return None if i is None else i[2]
    def fromutc(self, dt):
        if dt.tzinfo is not self: raise ValueError("fromutc: dt.tzinfo is not self")
        import bisect
        t = (dt.toordinal() - 719163) * 86400 + dt.hour * 3600 + dt.minute * 60 + dt.second
        fold = 0
        if self._trans and t < self._trans[0]: off = self._first[0]
        elif self._rule and (not self._trans or t >= self._trans[-1]):
            i, fold = self._rule.utc(t)
            off = i[0]
            if self._trans and not fold and t - self._trans[-1] < 86400: fold = self._fold(len(self._trans) - 1, t)
        else:
            k = bisect.bisect_right(self._trans, t) - 1
            off = self._after[k][0]
            fold = self._fold(k, t)
        r = dt + _dt.timedelta(seconds=off)
        return r.replace(fold=fold) if fold else r
    def _fold(self, k, t):
        before = self._after[k - 1][0] if k else self._first[0]
        return int(0 <= t - self._trans[k] < before - self._after[k][0])
    def __reduce__(self): return ZoneInfo, (self.key,)
    def __str__(self): return self.key or repr(self)
    def __repr__(self): return f"zoneinfo.ZoneInfo(key={self.key!r})"
def available_timezones():
    out = set()
    for root in TZPATH:
        for d, dirs, files in _os.walk(root):
            for x in ("right", "posix"):
                if x in dirs: dirs.remove(x)
            for f in files:
                p = _os.path.join(d, f)
                with open(p, "rb") as h:
                    if h.read(4) == b"TZif": out.add(_os.path.relpath(p, root).replace(_os.sep, "/"))
    return out - {"posixrules", "localtime", "Factory"}
)VX", nullptr};
}  // namespace

const LibModule LIB_MODULES[] = {
    {"__future__", 0, M0},
    {"_codecs", 0, M1},
    {"_collections_abc", 0, M2},
    {"_excgroup", 0, M3},
    {"_files", 1, M4},
    {"_json", 0, M5},
    {"_random", 0, M6},
    {"_time", 0, M7},
    {"_types", 0, M8},
    {"abc", 0, M9},
    {"argparse", 0, M10},
    {"array", 0, M11},
    {"asyncio.exceptions", 0, M12},
    {"asyncio", 0, M13},
    {"atexit", 0, M14},
    {"base64", 0, M15},
    {"binascii", 0, M16},
    {"bisect", 0, M17},
    {"cmath", 0, M18},
    {"codecs", 0, M19},
    {"collections.abc", 0, M20},
    {"collections", 0, M21},
    {"concurrent.futures", 1, M22},
    {"concurrent", 0, M23},
    {"configparser", 0, M24},
    {"contextlib", 0, M25},
    {"contextvars", 0, M26},
    {"copy", 0, M27},
    {"copyreg", 0, M28},
    {"csv", 0, M29},
    {"dataclasses", 0, M30},
    {"datetime", 0, M31},
    {"decimal", 0, M32},
    {"difflib", 0, M33},
    {"email.message", 0, M34},
    {"email.mime.base", 0, M35},
    {"email.mime.multipart", 0, M36},
    {"email.mime.text", 0, M37},
    {"email.mime", 0, M38},
    {"email.parser", 0, M39},
    {"email.policy", 0, M40},
    {"email.utils", 0, M41},
    {"email", 0, M42},
    {"enum", 0, M43},
    {"errno", 0, M44},
    {"fnmatch", 0, M45},
    {"fractions", 0, M46},
    {"functools", 0, M47},
    {"gc", 0, M48},
    {"glob", 1, M49},
    {"graphlib", 0, M50},
    {"gzip", 0, M51},
    {"hashlib", 0, M52},
    {"heapq", 0, M53},
    {"hmac", 0, M54},
    {"html.entities", 0, M55},
    {"html.parser", 0, M56},
    {"html", 0, M57},
    {"http.client", 1, M58},
    {"http.cookies", 0, M59},
    {"http.server", 1, M60},
    {"http", 1, M61},
    {"inspect", 0, M62},
    {"io", 0, M63},
    {"ipaddress", 0, M64},
    {"itertools", 0, M65},
    {"json.decoder", 0, M66},
    {"json.encoder", 0, M67},
    {"keyword", 0, M68},
    {"logging.config", 1, M69},
    {"logging.handlers", 1, M70},
    {"logging", 0, M71},
    {"mimetypes", 0, M72},
    {"numbers", 0, M73},
    {"operator", 0, M74},
    {"os.path", 0, M75},
    {"os", 1, M76},
    {"pathlib", 0, M77},
    {"pickle", 0, M78},
    {"pprint", 0, M79},
    {"queue", 1, M80},
    {"quopri", 0, M81},
    {"re", 0, M82},
    {"reprlib", 0, M83},
    {"runpy", 0, M84},
    {"secrets", 0, M85},
    {"select", 1, M86},
    {"selectors", 1, M87},
    {"shlex", 0, M88},
    {"shutil", 1, M89},
    {"socket", 1, M90},
    {"socketserver", 1, M91},
    {"sqlite3.dbapi2", 1, M92},
    {"sqlite3", 1, M93},
    {"ssl", 1, M94},
    {"stat", 0, M95},
    {"statistics", 0, M96},
    {"string", 0, M97},
    {"struct", 0, M98},
    {"subprocess", 1, M99},
    {"sys", 0, M100},
    {"tarfile", 0, M101},
    {"tempfile", 1, M102},
    {"textwrap", 0, M103},
    {"threading", 1, M104},
    {"tomllib", 0, M105},
    {"traceback", 0, M106},
    {"types", 0, M107},
    {"typing", 0, M108},
    {"unicodedata", 0, M109},
    {"urllib.error", 0, M110},
    {"urllib.parse", 0, M111},
    {"urllib.request", 1, M112},
    {"urllib.response", 0, M113},
    {"urllib", 0, M114},
    {"uuid", 0, M115},
    {"warnings", 0, M116},
    {"weakref", 0, M117},
    {"zipfile", 0, M118},
    {"zlib", 0, M119},
    {"zoneinfo", 1, M120},
    {nullptr, 0, nullptr}};

}  // namespace vx
