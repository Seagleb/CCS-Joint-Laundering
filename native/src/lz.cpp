// Small LZ77 byte compressor for messages: [varint literals][bytes][varint match-3 or 0=end][varint distance]...
#include "session.h"
namespace coop {
static void var(std::vector<u8>& o, size_t v) { while (v >= 0x80) { o.push_back(u8(v | 0x80)); v >>= 7; } o.push_back(u8(v)); }
std::vector<u8> pack(const u8* d, size_t n) {
    std::vector<u8> o; o.reserve(n / 2 + 16); var(o, n);
    static thread_local std::vector<u32> head; int bits = n > 65536 ? 16 : n > 4096 ? 13 : 10; head.assign(size_t(1) << bits, 0xFFFFFFFF);
    size_t i = 0, lit = 0;
    auto H = [&](size_t p) { u32 v; memcpy(&v, d + p, 4); return (v * 2654435761u) >> (32 - bits); };
    while (i + 4 <= n) {
        u32 h = H(i), c = head[h]; head[h] = u32(i);
        if (c != 0xFFFFFFFF && i - c < (1u << 22) && !memcmp(d + c, d + i, 4)) {
            size_t m = 4; while (i + m < n && d[c + m] == d[i + m]) m++;
            var(o, i - lit); o.insert(o.end(), d + lit, d + i); var(o, m - 3); var(o, i - c);
            size_t e = i + m; for (size_t k = i + 1; k < e && k + 4 <= n; k += (m > 64 ? 8 : 2)) head[H(k)] = u32(k);
            i = lit = e;
        } else i += 1 + ((i - lit) >> 6);
    }
    var(o, n - lit); o.insert(o.end(), d + lit, d + n); var(o, 0); return o;
}
bool unpack(const u8* d, size_t n, std::vector<u8>& out) {
    Reader r(d, n); u64 total = r.var(); if (r.bad || total > (256u << 20) || total > u64(n) * 4000 + 64) return false; out.clear(); out.reserve(total);
    for (;;) {
        u64 l = r.var(); if (r.bad || l > r.left() || out.size() + l > total) return false; out.insert(out.end(), r.p, r.p + l); r.p += l;
        u64 m = r.var(); if (r.bad) return false; if (!m) return out.size() == total;
        u64 dist = r.var(); m += 3; if (r.bad || !dist || dist > out.size() || out.size() + m > total) return false;
        size_t s = out.size() - dist; for (u64 k = 0; k < m; k++) out.push_back(out[s + k]);
    }
}
}
