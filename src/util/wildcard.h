#pragma once
// DOS-style file name patterns: '*' and '?', case-insensitive, and several
// patterns separated by ';' ("*.cpp;*.h").

#include <string_view>

namespace util {

bool wildcardMatch(std::u32string_view pattern, std::u32string_view name);
bool hasWildcards(std::u32string_view s);

}  // namespace util
