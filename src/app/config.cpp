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

std::u32string str(int n) { return utf::u32(std::to_string(n)); }

// "a,b,c,rest": reads `count` integers separated by commas; `rest` gets
// whatever follows the comma after the last one (empty if nothing does).
bool parseInts(std::u32string_view s, int count, std::vector<int>& out, std::u32string_view& rest) {
  out.clear();
  rest = {};
  for (int i = 0; i < count; ++i) {
    while (!s.empty() && s.front() == U' ') s.remove_prefix(1);
    bool neg = false;
    if (!s.empty() && s.front() == U'-') {
      neg = true;
      s.remove_prefix(1);
    }
    long long v = 0;
    std::size_t k = 0;
    while (k < s.size() && s[k] >= U'0' && s[k] <= U'9' && v < 1000000) v = v * 10 + (s[k++] - U'0');
    if (k == 0) return false;
    s.remove_prefix(k);
    while (!s.empty() && s.front() == U' ') s.remove_prefix(1);
    out.push_back(static_cast<int>(neg ? -v : v));
    if (s.empty()) return i + 1 == count;
    if (s.front() != U',') return false;
    s.remove_prefix(1);
  }
  while (!s.empty() && s.front() == U' ') s.remove_prefix(1);
  rest = s;
  return true;
}

// A file name from the ini must become a path. A value with a lone surrogate
// can't (the conversion throws), so it is refused rather than taking Edit
// down: a bad edit.ini must never stop the editor from starting.
bool tryPath(const std::u32string& s, fs::path& out) {
  try {
    out = fs::path(s);
    return true;
  } catch (const std::filesystem::filesystem_error&) {
    return false;
  }
}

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
    if (e.value.empty()) continue;
    fs::path p;
    if (!tryPath(e.value, p)) {
      warnings.push_back(U"a [recent] entry isn't a usable file name");
      continue;
    }
    if (static_cast<int>(recent.size()) < kMaxRecent) recent.push_back(std::move(p));
  }

  session.clear();
  sessionW = sessionH = 0;
  bool badWindow = false;
  for (const util::IniEntry& e : ini.section(U"session")) {
    std::vector<int> n;
    std::u32string_view rest;
    if (util::sameName(e.key, U"restore")) {
      if (!util::parseBool(e.value, restoreSession)) warnings.push_back(U"restore should be yes or no");
    } else if (util::sameName(e.key, U"screen")) {
      if (parseInts(e.value, 2, n, rest) && rest.empty() && n[0] > 0 && n[1] > 0) {
        sessionW = n[0];
        sessionH = n[1];
      }
    } else if (util::sameName(e.key, U"window")) {
      // x,y,w,h,zoomed,line,col,top,file
      fs::path file;
      if (parseInts(e.value, 8, n, rest) && !rest.empty() && n[2] > 0 && n[3] > 0 && n[5] >= 0 && n[6] >= 0 &&
          n[7] >= 0 && tryPath(std::u32string(rest), file)) {
        SessionWindow w;
        w.x = n[0];
        w.y = n[1];
        w.w = n[2];
        w.h = n[3];
        w.zoomed = n[4] != 0;
        w.line = n[5];
        w.col = n[6];
        w.top = n[7];
        w.file = std::move(file);
        session.push_back(std::move(w));
      } else {
        badWindow = true;
      }
    }
  }
  if (badWindow) warnings.push_back(U"a [session] window line isn't x,y,w,h,zoomed,line,col,top,file");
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
  t += U"\n[session]\n";
  t += U"; The files open when Edit last closed, reopened when it starts with no files named.\n";
  t += U"; restore = no turns that off (also in Options > Editor).\n";
  t += U"restore = " + yesNo(restoreSession) + U"\n";
  if (sessionW > 0 && sessionH > 0) t += U"screen = " + str(sessionW) + U"," + str(sessionH) + U"\n";
  for (const SessionWindow& w : session) {
    t += U"window = " + str(w.x) + U"," + str(w.y) + U"," + str(w.w) + U"," + str(w.h) + U"," +
         str(w.zoomed ? 1 : 0) + U"," + str(w.line) + U"," + str(w.col) + U"," + str(w.top) + U"," +
         w.file.u32string() + U"\n";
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
