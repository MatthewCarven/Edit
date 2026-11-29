#pragma once
// Edit's settings file, edit.ini: the Options settings, the theme, key
// overrides, the recent files list and the last session's windows. Edit
// rewrites it when Options change, a file is opened or saved, and on exit;
// [keys] lines are kept as they were written.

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

  // The files open when Edit last closed, reopened when it starts with no
  // files named (unless restoreSession is off).
  struct SessionWindow {
    std::filesystem::path file;
    int x = 0, y = 0, w = 0, h = 0;  // where the window was (before any zoom)
    bool zoomed = false;
    int line = 0, col = 0, top = 0;  // the cursor, and the first line shown
  };
  bool restoreSession = true;
  std::vector<SessionWindow> session;  // back to front: the last was the active window
  int sessionW = 0, sessionH = 0;      // the terminal's size then (0 = not known)

  static constexpr int kMaxRecent = 9;

  // A missing file just leaves the defaults. Values that don't make sense are
  // ignored and reported in `warnings`.
  bool load(const std::filesystem::path& p, std::u32string& error, std::vector<std::u32string>& warnings);
  bool save(const std::filesystem::path& p, std::u32string& error) const;
  std::u32string text() const;  // what save() writes

  void addRecent(const std::filesystem::path& p);
};
