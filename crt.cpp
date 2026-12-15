// The functions the compiler emits calls to (struct copies, zeroed arrays, a
// recognised string-length loop) in a build without the C runtime. `no_builtin` keeps the compiler from
// turning these very loops back into calls to themselves.
#include <cstddef>

extern "C" {

__attribute__((no_builtin)) void* memcpy(void* dst, const void* src, size_t n) {
    auto* d = static_cast<unsigned char*>(dst);
    const auto* s = static_cast<const unsigned char*>(src);
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

__attribute__((no_builtin)) void* memset(void* dst, int value, size_t n) {
    auto* d = static_cast<unsigned char*>(dst);
    for (size_t i = 0; i < n; ++i) d[i] = static_cast<unsigned char>(value);
    return dst;
}

__attribute__((no_builtin)) size_t strlen(const char* s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}

// The compiler's marker that the module uses floating point (MSVC ABI).
int _fltused = 0;
}
