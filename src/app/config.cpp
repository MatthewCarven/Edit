#include "app/config.h"

#include <fstream>
#include <iterator>

#include "app/keymap.h"
#include "editor/text_buffer.h"
#include "util/ini.h"
#include "util/utf.h"

namespace fs = std::filesystem;

namespace {

std::u32string yesNo(bool b) { return b ? U"yes" : U"no"; }

std::u32string lowerPath(const fs::path& p) {
  std::u32string s = p.lexically_normal().u32string();
  for (char32_t& c : s) {
    if (c >= U'A' && c <= U'Z') c += 32;
    if (c == U'/') c = U'\\';
  }
  return s;
}

}  // namespace

bool Config::load(const fs::path& p, std::u32string& error, std::vector<std::u32string>& warnings) {
  std::error_code ec;
  if (!fs::exists(p, ec)) return true;
  std::ifstream in(p, std::ios::binary);
  if (!in) {
    error = U"Can't read " + p.u32string();
    return false;
  }
  const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  util::Ini ini;
  ini.parse(decodeText(bytes).text);

  if (const std::u32string* v = ini.get(U"editor", U"tabsize")) {
    int n = 0;
    bool ok = !v->empty() && v->size() < 4;
    for (char32_t c : *v) {
      if (c < U'0' || c > U'9') ok = false;
      else n = n * 10 + static_cast<int>(c - U'0');
    }
    if (ok && n >= 1 && n <= 16) {
      tabSize = n;
    } else {
      warnings.push_back(U"tabsize should be 1 to 16");
    }
  }
  auto flag = [&](const char32_t* key, bool& out) {
    if (const std::u32string* v = ini.get(U"editor", key)) {
      if (!util::parseBool(*v, out)) warnings.push_back(std::u32string(key) + U" should be yes or no");
    }
  };
  flag(U"usetabs", useTabs);
  flag(U"autoindent", autoIndent);
  flag(U"syntax", syntax);
  if (const std::u32string* v = ini.get(U"display", U"theme")) {
    if (util::sameName(*v, U"classic") || util::sameName(*v, U"dark")) {
      theme = util::sameName(*v, U"dark") ? U"dark" : U"classic";
    } else {
      warnings.push_back(U"theme should be classic or dark");
    }
  }
  keys.clear();
  for (const util::IniEntry& e : ini.section(U"keys")) keys.push_back({e.key, e.value});
  recent.clear();
  for (const util::IniEntry& e : ini.section(U"recent")) {
    if (!e.value.empty() && static_cast<int>(recent.size()) < kMaxRecent) recent.emplace_back(e.value);
  }
  return true;
}

std::u32string Config::text() const {
  std::u32string t;
  t += U"; Edit's settings. Edit rewrites this file when you change Options or open a file;\n";
  t += U"; comments other than these are not kept.\n\n";
  t += U"[editor]\n";
  t += U"tabsize = " + utf::u32(std::to_string(tabSize)) + U"\n";
  t += U"usetabs = " + yesNo(useTabs) + U"\n";
  t += U"autoindent = " + yesNo(autoIndent) + U"\n";
  t += U"syntax = " + yesNo(syntax) + U"\n\n";
  t += U"[display]\n";
  t += U"; classic or dark\n";
  t += U"theme = " + theme + U"\n\n";
  t += U"[keys]\n";
  t += U"; Change a key: Key = Command, e.g.  F3 = SearchAgain   Ctrl+K X = Exit   Ctrl+W = None\n";
  t += U"; Commands:";
  int col = 11;
  for (const std::u32string& name : allCmdNames()) {
    if (col + static_cast<int>(name.size()) + 1 > 94) {
      t += U"\n;          ";
      col = 11;
    }
    t += U" " + name;
    col += static_cast<int>(name.size()) + 1;
  }
  t += U"\n";
  for (const auto& [k, v] : keys) t += k + U" = " + v + U"\n";
  t += U"\n[recent]\n";
  for (std::size_t i = 0; i < recent.size(); ++i) {
    t += utf::u32(std::to_string(i + 1)) + U" = " + recent[i].u32string() + U"\n";
  }
  return t;
}

bool Config::save(const fs::path& p, std::u32string& error) const {
  std::error_code ec;
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  std::u32string crlf;
  for (char32_t c : text()) {
    if (c == U'\n') crlf += U'\r';
    crlf += c;
  }
  const fs::path tmp = p.u32string() + U".edit-tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    const std::string bytes = utf::toUtf8(crlf);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!out) {
      error = U"Can't write " + p.u32string();
      return false;
    }
  }
  fs::rename(tmp, p, ec);
  if (ec) {
    fs::remove(tmp, ec);
    error = U"Can't write " + p.u32string();
    return false;
  }
  return true;
}

void Config::addRecent(const fs::path& p) {
  const std::u32string key = lowerPath(p);
  std::erase_if(recent, [&](const fs::path& r) { return lowerPath(r) == key; });
  recent.insert(recent.begin(), p);
  if (static_cast<int>(recent.size()) > kMaxRecent) recent.resize(kMaxRecent);
}
