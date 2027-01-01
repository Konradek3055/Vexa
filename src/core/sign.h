// Signatures for exported Android apps: a key of the user (RSA, or ECDSA P-256 as in versions before 0.6), its certificate, the APK Signature Scheme v2, and the signature of app bundles.
#pragma once

#include <cstdint>
#include <string>

namespace vxe::sign {

/** `secret`: nobody else may see it. An app can be replaced by a new version only when both have the same key. With a `modulus` it is RSA. */
struct Key { std::string secret, certificate, modulus; bool rsa() const { return !modulus.empty(); } };

/** A new key with a certificate for 30 years. `name`: letters, digits, spaces; everybody who has the app can read it. */
Key make(const std::string& name);
/** The same with RSA, 2048 bits: what Google Play wants. Takes about a second. */
Key makeRsa(const std::string& name);
/** A key out of a file of another program: .p12 .pfx .jks .keystore .pem. The password is used once and kept nowhere. Returns an error or "". (keys.cpp) */
std::string fromFile(const std::string& file, const std::string& password, Key& out);
/** The signature of a text with its certificate, as JAR files and app bundles have it. RSA only. */
std::string pkcs7(const Key& k, const std::string& message);
/** The public half as X.509 "SubjectPublicKeyInfo". */
std::string publicKey(const Key& k);
/** Over SHA-256: PKCS #1 for RSA, DER for ECDSA. */
std::string sign(const Key& k, const std::string& message);
bool verify(const std::string& publicKey, const std::string& message, const std::string& signature);

/** Text form for a file, and back. false: not a key. */
std::string toText(const Key& k);
bool fromText(const std::string& text, Key& out);

/** The block that stands between the files and the directory of an APK. `file` holds only the files, `files` = its length. */
bool apkBlock(const Key& k, const std::string& file, uint64_t files, const std::string& directory, const std::string& end, std::string& out);

std::string sha256(const std::string& s);
std::string random(size_t n);

}  // namespace vxe::sign
