#pragma once
// Edit's settings file, edit.ini: the Options settings, the theme, key
// overrides and the recent files list. Edit rewrites it when Options change
// or a file is opened or saved; [keys] lines are kept as they were written.

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

struct Config {
  int tabSize = 4;
  bool useTabs = false;
  bool autoIndent = true;
  bool syntax = true;
  std::u32string theme = U"classic";
  std::vector<std::pair<std::u32string, std::u32string>> keys;  // "F3" -> "SearchAgain"
  std::vector<std::filesystem::path> recent;                    // newest first

  static constexpr int kMaxRecent = 9;

  // A missing file just leaves the defaults. Values that don't make sense are
  // ignored and reported in `warnings`.
  bool load(const std::filesystem::path& p, std::u32string& error, std::vector<std::u32string>& warnings);
  bool save(const std::filesystem::path& p, std::u32string& error) const;
  std::u32string text() const;  // what save() writes

  void addRecent(const std::filesystem::path& p);
};
