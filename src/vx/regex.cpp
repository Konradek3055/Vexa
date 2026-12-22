/**
 * Regular expressions for the module `re`: the syntax and the results of Python's.
 *
 * pattern → tree (Parser) → small program (Emitter) → backtracking machine with an explicit stack (Matcher), so long texts cannot
 * overflow the C++ stack. Every step is paid from the VM's budget: a catastrophic pattern ends at the instruction limit.
 * ASCII text and bytes are matched in place, other text as code points, so positions are the indices of the string.
 */
#include <array>
#include <bitset>
#include <cstring>
#include <map>
#include <memory>

#include "unicode.h"
#include "vx.h"

namespace vx {

namespace {

constexpr int IGNORECASE = 2, LOCALE = 4, MULTILINE = 8, DOTALL = 16, UNICODE = 32, VERBOSE = 64, ASCII = 256;
constexpr uint32_t INF = UINT32_MAX;

struct Range { uint32_t lo, hi; };
/** A set of characters: [a-z\d], \w, `.` … */
struct CharClass {
    std::vector<Range> ranges;
    uint8_t kinds = 0;                      // 1 \d  2 \D  4 \w  8 \W  16 \s  32 \S
    bool negate = false, icase = false, ascii = false;
    std::bitset<256> low;                   // the answer for the first 256 characters
    bool has(uint32_t c) const { return c < 256 ? low[c] : slow(c); }
    bool one(uint32_t c) const {
        for (auto& r : ranges) if (c >= r.lo && c <= r.hi) return true;
        if (!kinds) return false;
        const bool in = !ascii || c < 128;
        const bool d = in && (c < 128 ? c >= '0' && c <= '9' : uni::isDecimal(c)), s = in && uni::isSpace(c) , w = in && (c == '_' || (c < 128 ? isalnum((int)c) != 0 : uni::isAlpha(c) || uni::isDecimal(c) || uni::isNumber(c)));
        const bool space = s || (in && c >= 0x1C && c <= 0x1F && !ascii);
        return ((kinds & 1) && d) || ((kinds & 2) && !d) || ((kinds & 4) && w) || ((kinds & 8) && !w) || ((kinds & 16) && space) || ((kinds & 32) && !space);
    }
    bool slow(uint32_t c) const { return (one(c) || (icase && (one(uni::toLower(c)) || one(uni::toUpper(c))))) != negate; }
    void finish() { for (uint32_t c = 0; c < 256; c++) low[c] = slow(c); }
};

enum class NK : uint8_t { Empty, Char, Class, Seq, Alt, Group, Repeat, Bol, Eol, Bos, Eos, WordB, NotWordB, Backref, Look, Atomic, Cond };
struct Node {
    NK k = NK::Empty;
    uint32_t a = 0, b = 0;          // Char: code · Class: index · Group / Backref / Cond: number · Repeat: min, max · Look: 1 behind, 2 negative
    uint8_t mode = 0;               // Repeat: 0 greedy, 1 lazy, 2 possessive · Bol, Eol: multiline · Char, Backref: ignore case · WordB: ASCII
    std::vector<Node> kids;
};

enum Op : uint8_t { CHAR, CHARI, CLASS, SPLIT, JMP, SAVE, MATCH, BOL, MBOL, EOL, MEOL, BOS, EOS, WORDB, NWORDB, SETPOS, PROGRESS, BACKREF, LOOK, SUBEND, ATOMIC, COND, REP, CZERO, CLOOP };
struct Inst { Op op; uint8_t mode = 0; uint32_t a = 0, b = 0, c = 0, d = 0; };

struct Program {
    std::vector<Inst> code;
    std::vector<CharClass> classes;
    int groups = 0, registers = 0, flags = 0;
    std::map<std::string, int> names;
    // what a match can start with: used to skip quickly while searching
    std::bitset<256> first;
    bool firstKnown = false, anchored = false;
    int firstChar = -1;
};

struct Parser {
    VM& vm;
    const std::vector<uint32_t>& p;
    Program& prog;
    bool bytes;
    size_t i = 0;
    int depth = 0, flags = 0;
    size_t nodes = 0;
    std::vector<bool> open;                 // groups that are not finished yet
    std::vector<int> widthsOf;              // group → fixed width, -1 when it varies (lookbehind with a backreference)

    [[noreturn]] void bad(const std::string& m, size_t at) {
        Value args[2] = {vm.text(m), at == SIZE_MAX ? Value::nil() : Value::num((double)at)};
        vm.throwValue(vm.callValue(vm.getAttr(vm.importModule(vm.str("re")), vm.str("_error")), 2, args));
    }
    bool more() const { return i < p.size(); }
    bool at(uint32_t c) const { return i < p.size() && p[i] == c; }
    bool take(uint32_t c) { if (!at(c)) return false; i++; return true; }
    static bool dec(uint32_t c) { return c >= '0' && c <= '9'; }
    static int hex(uint32_t c) { return dec(c) ? (int)(c - '0') : c >= 'a' && c <= 'f' ? (int)(c - 'a' + 10) : c >= 'A' && c <= 'F' ? (int)(c - 'A' + 10) : -1; }
    std::string text(size_t from, size_t to) const { std::string s; for (size_t k = from; k < std::min(to, p.size()); k++) uni::encode(s, p[k]); return s; }

    Node leaf(NK k, uint32_t a = 0, uint8_t mode = 0) { if (++nodes > 200000) bad("pattern too large", i); Node n; n.k = k; n.a = a; n.mode = mode; return n; }
    Node charNode(uint32_t c) {
        const bool ic = flags & IGNORECASE;
        const uint32_t l = ic ? (bytes && c > 127 ? c : uni::toLower(c)) : c;
        return leaf(NK::Char, l, ic && (uni::toUpper(l) != l || uni::toLower(l) != l));
    }
    Node classNode(CharClass cc) {
        cc.icase = flags & IGNORECASE;
        cc.ascii = bytes || (flags & ASCII);
        cc.finish();
        prog.classes.push_back(std::move(cc));
        return leaf(NK::Class, (uint32_t)prog.classes.size() - 1);
    }
    static uint8_t kindOf(uint32_t e) { switch (e) { case 'd': return 1; case 'D': return 2; case 'w': return 4; case 'W': return 8; case 's': return 16; case 'S': return 32; default: return 0; } }

    /** After the backslash at `from`; the letter is p[i]. */
    uint32_t escape(size_t from, bool inClass) {
        const uint32_t e = p[i++];
        switch (e) {
            case 'n': return '\n'; case 't': return '\t'; case 'r': return '\r'; case 'f': return '\f'; case 'v': return '\v'; case 'a': return 7;
            case 'b': if (inClass) return 8; break;
            case 'x': case 'u': case 'U': {
                if (e != 'x' && bytes) break;
                const size_t len = e == 'x' ? 2 : e == 'u' ? 4 : 8;
                uint32_t v = 0;
                size_t k = 0;
                for (; k < len && more() && hex(p[i]) >= 0; k++) v = v * 16 + (uint32_t)hex(p[i++]);
                if (k != len) bad("incomplete escape " + text(from, i), from);
                if (v > 0x10FFFF) bad("bad escape " + text(from, i), from);
                return v;
            }
            case 'N': {
                if (bytes) break;
                std::string n;
                size_t k = i;
                if (k < p.size() && p[k] == '{') for (k++; k < p.size() && p[k] != '}' && n.size() < 256; k++) uni::encode(n, p[k]);
                if (k >= p.size() || p[k] != '}') bad(i < p.size() && p[i] == '{' ? "missing }, unterminated name" : "missing {", i);
                const auto c = uni::decode(uni::byName(n, false));
                i = k + 1;
                if (c.size() != 1) bad("undefined character name '" + n + "'", from);
                return c[0];
            }
            default: break;
        }
        if (dec(e)) {
            if (e == '0' || inClass) {
                uint32_t v = e - '0';
                if (e > '7') bad("bad escape " + text(from, i), from);
                for (int k = 0; k < 2 && more() && p[i] >= '0' && p[i] <= '7'; k++) v = v * 8 + (p[i++] - '0');
                if (v > 255) bad("octal escape value " + text(from, i) + " outside of range 0-0o377", from);
                return v;
            }
        }
        if ((e >= 'a' && e <= 'z') || (e >= 'A' && e <= 'Z')) bad("bad escape \\" + text(i - 1, i), from);
        return e;
    }

    Node set(size_t start) {
        CharClass cc;
        cc.negate = take('^');
        bool first = true;
        while (true) {
            if (!more()) bad("unterminated character set", start);
            const size_t from = i;
            uint32_t c = p[i++];
            if (c == ']' && !first) break;
            first = false;
            uint8_t kind = 0;
            if (c == '\\') {
                if (!more()) bad("bad escape (end of pattern)", from);
                kind = kindOf(p[i]);
                if (kind) i++; else c = escape(from, true);
            }
            if (at('-') && i + 1 < p.size() && p[i + 1] != ']') {
                i++;
                const size_t from2 = i;
                uint32_t hi = p[i++];
                if (hi == '\\') {
                    if (!more()) bad("bad escape (end of pattern)", from2);
                    if (kindOf(p[i])) { i++; bad("bad character range " + text(from, i), from); }
                    hi = escape(from2, true);
                }
                if (kind || hi < c) bad("bad character range " + text(from, i), from);
                cc.ranges.push_back({c, hi});
                continue;
            }
            if (kind) cc.kinds |= kind; else cc.ranges.push_back({c, c});
        }
        // a set of one character is that character
        if (!cc.negate && !cc.kinds && cc.ranges.size() == 1 && cc.ranges[0].lo == cc.ranges[0].hi) return charNode(cc.ranges[0].lo);
        return classNode(std::move(cc));
    }

    std::string groupName(uint32_t end, const char* endText) {
        const size_t from = i;
        while (more() && p[i] != end) i++;
        const std::string n = text(from, i);
        if (n.empty() && more()) bad("missing group name", from);
        if (n.empty()) bad("missing group name", from);
        if (!more()) bad(std::string("missing ") + endText + ", unterminated name", from);
        i++;
        return n;
    }
    static bool identifier(const std::string& n) {
        bool ok = !n.empty() && !dec((unsigned char)n[0]);
        for (uint32_t c : uni::decode(n)) ok = ok && (c == '_' || dec(c) || uni::isAlpha(c));
        return ok;
    }
    Node reference(int n, size_t from, const std::string& shown) {
        if (n > prog.groups) bad("invalid group reference " + shown, from);
        if (open[(size_t)n]) bad("cannot refer to an open group", from);
        return leaf(NK::Backref, (uint32_t)n, (flags & IGNORECASE) != 0);
    }

    int flagOf(uint32_t c) { switch (c) { case 'i': return IGNORECASE; case 'L': return LOCALE; case 'm': return MULTILINE; case 's': return DOTALL; case 'x': return VERBOSE; case 'a': return ASCII; case 'u': return UNICODE; default: return 0; } }

    /** After "(". Returns false when the group adds nothing (comment, global flags). */
    bool group(Node& out, size_t start) {
        if (++depth > 100) bad("too many nested groups", start);
        struct Up { int& d; ~Up() { d--; } } up{depth};
        int number = -1, saved = flags;
        NK kind = NK::Seq;
        uint32_t a = 0;
        if (take('?')) {
            if (!more()) bad("unexpected end of pattern", i);
            const uint32_t k = p[i++];
            if (k == ':') {}
            else if (k == '=' || k == '!') { kind = NK::Look; a = k == '!' ? 2 : 0; }
            else if (k == '>') kind = NK::Atomic;
            else if (k == '#') {
                while (more() && p[i] != ')') i++;
                if (!take(')')) bad("missing ), unterminated comment", start);
                return false;
            } else if (k == 'P' || (k == '<' && more() && p[i] != '=' && p[i] != '!')) {
                if (k == 'P' && !more()) bad("unexpected end of pattern", i);
                if (k == '<' ? (bad("unknown extension ?<" + text(i, i + 1), start + 1), false) : take('<')) {
                    const size_t from = i;
                    const std::string n = groupName('>', ">");
                    if (!identifier(n)) bad("bad character in group name '" + n + "'", from);
                    if (auto it = prog.names.find(n); it != prog.names.end()) bad("redefinition of group name '" + n + "' as group " + std::to_string(prog.groups + 1) + "; was group " + std::to_string(it->second), from);
                    number = ++prog.groups;
                    prog.names[n] = number;
                } else if (take('=')) {
                    const size_t from = i;
                    const std::string n = groupName(')', ")");
                    if (!identifier(n)) bad("bad character in group name '" + n + "'", from);
                    auto it = prog.names.find(n);
                    if (it == prog.names.end()) bad("unknown group name '" + n + "'", from);
                    out = reference(it->second, from, n);
                    return true;
                } else bad("unknown extension ?P" + text(i, i + 1), start + 1);
            } else if (k == '<') { kind = NK::Look; a = p[i++] == '!' ? 3 : 1; }
            else if (k == '(') {
                const size_t from = i;
                const std::string n = groupName(')', ")");
                int g = 0;
                if (dec((unsigned char)n[0])) {
                    for (char c : n) { if (!dec((unsigned char)c)) bad("bad character in group name '" + n + "'", from); g = std::min(100000, g * 10 + (c - '0')); }
                    if (!g) bad("bad group number", from);
                    if (g > 9999) bad("invalid group reference " + n, from);
                } else {
                    if (!identifier(n)) bad("bad character in group name '" + n + "'", from);
                    auto it = prog.names.find(n);
                    if (it == prog.names.end()) bad("unknown group name '" + n + "'", from);
                    g = it->second;
                }
                conds.push_back({g, from, n});
                out = leaf(NK::Cond, (uint32_t)g);
                out.kids.push_back(sequence());
                if (take('|')) { out.kids.push_back(sequence()); if (at('|')) bad("conditional backref with more than two branches", i); }
                else out.kids.push_back(Node());
                if (!take(')')) bad("missing ), unterminated subpattern", start);
                return true;
            } else if (flagOf(k) || k == '-') {
                i--;
                int on = 0, off = 0;
                bool minus = false;
                while (true) {
                    if (!more()) bad("missing -, : or )", i);
                    const uint32_t c = p[i++];
                    if (c == ')' && !minus) {               // global flags: only at the start
                        if (start != 0 && !(atStart(start))) bad("global flags not at the start of the expression", start);
                        prog.flags |= on;
                        flags |= on;
                        return false;
                    }
                    if (c == ':') break;
                    if (c == '-' && !minus) { minus = true; continue; }
                    const int f = flagOf(c);
                    if (!f) bad(uni::isAlpha(c) ? "unknown flag" : minus ? "missing :" : "missing -, : or )", i - 1);
                    if (minus && (f == ASCII || f == UNICODE || f == LOCALE)) bad("bad inline flags: cannot turn off flags 'a', 'u' and 'L'", i);
                    if (f == LOCALE && !bytes) bad("bad inline flags: cannot use 'L' flag with a str pattern", i);
                    if (f == UNICODE && bytes) bad("bad inline flags: cannot use 'u' flag with a bytes pattern", i);
                    (minus ? off : on) |= f;
                }
                if (on & off) bad("bad inline flags: flag turned on and off", i - 1);
                if (on & ASCII) flags &= ~UNICODE;
                if (on & UNICODE) flags &= ~ASCII;
                flags = (flags | on) & ~off;
            } else bad("unknown extension ?" + text(i - 1, i), start + 1);
        } else number = ++prog.groups;
        if (number >= 0) { open.resize((size_t)number + 1, false); open[(size_t)number] = true; }
        Node inner = alternation();
        flags = saved;
        if (!take(')')) bad("missing ), unterminated subpattern", start);
        if (number >= 0) {
            open[(size_t)number] = false;
            widthsOf.resize(std::max(widthsOf.size(), (size_t)number + 1), -1);
            widthsOf[(size_t)number] = width(inner);
        }
        if (number < 0 && kind == NK::Seq) { out = std::move(inner); out.b |= out.k == NK::Repeat ? 0 : 0; wrapped = true; return true; }
        out = leaf(number >= 0 ? NK::Group : kind, number >= 0 ? (uint32_t)number : a);
        if (kind == NK::Look && (a & 1)) {
            const int w = width(inner);
            if (w < 0) bad("look-behind requires fixed-width pattern", SIZE_MAX);
            out.b = (uint32_t)w;
        }
        out.kids.push_back(std::move(inner));
        return true;
    }
    bool wrapped = false;
    struct CondRef { int group; size_t at; std::string name; };
    std::vector<CondRef> conds;
    /** Only comments, spaces (verbose) and other global flags before `pos`? */
    bool atStart(size_t pos) const {
        size_t k = 0;
        while (k < pos) {
            if ((flags & VERBOSE) && (p[k] < 128 && isspace((int)p[k]))) { k++; continue; }
            if (p[k] == '(' && k + 1 < pos && p[k + 1] == '?') { while (k < pos && p[k] != ')') k++; k++; continue; }
            return false;
        }
        return true;
    }

    /** Number of characters a node always takes, or -1. */
    int width(const Node& n) {
        switch (n.k) {
            case NK::Char: case NK::Class: return 1;
            case NK::Seq: { int64_t w = 0; for (auto& x : n.kids) { const int k = width(x); if (k < 0 || w + k > 1000000) return -1; w += k; } return (int)w; }
            case NK::Alt: { const int w = width(n.kids[0]); for (auto& x : n.kids) if (width(x) != w) return -1; return w; }
            case NK::Cond: { const int w = width(n.kids[0]); return width(n.kids[1]) == w ? w : -1; }
            case NK::Group: case NK::Atomic: return width(n.kids[0]);
            case NK::Repeat: { const int w = width(n.kids[0]); return w == 0 ? 0 : n.a != n.b || w < 0 || (int64_t)w * n.a > 1000000 ? -1 : w * (int)n.a; }
            case NK::Backref: return n.a < widthsOf.size() ? widthsOf[n.a] : -1;
            default: return 0;
        }
    }

    bool number(uint32_t& v) {
        if (!more() || !dec(p[i])) return false;
        uint64_t n = 0;
        while (more() && dec(p[i])) { n = n * 10 + (p[i++] - '0'); if (n >= INF) { vm.fail("OverflowError", "the repetition number is too large"); } }
        v = (uint32_t)n;
        return true;
    }

    void quantifier(Node& atom, size_t atomAt) {
        while (more()) {
            const size_t here = i;
            uint32_t lo = 0, hi = INF;
            const uint32_t c = p[i];
            if (c == '*') i++;
            else if (c == '+') { i++; lo = 1; }
            else if (c == '?') { i++; hi = 1; }
            else if (c == '{') {
                i++;
                if (at('}')) { i = here; return; }
                const bool a = number(lo);
                bool b = false;
                if (take(',')) b = number(hi); else hi = lo;
                if (!take('}') || (!a && !b && i - here == 2)) { i = here; return; }          // an ordinary {
                if (hi < lo) bad("min repeat greater than max repeat", here + 1);
            } else return;
            (void)atomAt;
            if (atom.k == NK::Bol || atom.k == NK::Eol || atom.k == NK::Bos || atom.k == NK::Eos || atom.k == NK::WordB || atom.k == NK::NotWordB) if (!wrapped) bad("nothing to repeat", here);
            if (atom.k == NK::Repeat && !wrapped) bad("multiple repeat", here);
            wrapped = false;
            Node r = leaf(NK::Repeat, lo);
            r.b = hi;
            if (take('?')) r.mode = 1; else if (take('+')) r.mode = 2;
            r.kids.push_back(std::move(atom));
            atom = std::move(r);
            if (flags & VERBOSE) skipSpace();
        }
    }
    void skipSpace() {
        while (more()) {
            if (p[i] == ' ' || (p[i] >= 9 && p[i] <= 13)) i++;
            else if (p[i] == '#') { while (more() && p[i] != '\n') i++; }
            else return;
        }
    }

    Node sequence() {
        Node out = leaf(NK::Seq);
        while (true) {
            if (flags & VERBOSE) skipSpace();
            if (!more() || p[i] == '|' || p[i] == ')') break;
            const size_t from = i;
            const uint32_t c = p[i++];
            Node n;
            wrapped = false;
            switch (c) {
                case '.':
                    if (flags & DOTALL) { CharClass cc; cc.ranges.push_back({0, INF}); n = classNode(std::move(cc)); }
                    else { CharClass cc; cc.negate = true; cc.ranges.push_back({'\n', '\n'}); n = classNode(std::move(cc)); }
                    break;
                case '^': n = leaf(NK::Bol, 0, (flags & MULTILINE) != 0); break;
                case '$': n = leaf(NK::Eol, 0, (flags & MULTILINE) != 0); break;
                case '[': n = set(from); break;
                case '*': case '+': case '?': bad("nothing to repeat", from);
                case '(': if (!group(n, from)) continue; break;
                case '\\': {
                    if (!more()) bad("bad escape (end of pattern)", from);
                    const uint32_t e = p[i];
                    const uint8_t narrow = bytes || (flags & ASCII);
                    if (const uint8_t k = kindOf(e)) { i++; CharClass cc; cc.kinds = k; n = classNode(std::move(cc)); }
                    else if (e == 'b') { i++; n = leaf(NK::WordB, 0, narrow); }
                    else if (e == 'B') { i++; n = leaf(NK::NotWordB, 0, narrow); }
                    else if (e == 'A') { i++; n = leaf(NK::Bos); }
                    else if (e == 'Z' || e == 'z') { i++; n = leaf(NK::Eos); }
                    else if (e >= '1' && e <= '9') {
                        // \12 is group 12, \123 with three octal digits a character
                        if (i + 2 < p.size() && e <= '7' && p[i + 1] >= '0' && p[i + 1] <= '7' && p[i + 2] >= '0' && p[i + 2] <= '7') {
                            const uint32_t v = (e - '0') * 64 + (p[i + 1] - '0') * 8 + (p[i + 2] - '0');
                            i += 3;
                            if (v > 255) bad("octal escape value " + text(from, i) + " outside of range 0-0o377", from);
                            n = charNode(v);
                        } else {
                            int g = (int)(p[i++] - '0');
                            if (more() && dec(p[i])) g = g * 10 + (int)(p[i++] - '0');
                            if (g <= prog.groups && open[(size_t)g]) bad("cannot refer to an open group", from);
                            n = reference(g, from + 1, std::to_string(g));
                        }
                    } else n = charNode(escape(from, false));
                    break;
                }
                default: n = charNode(c);
            }
            if (flags & VERBOSE) skipSpace();
            quantifier(n, from);
            out.kids.push_back(std::move(n));
        }
        return out;
    }
    Node alternation() {
        Node first = sequence();
        if (!at('|')) return first;
        Node out = leaf(NK::Alt);
        out.kids.push_back(std::move(first));
        while (take('|')) out.kids.push_back(sequence());
        return out;
    }
};

struct Emitter {
    Program& prog;
    Parser& ps;
    std::vector<Inst>& code;
    uint32_t here() const { return (uint32_t)code.size(); }
    uint32_t emit(Op op, uint32_t a = 0, uint32_t b = 0, uint8_t mode = 0, uint32_t c = 0) {
        if (code.size() > 100000) ps.bad("pattern too large", ps.p.size());
        code.push_back({op, mode, a, b, c, 0});
        return here() - 1;
    }
    static bool nullable(const Node& n) {
        switch (n.k) {
            case NK::Char: case NK::Class: return false;
            case NK::Seq: for (auto& x : n.kids) if (!nullable(x)) return false; return true;
            case NK::Alt: for (auto& x : n.kids) if (nullable(x)) return true; return false;
            case NK::Group: case NK::Atomic: return nullable(n.kids[0]);
            case NK::Repeat: return n.a == 0 || nullable(n.kids[0]);
            default: return true;
        }
    }
    static size_t size(const Node& n) { size_t s = 2; for (auto& x : n.kids) s += size(x); if (n.k == NK::Repeat && n.a > 1) s *= std::min(n.a, 1000u); return std::min<size_t>(s, 1000000); }
    static const Node& bare(const Node& n) { return n.k == NK::Seq && n.kids.size() == 1 ? bare(n.kids[0]) : n; }

    void node(const Node& n) {
        switch (n.k) {
            case NK::Empty: break;
            case NK::Char: emit(n.mode ? CHARI : CHAR, n.a); break;
            case NK::Class: emit(CLASS, n.a); break;
            case NK::Seq: for (auto& x : n.kids) node(x); break;
            case NK::Alt: {
                std::vector<uint32_t> ends;
                for (size_t k = 0; k < n.kids.size(); k++) {
                    if (k + 1 == n.kids.size()) { node(n.kids[k]); break; }
                    const uint32_t s = emit(SPLIT);
                    code[s].a = here();
                    node(n.kids[k]);
                    ends.push_back(emit(JMP));
                    code[s].b = here();
                }
                for (uint32_t e : ends) code[e].a = here();
                break;
            }
            case NK::Group: emit(SAVE, n.a * 2); node(n.kids[0]); emit(SAVE, n.a * 2 + 1); break;
            case NK::Bol: emit(n.mode ? MBOL : BOL); break;
            case NK::Eol: emit(n.mode ? MEOL : EOL); break;
            case NK::Bos: emit(BOS); break;
            case NK::Eos: emit(EOS); break;
            case NK::WordB: emit(WORDB, 0, 0, n.mode); break;
            case NK::NotWordB: emit(NWORDB, 0, 0, n.mode); break;
            case NK::Backref: emit(BACKREF, n.a, 0, n.mode); break;
            case NK::Look: { const uint32_t l = emit(LOOK, n.a, n.b); node(n.kids[0]); emit(SUBEND); code[l].c = here(); break; }
            case NK::Atomic: { const uint32_t l = emit(ATOMIC); node(n.kids[0]); emit(SUBEND); code[l].c = here(); break; }
            case NK::Cond: {
                const uint32_t c = emit(COND, n.a);
                node(n.kids[0]);
                const uint32_t e = emit(JMP);
                code[c].b = here();
                node(n.kids[1]);
                code[e].a = here();
                break;
            }
            case NK::Repeat: repeat(n); break;
        }
    }
    void repeat(const Node& n) {
        if (n.mode == 2) {                      // possessive x*+ is (?>x*)
            const uint32_t l = emit(ATOMIC);
            Node g = n;
            g.mode = 0;
            repeat(g);
            emit(SUBEND);
            code[l].c = here();
            return;
        }
        const Node& x = bare(n.kids[0]);
        const uint32_t lo = n.a, hi = n.b;
        if (hi == 0) return;
        if (x.k == NK::Char || x.k == NK::Class) {          // one character again and again: a single instruction
            const uint32_t r = emit(REP, lo, hi, n.mode, x.a);
            code[r].d = x.k == NK::Class ? 2 : x.mode ? 1 : 0;
            return;
        }
        if (lo == 1 && hi == 1) return node(x);
        const bool empty = nullable(x);
        const size_t one = size(x);
        if ((lo <= 1 && hi == INF && (lo == 0 || one <= 30)) || (lo == 0 && hi == 1) || (hi != INF && one * hi <= 60 && !empty)) {
            for (uint32_t k = 0; k < lo; k++) node(x);
            if (hi == INF) {
                // L: SPLIT body, end · body: SETPOS, x, PROGRESS, JMP L
                const uint32_t s = emit(SPLIT);
                const uint32_t body = here();
                uint32_t reg = 0;
                if (empty) { reg = (uint32_t)prog.registers++; emit(SETPOS, reg); }
                node(x);
                uint32_t pr = 0;
                if (empty) pr = emit(PROGRESS, reg);
                emit(JMP, s);
                code[s].a = n.mode ? here() : body;
                code[s].b = n.mode ? body : here();
                if (empty) code[pr].b = here();
            } else {
                std::vector<uint32_t> splits;
                for (uint32_t k = lo; k < hi; k++) { splits.push_back(emit(SPLIT)); node(x); }
                uint32_t k = 0;
                for (uint32_t s : splits) { (void)k; code[s].a = n.mode ? here() : s + 1; code[s].b = n.mode ? s + 1 : here(); }
            }
            return;
        }
        // counted loop: the number of rounds sits in a register
        const uint32_t cnt = (uint32_t)prog.registers++, reg = (uint32_t)prog.registers++;
        emit(CZERO, cnt);
        const uint32_t l = emit(CLOOP, cnt, lo, n.mode);
        code[l].d = hi;
        if (empty) emit(SETPOS, reg);
        node(x);
        if (empty) { const uint32_t pr = emit(PROGRESS, reg, 0, 1, cnt); code[pr].d = lo; emit(JMP, l); code[l].c = here(); code[pr].b = here(); }
        else { emit(JMP, l); code[l].c = here(); }
    }

    /** Characters a match may begin with. Returns true when the node can match nothing (then the next one counts too). */
    bool firsts(const Node& n, std::bitset<256>& f, bool& known) {
        switch (n.k) {
            case NK::Char:
                if (n.a < 256) f.set(n.a); else known = known && false;
                if (n.mode) { for (uint32_t c = 0; c < 256; c++) if (uni::toLower(c) == n.a) f.set(c); known = known && n.a < 128; }
                return false;
            case NK::Class: f |= prog.classes[n.a].low; return false;
            case NK::Seq: for (auto& x : n.kids) if (!firsts(x, f, known)) return false; return true;
            case NK::Alt: { bool e = false; for (auto& x : n.kids) e |= firsts(x, f, known); return e; }
            case NK::Group: case NK::Atomic: return firsts(n.kids[0], f, known);
            case NK::Repeat: return firsts(n.kids[0], f, known) || n.a == 0;
            case NK::Bol: case NK::Eol: case NK::Bos: case NK::Eos: case NK::WordB: case NK::NotWordB: case NK::Look: case NK::Empty: return true;
            default: known = false; return true;
        }
    }
};

std::shared_ptr<Program> compileRegex(VM& vm, const std::vector<uint32_t>& p, int flags, bool bytes) {
    auto prog = std::make_shared<Program>();
    vm.budget((int64_t)p.size() * 4 + 16);
    prog->flags = flags;
    Parser ps{vm, p, *prog, bytes};
    ps.flags = flags;
    ps.open.push_back(false);
    // (?x) at the start changes how the rest is read, so look for it first
    if (p.size() > 3 && p[0] == '(' && p[1] == '?') for (size_t k = 2; k < p.size() && ps.flagOf(p[k]); k++) if (p[k] == 'x' ) { size_t e = k; while (e < p.size() && ps.flagOf(p[e])) e++; if (e < p.size() && p[e] == ')') ps.flags |= VERBOSE; }
    Node root = ps.alternation();
    if (ps.more()) ps.bad("unbalanced parenthesis", ps.i);
    for (auto& c : ps.conds) if (c.group > prog->groups) ps.bad("invalid group reference " + c.name, c.at);
    if (!bytes && !(prog->flags & ASCII)) prog->flags |= UNICODE;
    Emitter e{*prog, ps, prog->code};
    e.node(root);
    e.emit(MATCH);
    bool known = true;
    if (!e.firsts(root, prog->first, known) && known) {
        prog->firstKnown = true;
        if (prog->first.count() == 1) for (int c = 0; c < 128; c++) if (prog->first[(size_t)c]) prog->firstChar = c;
    }
    prog->anchored = prog->code[0].op == BOS || prog->code[0].op == BOL;
    vm.budget((int64_t)prog->code.size());
    return prog;
}

template <class C> struct Matcher {
    VM& vm;
    const Program& prog;
    const C* s;
    int64_t size, end;              // the whole text; matching stops at `end`
    bool full = false;              // fullmatch: MATCH only at the end
    bool notEmptyAt = false;        // an empty match at `from` does not count (it follows another match there)
    int64_t from = 0;
    std::vector<int64_t> caps, regs;
    int64_t steps = 0;
    /** What to do when the current way fails: 0 go on at pc, sp · 1 restore a capture · 2 restore a register · 3 greedy REP: one less · 4 lazy REP: one more */
    struct Entry { uint8_t kind; uint32_t pc; int64_t sp, old; };
    std::vector<Entry> stack;

    static bool word(uint32_t c, bool ascii) { return c < 128 ? isalnum((int)c) || c == '_' : !ascii && (uni::isAlpha(c) || uni::isDecimal(c) || uni::isNumber(c)); }
    bool boundary(int64_t sp, bool ascii) const {
        if (end == 0) return false;
        const bool a = sp > 0 && word(s[sp - 1], ascii), b = sp < end && word(s[sp], ascii);
        return a != b;
    }
    bool single(const Inst& in, uint32_t c) const { return in.d == 2 ? prog.classes[in.c].has(c) : in.d == 1 ? c == in.c || uni::toLower(c) == in.c : c == in.c; }

    bool run(uint32_t pc, int64_t sp, int64_t& stop, int level = 0) {
        const size_t base = stack.size();
        const Inst* code = prog.code.data();
        auto setCap = [&](uint32_t slot, int64_t v) { stack.push_back({1, slot, 0, caps[slot]}); caps[slot] = v; };
        while (true) {
            if ((++steps & 1023) == 0) { vm.budget(512); if (stack.size() > 3000000) vm.error("re: too much backtracking"); }
            const Inst& in = code[pc];
            bool ok = true;
            switch (in.op) {
                case CHAR: if (sp < end && s[sp] == in.a) { sp++; pc++; } else ok = false; break;
                case CHARI: if (sp < end && (s[sp] == in.a || uni::toLower(s[sp]) == in.a)) { sp++; pc++; } else ok = false; break;
                case CLASS: if (sp < end && prog.classes[in.a].has(s[sp])) { sp++; pc++; } else ok = false; break;
                case SPLIT: stack.push_back({0, in.b, sp, 0}); pc = in.a; break;
                case JMP: pc = in.a; break;
                case SAVE:
                    setCap(in.a, sp);
                    if (in.a & 1) setCap((uint32_t)caps.size() - 1, in.a / 2);         // the group closed last
                    pc++;
                    break;
                case SETPOS: stack.push_back({2, in.a, 0, regs[in.a]}); regs[in.a] = sp; pc++; break;
                case PROGRESS:                  // a round that took nothing ends the loop
                    if (regs[in.a] != sp || (in.mode && regs[in.c] < (int64_t)in.d)) pc++; else pc = in.b;
                    break;
                case CZERO: stack.push_back({2, in.a, 0, regs[in.a]}); regs[in.a] = 0; pc++; break;
                case CLOOP: {
                    const int64_t n = regs[in.a];
                    if (n >= (int64_t)in.b) {
                        if (in.d != INF && n >= (int64_t)in.d) { pc = in.c; break; }
                        if (in.mode) {          // lazy: leave first; another round when that fails
                            stack.push_back({5, pc, sp, n});
                            pc = in.c;
                            break;
                        }
                        stack.push_back({0, in.c, sp, 0});
                    }
                    stack.push_back({2, in.a, 0, n});
                    regs[in.a] = n + 1;
                    pc++;
                    break;
                }
                case REP: {
                    const int64_t room = end - sp, least = in.a, most = in.b == INF ? room : std::min<int64_t>(room, in.b);
                    if (room < least) { ok = false; break; }
                    int64_t n = 0;
                    const int64_t want = in.mode ? least : most;
                    if (in.d == 2) { auto& cc = prog.classes[in.c]; while (n < want && cc.has(s[sp + n])) n++; }
                    else while (n < want && single(in, s[sp + n])) n++;
                    steps += n >> 3;
                    if (n < least) { ok = false; break; }
                    if (in.mode) { if (n < most) stack.push_back({4, pc, sp + n, sp + most}); }
                    else if (n > least) stack.push_back({3, pc, sp + n, sp + least});
                    sp += n;
                    pc++;
                    break;
                }
                case BOL: case BOS: if (sp == 0) pc++; else ok = false; break;
                case MBOL: if (sp == 0 || s[sp - 1] == '\n') pc++; else ok = false; break;
                case EOL: if (sp == end || (sp == end - 1 && s[sp] == '\n')) pc++; else ok = false; break;
                case MEOL: if (sp == end || s[sp] == '\n') pc++; else ok = false; break;
                case EOS: if (sp == end) pc++; else ok = false; break;
                case WORDB: if (boundary(sp, in.mode)) pc++; else ok = false; break;
                case NWORDB: if (!boundary(sp, in.mode)) pc++; else ok = false; break;
                case BACKREF: {
                    const int64_t a = caps[in.a * 2], b = caps[in.a * 2 + 1], n = b - a;
                    if (a < 0 || b < a || sp + n > end) { ok = false; break; }
                    for (int64_t k = 0; k < n && ok; k++) ok = s[a + k] == s[sp + k] || (in.mode && uni::toLower(s[a + k]) == uni::toLower(s[sp + k]));
                    steps += n >> 2;
                    if (ok) { sp += n; pc++; }
                    break;
                }
                case COND: pc = caps[in.a * 2] >= 0 && caps[in.a * 2 + 1] >= 0 ? pc + 1 : in.b; break;
                case LOOK: case ATOMIC: {
                    if (level > 60) vm.error("re: groups nested too deeply");
                    const bool look = in.op == LOOK, behind = look && (in.a & 1), negative = look && (in.a & 2);
                    if (behind && sp < (int64_t)in.b) { if (negative) pc = in.c; else ok = false; break; }
                    const std::vector<int64_t> before = caps;
                    int64_t e = 0;
                    const bool found = run(pc + 1, behind ? sp - in.b : sp, e, level + 1);
                    if (found && !negative) {
                        // the captures stay, and are undone when the match goes back over this point
                        for (uint32_t k = 0; k < caps.size(); k++) if (caps[k] != before[k]) stack.push_back({1, k, 0, before[k]});
                        if (!look) sp = e;
                        pc = in.c;
                    } else {
                        caps = before;
                        if (negative && !found) pc = in.c; else ok = false;
                    }
                    break;
                }
                case SUBEND: stop = sp; stack.resize(base); return true;
                case MATCH:
                    if ((full && sp != end) || (notEmptyAt && sp == from)) { ok = false; break; }
                    stop = sp;
                    stack.resize(base);
                    return true;
            }
            if (ok) continue;
            // go back to the last choice
            bool found = false;
            while (stack.size() > base) {
                Entry& e = stack.back();
                if (e.kind == 1) { caps[e.pc] = e.old; stack.pop_back(); continue; }
                if (e.kind == 2) { regs[e.pc] = e.old; stack.pop_back(); continue; }
                if (e.kind == 0) { pc = e.pc; sp = e.sp; stack.pop_back(); found = true; break; }
                if (e.kind == 5) {              // lazy counted loop: one more round
                    const Inst& l = code[e.pc];
                    pc = e.pc + 1; sp = e.sp;
                    const int64_t n = e.old;
                    stack.pop_back();
                    stack.push_back({2, l.a, 0, n});
                    regs[l.a] = n + 1;
                    found = true;
                    break;
                }
                const Inst& r = code[e.pc];
                pc = e.pc + 1;
                if (e.kind == 3) {
                    int64_t at = e.sp - 1;
                    const Inst& next = code[pc];
                    if (next.op == CHAR) while (at >= e.old && (at >= end || s[at] != next.a)) at--;     // only where the next character fits
                    if (at < e.old) { stack.pop_back(); continue; }
                    sp = at;
                    if (at == e.old) stack.pop_back(); else e.sp = at;
                } else {
                    if (e.sp >= e.old || !single(r, s[e.sp])) { stack.pop_back(); continue; }
                    sp = ++e.sp;
                    if (e.sp >= e.old) stack.pop_back();
                }
                found = true;
                break;
            }
            if (!found) return false;
        }
    }

    /** One match that starts at `pos` (search: or later). caps[0], caps[1] are its limits. */
    bool find(int64_t pos, bool search) {
        for (int64_t at = pos; at <= end; at++) {
            if (search) {
                if (prog.firstChar >= 0) {
                    if constexpr (sizeof(C) == 1) { const void* q = at < end ? std::memchr(s + at, prog.firstChar, (size_t)(end - at)) : nullptr; if (!q) { steps += (end - at) >> 6; break; } steps += ((const C*)q - (s + at)) >> 6; at = (const C*)q - s; }
                    else { while (at < end && s[at] != (uint32_t)prog.firstChar) at++; if (at >= end) break; }
                } else if (prog.firstKnown) {
                    const int64_t was = at;
                    while (at < end && s[at] < 256 && !prog.first[s[at]]) at++;
                    steps += (at - was) >> 4;
                    if (at >= end) break;
                }
                if (prog.anchored && at > 0) break;
            }
            std::fill(caps.begin(), caps.end(), -1);
            std::fill(regs.begin(), regs.end(), -1);
            from = at;
            int64_t stop = 0;
            if (run(0, at, stop)) { caps[0] = at; caps[1] = stop; vm.budget((steps & 1023) / 2 + 1); steps = 0; return true; }
            notEmptyAt = false;
            if (!search) break;
        }
        vm.budget((steps & 1023) / 2 + 1);
        steps = 0;
        return false;
    }
};

/** Text of the last call that was not ASCII, as code points: finditer and friends ask again and again for the same string. */
struct Decoded { const Obj* of = nullptr; uint64_t gc = 0; std::vector<uint32_t> cps; };

/** Calls f(matcher, slice) with the right kind of characters. slice(a, b) → that part of the text as a value. */
template <class F> Value withText(VM& vm, const Program& prog, bool bytes, Value v, Value pos, Value endpos, F f) {
    if (v.isObj() && v.o()->type == OT::Inst) {               // memoryview
        Value t;
        bool done = false;
        if (bytes) t = vm.instanceOp(v, "__bytes__", Value::nil(), done);
        if (done) v = t;
    }
    const bool isBytes = v.isObj() && v.o()->type == OT::Bytes;
    if (!isBytes && !(v.isObj() && v.o()->type == OT::Str)) vm.fail("TypeError", std::string("expected string or bytes-like object, got '") + vm.typeName(v) + "'");
    if (isBytes != bytes) vm.fail("TypeError", bytes ? "cannot use a bytes pattern on a string-like object" : "cannot use a string pattern on a bytes-like object");
    const std::string& s = isBytes ? ((ObjBytes*)v.o())->data : ((ObjStr*)v.o())->s;
    struct Root { VM& vm; Root(VM& m, Value x) : vm(m) { vm.roots.push_back(x); } ~Root() { vm.roots.pop_back(); } } root{vm, v};
    vm.budget(!isBytes && ((ObjStr*)v.o())->ascii >= 0 ? 1 : (int64_t)s.size() / 512 + 1);
    auto go = [&](auto* data, int64_t n, auto slice) {
        using C = std::remove_const_t<std::remove_pointer_t<decltype(data)>>;
        auto limit = [&](Value x, int64_t dflt) { if (x.isNil()) return dflt; if (x.isObj()) return n; const double d = vm.numArg(x, "re"); return d < 0 ? (int64_t)0 : d > (double)n ? n : (int64_t)d; };
        const int64_t start = limit(pos, 0), stop = limit(endpos, n);
        Matcher<C> m{vm, prog, data, n, stop};
        m.caps.assign((size_t)(prog.groups + 1) * 2 + 1, -1);
        m.regs.assign((size_t)prog.registers, -1);
        return f(m, start, slice);
    };
    if (isBytes) { const std::string kept = ((ObjBytes*)v.o())->mut ? s : std::string(); const std::string& copy = ((ObjBytes*)v.o())->mut ? kept : s; return go((const uint8_t*)copy.data(), (int64_t)copy.size(), [&](int64_t a, int64_t b) { return vm.bytes(copy.substr((size_t)a, (size_t)(b - a))); }); }
    if (((ObjStr*)v.o())->isAscii()) return go((const uint8_t*)s.data(), (int64_t)s.size(), [&](int64_t a, int64_t b) { return a == 0 && b == (int64_t)s.size() && !v.o()->sub ? v : vm.strv(std::string_view(s).substr((size_t)a, (size_t)(b - a))); });
    auto& keep = vm.nativeState["re"];
    if (!keep) keep = std::make_shared<Decoded>();
    auto d = std::static_pointer_cast<Decoded>(keep);
    if (d->of != v.o() || d->gc != vm.gcRuns || d->cps.size() > s.size()) {
        d = std::make_shared<Decoded>();
        d->cps = uni::decode(s);
        d->of = v.o(); d->gc = vm.gcRuns;
        keep = d;
        vm.budget((int64_t)s.size() / 16 + 1);
    }
    return go((const uint32_t*)d->cps.data(), (int64_t)d->cps.size(), [&, d](int64_t a, int64_t b) { std::string t; for (int64_t k = a; k < b; k++) uni::encode(t, d->cps[(size_t)k]); return vm.strv(t); });
}

Value tupleOf(VM& vm, std::initializer_list<Value> l) { ObjList* t = vm.list(); t->tuple = true; t->v.assign(l.begin(), l.end()); return Value::obj(t); }

/** What a compiled pattern does; the first argument names the operation. */
Value operate(VM& vm, const std::shared_ptr<Program>& prog, bool bytes, int argc, Value* a) {
    if (argc < 5) vm.fail("TypeError", "re: missing arguments");
    const int64_t op = vm.intArg(a[0], "re");
    const size_t ng = (size_t)prog->groups;
    const Value extra = argc > 4 ? a[4] : Value::nil();
    // 0 match · 1 search · 2 fullmatch → limits of all groups and the number of the last one, or None
    if (op <= 2) return withText(vm, *prog, bytes, a[1], a[2], a[3], [&](auto& m, int64_t pos, auto) {
        m.full = op == 2;
        if (!m.find(pos, op == 1)) return Value::nil();
        ObjList* out = vm.list();
        for (auto c : m.caps) out->v.push_back(Value::num((double)c));
        return Value::obj(out);
    });
    auto advance = [](auto& m, int64_t& pos) { m.notEmptyAt = m.caps[0] == m.caps[1]; pos = m.caps[1]; };     // after an empty match the next one there must take something
    // 3: up to `extra` matches, one after another, as limits (finditer)
    if (op == 3) return withText(vm, *prog, bytes, a[1], a[2], a[3], [&](auto& m, int64_t pos, auto) {
        const int64_t most = vm.intArg(extra, "count");
        ObjList* out = vm.list();
        vm.roots.push_back(Value::obj(out));
        m.notEmptyAt = argc > 5 && vm.truthy(a[5]);
        for (int64_t k = 0; k < most && m.find(pos, true); k++) {
            ObjList* one = vm.list();
            for (auto c : m.caps) one->v.push_back(Value::num((double)c));
            out->v.push_back(Value::obj(one));
            advance(m, pos);
        }
        vm.roots.pop_back();
        return Value::obj(out);
    });
    // 4: findall
    if (op == 4) return withText(vm, *prog, bytes, a[1], a[2], a[3], [&](auto& m, int64_t pos, auto slice) {
        ObjList* out = vm.list();
        vm.roots.push_back(Value::obj(out));
        auto part = [&](size_t g) { return m.caps[2 * g] < 0 || m.caps[2 * g + 1] < 0 ? slice(0, 0) : slice(m.caps[2 * g], m.caps[2 * g + 1]); };
        while (m.find(pos, true)) {
            if (ng <= 1) out->v.push_back(part(ng));
            else { ObjList* t = vm.list(); t->tuple = true; for (size_t g = 1; g <= ng; g++) t->v.push_back(part(g)); out->v.push_back(Value::obj(t)); }
            if (out->v.size() > vm.limits.maxCollection) vm.error("Too many items");
            advance(m, pos);
        }
        vm.roots.pop_back();
        return Value::obj(out);
    });
    // 5: split, at most `extra` times (0 = no limit)
    if (op == 5) return withText(vm, *prog, bytes, a[1], a[2], a[3], [&](auto& m, int64_t pos, auto slice) {
        const int64_t most = vm.intArg(extra, "maxsplit");
        ObjList* out = vm.list();
        vm.roots.push_back(Value::obj(out));
        int64_t last = 0;
        for (int64_t k = 0; (most == 0 || k < most) && most >= 0 && m.find(pos, true); k++) {
            out->v.push_back(slice(last, m.caps[0]));
            for (size_t g = 1; g <= ng; g++) out->v.push_back(m.caps[2 * g] < 0 || m.caps[2 * g + 1] < 0 ? Value::nil() : slice(m.caps[2 * g], m.caps[2 * g + 1]));
            last = m.caps[1];
            advance(m, pos);
        }
        out->v.push_back(slice(last, m.size));
        vm.roots.pop_back();
        return Value::obj(out);
    });
    // 6: replace at most `extra` matches with a[5]: a list of texts and group numbers → (text, count)
    if (op == 6) return withText(vm, *prog, bytes, a[1], a[2], a[3], [&](auto& m, int64_t pos, auto) {
        using C = std::remove_cv_t<std::remove_reference_t<decltype(m.s[0])>>;
        if (argc < 6 || !a[5].isObj() || a[5].o()->type != OT::List) vm.fail("TypeError", "re: bad template");
        const int64_t most = vm.intArg(extra, "count");
        std::string out;
        auto copy = [&](int64_t x, int64_t y) {
            if constexpr (sizeof(C) == 1) out.append((const char*)m.s + x, (size_t)(y - x)); else for (; x < y; x++) uni::encode(out, m.s[x]);
            if (out.size() > vm.limits.maxString) vm.error("String would be too long");
        };
        const Rooted<ValVec> tmpl(vm, arg<ObjList>(a[5])->v);
        int64_t last = 0, n = 0;
        while ((most == 0 || n < most) && m.find(pos, true)) {
            copy(last, m.caps[0]);
            for (const Value& t : tmpl) {
                if (t.isNum()) { const size_t g = t.n() >= 0 && t.n() <= (double)ng ? (size_t)t.n() : ng + 1; if (g > ng) vm.fail("IndexError", "no such group"); if (m.caps[2 * g] >= 0 && m.caps[2 * g + 1] >= 0) copy(m.caps[2 * g], m.caps[2 * g + 1]); }
                else if (t.isObj() && t.o()->type == OT::Str && !bytes) out += ((ObjStr*)t.o())->s;
                else if (t.isObj() && t.o()->type == OT::Bytes && bytes) out += ((ObjBytes*)t.o())->data;
                else vm.fail("TypeError", "re: bad template");
            }
            last = m.caps[1];
            n++;
            advance(m, pos);
        }
        copy(last, m.size);
        Value r = bytes ? vm.bytes(out) : vm.text(out);
        return tupleOf(vm, {n ? r : a[1], Value::num((double)n)});
    });
    vm.fail("ValueError", "re: unknown operation");
}

}  // namespace

void VM::installRegexNatives() {
    // __re_compile(pattern, flags) → (function that runs it, number of groups, {name: number}, flags)
    // __re_methods(Match, IndexError text…) → match, search, fullmatch of Pattern; group, start, end, span of Match: programs call them very often
    defineNative("__re_methods", [](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc != 1 || !a[0].isObj() || a[0].o()->type != OT::Class) vm.fail("TypeError", "__re_methods(class)");
        auto* cls = arg<ObjClass>(a[0]);
        ObjList* kept = vm.list();                          // the class and the names: what the functions below use stays alive
        const Value keep = Value::obj(kept);
        Rooted<ValVec> hold(vm, std::initializer_list<Value>{keep});
        kept->v.push_back(a[0]);
        auto name = [&](const char* n) { ObjStr* s = vm.str(n); kept->v.push_back(Value::obj(s)); return s; };
        struct Names { ObjStr *re, *string, *s, *pos, *endpos, *run, *groups, *index; };
        const Names n{name("re"), name("string"), name("_s"), name("pos"), name("endpos"), name("_run"), name("groups"), name("groupindex")};
        static const auto get = [](VM& vm, Value o, ObjStr* k) -> Value {
            if (!o.isObj() || o.o()->type != OT::Inst) vm.fail("TypeError", "descriptor requires a re object");
            auto& f = ((ObjInst*)o.o())->fields;
            const size_t i = f.index(k);
            if (i == f.size()) return vm.getAttr(o, k);
            return f.read(i);
        };
        ObjList* out = vm.list();
        out->tuple = true;
        hold.push_back(Value::obj(out));
        auto add = [&](const char* what, NativeFn f) { ObjNative* x = vm.holding(what, keep, std::move(f)); out->v.push_back(Value::obj(x)); };
        const char* kinds[] = {"match", "search", "fullmatch"};
        for (int kind = 0; kind < 3; kind++) add(kinds[kind], [cls, n, kind](VM& vm, int argc, Value* a, const KwArgs* kw) {
            Value v[4] = {argc > 0 ? a[0] : Value::nil(), argc > 1 ? a[1] : Value::nil(), argc > 2 ? a[2] : Value::num(0), argc > 3 ? a[3] : Value::nil()};
            bool text = argc > 1, known = false;
            if (argc < 1 || argc > 4) vm.fail("TypeError", "match() takes 1 to 3 arguments");
            if (kw) for (size_t i = 0; i < kw->size(); i++) {
                ObjStr* key = (*kw)[i].first;
                if (key == n.string) { v[1] = (*kw)[i].second; text = true; }
                else if (key == n.pos) v[2] = (*kw)[i].second;
                else if (key == n.endpos) v[3] = (*kw)[i].second;
                else vm.fail("TypeError", "match() got an unexpected keyword argument '" + key->s + "'");
            }
            if (!text) vm.fail("TypeError", "match() missing required argument 'string' (pos 1)");
            const Value run = get(vm, v[0], n.run);
            Value args[5] = {Value::num(kind), v[1], v[2], v[3], Value::nil()};
            const Value s = run.isObj() && run.o()->type == OT::Native ? ((ObjNative*)run.o())->fn(vm, 5, args, nullptr) : vm.callValue(run, 5, args);
            if (s.isNil()) return s;
            const double len = v[1].isObj() && v[1].o()->type == OT::Str ? (double)((ObjStr*)v[1].o())->chars() : v[1].isObj() && v[1].o()->type == OT::Bytes ? (double)((ObjBytes*)v[1].o())->data.size() : vm.instanceOp(v[1], "__len__", Value::nil(), known).n();
            ObjInst* in = vm.newInst(cls);
            in->fields[n.re] = v[0];
            in->fields[n.string] = v[1];
            in->fields[n.s] = s;
            const double p = v[2].isNum() ? v[2].n() : (double)vm.intArg(v[2], "pos");
            in->fields[n.pos] = Value::num(std::min(std::max(p, 0.0), len));
            in->fields[n.endpos] = Value::num(v[3].isNil() ? len : std::max(0.0, std::min((double)vm.intArg(v[3], "endpos"), len)));
            if (in->fields.n > cls->fieldHint) cls->fieldHint = in->fields.n;
            return Value::obj(in);
        });
        // number of a group given by number or name
        static const auto group = [](VM& vm, const Names& n, Value m, Value g) -> size_t {
            const Value re = get(vm, m, n.re);
            if (g.isObj() && g.o()->type == OT::Str) {
                const Value names = get(vm, re, n.index);
                const Value* v = names.isObj() && names.o()->type == OT::Dict ? ((ObjDict*)names.o())->look(g) : nullptr;
                if (!v) vm.fail("IndexError", "no such group");
                if (!v->isNum() || v->n() < 0 || v->n() > 1e6) vm.fail("IndexError", "no such group");
                return (size_t)v->n();
            }
            const int64_t k = vm.intArg(g, "group"), most = vm.intArg(get(vm, re, n.groups), "groups");
            if (k < 0 || k > most) vm.fail("IndexError", "no such group");
            return (size_t)k;
        };
        static const auto spans = [](VM& vm, const Names& n, Value m) -> const ValVec& { return arg<ObjList>(get(vm, m, n.s))->v; };
        /** Start and end of a group. The fields of a Match are open to the program: nothing about them is taken for granted. */
        static const auto place = [](VM& vm, const ValVec& s, size_t k) -> std::pair<double, double> {
            if (2 * k + 1 >= s.size() || !s[2 * k].isNum() || !s[2 * k + 1].isNum()) vm.fail("IndexError", "no such group");
            return {s[2 * k].n(), s[2 * k + 1].n()};
        };
        static const auto one = [](VM& vm, const Names& n, Value m, Value g) -> Value {
            const size_t k = g.isNum() && !g.fl() && g.n() == 0 ? 0 : group(vm, n, m, g);
            const ValVec& s = spans(vm, n, m);
            const auto [from, to] = place(vm, s, k);
            if (from < 0 || to < 0) return Value::nil();
            const Value t = get(vm, m, n.string);
            if (t.isObj() && t.o()->type == OT::Str && !t.o()->sub && ((ObjStr*)t.o())->isAscii()) return vm.strv(std::string_view(((ObjStr*)t.o())->s).substr((size_t)std::min(from, (double)((ObjStr*)t.o())->s.size()), (size_t)std::max(0.0, to - from)));
            return vm.sliceGet(t, s[2 * k], s[2 * k + 1], Value::nil());
        };
        add("group", [n](VM& vm, int argc, Value* a, const KwArgs*) {
            if (argc <= 1) return one(vm, n, a[0], Value::num(0));
            if (argc == 2) return one(vm, n, a[0], a[1]);
            ObjList* t = vm.list();
            t->tuple = true;
            Rooted<ValVec> hold(vm, std::initializer_list<Value>{Value::obj(t)});
            for (int i = 1; i < argc; i++) t->v.push_back(one(vm, n, a[0], a[i]));
            return Value::obj(t);
        });
        static const auto limit = [](VM& vm, const Names& n, int argc, Value* a, int which) -> Value {
            if (argc > 2) vm.fail("TypeError", "expected at most 1 argument");
            const size_t k = argc > 1 ? group(vm, n, a[0], a[1]) : 0;
            const ValVec& s = spans(vm, n, a[0]);
            const auto [from, to] = place(vm, s, k);
            return from < 0 || to < 0 ? Value::num(-1) : s[2 * k + (size_t)which];
        };
        add("start", [n](VM& vm, int argc, Value* a, const KwArgs*) { return limit(vm, n, argc, a, 0); });
        add("end", [n](VM& vm, int argc, Value* a, const KwArgs*) { return limit(vm, n, argc, a, 1); });
        add("span", [n](VM& vm, int argc, Value* a, const KwArgs*) {
            const Value x = limit(vm, n, argc, a, 0), y = limit(vm, n, argc, a, 1);
            ObjList* t = vm.list();
            t->tuple = true;
            t->v = {x, y};
            return Value::obj(t);
        });
        return Value::obj(out);
    });
    defineNative("__re_compile", [](VM& vm, int argc, Value* a, const KwArgs*) {
        const bool bytes = argc > 0 && a[0].isObj() && a[0].o()->type == OT::Bytes;
        if (argc < 2 || !a[0].isObj() || (a[0].o()->type != OT::Str && !bytes)) vm.fail("TypeError", "first argument must be string or compiled pattern");
        std::vector<uint32_t> cps;
        if (bytes) for (unsigned char c : arg<ObjBytes>(a[0])->data) cps.push_back(c); else cps = uni::decode(arg<ObjStr>(a[0])->s);
        auto prog = compileRegex(vm, cps, (int)vm.intArg(a[1], "flags"), bytes);
        ObjDict* names = vm.dict();
        std::vector<std::pair<int, std::string>> order;      // in the order of the groups
        for (auto& [k, v] : prog->names) order.push_back({v, k});
        std::sort(order.begin(), order.end());
        for (auto& [v, k] : order) names->set(vm.strv(k), Value::num(v));
        Value run = Value::obj(vm.alloc<ObjNative>("pattern", [prog, bytes](VM& vm, int argc, Value* a, const KwArgs*) { return operate(vm, prog, bytes, argc, a); }));
        return tupleOf(vm, {run, Value::num(prog->groups), Value::obj(names), Value::num(prog->flags)});
    });
}

}  // namespace vx
