#include "tv/file_dialog.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "platform/console.h"
#include "util/utf.h"
#include "util/wildcard.h"

namespace fs = std::filesystem;

namespace tv {

namespace {

std::u32string lower(std::u32string s) {
  for (char32_t& c : s) {
    if (c >= U'A' && c <= U'Z') c += 32;
  }
  return s;
}

std::u32string trim(std::u32string s) {
  auto junk = [](char32_t c) { return c == U' ' || c == U'"' || c == U'\t'; };
  while (!s.empty() && junk(s.back())) s.pop_back();
  std::size_t i = 0;
  while (i < s.size() && junk(s[i])) ++i;
  return s.substr(i);
}

// An absolute, tidied path: no "..", no trailing separator except on a root.
fs::path tidy(const fs::path& p) {
  std::error_code ec;
  fs::path a = fs::absolute(p, ec);
  if (ec) a = p;
  a = a.lexically_normal();
  std::u32string s = a.u32string();
  while (s.size() > 3 && (s.back() == U'\\' || s.back() == U'/')) s.pop_back();
  return fs::path(s);
}

std::u32string dateText(std::int64_t t) {
  if (t <= 0) return {};
  const std::time_t tt = static_cast<std::time_t>(t);
  std::tm tm{};
  if (localtime_s(&tm, &tt) != 0) return {};
  char buf[32];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min);
  return utf::u32(buf);
}

}  // namespace

std::u32string shortenPath(const std::u32string& s, int maxW) {
  if (static_cast<int>(s.size()) <= maxW || maxW < 12) return s;
  // Keep the drive ("C:\") and as much of the end as fits after an ellipsis,
  // starting the end part at a folder boundary when one is close.
  const std::u32string head = s.substr(0, 3);
  std::u32string tail = s.substr(s.size() - static_cast<std::size_t>(maxW - 4));
  const std::size_t sep = tail.find(U'\\');
  if (sep != std::u32string::npos && sep < tail.size() / 2) tail = tail.substr(sep);
  return head + U"…" + tail;
}

std::u32string groupDigits(std::uint64_t n) {
  std::u32string digits = utf::u32(std::to_string(n));
  std::u32string out;
  for (std::size_t i = 0; i < digits.size(); ++i) {
    if (i > 0 && (digits.size() - i) % 3 == 0) out += U',';
    out += digits[i];
  }
  return out;
}

FileDialog::FileDialog(const Theme& t, Mode mode, fs::path dir, std::u32string name)
    : Dialog(t, mode == Mode::Open ? U"Open a File" : U"Save File As", 70, 22), mode_(mode), dir_(tidy(dir)) {
  name_ = add<InputField>(Rect{}, name.empty() ? pattern_ : name);
  nameLabel_ = add<Label>(Rect{}, U"~N~ame", name_);
  ok_ = add<Button>(0, 0, mode == Mode::Open ? U"~O~pen" : U"~S~ave", kOk, true);
  list_ = add<ListBox>(Rect{});
  filesLabel_ = add<Label>(Rect{}, U"~F~iles", list_);
  cancel_ = add<Button>(0, 0, U"Cancel", kCancel);
  path_ = add<StaticText>(Rect{}, U"");
  info_ = add<StaticText>(Rect{}, U"");

  name_->hint = U" Type a name, a folder, or a pattern like ~*.txt~, then ~Enter~   ~Tab~ Files list";
  list_->hint = U" ~Enter~ Open the file or go into the folder   ~Tab~ Next   ~Esc~ Cancel";
  list_->onChange = [this] { listMoved(); };
  list_->onActivate = [this] { activate(); };
  load();
}

void FileDialog::layout(int screenW, int screenH) {
  w_ = std::max(40, std::min(70, screenW - 4));
  h_ = std::max(14, std::min(22, screenH - 2));
  const int fieldW = w_ - 21;
  nameLabel_->r = {3, 2, 10, 1};
  name_->r = {3, 3, fieldW, 1};
  ok_->r.x = w_ - 15;
  ok_->r.y = 3;
  filesLabel_->r = {3, 5, 10, 1};
  cancel_->r.x = w_ - 15;
  cancel_->r.y = 6;
  list_->r = {3, 6, fieldW, std::max(3, h_ - 10)};
  list_->setCur(list_->cur());
  path_->r = {3, h_ - 3, w_ - 6, 1};
  path_->text = shortenPath(pathFull_, path_->r.w);
  info_->r = {3, h_ - 2, w_ - 6, 1};
  Dialog::layout(screenW, screenH);
}

std::u32string FileDialog::entryText(const Entry& e) const {
  switch (e.kind) {
    case Entry::Kind::Parent: return U"..\\";
    case Entry::Kind::Dir: return e.name + U"\\";
    case Entry::Kind::Drive: return e.name;
    case Entry::Kind::File: return e.name;
  }
  return e.name;
}

void FileDialog::load() {
  entries_.clear();
  std::vector<plat::DirEntry> raw;
  std::u32string err;
  const bool ok = plat::listDirectory(dir_, raw, err);

  if (dir_.has_parent_path() && dir_.parent_path() != dir_) entries_.push_back({Entry::Kind::Parent, U"..", 0, 0});
  std::vector<Entry> dirs, files;
  for (const auto& d : raw) {
    if (d.dir) {
      dirs.push_back({Entry::Kind::Dir, d.name, 0, d.mtime});
    } else if (util::wildcardMatch(pattern_, d.name)) {
      files.push_back({Entry::Kind::File, d.name, d.size, d.mtime});
    }
  }
  auto byName = [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); };
  std::sort(dirs.begin(), dirs.end(), byName);
  std::sort(files.begin(), files.end(), byName);
  entries_.insert(entries_.end(), dirs.begin(), dirs.end());
  entries_.insert(entries_.end(), files.begin(), files.end());
  for (const auto& d : plat::driveRoots()) entries_.push_back({Entry::Kind::Drive, d, 0, 0});

  std::vector<std::u32string> items;
  std::vector<bool> special;
  for (const auto& e : entries_) {
    items.push_back(entryText(e));
    special.push_back(e.kind != Entry::Kind::File);
  }
  list_->setItems(std::move(items), std::move(special));

  std::u32string where = dir_.u32string();
  if (!where.empty() && where.back() != U'\\') where += U'\\';
  pathFull_ = where + pattern_;
  path_->text = shortenPath(pathFull_, path_->r.w);
  if (!ok) {
    info_->text = err;
  } else {
    const std::size_t first = entries_.size() && entries_[0].kind == Entry::Kind::Parent ? 1 : 0;
    showInfo(first < entries_.size() ? &entries_[first] : nullptr);
    if (files.empty() && dirs.empty()) info_->text = U"No files match " + pattern_;
  }
}

void FileDialog::showInfo(const Entry* e) {
  if (!e) {
    info_->text.clear();
    return;
  }
  switch (e->kind) {
    case Entry::Kind::Parent: info_->text = U"Up one folder"; break;
    case Entry::Kind::Drive: info_->text = U"Drive " + e->name.substr(0, 2); break;
    case Entry::Kind::Dir: info_->text = e->name + U"   folder   " + dateText(e->mtime); break;
    case Entry::Kind::File:
      info_->text = e->name + U"   " + groupDigits(e->size) + U" bytes   " + dateText(e->mtime);
      break;
  }
}

void FileDialog::listMoved() {
  if (entries_.empty()) return;
  const Entry& e = entries_[static_cast<std::size_t>(list_->cur())];
  showInfo(&e);
  // As in Turbo Vision, the name field follows the list.
  name_->line.text = entryText(e);
  name_->line.cur = static_cast<int>(name_->line.text.size());
  name_->line.selAll = false;
}

void FileDialog::activate() {
  if (entries_.empty()) return;
  const Entry e = entries_[static_cast<std::size_t>(list_->cur())];
  switch (e.kind) {
    case Entry::Kind::Parent:
    case Entry::Kind::Dir:
    case Entry::Kind::Drive: {
      const fs::path from = dir_;
      dir_ = e.kind == Entry::Kind::Parent ? dir_.parent_path() : e.kind == Entry::Kind::Drive ? fs::path(e.name)
                                                                                           : dir_ / e.name;
      dir_ = tidy(dir_);
      load();
      // Going up: put the cursor on the folder we came out of.
      if (e.kind == Entry::Kind::Parent) {
        for (std::size_t i = 0; i < entries_.size(); ++i) {
          if (entries_[i].kind == Entry::Kind::Dir && lower(entries_[i].name) == lower(from.filename().u32string())) {
            list_->setCur(static_cast<int>(i));
          }
        }
      }
      name_->set(pattern_);
      break;
    }
    case Entry::Kind::File:
      accept(e.name);
      break;
  }
}

void FileDialog::close(int r) {
  if (r != kOk) {
    Dialog::close(r);
    return;
  }
  // Enter in the list acts on the list; anywhere else it takes the name field.
  if (focused() == list_) {
    activate();
  } else {
    accept(name_->text());
  }
}

void FileDialog::accept(std::u32string text) {
  text = trim(std::move(text));
  if (text.empty()) return;
  // A name with a lone surrogate (a broken IME or a damaged paste) has no
  // path form: the conversion throws, so refuse the name instead.
  for (char32_t c : text) {
    if (c >= 0xD800 && c <= 0xDFFF) {
      info_->text = U"That name has a character that can't be in a file name";
      return;
    }
  }
  fs::path p(text);
  if (p.is_relative()) p = dir_ / p;
  std::error_code ec;

  const fs::path leaf = p.filename();
  if (util::hasWildcards(leaf.u32string())) {
    const fs::path parent = tidy(p.parent_path());
    if (!fs::is_directory(parent, ec)) {
      info_->text = U"No such folder: " + parent.u32string();
      return;
    }
    dir_ = parent;
    pattern_ = leaf.u32string();
    load();
    name_->set(pattern_);
    return;
  }
  const bool endsWithSep = text.back() == U'\\' || text.back() == U'/';
  if (endsWithSep || fs::is_directory(p, ec)) {
    if (!fs::is_directory(p, ec)) {
      info_->text = U"No such folder: " + tidy(p).u32string();
      return;
    }
    dir_ = tidy(p);
    load();
    name_->set(pattern_);
    return;
  }
  const fs::path file = tidy(p);
  if (!fs::is_directory(file.parent_path(), ec)) {
    info_->text = U"No such folder: " + file.parent_path().u32string();
    return;
  }
  chosen = file;
  Dialog::close(kOk);
}

}  // namespace tv
