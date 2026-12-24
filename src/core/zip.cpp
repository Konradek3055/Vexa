#include "zip.h"

#include <algorithm>
#include <filesystem>

namespace vx {
std::string deflateRaw(const std::string& d, int level);
uint32_t crcOf(const std::string& d, uint32_t before);
bool inflateRaw(const char* data, size_t n, size_t size, std::string& out);
}

namespace vxe {

namespace {
uint32_t g16(const std::string& s, size_t i) { return (uint32_t)(uint8_t)s[i] | (uint32_t)(uint8_t)s[i + 1] << 8; }
uint32_t g32(const std::string& s, size_t i) { return g16(s, i) | g16(s, i + 2) << 16; }
void p16(std::string& s, uint32_t v) { s += (char)v; s += (char)(v >> 8); }
void p32(std::string& s, uint32_t v) { p16(s, v & 0xFFFF); p16(s, v >> 16); }
constexpr uint32_t DAY = (2026u - 1980) << 9 | 1 << 5 | 1;           // the same game gives the same file
}

bool ZipReader::open(const std::string& path) {
    list.clear(); names.clear();
    f = std::ifstream(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    if (!f) return false;
    length = (uint64_t)f.tellg();
    const uint64_t n = std::min<uint64_t>(length, 65535 + 22);
    if (n < 22) return false;
    std::string tail((size_t)n, 0);
    f.seekg((std::streamoff)(length - n));
    if (!f.read(tail.data(), (std::streamsize)n)) return false;
    // something may follow the ZIP too (the signature of a Windows program): the table of contents decides whether this is one
    for (size_t i = tail.size() - 22; ; i--) {
        if (g32(tail, i) == 0x06054b50 && directory(length - n + i, g16(tail, i + 10), g32(tail, i + 12), g32(tail, i + 16))) return true;
        if (!i) return false;
    }
}

bool ZipReader::directory(uint64_t end, uint32_t count, uint32_t size, uint32_t off) {
    list.clear(); names.clear();
    if (size > end || (uint64_t)off + size > end) return false;
    const uint64_t dir = end - size;
    base = dir - off;
    std::string d(size, 0);
    f.clear();
    f.seekg((std::streamoff)dir);
    if (size && !f.read(d.data(), size)) return false;
    size_t p = 0;
    for (uint32_t k = 0; k < count; k++) {
        if (p + 46 > d.size() || g32(d, p) != 0x02014b50) return false;
        Entry e;
        e.method = (uint16_t)g16(d, p + 10); e.crc = g32(d, p + 16); e.packed = g32(d, p + 20); e.size = g32(d, p + 24);
        const uint32_t nl = g16(d, p + 28), skip = g16(d, p + 30) + g16(d, p + 32);
        e.at = g32(d, p + 42);
        if (p + 46 + nl + skip > d.size()) return false;
        e.name = d.substr(p + 46, nl);
        p += 46 + nl + skip;
        names[e.name] = list.size();
        list.push_back(e);
    }
    return p == d.size();
}

const ZipReader::Entry* ZipReader::find(const std::string& name) const { const auto i = names.find(name); return i == names.end() ? nullptr : &list[i->second]; }

bool ZipReader::raw(const Entry& e, std::string& out) {
    std::string h(30, 0);
    f.clear();
    f.seekg((std::streamoff)(base + e.at));
    if (!f.read(h.data(), 30) || g32(h, 0) != 0x04034b50) return false;
    const uint64_t at = base + e.at + 30 + g16(h, 26) + g16(h, 28);
    if (at + e.packed > length) return false;
    out.resize(e.packed);
    f.seekg((std::streamoff)at);
    return e.packed == 0 || (bool)f.read(out.data(), e.packed);
}

bool ZipReader::read(const Entry& e, std::string& out) {
    std::string r;
    if (!raw(e, r)) return false;
    if (e.method == 0) { if (e.packed != e.size) return false; out = std::move(r); }
    else if (e.method != 8 || e.size > 1u << 30 || (uint64_t)e.size > (uint64_t)e.packed * 1100 + 1100 || !vx::inflateRaw(r.data(), r.size(), e.size, out)) return false;
    return vx::crcOf(out, 0) == e.crc;
}

ZipWriter::ZipWriter(std::ostream& out) : o(out) {}

void ZipWriter::put(const std::string& name, const std::string& bytes, uint32_t size, uint32_t crc, uint16_t method, uint32_t align) {
    if (at + bytes.size() + 100000 > 0xFFFFFFFFull) { error = "The game is larger than 4 GB"; return; }
    std::string h;
    p32(h, 0x04034b50); p16(h, method ? 20 : 10); p16(h, 0x800); p16(h, method); p16(h, 0); p16(h, DAY);
    p32(h, crc); p32(h, (uint32_t)bytes.size()); p32(h, size); p16(h, (uint32_t)name.size());
    uint32_t pad = 0;
    if (!method) {
        // a field that every reader skips moves the bytes to their place
        const uint64_t begin = at + 30 + name.size();
        pad = (uint32_t)((align - begin % align) % align);
        if (pad && pad < 6) pad += align * ((6 - pad + align - 1) / align);
    }
    p16(h, pad);
    h += name;
    if (pad) { p16(h, 0xD935); p16(h, pad - 4); p16(h, align); h.append(pad - 6, 0); }
    p32(central, 0x02014b50); p16(central, 20); p16(central, method ? 20 : 10); p16(central, 0x800); p16(central, method); p16(central, 0); p16(central, DAY);
    p32(central, crc); p32(central, (uint32_t)bytes.size()); p32(central, size); p16(central, (uint32_t)name.size());
    p16(central, 0); p16(central, 0); p16(central, 0); p16(central, 0); p32(central, 0); p32(central, (uint32_t)at);
    central += name;
    count++;
    o.write(h.data(), (std::streamsize)h.size());
    o.write(bytes.data(), (std::streamsize)bytes.size());
    at += h.size() + bytes.size();
    if (!o) error = "Writing failed: is the disk full?";
    if (count > 65000) error = "The game has too many files";
}

ZipWriter::Packed ZipWriter::packed(const std::string& data, bool pack) {
    Packed p;
    p.size = (uint32_t)data.size();
    p.crc = vx::crcOf(data, 0);
    if (pack && data.size() > 60) if (std::string z = vx::deflateRaw(data, 6); z.size() + z.size() / 32 < data.size()) { p.bytes = std::move(z); p.method = 8; return p; }
    p.bytes = data;
    return p;
}

void ZipWriter::add(const std::string& name, const Packed& p, uint32_t align) { put(name, p.bytes, p.size, p.crc, p.method, align); }

void ZipWriter::add(const std::string& name, const std::string& data, bool pack, uint32_t align) {
    if (data.size() > 0xFFFFFFF0ull) { error = name + " is larger than 4 GB"; return; }
    add(name, packed(data, pack), align);
}

void ZipWriter::copy(const ZipReader::Entry& e, const std::string& raw, uint32_t align) { put(e.name, raw, e.size, e.crc, e.method, align); }

std::string ZipWriter::end(uint64_t directoryAt) const {
    std::string s;
    p32(s, 0x06054b50); p16(s, 0); p16(s, 0); p16(s, count); p16(s, count); p32(s, (uint32_t)central.size()); p32(s, (uint32_t)directoryAt); p16(s, 0);
    return s;
}

void ZipWriter::finish() {
    const std::string e = end(at);
    o.write(central.data(), (std::streamsize)central.size());
    o.write(e.data(), (std::streamsize)e.size());
    if (!o && error.empty()) error = "Writing failed: is the disk full?";
}

}  // namespace vxe
