// Lexer and parser of VX.
#include <cctype>
#include <set>

#include "ast.h"
#include "unicode.h"
#include "vx.h"

namespace vx {

enum class TT { Num, Str, FStr, Bytes, Name, Op, Newline, Indent, Dedent, Eof };

/** Part of an f-string: literal text, or the source of a replacement field (what stands between the braces). */
struct FPart { bool field; std::string text; int line; };
/** Up to 8 characters as one number: comparing names and signs of the language costs one instruction. Longer: 0. */
static constexpr uint64_t packed(std::string_view s) {
    if (s.size() > 8) return 0;
    uint64_t w = 0;
    for (size_t k = 0; k < s.size(); k++) w |= (uint64_t)(unsigned char)s[k] << (8 * k);
    return w;
}
struct Tok {
    TT t; std::string s; int line; double num = 0; bool isFloat = false; std::shared_ptr<std::vector<FPart>> parts = nullptr;
    uint64_t w = 0;                 // packed(s) of names and signs
};
/** A word or sign the parser looks for; made while compiling. */
struct Sign {
    const char* s;
    uint64_t w;
    constexpr Sign(const char* p) : s(p), w(packed(p)) {}
};

static bool isIdStart(unsigned char c) { return std::isalpha(c) || c == '_' || c >= 0x80; }
static bool isId(unsigned char c) { return std::isalnum(c) || c == '_' || c >= 0x80; }

class Lexer {
public:
    explicit Lexer(const std::string& s) : src(s) {}

    std::vector<Tok> lex() {
        bool lineStart = true;
        out.reserve(src.size() / 4 + 16);
        while (i < src.size()) {
            if (lineStart) {
                lineStart = false;
                int col = 0;
                while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) { col += src[i] == '\t' ? 4 : 1; i++; }
                if (i >= src.size()) break;
                if (src[i] == '\n' || src[i] == '#' || src[i] == '\r') {
                    while (i < src.size() && src[i] != '\n') i++;
                    if (i < src.size()) { i++; line++; }
                    lineStart = true;
                    continue;
                }
                if (depth == 0) {
                    if (col > indents.back()) { indents.push_back(col); out.push_back({TT::Indent, "", line}); }
                    while (col < indents.back()) {
                        indents.pop_back();
                        out.push_back({TT::Dedent, "", line});
                        if (col > indents.back()) throw VxError("Inconsistent indentation", line);
                    }
                }
            }
            char c = src[i];
            struct Place { std::vector<Tok>& out; const int& at; size_t n; ~Place() { if (at) for (size_t k = n; k < out.size(); k++) out[k].line = -at; } } place{out, given, out.size()};
            if (c == 2 && i + 1 < src.size()) {          // \x02 number \x02: line of the tree this text was made from, 0 = back to counting (compile() of a tree)
                given = 0;
                for (i++; i < src.size() && src[i] >= '0' && src[i] <= '9'; i++) given = given * 10 + (src[i] - '0');
                if (i < src.size() && src[i] == 2) i++;
            } else if (c == '\n') {
                if (depth == 0 && !out.empty() && out.back().t != TT::Newline) out.push_back({TT::Newline, "", line});
                line++; i++;
                if (depth == 0) lineStart = true;
            } else if (c == ' ' || c == '\t' || c == '\r' || c == '\f') {
                i++;
            } else if (c == '#') {
                while (i < src.size() && src[i] != '\n') i++;
            } else if (c == '\\' && i + 1 < src.size() && src[i + 1] == '\n') {
                i += 2; line++;
            } else if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < src.size() && std::isdigit((unsigned char)src[i + 1]))) {
                number();
            } else if (isIdStart((unsigned char)c)) {
                size_t st = i;
                while (i < src.size() && isId((unsigned char)src[i])) i++;
                const std::string_view w = std::string_view(src).substr(st, i - st);
                const bool quote = i < src.size() && (src[i] == '"' || src[i] == '\'') && w.size() <= 2;
                std::string lw;
                if (quote) for (char ch : w) lw += (char)std::tolower((unsigned char)ch);
                if (quote && (lw == "f" || lw == "rf" || lw == "fr")) str(true, false, lw.size() == 2);
                else if (quote && (lw == "b" || lw == "rb" || lw == "br")) str(false, true, lw.size() == 2);
                else if (quote && lw == "r") str(false, false, true);
                else if (quote && lw == "u") str(false);
                else word(TT::Name, w);
            } else if (c == '"' || c == '\'') {
                str(false);
            } else {
                op();
            }
        }
        if (!out.empty() && out.back().t != TT::Newline) out.push_back({TT::Newline, "", line});
        while (indents.size() > 1) { indents.pop_back(); out.push_back({TT::Dedent, "", line}); }
        out.push_back({TT::Eof, "", line});
        return std::move(out);
    }

private:
    void word(TT t, std::string_view s) { Tok& k = out.emplace_back(Tok{t, std::string(s), line}); k.w = packed(s); }
    int given = 0;
    const std::string& src;
    size_t i = 0;
    int line = 1;
    int depth = 0;
    std::vector<int> indents{0};
    std::vector<Tok> out;

    void number() {
        size_t st = i;
        if (src[i] == '0' && i + 1 < src.size() && std::string("xXoObB").find(src[i + 1]) != std::string::npos) {     // 0xff 0o755 0b1010
            const char kind = (char)std::tolower((unsigned char)src[i + 1]);
            const int base = kind == 'x' ? 16 : kind == 'o' ? 8 : 2;
            i += 2;
            std::vector<int> digits;
            for (; i < src.size() && (std::isalnum((unsigned char)src[i]) || src[i] == '_'); i++) {
                if (src[i] == '_') continue;
                const char h = (char)std::tolower((unsigned char)src[i]);
                const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : 99;
                if (d >= base) throw VxError(std::string("Invalid ") + (base == 16 ? "hex" : base == 8 ? "octal" : "binary") + " literal", line);
                digits.push_back(d);
            }
            if (digits.empty() || digits.size() > 20000) throw VxError(std::string("Invalid ") + (base == 16 ? "hex" : base == 8 ? "octal" : "binary") + " literal", line);
            double v = 0;
            for (int d : digits) v = v * base + d;
            if (v < INT_LIMIT) { out.push_back({TT::Num, "0b", line, v}); return; }
            std::vector<uint32_t> dec{0};                  // exact: decimal digits in groups of nine
            for (int d : digits) {
                uint64_t carry = (uint64_t)d;
                for (auto& g : dec) { uint64_t x = (uint64_t)g * (uint64_t)base + carry; g = (uint32_t)(x % 1000000000u); carry = x / 1000000000u; }
                if (carry) dec.push_back((uint32_t)carry);
            }
            std::string t = std::to_string(dec.back());
            for (size_t k = dec.size() - 1; k-- > 0;) { std::string g = std::to_string(dec[k]); t += std::string(9 - g.size(), '0') + g; }
            out.push_back({TT::Num, t, line, v});
            return;
        }
        for (bool dot = false; i < src.size() && (std::isdigit((unsigned char)src[i]) || (src[i] == '.' && !dot) || src[i] == '_'); i++) dot |= src[i] == '.';      // 1.0.real: the second dot asks for an attribute
        if (i < src.size() && (src[i] == 'e' || src[i] == 'E')) {
            i++;
            if (i < src.size() && (src[i] == '+' || src[i] == '-')) i++;
            while (i < src.size() && std::isdigit((unsigned char)src[i])) i++;
        }
        std::string t;
        for (size_t k = st; k < i; k++) if (src[k] != '_') t += src[k];
        char* end = nullptr;
        double v = std::strtod(t.c_str(), &end);
        if (end != t.c_str() + t.size()) throw VxError("Invalid number: " + t, line);
        if (i < src.size() && (src[i] == 'j' || src[i] == 'J') && !(i + 1 < src.size() && isId((unsigned char)src[i + 1]))) { i++; out.push_back({TT::Num, "j", line, v, true}); return; }
        out.push_back({TT::Num, t, line, v, t.find_first_of(".eE") != std::string::npos});
    }

public:
    /** The string literal whose opening quote is s[k]: position after its closing quote. */
    static size_t skipString(const std::string& s, size_t k, bool f, int line, int deep) {
        const char q = s[k];
        const bool triple = s.compare(k, 3, std::string(3, q)) == 0;
        for (k += triple ? 3 : 1; k < s.size();) {
            if (s[k] == '\\') { k = f && s.compare(k, 3, "\\N{") == 0 && s.find('}', k) != std::string::npos ? s.find('}', k) + 1 : k + 2; continue; }
            if (s[k] == q && (!triple || s.compare(k, 3, std::string(3, q)) == 0)) return k + (triple ? 3 : 1);
            if (f && s[k] == '{') { if (k + 1 < s.size() && s[k + 1] == '{') { k += 2; continue; } k = skipField(s, k + 1, line, deep + 1) + 1; continue; }
            if (!triple && s[k] == '\n') break;
            k++;
        }
        throw VxError("Unterminated string", line);
    }
    /** Is the quote s[k] the start of an f-string? `from`: where to stop looking for the letters before it. */
    static bool isFQuote(const std::string& s, size_t k, size_t from) {
        size_t b = k;
        while (b > from && isId((unsigned char)s[b - 1])) b--;
        return k - b <= 2 && k > b && s.find_first_of("fFtT", b) < k;
    }
    /** The replacement field that starts at s[k], just after '{': position of its '}'. */
    static size_t skipField(const std::string& s, size_t k, int line, int deep = 0) {
        if (deep > 100) throw VxError("f-string: too many nested parentheses", line);
        const size_t from = k;
        for (int depth = 0; k < s.size();) {
            const char c = s[k];
            if (c == '"' || c == '\'') { k = skipString(s, k, isFQuote(s, k, from), line, deep); continue; }
            if (c == '#') { while (k < s.size() && s[k] != '\n') k++; continue; }
            if (c == '(' || c == '[' || c == '{') depth++;
            else if (c == '}' && depth == 0) return k;
            else if (c == ')' || c == ']' || c == '}') depth--;
            else if (c == ':' && depth == 0) {              // the format: ordinary text and fields
                for (k++; k < s.size(); k++) {
                    if (s[k] == '}') return k;
                    if (s[k] == '{') k = skipField(s, k + 1, line, deep + 1);
                }
                break;
            }
            k++;
        }
        throw VxError("Unclosed { in f-string", line);
    }
    /** The parts of a format: f"{x:>{width}}". */
    std::shared_ptr<std::vector<FPart>> format(int atLine) {
        line = atLine;
        str(true, false, false, true);
        return out.back().parts;
    }

private:
    void str(bool f, bool isBytes = false, bool raw = false, bool whole = false) {
        char q = whole ? 0 : src[i];
        bool triple = !whole && src.compare(i, 3, std::string(3, q)) == 0;
        i += whole ? 0 : triple ? 3 : 1;
        auto parts = f ? std::make_shared<std::vector<FPart>>() : nullptr;
        std::string sb;
        int startLine = line;
        while (true) {
            if (i >= src.size()) { if (whole) break; throw VxError("Unterminated string", startLine); }
            char c = src[i];
            if (f && c == '{') {
                if (!whole && i + 1 < src.size() && src[i + 1] == '{') { sb += '{'; i += 2; continue; }
                const size_t end = skipField(src, i + 1, line);
                parts->push_back({false, sb, line});
                sb.clear();
                parts->push_back({true, src.substr(i + 1, end - i - 1), line});
                line += (int)std::count(src.begin() + (long)i, src.begin() + (long)end, '\n');
                i = end + 1;
                continue;
            }
            if (f && c == '}') {
                if (i + 1 >= src.size() || src[i + 1] != '}') throw VxError("f-string: single '}' is not allowed", line);
                sb += '}'; i += 2;
                continue;
            }
            if (f && c == '\\' && i + 1 < src.size() && (src[i + 1] == '{' || src[i + 1] == '}')) { sb += c; i++; continue; }
            if (triple && c == q && i + 2 < src.size() && src[i + 1] == q && src[i + 2] == q) { i += 3; break; }
            if (!triple && !whole && c == q) { i++; break; }
            if (!triple && !whole && c == '\n') throw VxError("Unterminated string", startLine);
            if (c == '\n') line++;
            if (raw && c == '\\' && i + 1 < src.size()) {      // raw string: backslash kept, escapes the next char only for termination
                sb += c;
                sb += src[i + 1];
                if (src[i + 1] == '\n') line++;
                i += 2;
                continue;
            }
            if (c == '\\' && i + 1 < src.size()) {
                char n = src[i + 1];
                switch (n) {
                    case 'n': sb += '\n'; break;
                    case 't': sb += '\t'; break;
                    case 'r': sb += '\r'; break;
                    case 'a': sb += '\a'; break;
                    case 'b': sb += '\b'; break;
                    case 'f': sb += '\f'; break;
                    case 'v': sb += '\v'; break;
                    case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7': {     // \033: one to three octal digits
                        int v = 0;
                        size_t k = i + 1;
                        for (int d = 0; d < 3 && k < src.size() && src[k] >= '0' && src[k] <= '7'; d++, k++) v = v * 8 + (src[k] - '0');
                        if (isBytes || v < 0x80) sb += (char)v;
                        else { sb += (char)(0xC0 | (v >> 6)); sb += (char)(0x80 | (v & 63)); }
                        i = k;
                        continue;
                    }
                    case 'x': case 'u': case 'U': {    // \xHH, \uXXXX, \UXXXXXXXX → UTF-8 (in bytes: \xHH is one raw byte)
                        if (isBytes && n != 'x') { sb += '\\'; sb += n; i += 2; continue; }
                        if (isBytes) {
                            int v = 0;
                            for (int k = 0; k < 2; k++) {
                                char h = i + 2 + k < src.size() ? src[i + 2 + k] : 0;
                                int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                                if (d < 0) throw VxError("Invalid \\x escape", line);
                                v = v * 16 + d;
                            }
                            sb += (char)v;
                            i += 4;
                            continue;
                        }
                        int len = n == 'x' ? 2 : n == 'u' ? 4 : 8;
                        uint32_t cp = 0;
                        for (int k = 0; k < len; k++) {
                            char h = i + 2 + k < src.size() ? src[i + 2 + k] : 0;
                            int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                            if (d < 0) throw VxError(std::string("Invalid \\") + n + " escape", line);
                            cp = cp * 16 + (uint32_t)d;
                        }
                        if (cp > 0x10FFFF) throw VxError("Invalid Unicode code point", line);
                        if (cp < 0x80) sb += (char)cp;
                        else if (cp < 0x800) { sb += (char)(0xC0 | (cp >> 6)); sb += (char)(0x80 | (cp & 63)); }
                        else if (cp < 0x10000) { sb += (char)(0xE0 | (cp >> 12)); sb += (char)(0x80 | ((cp >> 6) & 63)); sb += (char)(0x80 | (cp & 63)); }
                        else { sb += (char)(0xF0 | (cp >> 18)); sb += (char)(0x80 | ((cp >> 12) & 63)); sb += (char)(0x80 | ((cp >> 6) & 63)); sb += (char)(0x80 | (cp & 63)); }
                        i += 2 + len;
                        continue;
                    }
                    case 'N': {                        // \N{NAME OF THE CHARACTER}
                        if (isBytes) { sb += "\\N"; break; }
                        const size_t end = i + 2 < src.size() && src[i + 2] == '{' ? src.find('}', i + 3) : std::string::npos;
                        if (end == std::string::npos) throw VxError("malformed \\N character escape", line);
                        const std::string ch = uni::byName(src.substr(i + 3, end - i - 3), false);
                        if (ch.empty()) throw VxError("unknown Unicode character name", line);
                        sb += ch;
                        i = end + 1;
                        continue;
                    }
                    case '\\': sb += '\\'; break;
                    case '\'': sb += '\''; break;
                    case '"': sb += '"'; break;
                    case '\n': line++; break;
                    default: sb += '\\'; sb += n;
                }
                i += 2;
                continue;
            }
            if (isBytes && (unsigned char)c >= 0x80) throw VxError("bytes can only contain ASCII characters (use \\xHH)", line);
            // everything up to the next character that means something
            size_t e = i + 1;
            while (e < src.size()) { const char x = src[e]; if (x == q || x == '\\' || x == '\n' || x == '{' || x == '}' || (isBytes && (unsigned char)x >= 0x80)) break; e++; }
            sb.append(src, i, e - i);
            i = e;
        }
        if (isBytes) {
            out.push_back({TT::Bytes, sb, startLine});
            return;
        }
        if (f) parts->push_back({false, sb, line});
        out.push_back({f ? TT::FStr : TT::Str, f ? "" : sb, startLine, 0, false, parts});
    }

    void op() {
        static const char* ops3[] = {"**=", "//=", "...", "<<=", ">>="};
        static const char* ops2[] = {"@=", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "%=", "**", "//", "->", ":=", "<<", ">>", "&=", "|=", "^="};
        const char c = src[i], d = i + 1 < src.size() ? src[i + 1] : 0;
        if (d && std::string_view("=*/.<>:-").find(d) != std::string_view::npos) {           // the second characters of the longer signs ("->" has '>')
            for (auto o : ops3) if (c == o[0] && d == o[1] && src.compare(i, 3, o) == 0) { word(TT::Op, o); i += 3; return; }
            for (auto o : ops2) if (c == o[0] && d == o[1]) { word(TT::Op, o); i += 2; return; }
        }
        if (std::string_view("+-*/%<>=()[]{},:.;@&|^~").find(c) == std::string_view::npos)
            throw VxError(std::string("Unexpected character '") + c + "'", line);
        if (c == '(' || c == '[' || c == '{') depth++;
        if (c == ')' || c == ']' || c == '}') depth = depth > 0 ? depth - 1 : 0;
        word(TT::Op, std::string_view(&src[i], 1));
        i++;
    }
};

static const std::set<std::string> KEYWORDS = {
    "def", "class", "if", "elif", "else", "while", "for", "in", "return", "break", "continue", "pass", "and", "or", "not",
    "is", "None", "True", "False", "assert", "yield", "with", "global", "nonlocal", "import", "from", "as", "lambda", "del", "try", "except",
    "finally", "raise"};       // match, case, type, async, await are names unless the context says otherwise


class Parser {
public:
    explicit Parser(std::vector<Tok> t) : toks(std::move(t)) {}

    Block program() {
        Block out;
        while (peek().t != TT::Eof) {
            if (peek().t == TT::Newline) { p++; continue; }
            statements(out);
        }
        return out;
    }

    // Nesting limit: the parser and the compiler are recursive, so very deep code would overflow the C++ stack
    int nest = 0;
    int asyncDepth = 0;         // inside `async def`: await is an operator
    struct Nest {
        Parser& p;
        Nest(Parser& pp, int line) : p(pp) { if (++p.nest > 150) throw VxError("Code nested too deeply (limit 150 levels)", line); }
        ~Nest() { p.nest--; }
    };

    EP expr() {
        Nest guard(*this, peek().line);
        if (at("yield")) {           // yield [value] / yield from iterable
            int l = next().line;
            if (accept("from")) { if (asyncDepth) throw VxError("'yield from' inside async function", l); auto e = std::make_unique<Expr>(EK::YieldFrom, l); e->a = expr(); return e; }
            auto e = std::make_unique<Expr>(EK::Yield, l);
            if (!(peek().t == TT::Newline || at(")") || at("]") || at("}") || at(",") || at("=") || at(";") || peek().t == TT::Eof)) e->a = exprList();
            return e;
        }
        if (peek().t == TT::Name && peek(1).t == TT::Op && peek(1).s == ":=") {     // name := value
            auto e = std::make_unique<Expr>(EK::Bind, peek().line);
            e->s = name();
            p++;
            e->a = expr();
            return e;
        }
        if (at("*") && starOk) {      // *iterable inside a list, tuple, set or on the left of =
            int l = next().line;
            auto e = std::make_unique<Expr>(EK::Star, l);
            e->a = bitOr();
            return e;
        }
        if (at("lambda")) {
            int l = next().line;
            auto e = std::make_unique<Expr>(EK::Lambda, l);
            e->params = params(":");
            expect(":");
            e->a = expr();
            return e;
        }
        return ternary();
    }

    /** Expression where a leading * is allowed. */
    bool starOk = false;
    EP starExpr() { bool s = starOk; starOk = true; struct R { bool& b; bool v; ~R() { b = v; } } r{starOk, s}; if (at("*")) return expr(); starOk = false; return expr(); }

private:
    std::vector<Tok> toks;
    size_t p = 0;

    const Tok& peek(int o = 0) { return toks[std::min(p + (size_t)o, toks.size() - 1)]; }
    const Tok& next() { return toks[p++]; }
    bool at(Sign s) { const Tok& t = peek(); return (t.t == TT::Op || t.t == TT::Name) && t.w == s.w && (s.w || t.s == s.s); }
    bool accept(Sign s) { if (at(s)) { p++; return true; } return false; }
    void expect(Sign s) {
        if (!at(s)) throw VxError(std::string("Expected '") + s.s + "', got '" + describe(peek()) + "'", peek().line);
        p++;
    }
    static std::string describe(const Tok& t) {
        switch (t.t) {
            case TT::Newline: return "end of line";
            case TT::Indent: return "indent";
            case TT::Dedent: return "end of block";
            case TT::Eof: return "end of file";
            default: return t.s;
        }
    }
    std::string name() {
        const Tok& t = next();
        if (t.t != TT::Name || KEYWORDS.count(t.s)) throw VxError("Expected a name, got '" + describe(t) + "'", t.line);
        return t.s;
    }

    Block block() {
        Nest guard(*this, peek().line);
        expect(":");
        Block out;
        if (peek().t != TT::Newline) {
            out.push_back(simple()); flushPending(out);
            while (accept(";")) { if (peek().t == TT::Newline) break; out.push_back(simple()); flushPending(out); }
            if (peek().t == TT::Newline) p++;
            return out;
        }
        p++;
        if (peek().t != TT::Indent) throw VxError("Expected an indented block", peek().line);
        p++;
        while (peek().t != TT::Dedent && peek().t != TT::Eof) {
            if (peek().t == TT::Newline) { p++; continue; }
            statements(out);
        }
        if (peek().t == TT::Dedent) p++;
        return out;
    }

    void statements(Block& out) {
        const Tok& t = peek();
        if (t.t == TT::Name && (t.s == "def" || t.s == "class" || t.s == "if" || t.s == "while" || t.s == "for" || t.s == "try" || (t.s == "async" && peek(1).t == TT::Name && (peek(1).s == "def" || peek(1).s == "for")))) {
            define(out, compound(), {});
            return;
        }
        if (t.t == TT::Name && t.s == "with") { withStmt(out); return; }
        if (t.t == TT::Name && t.s == "async" && peek(1).t == TT::Name && peek(1).s == "with") {
            if (!asyncDepth) throw VxError("'async with' outside async function", t.line);
            p++;
            withStmt(out, true);
            return;
        }
        if (t.t == TT::Name && t.s == "type" && peek(1).t == TT::Name && !KEYWORDS.count(peek(1).s) && peek(2).t == TT::Op && (peek(2).s == "=" || peek(2).s == "[")) {     // type Alias[T] = …
            int l = next().line;
            std::string n = name();
            auto s = std::make_unique<Stmt>(SK::Assign, l);
            typeParamList(s->tparams);
            expect("=");
            std::vector<EP> a;
            a.push_back(textE(n, l));
            a.push_back(lambdaE(expr(), l));
            a.push_back(typeParamNames(s->tparams, l));
            s->v = callE("__type_alias", std::move(a), l);
            s->name = n;
            if (s->tparams.empty()) { s->targets.push_back(nameE(n, l)); out.push_back(std::move(s)); }
            else define(out, std::move(s), {});
            if (peek().t == TT::Newline) p++;
            return;
        }
        if (t.t == TT::Name && t.s == "match" && isMatchStmt()) { matchStmt(out); return; }
        if (t.t == TT::Op && t.s == "@") {      // decorators: @name / @expression(...) before def or class
            std::vector<EP> decos;
            while (accept("@")) {
                decos.push_back(expr());
                if (peek().t != TT::Newline) throw VxError("Expected a new line after the decorator", peek().line);
                p++;
            }
            if (!(at("def") || at("class") || (at("async") && peek(1).s == "def"))) throw VxError("A decorator must be followed by def or class", peek().line);
            define(out, compound(), std::move(decos));
            return;
        }
        out.push_back(simple()); flushPending(out);
        while (accept(";")) { if (peek().t == TT::Newline) break; out.push_back(simple()); flushPending(out); }
        if (peek().t == TT::Newline) p++;
        else if (peek().t != TT::Eof && peek().t != TT::Dedent) throw VxError("Unexpected '" + describe(peek()) + "'", peek().line);
    }

    // ---- with A as x, B as y: body  →  nested blocks of:
    //   $m = A; $ok = True; x = $m.__enter__()
    //   try: body
    //   except BaseException as $e: $ok = False; if not $m.__exit__(type($e), $e, $e.__traceback__): raise
    //   finally: if $ok: $m.__exit__(None, None, None)
    int withCounter = 0;
    EP nameE(const std::string& n, int l) { auto e = std::make_unique<Expr>(EK::Name, l); e->s = n; return e; }
    EP callMethod(const std::string& obj, const char* m, std::vector<EP> args, int l) {
        auto at = std::make_unique<Expr>(EK::Attr, l); at->a = nameE(obj, l); at->s = m;
        auto c = std::make_unique<Expr>(EK::Call, l); c->a = std::move(at); c->items = std::move(args);
        return c;
    }
    SP assign(EP target, EP value, int l) {
        auto s = std::make_unique<Stmt>(SK::Assign, l);
        s->targets.push_back(std::move(target)); s->v = std::move(value);
        return s;
    }
    EP textE(const std::string& s, int l) { auto e = std::make_unique<Expr>(EK::Str, l); e->s = s; return e; }
    EP lambdaE(EP body, int l) { auto e = std::make_unique<Expr>(EK::Lambda, l); e->a = std::move(body); return e; }
    EP typeParamNames(const std::vector<TypeParam>& ps, int l) { auto t = std::make_unique<Expr>(EK::Tuple, l); for (auto& x : ps) t->items.push_back(nameE(x.name, l)); return t; }
    /** def, class or type statement. With type parameters it moves into a hidden function whose variables they are. */
    void define(Block& out, SP s, std::vector<EP> decos) {
        if (s->tparams.empty()) { if (!decos.empty()) s->decos = std::move(decos); out.push_back(std::move(s)); return; }
        const int l = s->line;
        const std::string n = s->name, hidden = "<generic parameters of " + n + ">";
        const std::vector<TypeParam> ps = std::move(s->tparams);
        s->tparams.clear();
        auto f = std::make_unique<Stmt>(SK::Def, l);
        f->name = hidden;
        for (auto& x : ps) {
            std::vector<EP> a;
            a.push_back(textE(x.name, l));
            auto star = std::make_unique<Expr>(EK::Num, l); star->num = x.star; a.push_back(std::move(star));
            for (EP* e : {const_cast<EP*>(&x.bound), const_cast<EP*>(&x.def)}) a.push_back(*e ? lambdaE(std::move(*e), l) : std::make_unique<Expr>(EK::Nil, l));
            f->body.push_back(assign(nameE(x.name, l), callE("__type_param", std::move(a), l), l));
        }
        auto ret = std::make_unique<Stmt>(SK::Return, l);
        if (s->k == SK::Assign) ret->e = std::move(s->v);
        else {
            const bool cls = s->k == SK::Class;
            if (cls) { std::vector<EP> a; a.push_back(typeParamNames(ps, l)); s->targets.push_back(callE("__type_base", std::move(a), l)); }
            f->body.push_back(std::move(s));
            auto at = std::make_unique<Expr>(EK::Attr, l); at->a = nameE(n, l); at->s = "__type_params__";
            f->body.push_back(assign(std::move(at), typeParamNames(ps, l), l));
            ret->e = nameE(n, l);
        }
        f->body.push_back(std::move(ret));
        out.push_back(std::move(f));
        auto call = std::make_unique<Expr>(EK::Call, l); call->a = nameE(hidden, l);
        EP v = std::move(call);
        for (size_t i = decos.size(); i-- > 0;) { auto c = std::make_unique<Expr>(EK::Call, l); c->a = std::move(decos[i]); c->items.push_back(std::move(v)); v = std::move(c); }
        out.push_back(assign(nameE(n, l), std::move(v), l));
        auto del = std::make_unique<Stmt>(SK::Del, l);
        del->e = nameE(hidden, l);
        out.push_back(std::move(del));
    }
    void typeParamList(std::vector<TypeParam>& out) {
        if (!accept("[")) return;
        if (at("]")) throw VxError("Type parameter list cannot be empty", peek().line);
        while (!at("]")) {
            int star = accept("**") ? 2 : accept("*") ? 1 : 0;
            TypeParam x{name(), star, nullptr, nullptr};
            for (auto& y : out) if (y.name == x.name) throw VxError("duplicate type parameter '" + x.name + "'", peek().line);
            if (accept(":")) { if (star) throw VxError(std::string("cannot use bound with ") + (star == 1 ? "TypeVarTuple" : "ParamSpec"), peek().line); x.bound = expr(); }
            if (accept("=")) x.def = starExpr();
            else if (!out.empty() && out.back().def) throw VxError("non-default type parameter '" + x.name + "' follows default type parameter", peek().line);
            out.push_back(std::move(x));
            if (!accept(",")) break;
        }
        expect("]");
    }
    EP awaitE(EP e, bool on, int l) { if (!on) return e; auto a = std::make_unique<Expr>(EK::Await, l); a->a = std::move(e); return a; }
    bool parenthesisedWith() {          // with (a as x, b as y):
        if (!at("(")) return false;
        int depth = 0;
        bool as = false;
        for (size_t k = p; k < toks.size() && toks[k].t != TT::Newline; k++) {
            if (toks[k].t == TT::Op && (toks[k].s == "(" || toks[k].s == "[" || toks[k].s == "{")) depth++;
            else if (toks[k].t == TT::Op && (toks[k].s == ")" || toks[k].s == "]" || toks[k].s == "}")) { if (--depth == 0) return as && k + 1 < toks.size() && toks[k + 1].t == TT::Op && toks[k + 1].s == ":"; }
            else if (depth == 1 && toks[k].t == TT::Name && toks[k].s == "as") as = true;
        }
        return false;
    }
    void withStmt(Block& out, bool async = false) {
        const char *ENTER = async ? "__aenter__" : "__enter__", *EXIT = async ? "__aexit__" : "__exit__";
        int l = next().line;     // with
        struct Item { EP mgr; EP target; };
        std::vector<Item> items;
        const bool paren = parenthesisedWith();
        if (paren) p++;
        do {
            if (paren && at(")")) break;
            Item it; it.mgr = expr();
            if (accept("as")) { it.target = expr(); checkTarget(it.target.get()); }
            items.push_back(std::move(it));
        } while (accept(","));
        if (paren) expect(")");
        Block body = block();
        for (size_t k = items.size(); k-- > 0;) {        // innermost manager wraps the body first
            std::string id = std::to_string(withCounter++);
            std::string m = "__with_m" + id, ok = "__with_ok" + id, ex = "__with_e" + id;
            Block wrapped;
            wrapped.push_back(assign(nameE(m, l), std::move(items[k].mgr), l));
            wrapped.push_back(assign(nameE(ok, l), std::make_unique<Expr>(EK::True, l), l));
            EP enter = awaitE(callMethod(m, ENTER, {}, l), async, l);
            if (items[k].target) wrapped.push_back(assign(std::move(items[k].target), std::move(enter), l));
            else { auto s = std::make_unique<Stmt>(SK::Expr, l); s->e = std::move(enter); wrapped.push_back(std::move(s)); }
            auto tr = std::make_unique<Stmt>(SK::Try, l);
            tr->body = std::move(body);
            Block handler;
            handler.push_back(assign(nameE(ok, l), std::make_unique<Expr>(EK::False, l), l));
            std::vector<EP> exArgs;
            { auto tc = std::make_unique<Expr>(EK::Call, l); tc->a = nameE("__type", l); tc->items.push_back(nameE(ex, l)); exArgs.push_back(std::move(tc)); }
            exArgs.push_back(nameE(ex, l));
            { auto tb = std::make_unique<Expr>(EK::Attr, l); tb->a = nameE(ex, l); tb->s = "__traceback__"; exArgs.push_back(std::move(tb)); }
            auto notExit = std::make_unique<Expr>(EK::Unary, l); notExit->s = "not"; notExit->a = awaitE(callMethod(m, EXIT, std::move(exArgs), l), async, l);
            auto ifs = std::make_unique<Stmt>(SK::If, l);
            Block re; re.push_back(std::make_unique<Stmt>(SK::Raise, l));
            ifs->conds.emplace_back(std::move(notExit), std::move(re));
            handler.push_back(std::move(ifs));
            tr->conds.emplace_back(nameE("__BaseException", l), std::move(handler));
            tr->names.push_back(ex);
            std::vector<EP> none3;
            for (int z = 0; z < 3; z++) none3.push_back(std::make_unique<Expr>(EK::Nil, l));
            auto fin = std::make_unique<Stmt>(SK::If, l);
            Block exitNormal;
            { auto s = std::make_unique<Stmt>(SK::Expr, l); s->e = awaitE(callMethod(m, EXIT, std::move(none3), l), async, l); exitNormal.push_back(std::move(s)); }
            fin->conds.emplace_back(nameE(ok, l), std::move(exitNormal));
            tr->fin.push_back(std::move(fin));
            wrapped.push_back(std::move(tr));
            body = std::move(wrapped);
        }
        for (auto& s : body) out.push_back(std::move(s));
    }

    // ---- match (soft keyword): `match <expr>:` NEWLINE INDENT `case` …
    bool isMatchStmt() {
        int depth = 0;
        size_t k = p + 1;
        if (toks[k].t == TT::Op && (toks[k].s == "=" || toks[k].s == "." || toks[k].s == ":=" || toks[k].s == ",")) return false;
        for (; k < toks.size() && toks[k].t != TT::Newline && toks[k].t != TT::Eof; k++) {
            if (toks[k].t == TT::Op && (toks[k].s == "(" || toks[k].s == "[" || toks[k].s == "{")) depth++;
            if (toks[k].t == TT::Op && (toks[k].s == ")" || toks[k].s == "]" || toks[k].s == "}")) depth--;
        }
        if (k < 2 || !(toks[k - 1].t == TT::Op && toks[k - 1].s == ":") || depth != 0) return false;
        return k + 2 < toks.size() && toks[k + 1].t == TT::Indent && toks[k + 2].t == TT::Name && toks[k + 2].s == "case";
    }

    // A pattern is turned into a condition expression on a "subject path" (subject, subject[0], subject["k"], subject.attr…).
    // Captures become `name := value` bindings evaluated as True, so the whole case is a plain if/elif chain.
    struct Path { std::vector<std::pair<int, std::string>> steps; };   // 0 index(int), 1 key(str-literal), 2 attr, 3 slice(from,to-from-end)
    std::string matchVar;
    EP pathExpr(const Path& path, int l) {
        EP e = nameE(matchVar, l);
        for (auto& [kind, v] : path.steps) {
            if (kind == 2) { auto a = std::make_unique<Expr>(EK::Attr, l); a->a = std::move(e); a->s = v; e = std::move(a); continue; }
            if (kind == 3) {        // slice "from:back" → e[from:len(e)-back]
                size_t c = v.find(':');
                int from = std::stoi(v.substr(0, c)), back = std::stoi(v.substr(c + 1));
                auto sl = std::make_unique<Expr>(EK::Slice, l);
                sl->a = std::move(e);
                sl->b = numE(from, l);
                if (back > 0) sl->c = numE(-back, l);
                e = std::move(sl);
                continue;
            }
            auto ix = std::make_unique<Expr>(EK::Index, l);
            ix->a = std::move(e);
            if (kind == 0) ix->b = numE(std::stoi(v), l);
            else if (kind == 4) ix->b = keyExpr(v, l);
            else { auto s = std::make_unique<Expr>(EK::Str, l); s->s = v; ix->b = std::move(s); }
            e = std::move(ix);
        }
        return e;
    }
    /** Key of a mapping pattern that is not a string: its text is parsed again wherever it is needed. */
    EP keyExpr(const std::string& text, int l) {
        Lexer lx(text);
        auto t2 = lx.lex();
        for (auto& t : t2) t.line = l;
        Parser sub(t2);
        return sub.expr();
    }
    static std::string numText(double v) { char b[40]; std::snprintf(b, sizeof b, "%.17g", v); return b; }
    EP numE(double v, int l) { auto e = std::make_unique<Expr>(EK::Num, l); e->num = v; return e; }
    EP andE(EP a, EP b, int l) { if (!a) return b; if (!b) return a; auto e = std::make_unique<Expr>(EK::And, l); e->a = std::move(a); e->b = std::move(b); return e; }
    EP callE(const char* fn, std::vector<EP> args, int l) { auto c = std::make_unique<Expr>(EK::Call, l); c->a = nameE(fn, l); c->items = std::move(args); return c; }
    EP cmpE(EP a, const char* op, EP b, int l) { auto e = std::make_unique<Expr>(EK::Compare, l); e->ops.push_back(op); e->items.push_back(std::move(a)); e->items.push_back(std::move(b)); return e; }
    EP bindE(const std::string& n, EP v, int l) { auto e = std::make_unique<Expr>(EK::Bind, l); e->s = n; e->a = std::move(v); e->num = 1; return e; }
    EP trueE(int l) { return std::make_unique<Expr>(EK::True, l); }

    // pattern parser returning the condition
    EP pattern(const Path& path) {
        Nest guard(*this, peek().line);
        EP c = orPattern(path);
        if (accept("as")) { int l = peek().line; c = andE(std::move(c), bindE(name(), pathExpr(path, l), l), l); }
        return c;
    }
    EP orPattern(const Path& path) {
        EP c = closedPattern(path);
        while (peek().t == TT::Op && peek().s == "|") {
            int l = next().line;
            auto o = std::make_unique<Expr>(EK::Or, l);
            o->a = std::move(c);
            o->b = closedPattern(path);
            c = std::move(o);
        }
        return c;
    }
    /** Items up to the closing token at this nesting level; true when there is a comma (also a trailing one). */
    bool patternItems(const char* close, int& n, int& starAt, int l) {
        int depth = 0;
        bool comma = false, fresh = true;
        for (size_t k = p; k < toks.size() && toks[k].t != TT::Newline && toks[k].t != TT::Eof; k++) {
            const bool op = toks[k].t == TT::Op;
            if (depth == 0 && (op || toks[k].t == TT::Name) && (toks[k].s == close || (*close == ':' && toks[k].t == TT::Name && toks[k].s == "if"))) break;
            if (fresh) {
                n++;
                fresh = false;
                if (op && toks[k].s == "*") { if (starAt >= 0) throw VxError("match: only one *name in a sequence pattern", l); starAt = n - 1; }
            }
            if (op && (toks[k].s == "(" || toks[k].s == "[" || toks[k].s == "{")) depth++;
            else if (op && (toks[k].s == ")" || toks[k].s == "]" || toks[k].s == "}")) { if (--depth < 0) break; }
            else if (op && depth == 0 && toks[k].s == ",") { comma = true; fresh = true; }
        }
        return comma;
    }
    EP seqPattern(const Path& path, const char* close, int l) {
        // collect sub-patterns, find *rest
        struct Item { bool star; std::string starName; size_t tokPos; };
        std::vector<Item> items;
        // count the items and find the star without parsing (nested patterns would be parsed 2^depth times)
        int n = 0, starAt = -1;
        patternItems(close, n, starAt, l);
        int after = starAt < 0 ? 0 : n - starAt - 1;
        EP cond = callE("__match_seq", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); a.push_back(numE(starAt < 0 ? n : n - 1, l)); a.push_back(std::make_unique<Expr>(starAt < 0 ? EK::False : EK::True, l)); return a; }(), l);
        int idx = 0;
        while (!at(close)) {
            if (accept("*")) {
                std::string nm = name();
                if (nm != "_") {
                    Path sp = path; sp.steps.push_back({3, std::to_string(idx) + ":" + std::to_string(after)});
                    EP lst = callE("__list", [&] { std::vector<EP> a; a.push_back(pathExpr(sp, l)); return a; }(), l);
                    cond = andE(std::move(cond), bindE(nm, std::move(lst), l), l);
                }
            } else {
                Path sp = path;
                if (starAt >= 0 && idx > starAt) sp.steps.push_back({0, std::to_string(-(n - idx))});
                else sp.steps.push_back({0, std::to_string(idx)});
                cond = andE(std::move(cond), pattern(sp), l);
            }
            idx++;
            if (!accept(",")) break;
            if (at("if")) break;
        }
        return cond;
    }
    struct matchVarGuard { Parser& ps; std::string saved; matchVarGuard(Parser& p_) : ps(p_), saved(p_.matchVar) {} ~matchVarGuard() { ps.matchVar = saved; } };
    EP literalCond(EP lit, const Path& path, int l) {
        bool ident = lit->k == EK::Nil || lit->k == EK::True || lit->k == EK::False;
        if (ident) {       // None/True/False compare by identity (type too): 1 does not match True
            return callE("__match_is", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); a.push_back(std::move(lit)); return a; }(), l);
        }
        return cmpE(pathExpr(path, l), "==", std::move(lit), l);
    }
    EP closedPattern(const Path& path) {
        const Tok& t = peek();
        int l = t.line;
        if (t.t == TT::Num || t.t == TT::Str || t.t == TT::Bytes || (t.t == TT::Op && t.s == "-") || at("None") || at("True") || at("False")) {
            EP lit = unaryLiteral();
            return literalCond(std::move(lit), path, l);
        }
        if (accept("(")) {
            if (accept(")")) return callE("__match_seq", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); a.push_back(numE(0, l)); a.push_back(std::make_unique<Expr>(EK::False, l)); return a; }(), l);
            int n = 0, star = -1;
            if (!patternItems(")", n, star, l) && star < 0) { EP inner = pattern(path); expect(")"); return inner; }     // parenthesised pattern
            EP c = seqPattern(path, ")", l);
            expect(")");
            return c;
        }
        if (accept("[")) { EP c = seqPattern(path, "]", l); expect("]"); return c; }
        if (accept("{")) {
            std::vector<std::pair<bool, std::string>> seen;
            EP cond = callE("__match_map", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); return a; }(), l);
            while (!at("}")) {
                if (accept("**")) {
                    std::string rest = name();
                    std::vector<EP> a;
                    a.push_back(pathExpr(path, l));
                    for (auto& [str, k] : seen) { if (str) { auto se = std::make_unique<Expr>(EK::Str, l); se->s = k; a.push_back(std::move(se)); } else a.push_back(keyExpr(k, l)); }
                    cond = andE(std::move(cond), bindE(rest, callE("__match_rest", std::move(a), l), l), l);
                }
                else {
                    const bool strKey = peek().t == TT::Str;
                    std::string key;
                    if (strKey) key = next().s;
                    else {
                        size_t from = p;
                        unaryLiteral();
                        while (accept(".")) name();
                        for (size_t k = from; k < p; k++) key += toks[k].t != TT::Num ? toks[k].s : toks[k].s == "0b" ? std::to_string((long long)toks[k].num) : toks[k].s == "j" ? numText(toks[k].num) + "j" : toks[k].s;
                    }
                    seen.push_back({strKey, key});
                    expect(":");
                    auto has = std::make_unique<Expr>(EK::Compare, l);
                    has->ops.push_back("in");
                    if (strKey) { auto k = std::make_unique<Expr>(EK::Str, l); k->s = key; has->items.push_back(std::move(k)); }
                    else has->items.push_back(keyExpr(key, l));
                    has->items.push_back(pathExpr(path, l));
                    Path sp = path; sp.steps.push_back({strKey ? 1 : 4, key});
                    cond = andE(andE(std::move(cond), std::move(has), l), pattern(sp), l);
                }
                if (!accept(",")) break;
            }
            expect("}");
            return cond;
        }
        if (t.t == TT::Name) {
            std::string first = name();
            std::string dotted = first;
            bool isDotted = false;
            while (at(".")) { p++; dotted += "." + name(); isDotted = true; }
            if (accept("(")) {         // class pattern: Point(x, y=0)
                EP cls = dottedExpr(dotted, l);
                EP cond = callE("__isinstance", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); a.push_back(dottedExpr(dotted, l)); return a; }(), l);
                int pos = 0;
                while (!at(")")) {
                    if (peek().t == TT::Name && peek(1).t == TT::Op && peek(1).s == "=") {
                        std::string attr = name(); p++;
                        Path sp = path; sp.steps.push_back({2, attr});
                        EP has = callE("__hasattr", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); auto s = std::make_unique<Expr>(EK::Str, l); s->s = attr; a.push_back(std::move(s)); return a; }(), l);
                        cond = andE(andE(std::move(cond), std::move(has), l), pattern(sp), l);
                    } else {
                        // positional: attribute named by Class.__match_args__[pos]
                        std::string attrVar = "__match_attr";
                        EP nameOf = callE("__match_arg", [&] { std::vector<EP> a; a.push_back(dottedExpr(dotted, l)); a.push_back(numE(pos, l)); return a; }(), l);
                        Path sp = path;
                        // value = getattr(subject_path, Class.__match_args__[pos])
                        std::string tmp = "__match_pos" + std::to_string(withCounter++);
                        EP val = callE("__match_get", [&] { std::vector<EP> a; a.push_back(pathExpr(path, l)); a.push_back(std::move(nameOf)); return a; }(), l);
                        cond = andE(std::move(cond), bindE(tmp, std::move(val), l), l);
                        std::string savedVar = matchVar;
                        matchVar = tmp;
                        Path root;
                        cond = andE(std::move(cond), pattern(root), l);
                        matchVar = savedVar;
                        pos++;
                    }
                    if (!accept(",")) break;
                }
                expect(")");
                (void)cls;
                return cond;
            }
            if (isDotted) return cmpE(pathExpr(path, l), "==", dottedExpr(dotted, l), l);      // value pattern
            if (first == "_") return trueE(l);                                                  // wildcard
            return bindE(first, pathExpr(path, l), l);                                          // capture
        }
        throw VxError("match: invalid pattern", l);
    }
    EP dottedExpr(const std::string& d, int l) {
        size_t s = 0, k;
        EP e;
        while (true) {
            k = d.find('.', s);
            std::string part = d.substr(s, k == std::string::npos ? std::string::npos : k - s);
            if (!e) e = nameE(part, l);
            else { auto a = std::make_unique<Expr>(EK::Attr, l); a->a = std::move(e); a->s = part; e = std::move(a); }
            if (k == std::string::npos) break;
            s = k + 1;
        }
        return e;
    }
    EP unaryLiteral() {
        int l = peek().line;
        bool neg = accept("-");
        EP e = atom();
        if (neg) {
            if (e->k != EK::Num && !(e->k == EK::Call && e->a && e->a->k == EK::Name && e->a->s == "complex")) throw VxError("match: '-' only before a number", l);
            auto u = std::make_unique<Expr>(EK::Unary, l); u->s = "-"; u->a = std::move(e); e = std::move(u);
        }
        // `case 1 - 2j`: a real number, a sign and an imaginary one
        if ((at("+") || at("-")) && peek(1).t == TT::Num && peek(1).s == "j" && (e->k == EK::Num || e->k == EK::Unary)) {
            auto sum = std::make_unique<Expr>(EK::Bin, l); sum->s = next().s; sum->a = std::move(e); sum->b = atom(); return sum;
        }
        while (peek().t == TT::Str && e->k == EK::Str) e->s += next().s;
        return e;
    }

    void matchStmt(Block& out) {
        int l = next().line;     // match
        EP subject = exprList();
        expect(":");
        if (peek().t != TT::Newline) throw VxError("match: expected a new line", l);
        p++;
        if (peek().t != TT::Indent) throw VxError("match: expected indented case blocks", l);
        p++;
        std::string var = "__match_s" + std::to_string(withCounter++);
        out.push_back(assign(nameE(var, l), std::move(subject), l));
        auto chain = std::make_unique<Stmt>(SK::If, l);
        while (at("case")) {
            int cl = next().line;
            matchVar = var;
            Path root;
            EP cond;
            // top level `case a, b:` is a sequence pattern without brackets
            int n = 0, star = -1;
            if (patternItems(":", n, star, cl) || star >= 0) cond = seqPattern(root, ":", cl);
            else cond = pattern(root);
            if (accept("if")) cond = andE(std::move(cond), expr(), cl);
            Block body = block();
            chain->conds.emplace_back(std::move(cond), std::move(body));
        }
        if (peek().t == TT::Dedent) p++;
        else if (peek().t != TT::Eof) throw VxError("match: only case blocks are allowed inside match", l);
        if (!chain->conds.empty()) out.push_back(std::move(chain));
    }

    SP compound() {
        Tok t = next();
        const bool async = t.s == "async";
        if (async) t = next();
        if (async && t.s == "for" && !asyncDepth) throw VxError("'async for' outside async function", t.line);
        if (t.s == "def") {
            auto s = std::make_unique<Stmt>(SK::Def, t.line);
            s->async = async;
            s->name = name();
            typeParamList(s->tparams);
            expect("(");
            s->params = params(")");
            expect(")");
            if (accept("->")) s->ann = expr();
            const int saved = asyncDepth;
            asyncDepth = async ? 1 : 0;
            s->body = block();
            asyncDepth = saved;
            return s;
        }
        if (t.s == "class") {
            auto s = std::make_unique<Stmt>(SK::Class, t.line);
            s->name = name();
            typeParamList(s->tparams);
            if (accept("(")) {          // bases (several allowed) and keyword arguments (metaclass=…, __init_subclass__ arguments)
                while (!at(")")) {
                    if (peek().t == TT::Name && peek(1).t == TT::Op && peek(1).s == "=") {
                        Param kw;
                        kw.name = next().s; p++;
                        kw.def = expr();
                        s->params.push_back(std::move(kw));
                    } else if (accept("**")) { Param kw; kw.name = ""; kw.star = 2; kw.def = expr(); s->params.push_back(std::move(kw)); }
                    else if (accept("*")) { auto st = std::make_unique<Expr>(EK::Star, t.line); st->a = expr(); s->targets.push_back(std::move(st)); }
                    else s->targets.push_back(expr());
                    if (!accept(",")) break;
                }
                expect(")");
            }
            s->body = block();
            return s;
        }
        if (t.s == "if") {
            auto s = std::make_unique<Stmt>(SK::If, t.line);
            EP c = expr();
            s->conds.emplace_back(std::move(c), block());
            while (true) {
                if (accept("elif")) { EP c2 = expr(); s->conds.emplace_back(std::move(c2), block()); continue; }
                if (accept("else")) s->orelse = block();
                break;
            }
            return s;
        }
        if (t.s == "while") {
            auto s = std::make_unique<Stmt>(SK::While, t.line);
            s->e = expr();
            s->body = block();
            if (accept("else")) s->orelse = block();
            return s;
        }
        if (t.s == "for") {
            auto s = std::make_unique<Stmt>(SK::For, t.line);
            s->async = async;
            s->e = targetList();
            expect("in");
            s->v = exprList();
            s->body = block();
            if (accept("else")) s->orelse = block();
            return s;
        }
        // try
        auto s = std::make_unique<Stmt>(SK::Try, t.line);
        s->body = block();
        bool group = false;
        while (accept("except")) {
            EP type;
            std::string nm;
            const bool star = accept("*");
            if (!s->conds.empty() && star != group) throw VxError("cannot have both 'except' and 'except*' on the same 'try'", t.line);
            group = star;
            if (star && at(":")) throw VxError("expected one or more exception types", t.line);
            if (!at(":")) {
                type = expr();
                if (at(",")) {              // except A, B:
                    auto tu = std::make_unique<Expr>(EK::Tuple, t.line);
                    tu->items.push_back(std::move(type));
                    while (accept(",")) tu->items.push_back(expr());
                    type = std::move(tu);
                }
                if (accept("as")) nm = name();
            }
            Block h = block();
            s->conds.emplace_back(std::move(type), std::move(h));
            s->names.push_back(nm);
        }
        if (group) groupHandlers(*s, t.line);
        if (accept("else")) {
            if (s->conds.empty()) throw VxError("'else' in try requires at least one except", t.line);
            s->orelse = block();
        }
        if (accept("finally")) s->fin = block();
        if (s->conds.empty() && s->fin.empty()) throw VxError("try requires except or finally", t.line);
        return s;
    }

    /** except* T as e: body  →  one except clause that splits the group and runs each matching body:
     *    except BaseException as $g:
     *        $rest = $g; $new = []
     *        ($m, $rest) = _split_group($rest, T)
     *        if $m is not None: try: { try: raise $m; except BaseException as e: body } except BaseException as $x: $new.append($x)
     *        _join_group($g, $rest, $new)        (raises what is left) */
    void groupHandlers(Stmt& s, int l) {
        const std::string id = std::to_string(withCounter++), g = "__eg_g" + id, rest = "__eg_rest" + id, made = "__eg_new" + id, m = "__eg_m" + id, x = "__eg_x" + id;
        Block out;
        out.push_back(assign(nameE(rest, l), nameE(g, l), l));
        out.push_back(assign(nameE(made, l), std::make_unique<Expr>(EK::List, l), l));
        for (size_t i = 0; i < s.conds.size(); i++) {
            auto pair = std::make_unique<Expr>(EK::Tuple, l);
            pair->items.push_back(nameE(m, l));
            pair->items.push_back(nameE(rest, l));
            std::vector<EP> a;
            a.push_back(nameE(rest, l));
            a.push_back(std::move(s.conds[i].first));
            out.push_back(assign(std::move(pair), callE("_split_group", std::move(a), l), l));
            auto inner = std::make_unique<Stmt>(SK::Try, l);
            auto r = std::make_unique<Stmt>(SK::Raise, l);
            r->e = nameE(m, l);
            inner->body.push_back(std::move(r));
            inner->conds.emplace_back(nameE("__BaseException", l), std::move(s.conds[i].second));
            inner->names.push_back(s.names[i]);
            auto outer = std::make_unique<Stmt>(SK::Try, l);
            outer->body.push_back(std::move(inner));
            std::vector<EP> ap;
            ap.push_back(nameE(x, l));
            Block add;
            auto as = std::make_unique<Stmt>(SK::Expr, l);
            as->e = callMethod(made, "append", std::move(ap), l);
            add.push_back(std::move(as));
            outer->conds.emplace_back(nameE("__BaseException", l), std::move(add));
            outer->names.push_back(x);
            auto cond = std::make_unique<Stmt>(SK::If, l);
            Block then;
            then.push_back(std::move(outer));
            cond->conds.emplace_back(cmpE(nameE(m, l), "is not", std::make_unique<Expr>(EK::Nil, l), l), std::move(then));
            out.push_back(std::move(cond));
        }
        std::vector<EP> a;
        a.push_back(nameE(g, l)); a.push_back(nameE(rest, l)); a.push_back(nameE(made, l));
        auto j = std::make_unique<Stmt>(SK::Expr, l);
        j->e = callE("_join_group", std::move(a), l);
        out.push_back(std::move(j));
        s.conds.clear();
        s.names.clear();
        s.conds.emplace_back(nameE("__BaseException", l), std::move(out));
        s.names.push_back(g);
    }

    std::vector<SP> pending;     // extra statements produced by one line (import a, b)
    void flushPending(Block& out) { for (auto& x : pending) out.push_back(std::move(x)); pending.clear(); }

    SP simple() {
        const Tok t = peek();
        if (t.t == TT::Name) {
            if (t.s == "return") {
                p++;
                auto s = std::make_unique<Stmt>(SK::Return, t.line);
                if (peek().t != TT::Newline && !at(";") && peek().t != TT::Dedent && peek().t != TT::Eof) s->e = exprList();
                return s;
            }
            if (t.s == "break") { p++; return std::make_unique<Stmt>(SK::Break, t.line); }
            if (t.s == "continue") { p++; return std::make_unique<Stmt>(SK::Continue, t.line); }
            if (t.s == "pass") { p++; return std::make_unique<Stmt>(SK::Pass, t.line); }
            if (t.s == "global" || t.s == "nonlocal") {
                p++;
                auto s = std::make_unique<Stmt>(SK::Global, t.line);
                s->op = t.s;
                s->names.push_back(name());
                while (accept(",")) s->names.push_back(name());
                return s;
            }
            if (t.s == "del") { p++; auto s = std::make_unique<Stmt>(SK::Del, t.line); s->e = exprList(); return s; }
            if (t.s == "assert") {     // assert cond[, message] → AssertionError
                p++;
                auto s = std::make_unique<Stmt>(SK::Assert, t.line);
                s->e = expr();
                if (accept(",")) s->v = expr();
                return s;
            }
            if (t.s == "raise") {
                p++;
                auto s = std::make_unique<Stmt>(SK::Raise, t.line);
                if (peek().t != TT::Newline && !at(";")) s->e = expr();
                if (s->e && accept("from")) s->v = expr();
                return s;
            }
            if (t.s == "import") {
                p++;
                auto s = std::make_unique<Stmt>(SK::Import, t.line);
                s->name = dotted();
                if (accept("as")) s->alias = name();
                while (accept(",")) {      // import a, b as c → separate import statements
                    auto more = std::make_unique<Stmt>(SK::Import, t.line);
                    more->name = dotted();
                    if (accept("as")) more->alias = name();
                    pending.push_back(std::move(more));
                }
                return s;
            }
            if (t.s == "from") {
                p++;
                auto s = std::make_unique<Stmt>(SK::Import, t.line);
                std::string dots;
                while (at(".") || at("...")) dots += next().s;         // from . import x, from ..pkg import y
                s->name = dots + (dots.empty() || !at("import") ? dotted() : "");
                expect("import");
                if (accept("*")) s->names.push_back("*");
                else {
                    bool paren = accept("(");
                    // "x as y" is stored as "x\x01y"
                    auto one = [&] { std::string n = name(); if (accept("as")) n += "\x01" + name(); s->names.push_back(n); };
                    one();
                    while (accept(",")) { if (at(")")) break; one(); }
                    if (paren) expect(")");
                }
                return s;
            }
        }
        EP e = exprList();
        if (at("=")) {
            auto s = std::make_unique<Stmt>(SK::Assign, t.line);
            checkTarget(e.get());
            s->targets.push_back(std::move(e));
            while (accept("=")) {
                EP v = exprList();
                if (at("=")) { checkTarget(v.get()); s->targets.push_back(std::move(v)); }
                else s->v = std::move(v);
            }
            return s;
        }
        if (peek().t == TT::Op) {
            static const std::set<std::string> aug = {"+=", "-=", "*=", "/=", "%=", "//=", "**=", "&=", "|=", "^=", "<<=", ">>=", "@="};
            if (aug.count(peek().s)) {
                auto s = std::make_unique<Stmt>(SK::Aug, t.line);
                std::string o = next().s;
                s->op = o.substr(0, o.size() - 1);
                checkTarget(e.get());
                s->e = std::move(e);
                s->v = exprList();
                return s;
            }
            if (peek().s == ":") {   // adnotacja typu: x: int = 5
                p++;
                size_t from = p;
                EP type = expr();
                std::string ann;                    // the text stands in for a type that cannot be evaluated
                for (size_t k = from; k < p; k++) ann += (k > from && toks[k].t == TT::Name && toks[k - 1].t == TT::Name ? " " : "") + (toks[k].t == TT::Str ? "'" + toks[k].s + "'" : toks[k].s);
                if (accept("=")) {
                    auto s = std::make_unique<Stmt>(SK::Assign, t.line);
                    s->op = ann;
                    s->ann = std::move(type);
                    s->targets.push_back(std::move(e));
                    s->v = exprList();
                    return s;
                }
                auto s = std::make_unique<Stmt>(SK::Pass, t.line);
                s->op = ann;
                s->ann = std::move(type);
                s->e = std::move(e);
                return s;
            }
        }
        auto s = std::make_unique<Stmt>(SK::Expr, t.line);
        s->e = std::move(e);
        return s;
    }

    std::string dotted() { std::string s = name(); while (accept(".")) s += "." + name(); return s; }

    void checkTarget(Expr* e) {
        switch (e->k) {
            case EK::Name: case EK::Index: case EK::Attr: case EK::Slice: return;
            case EK::List: case EK::Tuple: {
                int stars = 0;
                for (auto& x : e->items) {
                    if (x->k == EK::Star) { if (++stars > 1) throw VxError("Multiple starred expressions in assignment", e->line); checkTarget(x->a.get()); }
                    else checkTarget(x.get());
                }
                return;
            }
            case EK::Star: throw VxError("A starred assignment target must be in a list or tuple", e->line);
            default: throw VxError("Cannot assign to this expression", e->line);
        }
    }

    EP targetList() {
        int l = peek().line;
        auto one = [&]() -> EP {
            if (!at("*")) return postfix();
            auto s = std::make_unique<Expr>(EK::Star, next().line);
            s->a = postfix();
            return s;
        };
        EP first = one();
        if (!at(",")) return first;
        auto t = std::make_unique<Expr>(EK::Tuple, l);
        t->items.push_back(std::move(first));
        while (accept(",")) { if (at("in")) break; t->items.push_back(one()); }
        checkTarget(t.get());
        return t;
    }

    std::vector<Param> params(const char* close) {
        std::vector<Param> ps;
        while (!at(close)) {
            if (accept("/")) { for (auto& q : ps) q.posOnly = true; if (!accept(",")) break; continue; }
            int star = accept("**") ? 2 : accept("*") ? 1 : 0;
            if (star == 1 && at(",")) { p++; Param b; b.star = 3; ps.push_back(std::move(b)); continue; }
            Param pr;
            pr.star = star;
            pr.name = name();
            if (std::string(close) != ":" && accept(":")) pr.ann = starExpr();
            if (accept("=")) pr.def = expr();
            ps.push_back(std::move(pr));
            if (!accept(",")) break;
        }
        return ps;
    }

    EP exprList() {
        int l = peek().line;
        EP first = starExpr();
        if (!at(",")) { if (first->k == EK::Star) throw VxError("Can't use a starred expression here", l); return first; }
        auto t = std::make_unique<Expr>(EK::Tuple, l);
        t->items.push_back(std::move(first));
        while (accept(",")) {
            if (peek().t == TT::Newline || peek().t == TT::Eof || at("=") || at(")") || at(":") || at(";") || at("]")) break;
            t->items.push_back(starExpr());
        }
        return t;
    }

    EP ternary() {
        EP a = orE();
        if (at("if")) {
            int l = next().line;
            auto e = std::make_unique<Expr>(EK::Cond, l);
            e->c = orE();
            expect("else");
            e->a = std::move(a);
            e->b = expr();
            return e;
        }
        return a;
    }

    EP orE() {
        EP a = andE();
        while (at("or")) { int l = next().line; auto e = std::make_unique<Expr>(EK::Or, l); e->a = std::move(a); e->b = andE(); grow(e); a = std::move(e); }
        return a;
    }
    EP andE() {
        EP a = notE();
        while (at("and")) { int l = next().line; auto e = std::make_unique<Expr>(EK::And, l); e->a = std::move(a); e->b = notE(); grow(e); a = std::move(e); }
        return a;
    }
    EP notE() {
        if (at("not")) { Nest guard(*this, peek().line); int l = next().line; auto e = std::make_unique<Expr>(EK::Unary, l); e->s = "not"; e->a = notE(); return e; }
        return compare();
    }

    EP compare() {
        int l = peek().line;
        EP first = bitOr();
        std::vector<std::string> ops;
        std::vector<EP> items;
        items.push_back(std::move(first));
        while (true) {
            std::string op;
            const Tok& t = peek();
            if (t.t == TT::Op && (t.s == "<" || t.s == ">" || t.s == "<=" || t.s == ">=" || t.s == "==" || t.s == "!=")) { op = t.s; p++; }
            else if (at("in")) { p++; op = "in"; }
            else if (at("not") && peek(1).s == "in") { p += 2; op = "not in"; }
            else if (at("is")) { p++; op = accept("not") ? "is not" : "is"; }
            else break;
            ops.push_back(op);
            items.push_back(bitOr());
        }
        if (ops.empty()) return std::move(items[0]);
        auto e = std::make_unique<Expr>(EK::Compare, l);
        e->ops = ops;
        e->items = std::move(items);
        return e;
    }

    EP bin(const char* op, EP a, EP b, int l) {
        auto e = std::make_unique<Expr>(EK::Bin, l);
        e->s = op; e->a = std::move(a); e->b = std::move(b);
        grow(e);
        return e;
    }
    static int depthOf(Expr* e) {
        if (!e) return 0;
        if (e->depth) return e->depth;
        int d = 0;
        for (Expr* x : {e->a.get(), e->b.get(), e->c.get(), e->starArgs.get(), e->starKw.get()}) d = std::max(d, depthOf(x));
        for (auto* v : {&e->items, &e->items2, &e->specs}) for (auto& x : *v) d = std::max(d, depthOf(x.get()));
        for (auto& f : e->fors) { d = std::max(d, std::max(depthOf(f.src.get()), depthOf(f.target.get()))); for (auto& x : f.ifs) d = std::max(d, depthOf(x.get())); }
        for (auto& q : e->params) d = std::max(d, depthOf(q.def.get()));
        return e->depth = d + 1;
    }
    /** Called for every step of a chain that is parsed in a loop. */
    static void grow(EP& e) { if (depthOf(e.get()) > 1000) throw VxError("Expression too long (more than 1000 operators or calls in a chain)", e->line); }

    EP bitOr() {
        EP a = bitXor();
        while (peek().t == TT::Op && peek().s == "|") { Tok t = next(); a = bin("|", std::move(a), bitXor(), t.line); }
        return a;
    }
    EP bitXor() {
        EP a = bitAnd();
        while (peek().t == TT::Op && peek().s == "^") { Tok t = next(); a = bin("^", std::move(a), bitAnd(), t.line); }
        return a;
    }
    EP bitAnd() {
        EP a = shift();
        while (peek().t == TT::Op && peek().s == "&") { Tok t = next(); a = bin("&", std::move(a), shift(), t.line); }
        return a;
    }
    EP shift() {
        EP a = arith();
        while (peek().t == TT::Op && (peek().s == "<<" || peek().s == ">>")) { Tok t = next(); a = bin(t.s.c_str(), std::move(a), arith(), t.line); }
        return a;
    }

    EP arith() {
        EP a = term();
        while (peek().t == TT::Op && (peek().s == "+" || peek().s == "-")) { Tok t = next(); a = bin(t.s.c_str(), std::move(a), term(), t.line); }
        return a;
    }
    EP term() {
        EP a = unary();
        while (peek().t == TT::Op && (peek().s == "*" || peek().s == "/" || peek().s == "//" || peek().s == "%" || peek().s == "@")) {
            Tok t = next();
            a = bin(t.s.c_str(), std::move(a), unary(), t.line);
        }
        return a;
    }
    EP unary() {
        Nest guard(*this, peek().line);
        if (peek().t == TT::Op && (peek().s == "-" || peek().s == "+" || peek().s == "~")) {
            Tok t = next();
            auto e = std::make_unique<Expr>(EK::Unary, t.line);
            e->s = t.s; e->a = unary();
            return e;
        }
        return power();
    }
    EP power() {
        EP a = postfix();
        if (peek().t == TT::Op && peek().s == "**") { Tok t = next(); return bin("**", std::move(a), unary(), t.line); }
        return a;
    }

    EP postfix() {
        if (asyncDepth && at("await")) {
            Nest guard(*this, peek().line);
            auto e = std::make_unique<Expr>(EK::Await, next().line);
            e->a = postfix();
            return e;
        }
        EP e = atom();
        while (peek().t == TT::Op) {
            Tok t = peek();
            if (t.s == "(") {
                p++;
                auto c = std::make_unique<Expr>(EK::Call, t.line);
                c->a = std::move(e);
                while (!at(")")) {
                    if (accept("**")) { c->ops.push_back("**"); c->items2.push_back(expr()); }
                    else if (accept("*")) {
                        if (!c->ops.empty() && c->ops.back() == "**") throw VxError("Iterable argument unpacking follows keyword argument unpacking", t.line);
                        auto s = std::make_unique<Expr>(EK::Star, t.line); s->a = expr(); c->items.push_back(std::move(s));
                    }
                    else if (peek().t == TT::Name && peek(1).t == TT::Op && peek(1).s == "=") {
                        c->ops.push_back(next().s); p++;
                        c->items2.push_back(expr());
                    } else {
                        if (!c->ops.empty()) throw VxError("Positional argument follows keyword argument", t.line);
                        EP a = expr();
                        if (atFor()) a = comprehension(EK::GenExp, std::move(a), t.line, nullptr);
                        c->items.push_back(std::move(a));
                    }
                    if (!accept(",")) break;
                }
                expect(")");
                // the common shapes f(a, *rest) and f(k=1, **d) have their own short code path
                int stars = 0, dstars = 0;
                for (auto& x : c->items) stars += x->k == EK::Star;
                for (auto& o : c->ops) dstars += o == "**";
                if (stars <= 1 && dstars <= 1 && stars + dstars > 0 && (!stars || c->items.back()->k == EK::Star) && (!dstars || c->ops.back() == "**")) {
                    if (stars) { c->starArgs = std::move(c->items.back()->a); c->items.pop_back(); }
                    if (dstars) { c->starKw = std::move(c->items2.back()); c->items2.pop_back(); c->ops.pop_back(); }
                }
                e = std::move(c);
            } else if (t.s == "[") {
                p++;
                auto part = [&]() -> EP {               // value or lo:hi:step
                    EP lo;
                    if (!at(":")) lo = starExpr();
                    if (!at(":")) return lo;
                    auto s = std::make_unique<Expr>(EK::Slice, next().line);
                    s->b = std::move(lo);
                    if (!at("]") && !at(":") && !at(",")) s->c = expr();
                    if (accept(":") && !at("]") && !at(",")) s->starArgs = expr();
                    return s;
                };
                EP first = part();
                if (at(",") || first->k == EK::Star) {
                    auto tu = std::make_unique<Expr>(EK::Tuple, t.line);
                    tu->items.push_back(std::move(first));
                    while (accept(",")) { if (at("]")) break; tu->items.push_back(part()); }
                    first = std::move(tu);
                }
                expect("]");
                if (first->k == EK::Slice && !first->a) { first->a = std::move(e); first->line = t.line; e = std::move(first); grow(e); continue; }
                auto ix = std::make_unique<Expr>(EK::Index, t.line);
                ix->a = std::move(e); ix->b = std::move(first);
                e = std::move(ix);
            } else if (t.s == ".") {
                p++;
                auto at = std::make_unique<Expr>(EK::Attr, t.line);
                at->a = std::move(e);
                at->s = name();
                e = std::move(at);
            } else break;
            grow(e);
        }
        return e;
    }

    bool atFor() { return at("for") || (at("async") && peek(1).t == TT::Name && peek(1).s == "for"); }
    EP comprehension(EK kind, EP e, int l, EP key) {
        auto c = std::make_unique<Expr>(kind, l);
        const int savedAsync = asyncDepth;
        while (atFor()) {
            CompFor f;
            f.async = accept("async");
            if (f.async && !asyncDepth && kind != EK::GenExp) throw VxError("asynchronous comprehension outside of an asynchronous function", l);
            p++;
            f.target = targetList();
            checkTarget(f.target.get());
            expect("in");
            f.src = orE();
            if (kind == EK::GenExp) asyncDepth = 1;             // a generator with await in it becomes an asynchronous one, in any function
            while (accept("if")) f.ifs.push_back(condNoTernary());
            asyncDepth = savedAsync;
            c->fors.push_back(std::move(f));
            if (c->fors.size() > 20) throw VxError("Too many nested loops in a comprehension", l);
        }
        c->a = std::move(e);
        c->b = std::move(key);
        return c;
    }
    EP condNoTernary() {        // `if (n := f(x))` is parsed by expr() inside its parentheses
        return at("lambda") ? expr() : orE();
    }

    /** Adjacent string literals, any mix of plain and f-strings: "a" f"{b}" 'c'. */
    EP strings(const Tok& first) {
        EP e;
        auto add = [&](const Tok& t) {
            if (t.t == TT::Str && (!e || e->k == EK::Str)) {
                if (!e) e = std::make_unique<Expr>(EK::Str, t.line);
                e->s += t.s;
                return;
            }
            EP part;
            if (t.t == TT::FStr) part = fstring(*t.parts, t.line);
            else { part = std::make_unique<Expr>(EK::FStr, t.line); part->texts.push_back(t.s); }
            if (!e) { e = std::move(part); return; }
            if (e->k == EK::Str) { part->texts[0] = e->s + part->texts[0]; e = std::move(part); return; }
            e->texts.back() += part->texts[0];
            for (size_t k = 0; k < part->items.size(); k++) {
                e->items.push_back(std::move(part->items[k]));
                e->fmts.push_back(part->fmts[k]);
                e->specs.push_back(std::move(part->specs[k]));
                e->convs += part->convs[k];
                e->texts.push_back(part->texts[k + 1]);
            }
        };
        add(first);
        while (peek().t == TT::Str || peek().t == TT::FStr) { Tok t = next(); add(t); }
        return e;
    }

    EP atom() {
        Tok t = next();
        switch (t.t) {
            case TT::Num: {
                if (t.s == "j") { std::vector<EP> a; a.push_back(numE(0, t.line)); a.push_back(numE(t.num, t.line)); return callE("complex", std::move(a), t.line); }
                auto e = std::make_unique<Expr>(EK::Num, t.line); e->num = t.num; e->isFloat = t.isFloat; if (t.s.rfind("0x", 0) != 0 && t.s.rfind("0b", 0) != 0) e->s = t.s; return e; }
            case TT::Str: case TT::FStr: return strings(t);
            case TT::Bytes: {
                auto e = std::make_unique<Expr>(EK::Bytes, t.line);
                e->s = t.s;
                while (peek().t == TT::Bytes) e->s += next().s;
                return e;
            }
            case TT::Name:
                if (t.s == "None") return std::make_unique<Expr>(EK::Nil, t.line);
                if (t.s == "True") return std::make_unique<Expr>(EK::True, t.line);
                if (t.s == "False") return std::make_unique<Expr>(EK::False, t.line);
                if (KEYWORDS.count(t.s)) throw VxError("Unexpected keyword '" + t.s + "'", t.line);
                { auto e = std::make_unique<Expr>(EK::Name, t.line); e->s = t.s; return e; }
            case TT::Op:
                if (t.s == "...") return nameE("Ellipsis", t.line);
                if (t.s == "(") {
                    if (accept(")")) return std::make_unique<Expr>(EK::Tuple, t.line);
                    EP e = starExpr();
                    if (atFor()) { EP c = comprehension(EK::GenExp, std::move(e), t.line, nullptr); expect(")"); return c; }
                    if (at(",")) {
                        auto tu = std::make_unique<Expr>(EK::Tuple, t.line);
                        tu->items.push_back(std::move(e));
                        while (accept(",")) { if (at(")")) break; tu->items.push_back(starExpr()); }
                        expect(")");
                        return tu;
                    }
                    expect(")");
                    if (e->k == EK::Star) throw VxError("Can't use a starred expression here", t.line);
                    return e;
                }
                if (t.s == "[") {
                    auto l = std::make_unique<Expr>(EK::List, t.line);
                    if (accept("]")) return l;
                    EP first = starExpr();
                    if (atFor()) { EP c = comprehension(EK::ListComp, std::move(first), t.line, nullptr); expect("]"); return c; }
                    l->items.push_back(std::move(first));
                    while (accept(",")) { if (at("]")) break; l->items.push_back(starExpr()); }
                    expect("]");
                    return l;
                }
                if (t.s == "{") {
                    auto d = std::make_unique<Expr>(EK::Dict, t.line);
                    if (accept("}")) return d;
                    bool dict = at("**");
                    EP k;
                    if (!dict) { k = starExpr(); dict = at(":"); }
                    if (!dict) {     // set: {a, b, c} or {x for x in …}
                        if (atFor()) { EP c = comprehension(EK::SetComp, std::move(k), t.line, nullptr); expect("}"); return c; }
                        auto st = std::make_unique<Expr>(EK::Set, t.line);
                        st->items.push_back(std::move(k));
                        while (accept(",")) { if (at("}")) break; st->items.push_back(starExpr()); }
                        expect("}");
                        return st;
                    }
                    // a null key marks **mapping
                    auto entry = [&](EP key) {
                        if (!key && accept("**")) { d->items2.push_back(nullptr); d->items.push_back(bitOr()); return; }
                        if (!key) key = expr();
                        expect(":");
                        d->items2.push_back(std::move(key));
                        d->items.push_back(expr());
                    };
                    entry(std::move(k));
                    if (atFor()) {
                        if (!d->items2[0]) throw VxError("Dict unpacking cannot be used in a dict comprehension", t.line);
                        EP c = comprehension(EK::DictComp, std::move(d->items[0]), t.line, std::move(d->items2[0]));
                        expect("}");
                        return c;
                    }
                    while (accept(",")) { if (at("}")) break; entry(nullptr); }
                    expect("}");
                    return d;
                }
                break;
            default: break;
        }
        throw VxError("Unexpected '" + describe(t) + "'", t.line);
    }

    EP fstring(const std::vector<FPart>& parts, int line) {
        Nest guard(*this, line);
        auto e = std::make_unique<Expr>(EK::FStr, line);
        std::string sb;
        for (auto& p : parts) {
            if (!p.field) { sb += p.text; continue; }
            const std::string& inner = p.text;
            std::string code = inner, fmt;
            char conv = 0;
            bool hasFmt = false;
            int d = 0;
            std::vector<std::pair<size_t, size_t>> comments;
            for (size_t k = 0; k < inner.size(); k++) {
                const char ch = inner[k];
                if (ch == '"' || ch == '\'') { k = Lexer::skipString(inner, k, Lexer::isFQuote(inner, k, 0), line, 0) - 1; continue; }
                if (ch == '#') { const size_t from = k; while (k + 1 < inner.size() && inner[k + 1] != '\n') k++; comments.push_back({from, k + 1}); continue; }
                if (ch == '(' || ch == '[' || ch == '{') d++;
                if (ch == ')' || ch == ']' || ch == '}') d--;
                if (ch == '!' && d == 0 && k + 1 < inner.size() && inner[k + 1] != '=') {
                    conv = inner[k + 1];
                    size_t after = k + 2;
                    while (after < inner.size() && inner[after] == ' ') after++;
                    if ((conv != 'r' && conv != 's' && conv != 'a') || (after < inner.size() && inner[after] != ':')) throw VxError("f-string: invalid conversion (use !r, !s or !a)", line);
                    code = inner.substr(0, k);
                    if (after < inner.size()) { fmt = inner.substr(after + 1); hasFmt = true; }
                    break;
                }
                if (ch == ':' && d == 0) { code = inner.substr(0, k); fmt = inner.substr(k + 1); hasFmt = true; break; }
            }
            for (size_t k = comments.size(); k-- > 0;) if (comments[k].second <= code.size()) code.erase(comments[k].first, comments[k].second - comments[k].first);
            // f"{x = }": the text of the expression, then its repr
            size_t last = code.find_last_not_of(" \t\n");
            if (last != std::string::npos && code[last] == '=' && !(last && std::string_view("=!<>").find(code[last - 1]) != std::string_view::npos)) {
                sb += code;
                code.resize(last);
                if (!conv && !hasFmt) conv = 'r';
            }
            if (code.find_first_not_of(" \t\n") == std::string::npos) throw VxError("f-string: empty expression not allowed", line);
            Lexer lx(code = "(" + code + "\n)");         // parentheses: line breaks inside a field are fine; the last one ends a comment
            auto toks2 = lx.lex();
            for (auto& t2 : toks2) t2.line += p.line - 1;
            Parser sub(toks2);
            sub.nest = nest;
            sub.asyncDepth = asyncDepth;
            e->texts.push_back(sb); sb.clear();
            e->items.push_back(sub.expr());
            if (sub.peek().t != TT::Newline) throw VxError("f-string: invalid expression '" + code.substr(1, code.size() - 3) + "'", line);
            e->convs += conv;
            EP spec;
            if (hasFmt) {
                auto fp = Lexer(fmt).format(p.line);
                if (fp->size() == 1) fmt = (*fp)[0].text;
                else spec = fstring(*fp, line);
            }
            e->fmts.push_back(spec ? "" : fmt);
            e->specs.push_back(std::move(spec));
        }
        e->texts.push_back(sb);    // closing text (texts has one element more than items)
        return e;
    }
};

Block parseVx(const std::string& text) {
    std::string clean;
    const std::string* src = &text;
    if (text.find('\r') != std::string::npos || text.rfind("\xEF\xBB\xBF", 0) == 0) {        // Windows line ends, byte order mark
        for (size_t i = text.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0; i < text.size(); i++) {
            if (text[i] != '\r') clean += text[i];
            else if (i + 1 >= text.size() || text[i + 1] != '\n') clean += '\n';
        }
        src = &clean;
    }
    Lexer lx(*src);
    Parser p(lx.lex());
    return p.program();
}

}  // namespace vx
