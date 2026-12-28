#include "Crypto.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <stdexcept>
#include <vector>

namespace {
    constexpr std::string_view LETTERS = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // no I, O, 0 or 1
    constexpr std::string_view BASE64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    constexpr size_t CODE_LENGTH = 8;
    constexpr size_t NONCE = 12;
    constexpr size_t MAC = 16;

    PUCHAR bytes(std::string_view text) { return reinterpret_cast<PUCHAR>(const_cast<char*>(text.data())); }
    ULONG length(std::string_view text) { return static_cast<ULONG>(text.size()); }

    void check(NTSTATUS status) {
        if (status < 0) throw std::runtime_error("Windows encryption failed");
    }

    struct Algorithm {
        BCRYPT_ALG_HANDLE handle = nullptr;
        Algorithm(LPCWSTR name, ULONG flags) { check(BCryptOpenAlgorithmProvider(&handle, name, nullptr, flags)); }
        ~Algorithm() { BCryptCloseAlgorithmProvider(handle, 0); }
        Algorithm(Algorithm const&) = delete;
    };

    struct Key {
        BCRYPT_KEY_HANDLE handle = nullptr;
        Algorithm aes { BCRYPT_AES_ALGORITHM, 0 };
        explicit Key(std::string_view secret) {
            check(BCryptSetProperty(
                aes.handle, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                sizeof(BCRYPT_CHAIN_MODE_GCM), 0
            ));
            check(BCryptGenerateSymmetricKey(aes.handle, &handle, nullptr, 0, bytes(secret), length(secret), 0));
        }
        ~Key() { BCryptDestroyKey(handle); }
        Key(Key const&) = delete;
    };

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info(std::string_view nonce, std::string_view mac) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO out;
        BCRYPT_INIT_AUTH_MODE_INFO(out);
        out.pbNonce = bytes(nonce);
        out.cbNonce = length(nonce);
        out.pbTag = bytes(mac);
        out.cbTag = length(mac);
        return out;
    }

    std::string toText(std::string_view raw) {
        std::string out;
        unsigned held = 0;
        int bits = 0;
        for (unsigned char const c : raw) {
            held = (held << 8 | c) & 0xFFFF;
            for (bits += 8; bits >= 6; bits -= 6) out += BASE64[held >> (bits - 6) & 63];
        }
        if (bits) out += BASE64[held << (6 - bits) & 63];
        return out;
    }

    std::optional<std::string> fromText(std::string_view text) {
        std::string out;
        unsigned held = 0;
        int bits = 0;
        for (char const c : text) {
            auto const value = BASE64.find(c);
            if (value == std::string_view::npos) return std::nullopt;
            held = (held << 6 | static_cast<unsigned>(value)) & 0xFFFF;
            if ((bits += 6) >= 8) out += static_cast<char>(held >> (bits -= 8) & 255);
        }
        return out;
    }
}

std::string online::randomBytes(size_t count) {
    std::string out(count, '\0');
    check(BCryptGenRandom(nullptr, bytes(out), length(out), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    return out;
}

std::string online::makeCode() {
    auto code = randomBytes(CODE_LENGTH);
    for (char& c : code) c = LETTERS[static_cast<unsigned char>(c) % LETTERS.size()];
    return code;
}

std::string online::cleanCode(std::string_view typed) {
    std::string code;
    for (char c : typed) {
        if (c == ' ' || c == '-' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (!LETTERS.contains(c)) return {};
        code += c;
    }
    return code.size() == CODE_LENGTH ? code : std::string();
}

std::string online::prettyCode(std::string_view code) {
    std::string out(code);
    if (out.size() == CODE_LENGTH) out.insert(CODE_LENGTH / 2, "-");
    return out;
}

online::RoomKeys online::deriveKeys(std::string_view code) {
    constexpr std::string_view salt = "claudes.plan/room/1";
    Algorithm sha(BCRYPT_SHA256_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    std::string out(32 * 4, '\0');
    check(BCryptDeriveKeyPBKDF2(sha.handle, bytes(code), length(code), bytes(salt), length(salt), 100'000, bytes(out), length(out), 0));

    RoomKeys keys { .topic = "cp", .seal = out.substr(32, 32), .proof = out.substr(64, 32), .tag = out.substr(96, 8) };
    for (unsigned char const c : std::string_view(out).substr(0, 16)) {
        keys.topic += "0123456789abcdef"[c >> 4];
        keys.topic += "0123456789abcdef"[c & 15];
    }
    return keys;
}

std::string online::hmac(std::string_view key, std::string_view message) {
    Algorithm sha(BCRYPT_SHA256_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    std::string out(32, '\0');
    check(BCryptHash(sha.handle, bytes(key), length(key), bytes(message), length(message), bytes(out), length(out)));
    return out;
}

bool online::sameSecret(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    unsigned char different = 0;
    for (size_t i = 0; i < a.size(); i++) different |= static_cast<unsigned char>(a[i] ^ b[i]);
    return different == 0;
}

std::string online::sealText(std::string_view secret, std::string_view plain) {
    Key key(secret);
    auto const nonce = randomBytes(NONCE);
    std::string mac(MAC, '\0');
    std::string cipher(plain.size(), '\0');
    auto mode = info(nonce, mac);
    ULONG written = 0;
    check(BCryptEncrypt(key.handle, bytes(plain), length(plain), &mode, nullptr, 0, bytes(cipher), length(cipher), &written, 0));
    return toText(nonce + mac + cipher);
}

std::optional<std::string> online::openText(std::string_view secret, std::string_view sealed) {
    auto const raw = fromText(sealed);
    if (!raw || raw->size() < NONCE + MAC) return std::nullopt;
    Key key(secret);
    std::string const nonce = raw->substr(0, NONCE);
    std::string const mac = raw->substr(NONCE, MAC);
    std::string const cipher = raw->substr(NONCE + MAC);
    std::string plain(cipher.size(), '\0');
    auto mode = info(nonce, mac);
    ULONG written = 0;
    auto const status = BCryptDecrypt(key.handle, bytes(cipher), length(cipher), &mode, nullptr, 0, bytes(plain), length(plain), &written, 0);
    if (status < 0) return std::nullopt;
    return plain;
}
