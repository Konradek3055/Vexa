#include "mp4join.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

// The boxes are those of ISO/IEC 14496-12: four bytes of length, four letters, contents; numbers begin with their largest byte.

namespace vxe {

namespace {

using Bytes = std::vector<uint8_t>;

struct Bad { const char* why; };

struct Box {
    const uint8_t *p = nullptr, *end = nullptr;
    size_t size() const { return (size_t)(end - p); }
    explicit operator bool() const { return p != nullptr; }
    uint32_t u32(size_t at) const { if (at + 4 > size()) throw Bad{"A part of the film is damaged"}; return (uint32_t)p[at] << 24 | (uint32_t)p[at + 1] << 16 | (uint32_t)p[at + 2] << 8 | p[at + 3]; }
    uint64_t u64(size_t at) const { return (uint64_t)u32(at) << 32 | u32(at + 4); }
    /** The first box of this kind in here, from `at` on. */
    Box child(const char* kind, size_t at = 0) const {
        while (at + 8 <= size()) {
            const uint64_t n = u32(at);
            if (n < 8 || n > size() - at) break;
            if (!memcmp(p + at + 4, kind, 4)) return {p + at + 8, p + at + n};
            at += (size_t)n;
        }
        return {};
    }
    Box need(const char* kind) const { const Box b = child(kind); if (!b) throw Bad{"A part of the film is damaged"}; return b; }
};

struct Sample { uint64_t at; uint32_t size, length; int64_t shift; bool key; };
struct Track {
    uint32_t scale = 0, language = 0;
    Bytes shape, handler, media, where, kind;       // the end of tkhd; hdlr, vmhd or smhd, dinf, stsd as they are
    std::vector<Sample> samples;
    int64_t from = -1;                              // where the edit list begins to play; −1: there is none
};

Bytes whole(const Box& b) { return Bytes(b.p - 8, b.end); }

Bytes readMoov(std::ifstream& f, uint64_t size) {
    uint64_t at = 0;
    while (at + 8 <= size) {
        uint8_t h[16];
        f.seekg((std::streamoff)at);
        if (!f.read((char*)h, 8)) break;
        uint64_t n = (uint64_t)h[0] << 24 | (uint64_t)h[1] << 16 | (uint64_t)h[2] << 8 | h[3];
        size_t head = 8;
        if (n == 1) { if (!f.read((char*)h + 8, 8)) break; n = 0; for (int i = 8; i < 16; i++) n = n << 8 | h[i]; head = 16; }
        if (n == 0) n = size - at;
        if (n < head || n > size - at) break;
        if (!memcmp(h + 4, "moov", 4)) {
            if (n > (1u << 30)) break;
            Bytes b((size_t)n - head);
            if (!f.read((char*)b.data(), (std::streamsize)b.size())) break;
            return b;
        }
        at += n;
    }
    throw Bad{"A part of the film was not finished"};
}

bool readTrack(const Box& moov, const char* handler, uint64_t fileSize, Track& t) {
    for (size_t at = 0; at + 8 <= moov.size(); at += moov.u32(at)) {
        const uint32_t n = moov.u32(at);
        if (n < 8 || n > moov.size() - at) throw Bad{"A part of the film is damaged"};
        if (memcmp(moov.p + at + 4, "trak", 4)) continue;
        const Box trak{moov.p + at + 8, moov.p + at + n}, mdia = trak.need("mdia"), hdlr = mdia.need("hdlr");
        if (hdlr.size() < 12 || memcmp(hdlr.p + 8, handler, 4)) continue;
        const Box tkhd = trak.need("tkhd"), mdhd = mdia.need("mdhd"), minf = mdia.need("minf"), stbl = minf.need("stbl");
        const size_t before = tkhd.size() && tkhd.p[0] == 1 ? 36 : 24;
        if (tkhd.size() < before + 60) throw Bad{"A part of the film is damaged"};
        t.shape.assign(tkhd.p + before, tkhd.p + before + 60);
        const bool longer = mdhd.size() && mdhd.p[0] == 1;
        t.scale = mdhd.u32(longer ? 20 : 12);
        t.language = mdhd.u32(longer ? 32 : 20);
        if (!t.scale) throw Bad{"A part of the film is damaged"};
        t.handler = whole(hdlr);
        t.media = whole(minf.need(memcmp(handler, "vide", 4) ? "smhd" : "vmhd"));
        t.where = whole(minf.need("dinf"));
        t.kind = whole(stbl.need("stsd"));
        if (const Box edts = trak.child("edts")) if (const Box elst = edts.child("elst"); elst && elst.size() >= 8) {
            const bool v1 = elst.p[0] == 1;
            for (uint32_t i = 0; i < elst.u32(4) && t.from < 0; i++) t.from = v1 ? (int64_t)elst.u64(8 + i * 20 + 8) : (int32_t)elst.u32(8 + i * 12 + 4);
        }
        const Box stsz = stbl.need("stsz"), stsc = stbl.need("stsc"), stts = stbl.need("stts"), ctts = stbl.child("ctts"), stss = stbl.child("stss"), co64 = stbl.child("co64"), stco = co64 ? co64 : stbl.need("stco");
        const uint32_t count = stsz.u32(8), same = stsz.u32(4), chunks = stco.u32(4), runs = stsc.u32(4);
        if (count > fileSize || (!same && (uint64_t)count * 4 + 12 > stsz.size())) throw Bad{"A part of the film is damaged"};
        t.samples.resize(count);
        for (uint32_t i = 0; i < count; i++) t.samples[i] = {0, same ? same : stsz.u32(12 + (size_t)i * 4), 0, 0, !stss};
        uint32_t s = 0;
        for (uint32_t c = 0, r = 0; c < chunks && s < count; c++) {
            while (r + 1 < runs && stsc.u32(8 + (size_t)(r + 1) * 12) <= c + 1) r++;
            uint64_t where = co64 ? stco.u64(8 + (size_t)c * 8) : stco.u32(8 + (size_t)c * 4);
            for (uint32_t k = stsc.u32(8 + (size_t)r * 12 + 4); k && s < count; k--, s++) {
                t.samples[s].at = where;
                where += t.samples[s].size;
                if (where > fileSize) throw Bad{"A part of the film is damaged"};
            }
        }
        if (s < count) throw Bad{"A part of the film is damaged"};
        s = 0;
        for (uint32_t i = 0; i < stts.u32(4); i++) for (uint32_t k = stts.u32(8 + (size_t)i * 8); k && s < count; k--) t.samples[s++].length = stts.u32(12 + (size_t)i * 8);
        s = 0;
        if (ctts) for (uint32_t i = 0; i < ctts.u32(4); i++) for (uint32_t k = ctts.u32(8 + (size_t)i * 8); k && s < count; k--) t.samples[s++].shift = (int32_t)ctts.u32(12 + (size_t)i * 8);
        if (stss) for (uint32_t i = 0; i < stss.u32(4); i++) if (const uint32_t k = stss.u32(8 + (size_t)i * 4); k && k <= count) t.samples[k - 1].key = true;
        return true;
    }
    return false;
}

struct Out {
    Bytes b;
    void u32(uint32_t v) { for (int i = 24; i >= 0; i -= 8) b.push_back((uint8_t)(v >> i)); }
    void u64(uint64_t v) { u32((uint32_t)(v >> 32)); u32((uint32_t)v); }
    void add(const Bytes& v) { b.insert(b.end(), v.begin(), v.end()); }
    size_t open(const char* kind) { u32(0); b.insert(b.end(), kind, kind + 4); return b.size() - 8; }
    void close(size_t at) { const uint32_t n = (uint32_t)(b.size() - at); for (int i = 0; i < 4; i++) b[at + (size_t)i] = (uint8_t)(n >> (24 - i * 8)); }
};

struct Chunk { size_t first, count; int kind; uint64_t at = 0; };
struct Made { Track t; std::vector<Chunk> chunks; std::vector<int> file, kindOf; uint64_t length = 0; };         // file: which file each sample comes from

void writeTrack(Out& o, const Made& m, uint32_t id, uint32_t movie, uint64_t shown) {
    const Track& t = m.t;
    const std::vector<Sample>& s = t.samples;
    const size_t trak = o.open("trak"), tkhd = o.open("tkhd");
    o.u32(0x01000003); o.u64(0); o.u64(0); o.u32(id); o.u32(0); o.u64(shown); o.add(t.shape);
    o.close(tkhd);
    if (t.from >= 0) {
        const size_t edts = o.open("edts"), elst = o.open("elst");
        o.u32(0x01000000); o.u32(1); o.u64(shown); o.u64((uint64_t)t.from); o.u32(0x00010000);
        o.close(elst); o.close(edts);
    }
    const size_t mdia = o.open("mdia"), mdhd = o.open("mdhd");
    o.u32(0x01000000); o.u64(0); o.u64(0); o.u32(t.scale); o.u64(m.length); o.u32(t.language);
    o.close(mdhd);
    o.add(t.handler);
    const size_t minf = o.open("minf");
    o.add(t.media); o.add(t.where);
    const size_t stbl = o.open("stbl");
    o.add(t.kind);
    const auto runs = [&](const char* kind, uint32_t version, auto value) {
        const size_t box = o.open(kind);
        o.u32(version << 24);
        const size_t count = o.b.size();
        o.u32(0);
        uint32_t n = 0;
        for (size_t i = 0; i < s.size(); n++) { size_t k = i; while (k < s.size() && value(s[k]) == value(s[i])) k++; o.u32((uint32_t)(k - i)); o.u32(value(s[i])); i = k; }
        for (int i = 0; i < 4; i++) o.b[count + (size_t)i] = (uint8_t)(n >> (24 - i * 8));
        o.close(box);
    };
    runs("stts", 0, [](const Sample& x) { return x.length; });
    if (std::any_of(s.begin(), s.end(), [](const Sample& x) { return x.shift != 0; })) runs("ctts", std::any_of(s.begin(), s.end(), [](const Sample& x) { return x.shift < 0; }) ? 1 : 0, [](const Sample& x) { return (uint32_t)(int32_t)x.shift; });
    if (const auto keys = (uint32_t)std::count_if(s.begin(), s.end(), [](const Sample& x) { return x.key; }); keys < s.size()) {
        const size_t stss = o.open("stss");
        o.u32(0); o.u32(keys);
        for (size_t i = 0; i < s.size(); i++) if (s[i].key) o.u32((uint32_t)i + 1);
        o.close(stss);
    }
    const size_t stsc = o.open("stsc");
    o.u32(0); o.u32((uint32_t)m.chunks.size());
    for (size_t i = 0; i < m.chunks.size(); i++) { o.u32((uint32_t)i + 1); o.u32((uint32_t)m.chunks[i].count); o.u32((uint32_t)m.chunks[i].kind); }
    o.close(stsc);
    const size_t stsz = o.open("stsz");
    o.u32(0); o.u32(0); o.u32((uint32_t)s.size());
    for (const Sample& x : s) o.u32(x.size);
    o.close(stsz);
    const size_t co64 = o.open("co64");
    o.u32(0); o.u32((uint32_t)m.chunks.size());
    for (const Chunk& c : m.chunks) o.u64(c.at);
    o.close(co64);
    o.close(stbl); o.close(minf); o.close(mdia); o.close(trak);
}

Track load(const std::string& path, const char* handler) {
    std::error_code ec;
    const uint64_t size = fs::file_size(fs::u8path(path), ec);
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (ec || !f) throw Bad{"A part of the film is missing"};
    const Bytes moov = readMoov(f, size);
    Track t;
    if (!readTrack({moov.data(), moov.data() + moov.size()}, handler, size, t)) t.samples.clear();
    return t;
}

}  // namespace

int mp4Frames(const std::string& path) {
    try { return (int)load(path, "vide").samples.size(); } catch (const Bad&) { return 0; } catch (const std::exception&) { return 0; }
}

std::string joinMp4(const std::vector<std::string>& parts, const std::string& sound, double fps, const std::string& out) {
    try {
        std::vector<std::string> files = parts;
        Made picture, voice;
        std::vector<Bytes> kinds;                                       // stsd without its head: one for every way the pictures are described
        std::vector<Track> read;
        int64_t late = 0;
        std::vector<int64_t> lates;
        for (const std::string& p : parts) {
            read.push_back(load(p, "vide"));
            const Track& t = read.back();
            if (t.samples.empty()) return "A part of the film has no pictures";
            // the first picture that is seen: encoders that look ahead write later ones before it
            int64_t time = 0, first = INT64_MAX;
            for (const Sample& s : t.samples) { first = std::min(first, time + s.shift); time += s.length; }
            lates.push_back(first);
            late = std::max(late, first);
        }
        Track& v = picture.t;
        v = read[0];
        v.samples.clear();
        const uint32_t scale = v.scale;
        size_t frames = 0;
        for (size_t p = 0; p < read.size(); p++) {
            Track& t = read[p];
            if (t.scale != scale) return "The parts of the film do not belong together";
            Box desc{t.kind.data() + 8, t.kind.data() + t.kind.size()};
            if (desc.u32(4) != 1) return "The parts of the film do not belong together";
            Bytes one(desc.p + 8, desc.end);
            size_t k = (size_t)(std::find(kinds.begin(), kinds.end(), one) - kinds.begin());
            if (k == kinds.size()) kinds.push_back(std::move(one));
            // every part begins exactly where its first frame belongs, whatever the rounding of its encoder
            const uint64_t end = (uint64_t)std::llround((double)(frames + t.samples.size()) * scale / fps);
            uint64_t time = picture.length;
            for (size_t i = 0; i < t.samples.size(); i++) {
                Sample s = t.samples[i];
                s.shift += late - lates[p];
                if (i + 1 == t.samples.size()) s.length = end > time ? (uint32_t)(end - time) : 1;
                time += s.length;
                v.samples.push_back(s);
                picture.file.push_back((int)p);
                picture.kindOf.push_back((int)k + 1);
            }
            picture.length = time;
            frames += t.samples.size();
        }
        v.from = late;
        {
            Out o;
            const size_t stsd = o.open("stsd");
            o.u32(0); o.u32((uint32_t)kinds.size());
            for (const Bytes& b : kinds) o.add(b);
            o.close(stsd);
            v.kind = std::move(o.b);
        }
        if (!sound.empty()) {
            voice.t = load(sound, "soun");
            files.push_back(sound);
            for (const Sample& s : voice.t.samples) voice.length += s.length;
            voice.file.assign(voice.t.samples.size(), (int)files.size() - 1);
            voice.kindOf.assign(voice.t.samples.size(), 1);
        }
        const bool hears = !voice.t.samples.empty();
        // half a second of pictures, half a second of sound: a player does not have to jump about
        std::vector<std::pair<Made*, size_t>> order;
        size_t i = 0, a = 0;
        uint64_t seen = 0, heard = 0;
        while (i < v.samples.size() || (hears && a < voice.t.samples.size())) {
            const auto take = [&](Made& m, size_t& n, uint64_t& time) {
                Chunk c{n, 0, 1};
                for (const uint64_t stop = time + m.t.scale / 2; n < m.t.samples.size() && time < stop && m.file[n] == m.file[c.first] && m.kindOf[n] == m.kindOf[c.first]; n++, c.count++) time += m.t.samples[n].length;
                c.kind = m.kindOf[c.first];
                m.chunks.push_back(c);
                order.push_back({&m, m.chunks.size() - 1});
            };
            const bool pictureNext = i < v.samples.size() && (!hears || a >= voice.t.samples.size() || (double)seen / scale <= (double)heard / voice.t.scale);
            if (pictureNext) take(picture, i, seen); else take(voice, a, heard);
        }
        const uint64_t shown = picture.length;
        const auto moov = [&] {
            Out o;
            const size_t box = o.open("moov"), mvhd = o.open("mvhd");
            o.u32(0x01000000); o.u64(0); o.u64(0); o.u32(scale); o.u64(shown); o.u32(0x00010000); o.u32(0x01000000); o.u64(0);
            for (uint32_t m : {0x00010000u, 0u, 0u, 0u, 0x00010000u, 0u, 0u, 0u, 0x40000000u}) o.u32(m);
            for (int k = 0; k < 6; k++) o.u32(0);
            o.u32(hears ? 3 : 2);
            o.close(mvhd);
            writeTrack(o, picture, 1, scale, shown);
            if (hears) {
                const uint64_t rest = voice.length - (uint64_t)std::clamp<int64_t>(voice.t.from, 0, (int64_t)voice.length);
                writeTrack(o, voice, 2, scale, std::min(shown, (uint64_t)std::llround((double)rest / voice.t.scale * scale)));
            }
            o.close(box);
            return o.b;
        };
        Out head;
        const size_t ftyp = head.open("ftyp");
        for (const char* brand : {"isom"}) head.b.insert(head.b.end(), brand, brand + 4);
        head.u32(0x200);
        for (const char* brand : {"isom", "iso2", "mp41", "mp42"}) head.b.insert(head.b.end(), brand, brand + 4);
        head.close(ftyp);
        const Bytes size = moov();                                       // the places have a fixed length: the second time it is just as long
        uint64_t at = head.b.size() + size.size() + 16, bytes = 16;
        for (auto& [m, c] : order) { Chunk& k = m->chunks[c]; k.at = at; for (size_t n = 0; n < k.count; n++) { at += m->t.samples[k.first + n].size; bytes += m->t.samples[k.first + n].size; } }
        head.add(moov());
        head.u32(1); for (char c : {'m', 'd', 'a', 't'}) head.b.push_back((uint8_t)c); head.u64(bytes);

        const std::string made = out + ".joining";
        {
            std::ofstream f(fs::u8path(made), std::ios::binary);
            f.write((const char*)head.b.data(), (std::streamsize)head.b.size());
            std::ifstream in;
            int open = -1;
            Bytes data;
            for (auto& [m, c] : order) {
                const Chunk& k = m->chunks[c];
                if (open != m->file[k.first]) { open = m->file[k.first]; in = std::ifstream(fs::u8path(files[(size_t)open]), std::ios::binary); }
                for (size_t n = 0; n < k.count; n++) {
                    const Sample& s = m->t.samples[k.first + n];
                    data.resize(s.size);
                    in.seekg((std::streamoff)s.at);
                    if (!in.read((char*)data.data(), (std::streamsize)s.size)) { f.close(); std::error_code ec; fs::remove(fs::u8path(made), ec); return "A part of the film cannot be read"; }
                    f.write((const char*)data.data(), (std::streamsize)s.size);
                }
            }
            f.close();
            if (!f) { std::error_code ec; fs::remove(fs::u8path(made), ec); return "The file cannot be written: is there enough space?"; }
        }
        std::error_code ec;
        fs::rename(fs::u8path(made), fs::u8path(out), ec);
        if (ec) { fs::remove(fs::u8path(made), ec); return "The file cannot be written: is it open in another program?"; }
        return "";
    } catch (const Bad& b) { return b.why; } catch (const std::exception&) { return "A part of the film is damaged"; }
}

}  // namespace vxe
