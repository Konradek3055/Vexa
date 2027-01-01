// Certificates for finished Windows games. The engine never sees a private key or a password: the certificate lies in the store of this Windows user, and Windows signs.
#pragma once

#include <string>
#include <vector>

namespace vxe::signing {

struct Certificate { std::string thumb, name, until; };      // thumb: 40 hexadecimal digits, no secret; until: 2027-01-31
/** Those of this user that are made for signing code and have their key here. Takes a moment: Windows is asked. Empty elsewhere. */
std::vector<Certificate> certificates();
bool isThumb(const std::string& s);
/** A .pfx or .p12 file goes into the store of this Windows user; its key cannot be taken out of there again. The password is used once. */
std::string add(const std::string& file, const std::string& password, std::string& thumb);
/** A certificate of one's own for three years: good for trying it out, Windows does not trust it on other computers. */
std::string create(const std::string& name, std::string& thumb);
/** Takes it out of the store, with its key. */
std::string remove(const std::string& thumb);
/** Signs a program with SHA-256 and the time of a public time server. Returns an error or "". `by`: who signed, `note`: what to know about it (no time server answered, Windows does not trust the certificate). */
std::string sign(const std::string& program, const std::string& thumb, std::string& by, std::string& note);

}  // namespace vxe::signing
