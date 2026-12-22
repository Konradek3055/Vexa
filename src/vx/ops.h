// VM opcodes. A 32-bit word: 8-bit opcode + 24-bit argument. Jumps are absolute.
#pragma once
#include <cstdint>

namespace vx {

enum Op : uint8_t {
    OP_CONST, OP_NIL, OP_TRUE, OP_FALSE, OP_POP, OP_DUP, OP_DUP2, OP_SWAP,
    OP_GET_LOCAL, OP_SET_LOCAL, OP_GET_GLOBAL, OP_SET_GLOBAL, OP_GET_UPVAL, OP_SET_UPVAL,
    OP_GET_ATTR, OP_SET_ATTR, OP_GET_INDEX, OP_SET_INDEX, OP_DEL_INDEX, OP_SLICE,
    OP_BIN, OP_NEG, OP_POS, OP_NOT, OP_CMP,
    OP_JUMP, OP_JUMP_IF_FALSE, OP_JUMP_IF_FALSE_KEEP, OP_JUMP_IF_TRUE_KEEP,
    OP_CALL, OP_CALL_KW, OP_INVOKE, OP_RETURN, OP_CLOSURE,
    OP_BUILD_LIST, OP_BUILD_TUPLE, OP_BUILD_DICT, OP_UNPACK,
    OP_GET_ITER, OP_FOR_ITER, OP_BUILD_STRING, OP_FORMAT,
    OP_CLASS, OP_INHERIT, OP_METHOD, OP_GET_SUPER,
    OP_TRY_BEGIN, OP_TRY_END, OP_RAISE, OP_IMPORT, OP_IMPORT_STAR, OP_LIST_APPEND, OP_DICT_SET, OP_SET_SLICE,
    OP_BNOT, OP_EXC_MATCH, OP_CALL_EX, OP_BUILD_SET,
    // superinstructions (fewer dispatches): arg = bit fields, see compiler.cpp
    OP_BIN_K, OP_CMP_K, OP_AUG_LOCAL, OP_FOR_LOCAL, OP_LOCAL_ATTR,
    OP_YIELD, OP_YIELD_FROM, OP_PICK, OP_REVERSE,
    OP_UNPACK_EX,       // a, *b, c = …: arg = names before the star | names after << 12
    OP_LIST_PUSH, OP_LIST_EXTEND, OP_TO_TUPLE, OP_TO_SET,       // displays with *x: [*a, 1]
    OP_DICT_PUT, OP_DICT_MERGE,     // {**a, k: v}; merge arg 1 = call keywords (duplicates are an error)
    OP_CONVERT,         // f"{x!r}": 1 repr, 2 str, 3 ascii
    OP_CLASS_END, OP_SET_OWNER, OP_DEL_ATTR,
    OP_CLASS_PREP,      // class, keywords → class, keywords: runs __prepare__ of the metaclass
    OP_CLASS_NAME,      // class → value of a name read in the class body: its namespace, then the globals
    OP_EXC_SAVE, OP_EXC_RESTORE,    // slot that keeps the outer error while an except block runs
    OP_AWAIT,           // object → iterator for `await` (then YIELD_FROM)
    OP_LL_BIN, OP_LK_BIN, OP_LL_CMP, OP_LK_CMP,     // local op local, local op constant: a | b << 8 | op << 20 (local: 8 bits, constant: 12 bits)
    OP_DEL_GLOBAL, OP_UNSET_UP,     // bit 23 of DEL_GLOBAL: a missing name is not an error (end of `except … as e`)
    OP_IMPORT_FROM,     // module → module, attribute or submodule
    OP_BUILD_SLICE,     // lo hi step → slice object
    OP_SET_ANNOT,       // function, function that builds its annotations → function
    OP_UNSET,           // del name: the local variable becomes unassigned
};

// Operators of OP_BIN / OP_CMP
enum BinOp : uint8_t { B_ADD, B_SUB, B_MUL, B_DIV, B_IDIV, B_MOD, B_POW, B_MATMUL, B_AND, B_OR, B_XOR, B_SHL, B_SHR };
enum CmpOp : uint8_t { C_LT, C_GT, C_LE, C_GE, C_EQ, C_NE, C_IN, C_NOT_IN, C_IS, C_IS_NOT };

inline uint32_t enc(Op op, uint32_t arg = 0) { return (uint32_t)op | (arg << 8); }
inline Op opOf(uint32_t w) { return (Op)(w & 0xFF); }
inline uint32_t argOf(uint32_t w) { return w >> 8; }

}  // namespace vx
