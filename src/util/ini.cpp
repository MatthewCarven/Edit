#include "util/ini.h"

namespace util {

namespace {

std::u32string_view trim(std::u32string_view s) {
  while (!s.empty() && (s.front() == U' ' || s.front() == U'\t' || s.front() == 0xFEFF)) s.remove_prefix(1);
  while (!s.empty() && (s.back() == U' ' || s.back() == U'\t' || s.back() == U'\r')) s.remove_suffix(1);
  return s;
}

char32_t lowerAscii(char32_t c) { return (c >= U'A' && c <= U'Z') ? c + 32 : c; }

}  // namespace

bool sameName(std::u32string_view a, std::u32string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (lowerAscii(a[i]) != lowerAscii(b[i])) return false;
  }
  return true;
}

bool parseBool(std::u32string_view s, bool& out) {
  s = trim(s);
  for (const char32_t* yes : {U"yes", U"true", U"on", U"1"}) {
    if (sameName(s, yes)) {
      out = true;
      return true;
    }
  }
  for (const char32_t* no : {U"no", U"false", U"off", U"0"}) {
    if (sameName(s, no)) {
      out = false;
      return true;
    }
  }
  return false;
}

void Ini::parse(std::u32string_view text) {
  entries.clear();
  std::u32string section;
  std::size_t start = 0;
  while (start <= text.size()) {
    std::size_t nl = text.find(U'\n', start);
    if (nl == std::u32string_view::npos) nl = text.size();
    const std::u32string_view line = trim(text.substr(start, nl - start));
    start = nl + 1;
    if (line.empty() || line.front() == U';' || line.front() == U'#') continue;
    if (line.front() == U'[') {
      const std::size_t close = line.find(U']');
      section = std::u32string(trim(line.substr(1, close == std::u32string_view::npos ? line.size() - 1 : close - 1)));
      continue;
    }
    const std::size_t eq = line.find(U'=');
    if (eq == std::u32string_view::npos) continue;
    entries.push_back({section, std::u32string(trim(line.substr(0, eq))), std::u32string(trim(line.substr(eq + 1)))});
  }
}

const std::u32string* Ini::get(std::u32string_view sec, std::u32string_view key) const {
  const std::u32string* found = nullptr;
  for (const IniEntry& e : entries) {
    if (sameName(e.section, sec) && sameName(e.key, key)) found = &e.value;
  }
  return found;
}

std::vector<IniEntry> Ini::section(std::u32string_view name) const {
  std::vector<IniEntry> out;
  for (const IniEntry& e : entries) {
    if (sameName(e.section, name)) out.push_back(e);
  }
  return out;
}

}  // namespace util
