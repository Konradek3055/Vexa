// ZIP files: the parts of a finished game. An Android app is one, and a game for a PC carries its files in one at its end.
#pragma once

#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace vxe {

class ZipReader {
public:
    struct Entry { std::string name; uint64_t at = 0; uint32_t packed = 0, size = 0, crc = 0; uint16_t method = 0; };
    /** `path` in UTF-8. The file may have anything before the ZIP. false: there is none in it. */
    bool open(const std::string& path);
    const std::vector<Entry>& entries() const { return list; }
    const Entry* find(const std::string& name) const;
    /** The bytes as they lie in the file. */
    bool raw(const Entry& e, std::string& out);
    /** Unpacked and checked. */
    bool read(const Entry& e, std::string& out);
    bool read(const std::string& name, std::string& out) { const Entry* e = find(name); return e && read(*e, out); }
    /** Where the ZIP begins in the file. */
    uint64_t begin() const { return base; }

private:
    std::ifstream f;
    uint64_t base = 0, length = 0;
    std::vector<Entry> list;
    std::map<std::string, size_t> names;
    bool directory(uint64_t end, uint32_t count, uint32_t size, uint32_t offset);
};

/** Writes at the end of an open stream. Files over 4 GB are not supported: `error` says so. */
class ZipWriter {
public:
    explicit ZipWriter(std::ostream& o);
    /** align: where the bytes of a stored file begin (Android maps them from the file). */
    void add(const std::string& name, const std::string& data, bool pack, uint32_t align = 4);
    /** The same in two steps: packing is the slow one and can be done for several files at once. */
    struct Packed { std::string bytes; uint32_t size = 0, crc = 0; uint16_t method = 0; };
    static Packed packed(const std::string& data, bool pack);
    void add(const std::string& name, const Packed& p, uint32_t align = 4);
    /** An entry of another ZIP, still packed. */
    void copy(const ZipReader::Entry& e, const std::string& raw, uint32_t align = 4);
    /** The table of contents, not written yet: an Android signature stands before it. `after`: how many bytes will stand between. */
    std::string directory() const { return central; }
    std::string end(uint64_t directoryAt) const;
    uint64_t size() const { return at; }
    void finish();
    std::string error;

private:
    std::ostream& o;
    std::string central;
    uint64_t at = 0;
    uint32_t count = 0;
    void put(const std::string& name, const std::string& bytes, uint32_t size, uint32_t crc, uint16_t method, uint32_t align);
};

}  // namespace vxe
