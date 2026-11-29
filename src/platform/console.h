#pragma once
// The terminal: raw input in, a screen of cells out. The Windows version is
// console_win32.cpp; a Linux/ANSI version can implement the same interface.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "tv/event.h"
#include "tv/screen.h"

namespace plat {

enum class CursorShape { Underline, Block };

class Console {
 public:
  Console();
  ~Console();
  Console(const Console&) = delete;
  Console& operator=(const Console&) = delete;

  // Switches to the alternate screen and raw input. Undone by close(), and
  // also on Ctrl+Break, the window closing, or a crash.
  bool open(std::u32string& error);
  void close();

  void size(int& w, int& h);

  // Waits up to timeoutMs for an event. Returns false on timeout.
  bool poll(tv::Event& e, int timeoutMs);

  // When the console window is closed, poll() returns an EventType::Close.
  // Windows gives a closing console's programs about five seconds: the app
  // saves what it must, then calls this, which restores the console and
  // ends the process. (The close arrives on a thread of its own, which only
  // signals the main thread and waits for it, so nothing is touched from two
  // threads at once.)
  [[noreturn]] void exitAfterClose();

  // Sends the cells that changed since the last call.
  void present(const tv::ScreenBuffer& sb, bool cursorVisible, int cx, int cy, CursorShape shape);
  void invalidate();  // next present() redraws everything

  void setTitle(std::u32string_view title);

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

// The system clipboard. Text uses '\n' line breaks on this side.
// With EDIT_CLIPBOARD=private in the environment, Edit keeps a clipboard of
// its own instead and never touches the Windows one (the tests use this).
bool clipboardSet(std::u32string_view text);
bool clipboardGet(std::u32string& text);
bool clipboardHasText();
std::uint32_t clipboardSequence();  // changes whenever the clipboard does

// Directory listing for the file dialog. Hidden and system entries are left
// out, as `dir` does by default.
struct DirEntry {
  std::u32string name;
  bool dir = false;
  std::uint64_t size = 0;
  std::int64_t mtime = 0;  // seconds since 1970, UTC
};
bool listDirectory(const std::filesystem::path& dir, std::vector<DirEntry>& out, std::u32string& error);
std::vector<std::u32string> driveRoots();  // "C:\", "D:\", ...

// Where edit.ini lives: %EDIT_INI% if set; else edit.ini beside edit.exe if
// one is there (a portable copy); else %APPDATA%\Edit\edit.ini.
std::filesystem::path configPath();

}  // namespace plat
