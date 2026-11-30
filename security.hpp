// security.hpp — модуль защиты (раздел 6 ТЗ). Только стандартная библиотека C++17.
//  * SHA-256 / HMAC-SHA256
//  * подпись и проверка запросов (timestamp + nonce => защита от подмены и replay)
//  * TokenBucket (клиентский лимит 5–10 запросов/мин)
//  * SlidingWindowLimiter по ключу (IP) для серверной стороны -> HTTP 429
//  * подпись файла сохранения (anti-tampering)
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sec {

using Digest = std::array<uint8_t, 32>;

inline Digest sha256(const uint8_t* data, size_t n) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<uint8_t> m(data, data + n);
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    uint64_t bits = static_cast<uint64_t>(n) * 8;
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<uint8_t>(bits >> (i * 8)));
    auto rotr = [](uint32_t x, int s) { return (x >> s) | (x << (32 - s)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(m[off + 4 * i]) << 24) | (uint32_t(m[off + 4 * i + 1]) << 16) |
                   (uint32_t(m[off + 4 * i + 2]) << 8) | uint32_t(m[off + 4 * i + 3]);
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    Digest out{};
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 4; ++j) out[i * 4 + j] = static_cast<uint8_t>(h[i] >> (24 - 8 * j));
    return out;
}

inline Digest sha256(const std::string& s) {
    return sha256(reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

inline std::string toHex(const Digest& d) {
    static const char* hx = "0123456789abcdef";
    std::string s;
    for (uint8_t b : d) { s += hx[b >> 4]; s += hx[b & 15]; }
    return s;
}

inline Digest hmacSha256(const std::string& key, const std::string& msg) {
    std::vector<uint8_t> k(64, 0);
    if (key.size() > 64) { Digest kd = sha256(key); std::memcpy(k.data(), kd.data(), 32); }
    else std::memcpy(k.data(), key.data(), key.size());
    std::vector<uint8_t> inner(64), outer(64);
    for (int i = 0; i < 64; ++i) { inner[i] = k[i] ^ 0x36; outer[i] = k[i] ^ 0x5c; }
    inner.insert(inner.end(), msg.begin(), msg.end());
    Digest ih = sha256(inner.data(), inner.size());
    outer.insert(outer.end(), ih.begin(), ih.end());
    return sha256(outer.data(), outer.size());
}

inline std::string hmacHex(const std::string& key, const std::string& msg) {
    return toHex(hmacSha256(key, msg));
}

// Сравнение за постоянное время (против timing-атак).
inline bool constTimeEq(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char r = 0;
    for (size_t i = 0; i < a.size(); ++i) r |= static_cast<unsigned char>(a[i] ^ b[i]);
    return r == 0;
}

// Ключ не хранится строкой в бинарнике целиком: собирается из кусков + хэшируется.
// ВАЖНО: любой секрет внутри клиента извлекаем; это лишь барьер от «ленивой» правки save.json.
inline std::string embeddedKey() {
    const char a[] = {'p', 'x', 'r', '-', 0x13, 0x37};
    const char b[] = {'s', 'a', 'v', 'e', '#', 0x5A, 0x21};
    std::string raw(a, sizeof a);
    raw.append(b, sizeof b);
    return toHex(sha256(raw));
}

inline int64_t nowUnix() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

// ---------- Подпись запросов (клиент -> API) ----------
struct SignedHeaders { std::string timestamp, nonce, signature; };

inline std::string canonical(const std::string& method, const std::string& path,
                             const std::string& ts, const std::string& nonce,
                             const std::string& body) {
    return method + "\n" + path + "\n" + ts + "\n" + nonce + "\n" + toHex(sha256(body));
}

inline SignedHeaders signRequest(const std::string& secret, const std::string& method,
                                 const std::string& path, const std::string& body,
                                 const std::string& nonce, int64_t ts = nowUnix()) {
    SignedHeaders h;
    h.timestamp = std::to_string(ts);
    h.nonce = nonce;
    h.signature = hmacHex(secret, canonical(method, path, h.timestamp, nonce, body));
    return h;
}

// Серверная проверка: подпись + допуск по времени + одноразовый nonce (anti-replay).
class RequestVerifier {
public:
    explicit RequestVerifier(std::string secret, int64_t maxSkewSec = 30)
        : secret_(std::move(secret)), skew_(maxSkewSec) {}
    bool verify(const std::string& method, const std::string& path, const std::string& body,
                const SignedHeaders& h, int64_t now = nowUnix()) {
        int64_t ts = 0;
        try { ts = std::stoll(h.timestamp); } catch (...) { return false; }
        if (ts > now + skew_ || ts < now - skew_) return false;
        std::string expect = hmacHex(secret_, canonical(method, path, h.timestamp, h.nonce, body));
        if (!constTimeEq(expect, h.signature)) return false;
        std::lock_guard<std::mutex> lk(m_);
        // чистим старые nonce
        for (auto it = seen_.begin(); it != seen_.end();)
            it = (it->second < now - skew_) ? seen_.erase(it) : std::next(it);
        if (seen_.count(h.nonce)) return false;  // replay
        seen_[h.nonce] = ts;
        return true;
    }
private:
    std::string secret_;
    int64_t skew_;
    std::mutex m_;
    std::unordered_map<std::string, int64_t> seen_;
};

// ---------- Token Bucket (клиентский лимит запросов) ----------
class TokenBucket {
public:
    // по умолчанию 10 запросов в минуту
    explicit TokenBucket(double capacity = 10, double refillPerSec = 10.0 / 60.0)
        : cap_(capacity), rate_(refillPerSec), tokens_(capacity), last_(Clock::now()) {}
    bool tryConsume(double cost = 1.0) {
        std::lock_guard<std::mutex> lk(m_);
        auto now = Clock::now();
        double dt = std::chrono::duration<double>(now - last_).count();
        last_ = now;
        tokens_ = std::min(cap_, tokens_ + dt * rate_);
        if (tokens_ >= cost) { tokens_ -= cost; return true; }
        return false;
    }
private:
    using Clock = std::chrono::steady_clock;
    double cap_, rate_, tokens_;
    Clock::time_point last_;
    std::mutex m_;
};

// ---------- Скользящее окно по ключу (IP) — для сервера; false => ответить 429 ----------
class SlidingWindowLimiter {
public:
    SlidingWindowLimiter(size_t maxRequests = 10, double windowSec = 60.0)
        : max_(maxRequests), win_(windowSec) {}
    bool allow(const std::string& key) {
        std::lock_guard<std::mutex> lk(m_);
        auto now = Clock::now();
        auto& q = hits_[key];
        while (!q.empty() && std::chrono::duration<double>(now - q.front()).count() > win_) q.pop_front();
        if (q.size() >= max_) return false;  // 429 Too Many Requests
        q.push_back(now);
        return true;
    }
    static constexpr int kTooManyRequests = 429;
private:
    using Clock = std::chrono::steady_clock;
    size_t max_;
    double win_;
    std::mutex m_;
    std::unordered_map<std::string, std::deque<Clock::time_point>> hits_;
};

// Challenge-Response (proof-of-work) для «тяжёлых» эндпоинтов: клиент подбирает
// nonce, чтобы SHA256(challenge+nonce) начинался с N нулевых hex-символов.
inline bool powValid(const std::string& challenge, const std::string& nonce, int zeros) {
    std::string h = toHex(sha256(challenge + nonce));
    for (int i = 0; i < zeros; ++i) if (h[i] != '0') return false;
    return true;
}
inline std::string powSolve(const std::string& challenge, int zeros) {
    for (uint64_t n = 0;; ++n) {
        std::string s = std::to_string(n);
        if (powValid(challenge, s, zeros)) return s;
    }
}

}  // namespace sec
