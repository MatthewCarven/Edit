#include "util/wildcard.h"

#include <cstddef>

namespace util {

namespace {

char32_t fold(char32_t c) {
  if (c >= U'A' && c <= U'Z') return c + 32;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;  // Latin-1 capitals
  return c;
}

// One pattern, no ';'. Iterative, with backtracking to the last '*'.
bool matchOne(std::u32string_view p, std::u32string_view n) {
  std::size_t pi = 0, ni = 0;
  std::size_t star = std::u32string_view::npos, mark = 0;
  while (ni < n.size()) {
    if (pi < p.size() && p[pi] == U'*') {
      // The '*' is a wildcard, never a literal match of a '*' in the name:
      // taken literally it is lost, and "a*b" could no longer match "a*ab".
      star = pi++;
      mark = ni;
    } else if (pi < p.size() && (p[pi] == U'?' || fold(p[pi]) == fold(n[ni]))) {
      ++pi;
      ++ni;
    } else if (star != std::u32string_view::npos) {
      pi = star + 1;
      ni = ++mark;
    } else {
      return false;
    }
  }
  while (pi < p.size() && p[pi] == U'*') ++pi;
  return pi == p.size();
}

}  // namespace

bool wildcardMatch(std::u32string_view pattern, std::u32string_view name) {
  std::size_t start = 0;
  while (start <= pattern.size()) {
    std::size_t end = pattern.find(U';', start);
    if (end == std::u32string_view::npos) end = pattern.size();
    std::u32string_view one = pattern.substr(start, end - start);
    while (!one.empty() && one.front() == U' ') one.remove_prefix(1);
    while (!one.empty() && one.back() == U' ') one.remove_suffix(1);
    if (!one.empty()) {
      // "*.*" means every file, with or without a dot, as it did in DOS.
      if (one == U"*.*" || matchOne(one, name)) return true;
    }
    start = end + 1;
  }
  return false;
}

bool hasWildcards(std::u32string_view s) { return s.find_first_of(U"*?") != std::u32string_view::npos; }

}  // namespace util
