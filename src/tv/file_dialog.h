#pragma once
// The Open and Save As dialog: a name field, a list of the folder's files
// and subfolders (and the drives), and the folder being shown. Enter on a
// folder goes into it; typing a pattern such as *.cpp filters the list.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "tv/dialog.h"

namespace tv {

class FileDialog : public Dialog {
 public:
  enum class Mode { Open, Save };

  // `name` starts in the name field; empty shows the pattern (*.*) instead.
  FileDialog(const Theme& t, Mode mode, std::filesystem::path dir, std::u32string name);

  std::filesystem::path chosen;  // the file, when the result is kOk

  void close(int result) override;
  void layout(int screenW, int screenH) override;

 private:
  struct Entry {
    enum class Kind { Parent, Dir, File, Drive } kind;
    std::u32string name;
    std::uint64_t size = 0;
    std::int64_t mtime = 0;
  };

  void load();
  void listMoved();
  void activate();
  void accept(std::u32string text);
  void showInfo(const Entry* e);
  std::u32string entryText(const Entry& e) const;

  Mode mode_;
  std::filesystem::path dir_;
  std::u32string pattern_ = U"*.*";
  std::u32string pathFull_;  // the folder and pattern, before shortening to fit
  std::vector<Entry> entries_;

  Label* nameLabel_;
  InputField* name_;
  Button* ok_;
  Label* filesLabel_;
  Button* cancel_;
  ListBox* list_;
  StaticText* path_;
  StaticText* info_;
};

// "1,234,567"
std::u32string groupDigits(std::uint64_t n);
// "C:\…\build\pty\work\*.*": a path cut down to maxW from the left.
std::u32string shortenPath(const std::u32string& s, int maxW);

}  // namespace tv
