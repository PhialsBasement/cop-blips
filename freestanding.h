// cop-blips is built without the C runtime (/NODEFAULTLIB): the runtime's own
// startup, stdio and console code import kernel32 functions PengVIn's census
// refuses. These are the few helpers the plugin needs instead.
#pragma once
#include <cstddef>
#include <cstdint>

namespace fs {

inline size_t length(const char* s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}

inline bool same(const char* a, const char* b) {
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
}

inline const char* find(const char* s, char c) {
    for (; *s; ++s)
        if (*s == c) return s;
    return nullptr;
}

// Copies `src` into `dst` of `cap` bytes, cut to fit and always terminated.
inline void copy(char* dst, size_t cap, const char* src) {
    size_t i = 0;
    for (; src[i] && i + 1 < cap; ++i) dst[i] = src[i];
    dst[i] = 0;
}

// A decimal integer at the start of `s` (leading blanks and a sign allowed); `ok`
// says whether any digit was read.
inline long to_long(const char* s, bool* ok = nullptr) {
    while (*s == ' ' || *s == '\t') ++s;
    const bool negative = *s == '-';
    if (*s == '-' || *s == '+') ++s;
    long v = 0;
    bool any = false;
    for (; *s >= '0' && *s <= '9'; ++s, any = true) v = v * 10 + (*s - '0');
    if (ok) *ok = any;
    return negative ? -v : v;
}

// A plain decimal number ("0.5", "1", ".75"); NaN-free: no digits gives -1.
inline float to_float(const char* s) {
    while (*s == ' ' || *s == '\t') ++s;
    float whole = 0, scale = 1;
    bool any = false, fraction = false;
    for (; (*s >= '0' && *s <= '9') || (*s == '.' && !fraction); ++s) {
        if (*s == '.') {
            fraction = true;
            continue;
        }
        any = true;
        whole = whole * 10 + static_cast<float>(*s - '0');
        if (fraction) scale *= 10;
    }
    return any ? whole / scale : -1.0f;
}

// Appends text, a decimal or a 16-digit hex number to a line of `cap` bytes.
struct Line {
    char text[512];
    size_t used = 0;
    Line() { text[0] = 0; }
    Line& add(const char* s) {
        while (*s && used + 1 < sizeof text) text[used++] = *s++;
        text[used] = 0;
        return *this;
    }
    Line& add(long v) {
        char digits[24];
        int n = 0;
        unsigned long u = v < 0 ? 0ul - static_cast<unsigned long>(v) : static_cast<unsigned long>(v);
        do digits[n++] = static_cast<char>('0' + u % 10); while ((u /= 10) && n < 23);
        if (v < 0) add("-");
        while (n) {
            const char one[2] = {digits[--n], 0};
            add(one);
        }
        return *this;
    }
    Line& hex(uint64_t v) {
        char digits[17];
        for (int i = 15; i >= 0; --i, v >>= 4) digits[i] = "0123456789abcdef"[v & 15];
        digits[16] = 0;
        return add(digits);
    }
};

}  // namespace fs
