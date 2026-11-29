#pragma once
// A small INI reader: [sections], key = value lines, ; and # comments.
// Section and key names compare without regard to case.

#include <string>
#include <string_view>
#include <vector>

namespace util {

struct IniEntry {
  std::u32string section, key, value;
};

class Ini {
 public:
  void parse(std::u32string_view text);
  // The last value for the key, or nullptr.
  const std::u32string* get(std::u32string_view section, std::u32string_view key) const;
  std::vector<IniEntry> section(std::u32string_view name) const;  // in file order

  std::vector<IniEntry> entries;
};

bool sameName(std::u32string_view a, std::u32string_view b);  // ASCII case-insensitive
// yes/no, true/false, on/off, 1/0. Anything else leaves `out` alone.
bool parseBool(std::u32string_view s, bool& out);

}  // namespace util
