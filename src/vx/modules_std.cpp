// Standard modules written in VX, part 2: functools, itertools, operator, enum, dataclasses, abc, contextlib, copy, typing,
// types, heapq, bisect, string, textwrap, io, base64, csv. Pure computation, available in every profile.
// Written for VX from the documented behaviour of the Python modules; each literal stays below 16 KB (MSVC limit).
#include "vx.h"

namespace vx {

extern const char* const STD_FUNCTOOLS = R"VX(
WRAPPER_ASSIGNMENTS = ("__module__", "__name__", "__qualname__", "__doc__")

def update_wrapper(wrapper, wrapped, assigned=WRAPPER_ASSIGNMENTS, updated=()):
    for name in assigned:
        if hasattr(wrapped, name):
            setattr(wrapper, name, getattr(wrapped, name))
    wrapper.__wrapped__ = wrapped
    return wrapper

def wraps(wrapped, assigned=WRAPPER_ASSIGNMENTS, updated=()):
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

def singledispatch(func):
    registry = {object: func}
    def dispatch(cls):
        if cls in registry:
            return registry[cls]
        if hasattr(cls, "__mro__"):
            for c in cls.__mro__:
                if c in registry:
                    return registry[c]
        if cls is bool and int in registry:
            return registry[int]
        return func
    def register(cls, impl=None):
        if impl is None:
            return lambda f: register(cls, f)
        registry[cls] = impl
        return impl
    def wrapper(*args, **kw):
        if not args:
            raise TypeError(func.__name__ + " requires at least 1 positional argument")
        return dispatch(type(args[0]))(*args, **kw)
    wrapper.register = register
    wrapper.dispatch = dispatch
    wrapper.registry = registry
    return update_wrapper(wrapper, func)
)VX";

extern const char* const STD_ITERTOOLS = R"VX(
_END = object()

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
)VX";

extern const char* const STD_OPERATOR = R"VX(
def lt(a, b): return a < b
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
def index(a): return a.__index__() if hasattr(a, "__index__") else a
def iadd(a, b):
    a += b
    return a
def isub(a, b):
    a -= b
    return a
def imul(a, b):
    a *= b
    return a
def call(f, *args, **kw): return f(*args, **kw)

def itemgetter(item, *items):
    if not items:
        return lambda obj: obj[item]
    keys = (item,) + items
    return lambda obj: tuple([obj[k] for k in keys])

def _resolve(obj, path):
    for name in path:
        obj = getattr(obj, name)
    return obj

def attrgetter(attr, *attrs):
    paths = [a.split(".") for a in (attr,) + attrs]
    if not attrs:
        return lambda obj: _resolve(obj, paths[0])
    return lambda obj: tuple([_resolve(obj, p) for p in paths])

def methodcaller(name, *args, **kw):
    return lambda obj: getattr(obj, name)(*args, **kw)
)VX";

extern const char* const STD_ABC = R"VX(
class ABCMeta(type):
    def __init__(cls, name, bases, ns, **kw):
        missing = [k for k, v in ns.items() if getattr(v, "__isabstractmethod__", False)]
        for b in bases:
            for k in getattr(b, "__abstractmethods__", ()):
                if k not in missing and getattr(getattr(cls, k, None), "__isabstractmethod__", False):
                    missing.append(k)
        for k, v in ns.items():
            if isinstance(v, property) and getattr(v.fget, "__isabstractmethod__", False) and k not in missing:
                missing.append(k)
        for b in bases:
            for k in getattr(b, "__abstractmethods__", ()):
                if k not in missing and k not in ns and isinstance(getattr(b, k, None), property):
                    missing.append(k)
        cls.__abstractmethods__ = frozenset(missing)
        cls._abc_registry = []
    def __call__(cls, *args, **kw):
        if cls.__abstractmethods__:
            names = sorted(cls.__abstractmethods__)
            raise TypeError(f"Can't instantiate abstract class {cls.__name__} without an implementation for abstract method" + ("s " if len(names) > 1 else " ") + ", ".join([f"'{n}'" for n in names]))
        return super().__call__(*args, **kw)
    def register(cls, sub):
        cls._abc_registry.append(sub)
        return sub
    def __instancecheck__(cls, obj):
        return any(type(obj) is c or isinstance(obj, c) for c in cls._abc_registry)

class ABC(metaclass=ABCMeta): pass

def abstractmethod(f):
    f.__isabstractmethod__ = True
    return f
)VX";

extern const char* const STD_CONTEXTLIB = R"VX(
from functools import wraps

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
    def __exit__(self, kind, value, tb): return kind is not None and issubclass(kind, self._exceptions)

class nullcontext:
    def __init__(self, enter_result=None): self.enter_result = enter_result
    def __enter__(self): return self.enter_result
    def __exit__(self, *exc): return None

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
)VX";

extern const char* const STD_ENUM = R"VX(
class auto:
    def __init__(self): self.value = None
    def _get(self): return self.value
    def __or__(self, o): return _Later(self, o, lambda a, b: a | b)         # RW = R | W before R and W have values
    def __and__(self, o): return _Later(self, o, lambda a, b: a & b)
    def __xor__(self, o): return _Later(self, o, lambda a, b: a ^ b)
    __ror__, __rand__, __rxor__ = __or__, __and__, __xor__
class _Later(auto):
    def __init__(self, a, b, f): self._a, self._b, self._f = a, b, f
    def _get(self): return self._f(*[x._get() if isinstance(x, auto) else x for x in (self._a, self._b)])

class _OrderOps:
    def __eq__(self, o): return self._value_ == (o._value_ if isinstance(o, Enum) else o)
    def __ne__(self, o): return not self == o
    def __lt__(self, o): return self._value_ < (o._value_ if isinstance(o, Enum) else o)
    def __le__(self, o): return self._value_ <= (o._value_ if isinstance(o, Enum) else o)
    def __gt__(self, o): return self._value_ > (o._value_ if isinstance(o, Enum) else o)
    def __ge__(self, o): return self._value_ >= (o._value_ if isinstance(o, Enum) else o)
    def __hash__(self): return hash(self._value_)
    def __bool__(self): return bool(self._value_)
    def __add__(self, o): return self._value_ + (o._value_ if isinstance(o, Enum) else o)
    def __radd__(self, o): return o + self._value_
    def __format__(self, spec): return format(str(self), spec) if type(self).__str__ is not Enum.__str__ else format(self._value_, spec)

class _IntOps:
    def __int__(self): return self._value_
    def __index__(self): return self._value_
    def __float__(self): return float(self._value_)
    def __sub__(self, o): return self._value_ - (o._value_ if isinstance(o, Enum) else o)
    def __rsub__(self, o): return o - self._value_
    def __mul__(self, o): return self._value_ * (o._value_ if isinstance(o, Enum) else o)
    def __rmul__(self, o): return o * self._value_
    def __truediv__(self, o): return self._value_ / (o._value_ if isinstance(o, Enum) else o)
    def __rtruediv__(self, o): return o / self._value_
    def __floordiv__(self, o): return self._value_ // (o._value_ if isinstance(o, Enum) else o)
    def __rfloordiv__(self, o): return o // self._value_
    def __mod__(self, o): return self._value_ % (o._value_ if isinstance(o, Enum) else o)
    def __rmod__(self, o): return o % self._value_
    def __pow__(self, o): return self._value_ ** (o._value_ if isinstance(o, Enum) else o)
    def __neg__(self): return -self._value_
    def __abs__(self): return abs(self._value_)

class _StrOps:
    def __len__(self): return len(self._value_)
    def __iter__(self): return iter(self._value_)
    def __getitem__(self, i): return self._value_[i]
    def __contains__(self, x): return x in self._value_
    def __getattr__(self, name):
        if name.startswith("_"):
            raise AttributeError(name)
        return getattr(self._value_, name)

def _is_member(name, value):
    if name.startswith("__") and name.endswith("__") or name.startswith("_") and name.endswith("_"):
        return False
    if type(value).__name__ in ("function", "staticmethod", "classmethod", "property", "type"):
        return False
    return not hasattr(type(value), "__get__")

class EnumMeta(type):
    __native_bases__ = True                 # class Color(str, Enum), class N(int, Enum)
    def __init__(cls, name, bases, ns, **kw):
        native = ns.get("__native_base__")
        if native is None:
            native = getattr(cls, "_member_type_", None)
        cls._member_type_ = native
        mixins = [] if native is None else [_OrderOps] + ([_StrOps] if native is str else [_IntOps] if native in (int, float) else [])
        for m in mixins:
            for k, v in m.__dict__.items():
                if k != "__doc__" and k not in ns:
                    setattr(cls, k, v)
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
            if native is not None and native is not str and isinstance(v, tuple) is False:
                v = native(v)
            m = None
            if init is None:
                for other in cls._value_list_:
                    if other._value_ == v:
                        m = other
            if m is None:
                m = object.__new__(cls)
                object.__setattr__(m, "_name_", k)
                object.__setattr__(m, "_value_", v)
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
        m = object.__new__(cls)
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
)VX";

extern const char* const STD_DATACLASSES = R"VX(
class _Missing:
    def __repr__(self): return "<dataclasses._MISSING_TYPE object>"
MISSING = _Missing()
class KW_ONLY: pass
class InitVar:
    def __class_getitem__(cls, item): return cls
class FrozenInstanceError(AttributeError): pass

class Field:
    def __init__(self, default, default_factory, init, repr, hash, compare, metadata, kw_only):
        self.name = None
        self.type = None
        self.default, self.default_factory = default, default_factory
        self.init, self.repr, self.hash, self.compare = init, repr, hash, compare
        self.metadata, self.kw_only = metadata, kw_only
        self._initvar = False
    def __repr__(self):
        return f"Field(name={self.name!r},type={self.type!r},default={self.default!r})"

def field(*, default=MISSING, default_factory=MISSING, init=True, repr=True, hash=None, compare=True, metadata=None, kw_only=MISSING):
    if default is not MISSING and default_factory is not MISSING:
        raise ValueError("cannot specify both default and default_factory")
    return Field(default, default_factory, init, repr, hash, compare, metadata or {}, kw_only)

def _collect(cls, kw_only):
    out = {}
    for base in reversed(cls.__mro__[1:]):
        for f in base.__dict__.get("__dataclass_fields__", {}).values():
            out[f.name] = f
    ns = cls.__dict__
    kw = kw_only
    for name, text in ns.get("__annotations__", {}).items():
        text = text.strip("'")
        kind = text.split("[")[0].split(".")[-1]
        if kind == "ClassVar":
            continue
        if kind == "KW_ONLY":
            kw = True
            continue
        default = ns.get(name, MISSING)
        if isinstance(default, Field):
            f = default
            if f.default is MISSING:
                delattr(cls, name)
            else:
                setattr(cls, name, f.default)
        else:
            if isinstance(default, (list, dict, set)):
                raise ValueError(f"mutable default {type(default)} for field {name} is not allowed: use default_factory")
            f = field(default=default)
        f.name = name
        f.type = text
        f._initvar = kind == "InitVar"
        if f.kw_only is MISSING:
            f.kw_only = kw
        out[name] = f
    return out

def _make_init(cls, fs, frozen, post):
    init = [f for f in fs if f.init]
    positional = [f for f in init if not f.kw_only]
    names = [f.name for f in init]
    optional = first_optional = None
    for f in positional:
        if f.default is not MISSING or f.default_factory is not MISSING:
            first_optional = first_optional or f.name
            optional = f.name
        elif optional is not None:
            raise TypeError(f"non-default argument '{f.name}' follows default argument '{optional}'")
    npos = len(positional)
    simple = not frozen and not post and len(fs) == npos
    pos_names = [f.name for f in positional]
    put = object.__setattr__ if frozen else setattr
    def __init__(self, *args, **kw):
        n = len(args)
        if n > npos:
            least = npos + 1 if first_optional is None else pos_names.index(first_optional) + 1
            span = str(npos + 1) if least == npos + 1 else f"from {least} to {npos + 1}"
            raise TypeError(f"{cls.__name__}.__init__() takes {span} positional arguments but {n + 1} were given")
        if simple and n == npos and not kw:
            for i in range(n):
                setattr(self, pos_names[i], args[i])
            return
        initvars = []
        i = 0
        for f in fs:
            name = f.name
            if f.init and not f.kw_only and i < n:
                v = args[i]
                i += 1
                if name in kw:
                    raise TypeError(f"{cls.__name__}.__init__() got multiple values for argument '{name}'")
            elif f.init and name in kw:
                v = kw.pop(name)
            elif f.default is not MISSING:
                v = f.default
            elif f.default_factory is not MISSING:
                v = f.default_factory()
            elif f.init:
                missing = [x.name for j, x in enumerate(init) if x.default is MISSING and x.default_factory is MISSING and x.name not in kw and not hasattr(self, x.name) and (x.kw_only or positional.index(x) >= n)]
                missing = [m for m in missing if m not in self.__dict__]
                raise TypeError(f"{cls.__name__}.__init__() missing {len(missing)} required positional argument{'s' if len(missing) > 1 else ''}: " + _and([repr(m) for m in missing]))
            else:
                continue
            if f._initvar:
                initvars.append(v)
            else:
                put(self, name, v)
        if kw:
            raise TypeError(f"{cls.__name__}.__init__() got an unexpected keyword argument '{list(kw)[0]}'")
        if post:
            self.__post_init__(*initvars)
    return __init__

def _and(items):
    if len(items) < 3:
        return " and ".join(items)
    return ", ".join(items[:-1]) + ", and " + items[-1]

def dataclass(cls=None, /, *, init=True, repr=True, eq=True, order=False, unsafe_hash=False, frozen=False, match_args=True, kw_only=False, slots=False, weakref_slot=False):
    if cls is None:
        return lambda c: _process(c, init, repr, eq, order, unsafe_hash, frozen, match_args, kw_only)
    return _process(cls, init, repr, eq, order, unsafe_hash, frozen, match_args, kw_only)

def _process(cls, init, want_repr, eq, order, unsafe_hash, frozen, match_args, kw_only):
    fields_ = _collect(cls, kw_only)
    ns = cls.__dict__
    fs = list(fields_.values())
    real = [f for f in fs if not f._initvar]
    cls.__dataclass_fields__ = {f.name: f for f in real}
    cls.__dataclass_frozen__ = frozen
    if init and "__init__" not in ns:
        cls.__init__ = _make_init(cls, fs, frozen, hasattr(cls, "__post_init__"))
    shown = [f.name for f in real if f.repr]
    if want_repr and "__repr__" not in ns:
        def __repr__(self):
            return type(self).__name__ + "(" + ", ".join([f"{n}={getattr(self, n)!r}" for n in shown]) + ")"
        cls.__repr__ = __repr__
    compared = [f.name for f in real if f.compare]
    def key(obj):
        return tuple([getattr(obj, n) for n in compared])
    if eq and "__eq__" not in ns:
        def __eq__(self, other):
            return key(self) == key(other) if type(self) is type(other) else NotImplemented
        cls.__eq__ = __eq__
    if order:
        if not eq:
            raise ValueError("eq must be true if order is true")
        def compare(op):
            return lambda self, other: op(key(self), key(other)) if type(self) is type(other) else NotImplemented
        for name, op in (("__lt__", lambda a, b: a < b), ("__le__", lambda a, b: a <= b), ("__gt__", lambda a, b: a > b), ("__ge__", lambda a, b: a >= b)):
            if name in ns:
                raise TypeError(f"Cannot overwrite attribute {name} in class {cls.__name__}. Consider using functools.total_ordering")
            setattr(cls, name, compare(op))
    if "__hash__" not in ns and (unsafe_hash or (eq and frozen)):
        hashed = [f.name for f in real if (f.compare if f.hash is None else f.hash)]
        cls.__hash__ = lambda self: hash(tuple([getattr(self, n) for n in hashed]))
    if frozen:
        def __setattr__(self, name, value):
            raise FrozenInstanceError(f"cannot assign to field '{name}'")
        def __delattr__(self, name):
            raise FrozenInstanceError(f"cannot delete field '{name}'")
        cls.__setattr__ = __setattr__
        cls.__delattr__ = __delattr__
    if match_args and "__match_args__" not in ns:
        cls.__match_args__ = tuple([f.name for f in real if f.init and not f.kw_only])
    return cls

def is_dataclass(obj): return hasattr(obj, "__dataclass_fields__")
def fields(obj):
    if not is_dataclass(obj):
        raise TypeError("must be called with a dataclass type or instance")
    return tuple(obj.__dataclass_fields__.values())

def _convert(v, make):
    if is_dataclass(v) and not isinstance(v, type):
        return make(v)
    if isinstance(v, list):
        return [_convert(x, make) for x in v]
    if isinstance(v, tuple):
        return tuple([_convert(x, make) for x in v])
    if isinstance(v, dict):
        return {_convert(k, make): _convert(x, make) for k, x in v.items()}
    return v

def asdict(obj, *, dict_factory=dict):
    if isinstance(obj, type) or not is_dataclass(obj):
        raise TypeError("asdict() should be called on dataclass instances")
    return dict_factory([(f.name, _convert(getattr(obj, f.name), lambda v: asdict(v, dict_factory=dict_factory))) for f in fields(obj)])

def astuple(obj, *, tuple_factory=tuple):
    if isinstance(obj, type) or not is_dataclass(obj):
        raise TypeError("astuple() should be called on dataclass instances")
    return tuple_factory([_convert(getattr(obj, f.name), lambda v: astuple(v, tuple_factory=tuple_factory)) for f in fields(obj)])

def replace(obj, /, **changes):
    for f in fields(obj):
        if not f.init:
            if f.name in changes:
                raise ValueError(f"field {f.name} is declared with init=False, it cannot be specified with replace()")
        elif f.name not in changes:
            changes[f.name] = getattr(obj, f.name)
    return type(obj)(**changes)

def make_dataclass(name, fields_, *, bases=(), namespace=None, **kw):
    ns = dict(namespace or {})
    ann = {}
    for f in fields_:
        f = (f, "Any") if isinstance(f, str) else f
        ann[f[0]] = f[1] if isinstance(f[1], str) else f[1].__name__
        if len(f) > 2:
            ns[f[0]] = f[2]
    ns["__annotations__"] = ann
    return dataclass(type(name, bases, ns), **kw)
)VX";

extern const char* const STD_COPY = R"VX(
class Error(Exception): pass

def copy(x):
    if isinstance(x, (list, dict, set)):
        return x.copy()
    if isinstance(x, (int, float, str, bytes, tuple, frozenset, range, type)) or x is None or callable(x) and not hasattr(type(x), "__mro__"):
        return x
    cls = type(x)
    if hasattr(cls, "__copy__"):
        return x.__copy__()
    if not hasattr(cls, "__mro__"):
        raise Error(f"cannot copy '{cls.__name__}' object")
    new = object.__new__(cls)
    for k, v in x.__dict__.items():
        object.__setattr__(new, k, v)
    return new

def deepcopy(x, memo=None):
    if x is None or isinstance(x, (int, float, str, bytes, range, type)):
        return x
    memo = {} if memo is None else memo
    key = id(x)
    if key in memo:
        return memo[key][1]
    if isinstance(x, list):
        new = []
        memo[key] = (x, new)            # x is kept alive: its id stays unique
        for v in x:
            new.append(deepcopy(v, memo))
        return new
    if isinstance(x, dict):
        new = {}
        memo[key] = (x, new)
        for k, v in x.items():
            new[deepcopy(k, memo)] = deepcopy(v, memo)
        return new
    if isinstance(x, (tuple, set, frozenset)):
        new = type(x)([deepcopy(v, memo) for v in x])
        memo[key] = (x, new)
        return new
    cls = type(x)
    if hasattr(cls, "__deepcopy__"):
        new = x.__deepcopy__(memo)
        memo[key] = (x, new)
        return new
    if not hasattr(cls, "__mro__"):
        if callable(x):
            return x
        raise Error(f"cannot copy '{cls.__name__}' object")
    if hasattr(cls, "_member_map_"):
        return x                        # enum members are unique
    new = object.__new__(cls)
    memo[key] = (x, new)
    for k, v in x.__dict__.items():
        object.__setattr__(new, k, deepcopy(v, memo))
    return new

def replace(obj, /, **changes):
    return obj.__replace__(**changes)
)VX";

extern const char* const STD_TYPING = R"VX(
# Names used in annotations. VX does not check types at run time, like Python.
class _Form:
    def __init__(self, name): self._name = name
    def __getitem__(self, item): return self
    def __call__(self, *args, **kw): raise TypeError(f"Cannot instantiate typing.{self._name}")
    def __or__(self, other): return Union
    def __ror__(self, other): return Union
    def __repr__(self): return "typing." + self._name

Any = _Form("Any")
Union = _Form("Union")
Optional = _Form("Optional")
Callable = _Form("Callable")
Literal = _Form("Literal")
Final = _Form("Final")
ClassVar = _Form("ClassVar")
Annotated = _Form("Annotated")
Type = _Form("Type")
List = _Form("List")
Dict = _Form("Dict")
Set = _Form("Set")
FrozenSet = _Form("FrozenSet")
Tuple = _Form("Tuple")
Deque = _Form("Deque")
DefaultDict = _Form("DefaultDict")
Counter = _Form("Counter")
Iterable = _Form("Iterable")
Iterator = _Form("Iterator")
Generator = _Form("Generator")
Sequence = _Form("Sequence")
MutableSequence = _Form("MutableSequence")
Mapping = _Form("Mapping")
MutableMapping = _Form("MutableMapping")
Collection = _Form("Collection")
Container = _Form("Container")
Hashable = _Form("Hashable")
Sized = _Form("Sized")
Awaitable = _Form("Awaitable")
Coroutine = _Form("Coroutine")
AsyncIterator = _Form("AsyncIterator")
AsyncIterable = _Form("AsyncIterable")
NoReturn = _Form("NoReturn")
Never = _Form("Never")
Self = _Form("Self")
TypeAlias = _Form("TypeAlias")
TypeGuard = _Form("TypeGuard")
Concatenate = _Form("Concatenate")
Required = _Form("Required")
NotRequired = _Form("NotRequired")
LiteralString = _Form("LiteralString")
SupportsInt = _Form("SupportsInt")
SupportsFloat = _Form("SupportsFloat")
AnyStr = _Form("AnyStr")
Text = str
TYPE_CHECKING = False

class Generic:
    def __class_getitem__(cls, item): return cls
class Protocol:
    def __class_getitem__(cls, item): return cls

class TypeVar:
    def __init__(self, name, *constraints, bound=None, covariant=False, contravariant=False, default=None):
        self.__name__ = name
        self.__constraints__ = constraints
        self.__bound__ = bound
    def __or__(self, other): return Union
    def __ror__(self, other): return Union
    def __repr__(self): return "~" + self.__name__
class ParamSpec:
    def __init__(self, name, **kw):
        self.__name__ = name
        self.args = self.kwargs = Any

def NewType(name, tp):
    def make(x): return x
    make.__name__ = name
    make.__supertype__ = tp
    return make

def cast(tp, value): return value
def overload(f): return f
def final(f): return f
def override(f): return f
def no_type_check(f): return f
def runtime_checkable(cls): return cls
def assert_never(value): raise AssertionError(f"Expected code to be unreachable, but got: {value!r}")
def assert_type(value, tp): return value
def reveal_type(value): return value
def get_type_hints(obj): return dict(getattr(obj, "__annotations__", {}))
def NamedTuple(typename, fields=()):
    from collections import namedtuple
    return namedtuple(typename, [f[0] for f in fields])
)VX";

extern const char* const STD_TYPES = R"VX(
class SimpleNamespace:
    def __init__(self, mapping=None, /, **kw):
        for k, v in {**(mapping or {}), **kw}.items():
            setattr(self, k, v)
    def __eq__(self, o): return isinstance(o, SimpleNamespace) and self.__dict__ == o.__dict__
    __hash__ = None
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
MappingProxyType = lambda mapping: mapping
def new_class(name, bases=(), kwds=None, exec_body=None):
    ns = {}
    if exec_body is not None:
        exec_body(ns)
    return type(name, bases, ns)
)VX";

extern const char* const STD_HEAPQ = R"VX(
def _up(heap, pos, stop=0):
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
)VX";

extern const char* const STD_BISECT = R"VX(
def bisect_right(a, x, lo=0, hi=None, *, key=None):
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
)VX";

extern const char* const STD_STRING = R"VX(
whitespace = " \t\n\r\x0b\x0c"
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
    def __init__(self, template): self.template = template
    def _run(self, values, safe):
        s = self.template
        out = []
        i = 0
        while i < len(s):
            j = s.find("$", i)
            if j < 0:
                out.append(s[i:])
                break
            out.append(s[i:j])
            if s[j + 1:j + 2] == "$":
                out.append("$")
                i = j + 2
                continue
            brace = s[j + 1:j + 2] == "{"
            k = st = j + (2 if brace else 1)
            while k < len(s) and s[k].isascii() and (s[k].isalnum() or s[k] == "_"):
                k += 1
            name = s[st:k]
            if not name.isidentifier() or brace and s[k:k + 1] != "}":
                if not safe:
                    raise ValueError(f"Invalid placeholder in string: line {s.count(chr(10), 0, j) + 1}, col {j - s.rfind(chr(10), 0, j)}")
                out.append("$")
                i = j + 1
                continue
            end = k + 1 if brace else k
            if name in values:
                out.append(str(values[name]))
            elif safe:
                out.append(s[j:end])
            else:
                raise KeyError(name)
            i = end
        return "".join(out)
    def substitute(self, mapping=None, /, **kw): return self._run({**(mapping or {}), **kw}, False)
    def safe_substitute(self, mapping=None, /, **kw): return self._run({**(mapping or {}), **kw}, True)
)VX";

extern const char* const STD_TEXTWRAP = R"VX(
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

def wrap(text, width=70, *, initial_indent="", subsequent_indent="", break_long_words=True, max_lines=None, placeholder=" [...]"):
    if width <= 0:
        raise ValueError(f"invalid width {width!r} (must be > 0)")
    words = text.expandtabs().split()
    lines = []
    cur = ""
    i = 0
    while i < len(words) or cur:
        ind = subsequent_indent if lines else initial_indent
        room = width - len(ind)
        while i < len(words) and len(cur) + (1 if cur else 0) + len(words[i]) <= room:
            cur += (" " if cur else "") + words[i]
            i += 1
        if i < len(words) and len(words[i]) > room and break_long_words:
            left = max(1, room - len(cur) - (1 if cur else 0)) if not cur else room - len(cur) - 1
            if left > 0:
                cur += (" " if cur else "") + words[i][:left]
                words[i] = words[i][left:]
        elif i < len(words) and not cur:
            cur = words[i]
            i += 1
        if max_lines is not None and len(lines) + 1 == max_lines and i < len(words):
            parts = cur.split(" ")
            while parts and len(" ".join(parts) + placeholder) > room:
                parts.pop()
            lines.append(ind + (" ".join(parts) + placeholder if parts else placeholder.lstrip()))
            return lines
        lines.append(ind + cur)
        cur = ""
    return lines

def fill(text, width=70, **kw): return "\n".join(wrap(text, width, **kw))
def shorten(text, width, **kw):
    return fill(" ".join(text.split()), width, max_lines=1, **kw)
)VX";

extern const char* const STD_IO = R"VX(
SEEK_SET, SEEK_CUR, SEEK_END = 0, 1, 2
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
        d = self._all()[self._pos:]
        k = d.find("\n" if self._empty == "" else b"\n")
        r = d if k < 0 else d[:k + 1]
        if size is not None and size >= 0:
            r = r[:size]
        self._pos += len(r)
        return r
    def readlines(self, hint=-1): return list(self)
    def __iter__(self):
        while True:
            l = self.readline()
            if not l:
                return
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

class BytesIO(_Memory):
    def __init__(self, initial_bytes=b""): super().__init__(initial_bytes, b"")
    def write(self, s):
        if not isinstance(s, bytes):
            raise TypeError(f"a bytes-like object is required, not '{type(s).__name__}'")
        return super().write(s)
)VX";

extern const char* const STD_BASE64 = R"VX(
_STD = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
_URL = _STD[:62] + "-_"
def _enc(data, table):
    out = []
    for i in range(0, len(data), 3):
        c = data[i:i + 3]
        n = int.from_bytes(c + bytes(3 - len(c)), "big")
        q = table[n >> 18] + table[n >> 12 & 63] + table[n >> 6 & 63] + table[n & 63]
        out.append(q if len(c) == 3 else q[:len(c) + 1] + "=" * (3 - len(c)))
    return "".join(out).encode()
def _dec(s, table):
    if isinstance(s, bytes):
        s = s.decode("ascii")
    index = {c: i for i, c in enumerate(table)}
    n = bits = chars = 0
    out = []
    for c in s:
        if c == "=":
            break
        if c not in index:
            continue
        chars += 1
        n = n << 6 | index[c]
        bits += 6
        if bits >= 8:
            bits -= 8
            out.append(n >> bits)
            n &= (1 << bits) - 1
    if chars % 4 == 1 or chars % 4 and s.count("=") < 4 - chars % 4:
        raise ValueError("Incorrect padding")
    return bytes(out)
def b64encode(data): return _enc(data, _STD)
def b64decode(s): return _dec(s, _STD)
standard_b64encode, standard_b64decode = b64encode, b64decode
def urlsafe_b64encode(data): return _enc(data, _URL)
def urlsafe_b64decode(s): return _dec(s, _URL)
def b16encode(data): return data.hex().upper().encode()
def b16decode(s): return bytes.fromhex(s.decode() if isinstance(s, bytes) else s)
)VX";

extern const char* const STD_CSV = R"VX(
QUOTE_MINIMAL, QUOTE_ALL, QUOTE_NONNUMERIC, QUOTE_NONE = 0, 1, 2, 3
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
)VX";

}  // namespace vx
