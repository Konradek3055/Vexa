// The parts of an Android App Bundle (.aab), the form in which Google Play takes apps: manifests as protocol buffers, and the signature of a JAR file.
#pragma once

#include <string>

#include "../core/sign.h"
#include "../core/zip.h"

namespace vxe::bundle {

struct Values { std::string package, title, version; int code = 1, turn = 0; bool internet = false; };
/** The manifest of the player (aapt2, proto form) with the values of the game. */
std::string manifest(const std::string& proto, const Values& v, std::string& err);
/** The manifest of a pack of files that is installed with the app. Play allows 200 MB in the app itself and 1 GB in such a pack. */
std::string packManifest(const std::string& package, const std::string& pack);
/** BundleConfig.pb: the files of the game stay as they are, they are packed already. */
std::string config();

/** What lies in the bundle, with the digest of every file, for the signature at the end. */
class Writer {
public:
    explicit Writer(std::ostream& o) : z(o) {}
    void add(const std::string& name, const std::string& data, bool pack);
    void add(const std::string& name, const ZipWriter::Packed& p, const std::string& digest);
    /** The three files of META-INF and the end of the ZIP. Returns an error or "". */
    std::string finish(const sign::Key& k);
    const std::string& error() const { return z.error; }

private:
    ZipWriter z;
    std::string list;
};

}  // namespace vxe::bundle
