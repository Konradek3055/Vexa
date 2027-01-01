#include "bundle.h"

#include <functional>
#include <vector>

namespace vxe::bundle {

namespace {

// ---- protocol buffers, as far as a manifest needs them: a message is a list of numbered fields
struct Field { uint32_t number = 0; int wire = 2; uint64_t value = 0; std::string bytes; };
using Message = std::vector<Field>;

bool varint(const std::string& s, size_t& at, uint64_t& v) { v = 0; for (int shift = 0; at < s.size() && shift < 64; shift += 7) { const uint8_t b = (uint8_t)s[at++]; v |= (uint64_t)(b & 127) << shift; if (!(b & 128)) return true; } return false; }
bool parse(const std::string& s, Message& m) {
    m.clear();
    for (size_t at = 0; at < s.size();) {
        uint64_t key = 0, n = 0;
        Field f;
        if (!varint(s, at, key)) return false;
        f.number = (uint32_t)(key >> 3); f.wire = (int)(key & 7);
        if (f.wire == 0) { if (!varint(s, at, f.value)) return false; }
        else if (f.wire == 2) { if (!varint(s, at, n) || n > s.size() - at) return false; f.bytes = s.substr(at, (size_t)n); at += (size_t)n; }
        else if (f.wire == 5 || f.wire == 1) { const size_t k = f.wire == 5 ? 4 : 8; if (k > s.size() - at) return false; f.bytes = s.substr(at, k); at += k; }
        else return false;
        m.push_back(std::move(f));
    }
    return true;
}
std::string number(uint64_t v) { std::string o; do { o += (char)((v & 127) | (v > 127 ? 128 : 0)); v >>= 7; } while (v); return o; }
std::string text(uint32_t n, const std::string& s) { return number(n << 3 | 2) + number(s.size()) + s; }
std::string value(uint32_t n, uint64_t v) { return number(n << 3) + number(v); }
std::string write(const Message& m) {
    std::string o;
    for (const Field& f : m) o += f.wire == 0 ? value(f.number, f.value) : f.wire == 2 ? text(f.number, f.bytes) : number(f.number << 3 | (uint32_t)f.wire) + f.bytes;
    return o;
}
std::string get(const Message& m, uint32_t n) { for (const Field& f : m) if (f.number == n && f.wire == 2) return f.bytes; return ""; }

// Resources.proto of aapt2: XmlNode { element = 1, text = 2, source = 3 }, XmlElement { namespaces = 1, uri = 2, name = 3, attributes = 4, children = 5 },
// XmlAttribute { uri = 1, name = 2, value = 3, source = 4, resource = 5, compiled = 6 }, Item { ref = 1, … prim = 7 }, Primitive { decimal = 6, hex = 7, boolean = 8 }
enum Kind { Text, Decimal, Boolean };
std::string attribute(const std::string& uri, const std::string& name, const std::string& v, uint32_t resource = 0) { return (uri.empty() ? "" : text(1, uri)) + text(2, name) + text(3, v) + (resource ? value(5, resource) : ""); }

/** "android:name" and its value in an element; `change` may alter the attribute or return false to leave it. */
Message* find(std::vector<Message>& all, const char* name) { for (Message& a : all) if (get(a, 2) == name) return &a; return nullptr; }
void put(Message& a, Kind kind, const std::string& v, uint64_t n = 0) {
    Message r;
    for (const Field& f : a) if (f.number != 3 && f.number != 6) r.push_back(f);
    r.push_back({3, 2, 0, v});
    if (kind != Text) r.push_back({6, 2, 0, text(7, value(kind == Decimal ? 6 : 8, n))});
    a = r;
}

}  // namespace

std::string manifest(const std::string& proto, const Values& v, std::string& err) {
    bool named = false, shown = false, good = true;
    std::string icon;                                       // the compiled item of the picture of the game
    // the picture stands in an element inside of the application: it is looked for first
    const std::function<std::string(const std::string&, int)> walk = [&](const std::string& node, int pass) -> std::string {
        Message n, e;
        if (!parse(node, n)) { good = false; return ""; }
        const std::string element = get(n, 1);
        if (element.empty()) return node;
        if (!parse(element, e)) { good = false; return ""; }
        const std::string name = get(e, 3);
        std::vector<Message> attrs;
        for (const Field& f : e) if (f.number == 4) { Message a; if (!parse(f.bytes, a)) { good = false; return ""; } attrs.push_back(a); }
        const auto of = [&](const char* k) { const Message* a = find(attrs, k); return a ? get(*a, 3) : std::string(); };
        if (name == "meta-data" && of("name") == "vexa.game_icon") { if (const Message* a = find(attrs, "resource")) icon = get(*a, 6); return ""; }
        if (name == "uses-permission" && !(v.internet && of("name") == "android.permission.INTERNET")) return "";
        if (pass) {
            const auto set = [&](const char* k, Kind kind, const std::string& s, uint64_t x = 0) { Message* a = find(attrs, k); if (a) put(*a, kind, s, x); return a != nullptr; };
            if (name == "manifest") { named = set("package", Text, v.package); set("versionName", Text, v.version); set("versionCode", Decimal, std::to_string(v.code), (uint64_t)v.code); }
            else if (name == "application") {
                shown = set("label", Text, v.title);
                set("isGame", Boolean, "true", 1);
                set("appCategory", Decimal, "0", 0);
                if (Message* a = find(attrs, "icon"); a && !icon.empty()) { Message r; for (const Field& f : *a) r.push_back(f.number == 6 ? Field{6, 2, 0, icon} : f.number == 3 ? Field{3, 2, 0, "@mipmap/game"} : f); *a = r; }
            } else if (name == "activity") { const int t = v.turn == 1 ? 6 : v.turn == 2 ? 7 : 10; set("screenOrientation", Decimal, std::to_string(t), (uint64_t)t); }
        }
        Message r;
        size_t at = 0;
        for (Field& f : e) {
            if (f.number == 4) f.bytes = write(attrs[at++]);
            else if (f.number == 5) { f.bytes = walk(f.bytes, pass); if (f.bytes.empty()) continue; }
            r.push_back(f);
        }
        for (Field& f : n) if (f.number == 1) f.bytes = write(r);
        return write(n);
    };
    walk(proto, 0);
    const std::string out = walk(proto, 1);
    if (!good || !named || !shown || icon.empty()) { err = "The player for Android is damaged"; return ""; }
    return out;
}

std::string packManifest(const std::string& package, const std::string& pack) {
    const std::string D = "http://schemas.android.com/apk/distribution";
    const auto node = [](const std::string& uri, const std::string& name, const std::string& attrs, const std::string& children, const std::string& spaces = "") { return text(1, spaces + (uri.empty() ? "" : text(2, uri)) + text(3, name) + attrs + children); };
    const std::string install = node(D, "delivery", "", text(5, node(D, "install-time", "", ""))), fusing = node(D, "fusing", text(4, attribute(D, "include", "true") + text(6, text(7, value(8, 1)))), "");
    return node("", "manifest", text(4, attribute("", "package", package)) + text(4, attribute("", "split", pack)),
                text(5, node(D, "module", text(4, attribute(D, "type", "asset-pack")), text(5, install) + text(5, fusing))), text(1, text(1, "dist") + text(2, D)));
}

std::string config() { return text(1, text(2, "1.18.1")) + text(3, text(1, "assets/game/**")); }

namespace {
std::string base64(const std::string& s) {
    static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < s.size(); i += 3) {
        const uint32_t v = (uint32_t)(uint8_t)s[i] << 16 | (i + 1 < s.size() ? (uint32_t)(uint8_t)s[i + 1] << 8 : 0) | (i + 2 < s.size() ? (uint8_t)s[i + 2] : 0);
        o += B[v >> 18]; o += B[v >> 12 & 63]; o += i + 1 < s.size() ? B[v >> 6 & 63] : '='; o += i + 2 < s.size() ? B[v & 63] : '=';
    }
    return o;
}
/** A line of a JAR manifest has at most 72 bytes; the rest goes on after a space. */
std::string line(const std::string& s) { std::string o; for (size_t i = 0; i < s.size();) { const size_t n = i ? 69 : 70; o += (i ? " " : "") + s.substr(i, n) + "\r\n"; i += n; } return o; }
}  // namespace

void Writer::add(const std::string& name, const std::string& data, bool pack) { add(name, ZipWriter::packed(data, pack), sign::sha256(data)); }
void Writer::add(const std::string& name, const ZipWriter::Packed& p, const std::string& digest) {
    z.add(name, p);
    list += line("Name: " + name) + line("SHA-256-Digest: " + base64(digest)) + "\r\n";
}
std::string Writer::finish(const sign::Key& k) {
    const std::string all = "Manifest-Version: 1.0\r\nCreated-By: Vexa\r\n\r\n" + list, sf = "Signature-Version: 1.0\r\nSHA-256-Digest-Manifest: " + base64(sign::sha256(all)) + "\r\nCreated-By: Vexa\r\n\r\n", p7 = sign::pkcs7(k, sf);
    if (p7.empty()) return "An app bundle needs an RSA key";
    z.add("META-INF/MANIFEST.MF", all, true);
    z.add("META-INF/VEXA.SF", sf, true);
    z.add("META-INF/VEXA.RSA", p7, true);
    z.finish();
    return z.error;
}

}  // namespace vxe::bundle
