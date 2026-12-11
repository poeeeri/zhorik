#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

constexpr unsigned COLS = 37, PAGE_ROWS = 11, MAX_ROWS = 88;
constexpr std::size_t BUF_SIZE = 8192;
inline uint32_t utf8_glyph(const char*& p) {
    const uint8_t first = static_cast<uint8_t>(*p++);
    if (first < 0x80) return first;
    if ((first == 0xd0 || first == 0xd1) &&
        (static_cast<uint8_t>(*p) & 0xc0) == 0x80) {
        return ((first & 0x1f) << 6) | (static_cast<uint8_t>(*p++) & 0x3f);
    }
    return 0xfffd;
}
inline int glyph_index(uint32_t c) {
    if (c >= 32 && c <= 126) return c - 32;
    if (c == 0x401) return 95;
    if (c >= 0x410 && c <= 0x44f) return 96 + c - 0x410;
    if (c == 0x451) return 160;
    return -1;
}
inline unsigned check_frame(const char* line) {
    if (std::strncmp(line, "SHOW\t", 5) != 0 || !line[5]) return 0;
    unsigned rows = 1, columns = 0, total = 0;
    const char* p = line + 5;
    while (*p) {
        if (*p == '\x1e') {
            ++p; ++rows; columns = 0;
            if (rows > MAX_ROWS || !*p) return 0;
        } else {
            if (++columns > COLS || glyph_index(utf8_glyph(p)) < 0) return 0;
            ++total;
        }
    }
    return total ? rows : 0;
}
