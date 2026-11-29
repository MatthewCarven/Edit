#pragma once
// Text encoding conversions. Edit keeps text as UTF-32 (one char32_t per code
// point) internally; these move it to and from the outside world.

#include <cstddef>
#include <string>
#include <string_view>

namespace utf {

// Strict UTF-8: false on any malformed byte, overlong form, surrogate or code
// point above U+10FFFF. Used to decide whether a file really is UTF-8.
bool decodeUtf8Strict(std::string_view in, std::u32string& out);

// Lenient UTF-8: malformed bytes become U+FFFD.
std::u32string fromUtf8(std::string_view in);
std::string toUtf8(std::u32string_view in);

// UTF-16. Unpaired surrogates are kept as their own code points so that a
// damaged file still round-trips.
std::u32string fromUtf16(const char16_t* p, std::size_t n);
std::u16string toUtf16(std::u32string_view in);

std::u32string fromWide(std::wstring_view in);
std::wstring toWide(std::u32string_view in);

// Windows-1252. The five bytes 1252 leaves undefined (81 8D 8F 90 9D) map to
// the C1 code points of the same value, so every byte string round-trips.
std::u32string fromCp1252(std::string_view in);
bool toCp1252(std::u32string_view in, std::string& out);  // false if a char won't fit

// Convenience for literals written in UTF-8 source.
inline std::u32string u32(std::string_view s) { return fromUtf8(s); }

// Terminal cells a code point takes: 2 for East Asian wide and fullwidth
// characters (CJK, Hangul, kana, fullwidth forms) and emoji shown as emoji,
// 1 for everything else. Like wcwidth(), from Unicode 16's EastAsianWidth
// and emoji tables. Combining marks and joiners still count 1 (see TODO.md).
int charWidth(char32_t c);
int textWidth(std::u32string_view s);  // the sum of charWidth

}  // namespace utf
