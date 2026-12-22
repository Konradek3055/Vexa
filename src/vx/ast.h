// Syntax tree of VX (compiled to bytecode; visual scripts build the same tree).
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace vx {

enum class EK {
    Num, Str, FStr, Name, Nil, True, False, List, Tuple, Dict, Unary, Bin, And, Or, Compare, Call, Index, Slice,
    Attr, Cond, Lambda, ListComp, DictComp, Set, Yield, YieldFrom, Await, Bytes, Bind,
    Star, GenExp, SetComp       // *x in a display, target or call; (x for …); {x for …}
};

struct Expr;
using EP = std::unique_ptr<Expr>;

struct Param { std::string name; EP def, ann; int star = 0; bool posOnly = false; };   // star: 1 = *args, 2 = **kwargs, 3 = bare * (keyword-only follow)
struct Stmt;
using SP = std::unique_ptr<Stmt>;
using Block = std::vector<SP>;

/** T of def f[T: bound = default](…); star: 1 = *Ts, 2 = **P. */
struct TypeParam { std::string name; int star; EP bound, def; };

/** One `for target in source [if cond]…` of a comprehension. */
struct CompFor { EP target, src; std::vector<EP> ifs; bool async = false; };

struct Expr {
    EK k;
    int line;
    int depth = 0;                  // height of the tree, kept for chains (a + b + c, a.b.c): the compiler and the destructor recurse
    double num = 0;
    bool isFloat = false;
    std::string s;                  // string, name, operator, attribute name
    std::vector<EP> items;          // elements, arguments, dict values (keys in items2)
    std::vector<EP> items2;
    std::vector<std::string> ops;   // chained comparisons; names of keyword arguments
    std::vector<std::string> fmts;  // f-string: format of each part
    std::vector<std::string> texts; // f-string: text before each part
    EP a, b, c;                     // operands / object / index / condition
    std::vector<Param> params;      // lambda
    std::vector<CompFor> fors;      // comprehension: element in a (key in b for a dict)
    std::vector<EP> specs;          // f-string: format computed at run time (f"{x:{width}}"), or null
    std::string convs;              // f-string: conversion of each part ('r', 's', 'a' or 0)
    EP starArgs, starKw;            // call f(*items, **d); slice: step in starArgs (a == null: a slice inside x[1:2, 3])
    Expr(EK kind, int l) : k(kind), line(l) {}
};

enum class SK { Expr, Assign, Aug, If, While, For, Def, Class, Return, Break, Continue, Pass, Global, Import, Del, Try, Raise, Assert };

struct Stmt {
    SK k;
    int line;
    EP e, v;                                 // expression / target / value
    std::vector<EP> targets;                 // chained assignment a = b = 1
    std::string op, name, alias;
    std::vector<std::string> names;
    std::vector<std::pair<EP, Block>> conds; // if/elif; try: except clauses (type or null, block), names in `names`
    Block body, orelse, fin;                 // fin: the finally block
    std::vector<EP> decos;                   // decorators @…
    EP ann;                                  // annotation: `name: type`, def … -> type
    std::vector<Param> params;
    bool async = false;                      // async def, async for
    std::vector<TypeParam> tparams;          // def f[T](…), class X[T]
    Stmt(SK kind, int l) : k(kind), line(l) {}
};

/** Parses VX source. */
Block parseVx(const std::string& src);

}  // namespace vx
